#!/usr/bin/env python3
"""pyb_sim.py - reference Python VM for MINIPYB1 (precompiled MiniPython bytecode).

    python pyb_sim.py cc_mini.pyb <file.cpp> [more args...]
    python pyb_sim.py prog.pyb --stdin LINE --cover --stats --disasm

This is the PC side reference implementation of the executor that
src/interp_py.cpp::run_pyb() implements on the device: same instruction set,
same operand encoding, same Value model and the same MiniPython semantics
(int/double/str(bytes)/list(shared)/range/iterator, applyBin rules, builtins
and soft memory charging).

Exit code 0 on success, 1 when the script raised (prints
"ERROR: <msg> (line 0)" exactly like py_proc_entry does).
"""

import math
import os
import struct
import sys

import mini_shim

MAGIC = b"MINIPYB1"
OPNAMES = {
    1: "HALT", 2: "PUSH_NONE", 3: "PUSH_I8", 4: "PUSH_I16", 5: "PUSH_I64",
    6: "PUSH_DBL", 7: "PUSH_STR", 8: "LOAD_LOCAL", 9: "STORE_LOCAL",
    10: "LOAD_GLOBAL", 11: "STORE_GLOBAL", 12: "MK_LIST", 13: "GET_INDEX",
    14: "SET_INDEX", 15: "BIN", 16: "UNARY", 17: "JUMP", 18: "JMP_IF_FALSE",
    19: "JMP_IF_TRUE", 20: "TO_BOOL", 21: "CALL_FUNC", 22: "CALL_BUILTIN",
    23: "METHOD", 24: "RETURN", 25: "GET_ITER", 26: "ITER_NEXT", 27: "DUP",
    28: "POP",
}
BOPNAMES = ["+", "-", "*", "/", "//", "%", "==", "!=", "<", ">", "<=", ">=", "in",
            "**"]
MNAMES = ["append", "upper", "lower", "strip", "split", "find", "replace",
          "startswith", "endswith", "isdigit", "join", "pop", "insert",
          "clear", "reverse", "sort", "extend", "count", "remove", "index"]


class PyError(Exception):
    def __init__(self, msg):
        Exception.__init__(self, msg)
        self.msg = msg


class VRange(object):
    __slots__ = ("cur", "end", "step")

    def __init__(self, cur, end, step):
        self.cur = cur
        self.end = end
        self.step = step


class VIter(object):
    __slots__ = ("mode", "obj", "idx", "cur", "end", "step")

    def __init__(self, mode, obj=None, idx=0, cur=0, end=0, step=1):
        self.mode = mode       # 0 list, 1 str, 2 range
        self.obj = obj
        self.idx = idx
        self.cur = cur
        self.end = end
        self.step = step


# ---------------------------------------------------------------- value helpers
def is_int(v):
    return type(v) is int


def is_dbl(v):
    return type(v) is float


def is_str(v):
    return type(v) is str


def is_list(v):
    return type(v) is list


def is_num(v):
    t = type(v)
    return t is int or t is float


def truthy(v):
    t = type(v)
    if v is None:
        return False
    if t is int:
        return v != 0
    if t is float:
        return v != 0.0
    if t is str:
        return v != ""
    if t is list:
        return len(v) > 0
    if t is VRange:
        return range_count(v) > 0
    return True            # iterator


def range_count(v):
    if v.step > 0:
        return (v.end - v.cur + v.step - 1) // v.step
    if v.step < 0:
        return (v.cur - v.end + (-v.step) - 1) // (-v.step)
    return 0


def to_str(v):
    t = type(v)
    if v is None:
        return "None"
    if t is int:
        return "%d" % v
    if t is float:
        return "%g" % v
    if t is str:
        return v
    if t is list:
        return "[" + ", ".join(to_str(x) for x in v) + "]"
    if t is VRange:
        return "range(...)"
    return "iter(...)"


def num_of(v):
    if type(v) is int:
        return float(v)
    if type(v) is float:
        return v
    raise PyError("expected number")


def int_of(v):
    if type(v) is int:
        return v
    if type(v) is float:
        return int(v)
    if type(v) is str:
        # strtoll: leading spaces, optional sign, digits, stop at junk
        i = 0
        n = len(v)
        while i < n and v[i] in " \t\n\r":
            i += 1
        sign = 1
        if i < n and v[i] in "+-":
            if v[i] == "-":
                sign = -1
            i += 1
        d = 0
        while i < n and "0" <= v[i] <= "9":
            d = d * 10 + (ord(v[i]) - 48)
            i += 1
        return sign * d
    raise PyError("expected int")


def vals_equal(a, b):
    ta, tb = type(a), type(b)
    if ta is tb:
        if a is None:
            return True
        if ta is list:
            if len(a) != len(b):
                return False
            for k in range(len(a)):
                if not vals_equal(a[k], b[k]):
                    return False
            return True
        if ta is VRange:
            return a.cur == b.cur and a.end == b.end and a.step == b.step
        if ta is VIter:
            return a is b
        return a == b
    if is_num(a) and is_num(b):
        return num_of(a) == num_of(b)
    return False


def apply_bin(op, a, b, charge):
    if op == "+":
        if type(a) is str and type(b) is str:
            s = a + b
            if len(s) > 24:
                charge(len(s))
            return s
        if type(a) is list and type(b) is list:
            l = a + b
            charge(32 + 8 * len(l))
            return l
        if is_num(a) and is_num(b):
            if is_int(a) and is_int(b):
                return a + b
            return num_of(a) + num_of(b)
        raise PyError("unsupported '+' operands")
    if op == "-":
        if is_num(a) and is_num(b):
            if is_int(a) and is_int(b):
                return a - b
            return num_of(a) - num_of(b)
        raise PyError("unsupported '-' operands")
    if op == "*":
        if type(a) is str and is_int(b):
            s = a * max(0, b)
            if len(s) > 24:
                charge(len(s))
            return s
        if is_int(a) and type(b) is str:
            s = b * max(0, a)
            if len(s) > 24:
                charge(len(s))
            return s
        if is_num(a) and is_num(b):
            if is_int(a) and is_int(b):
                return a * b
            return num_of(a) * num_of(b)
        raise PyError("unsupported '*' operands")
    if op == "/":
        y = num_of(b)
        if y == 0.0:
            raise PyError("division by zero")
        return num_of(a) / y
    if op == "**":
        if not is_num(a) or not is_num(b):
            raise PyError("unsupported '**' operands")
        if is_int(a) and is_int(b) and b >= 0:
            r = 1
            base = a
            ex = b
            while ex > 0:
                if ex & 1:
                    r *= base
                ex >>= 1
                if ex > 0:
                    base *= base
            return r
        return num_of(a) ** num_of(b)
    if op == "//":
        if is_int(a) and is_int(b):
            if b == 0:
                raise PyError("division by zero")
            return a // b
        y = num_of(b)
        if y == 0.0:
            raise PyError("division by zero")
        return math.floor(num_of(a) / y)
    if op == "%":
        if is_int(a) and is_int(b):
            if b == 0:
                raise PyError("division by zero")
            return a % b
        y = num_of(b)
        if y == 0.0:
            raise PyError("division by zero")
        x = num_of(a)
        return x - math.floor(x / y) * y
    if op == "==":
        return 1 if vals_equal(a, b) else 0
    if op == "!=":
        return 0 if vals_equal(a, b) else 1
    if op in ("<", ">", "<=", ">="):
        if type(a) is str and type(b) is str:
            if op == "<":
                return 1 if a < b else 0
            if op == ">":
                return 1 if a > b else 0
            if op == "<=":
                return 1 if a <= b else 0
            return 1 if a >= b else 0
        x = num_of(a)
        y = num_of(b)
        if op == "<":
            return 1 if x < y else 0
        if op == ">":
            return 1 if x > y else 0
        if op == "<=":
            return 1 if x <= y else 0
        return 1 if x >= y else 0
    if op == "in":
        if type(b) is str:
            if type(a) is not str:
                raise PyError("'in' needs string")
            return 1 if a in b else 0
        if type(b) is list:
            for x in b:
                if vals_equal(x, a):
                    return 1
            return 0
        raise PyError("unsupported 'in' operand")
    raise PyError("unknown operator " + op)


# ------------------------------------------------------------------- bytecode
class Program(object):
    def __init__(self, data):
        if data[:8] != MAGIC:
            raise PyError("bad bytecode magic")
        pos = 0
        found = False
        while pos < len(data):
            nl = data.find(b"\n", pos)
            if nl < 0:
                raise PyError("bad bytecode header")
            line = data[pos:nl]
            pos = nl + 1
            if line.endswith(b"\r"):
                line = line[:-1]
            if line == b"DATA":
                found = True
                break
        if not found:
            raise PyError("bytecode header missing DATA")

        def rd_u32():
            nonlocal pos
            if pos + 4 > len(data):
                raise PyError("truncated bytecode")
            v = struct.unpack_from("<I", data, pos)[0]
            pos += 4
            return v

        nstr = rd_u32()
        if nstr > 65536:
            raise PyError("too many bytecode strings")
        strs = []
        for _ in range(nstr):
            ln = rd_u32()
            if pos + ln > len(data):
                raise PyError("truncated bytecode strings")
            strs.append(data[pos:pos + ln].decode("latin-1"))
            pos += ln
        self.nstr = nstr
        self.strs = strs
        self.nglob = rd_u32()
        if self.nglob > 8192:
            raise PyError("too many bytecode globals")
        self.nfunc = rd_u32()
        if self.nfunc > 2048:
            raise PyError("too many bytecode functions")
        self.funcs = []
        for _ in range(self.nfunc):
            entry = rd_u32()
            npar = rd_u32()
            nloc = rd_u32()
            nidx = rd_u32()
            nlen = rd_u32()
            self.funcs.append((entry, npar, nloc, nidx, nlen))
        self.codelen = rd_u32()
        if pos + self.codelen > len(data):
            raise PyError("truncated bytecode code")
        self.code = data[pos:pos + self.codelen]
        self.size = len(data)

    def name_of(self, fid):
        if fid >= len(self.funcs):
            return "?"
        return self.strs[self.funcs[fid][3]]


def disasm(prog):
    code = prog.code
    pc = 0
    n = len(code)
    out = []
    while pc < n:
        start = pc
        op = code[pc]
        pc += 1
        nm = OPNAMES.get(op, "?%d" % op)
        arg = ""
        if nm in ("PUSH_I8",):
            arg = str(struct.unpack_from("<b", code, pc)[0])
            pc += 1
        elif nm in ("PUSH_I16",):
            arg = str(struct.unpack_from("<h", code, pc)[0])
            pc += 2
        elif nm in ("PUSH_I64",):
            arg = str(struct.unpack_from("<q", code, pc)[0])
            pc += 8
        elif nm in ("PUSH_DBL",):
            arg = repr(struct.unpack_from("<d", code, pc)[0])
            pc += 8
        elif nm in ("PUSH_STR", "CALL_BUILTIN"):
            idx = struct.unpack_from("<H", code, pc)[0]
            pc += 2
            if nm == "CALL_BUILTIN":
                argc = code[pc]
                pc += 1
                arg = "%s argc=%d" % (prog.strs[idx], argc)
            else:
                arg = "s%d=%r" % (idx, prog.strs[idx])
        elif nm in ("LOAD_LOCAL", "STORE_LOCAL", "LOAD_GLOBAL", "STORE_GLOBAL",
                    "MK_LIST"):
            arg = str(struct.unpack_from("<H", code, pc)[0])
            pc += 2
        elif nm in ("BIN", "UNARY"):
            arg = str(code[pc])
            if nm == "BIN":
                arg += " (" + BOPNAMES[code[pc]] + ")"
            pc += 1
        elif nm in ("JUMP", "JMP_IF_FALSE", "JMP_IF_TRUE", "ITER_NEXT"):
            arg = "-> %d" % struct.unpack_from("<I", code, pc)[0]
            pc += 4
        elif nm == "CALL_FUNC":
            fid = struct.unpack_from("<H", code, pc)[0]
            argc = code[pc + 2]
            pc += 3
            arg = "f%d=%s argc=%d" % (fid, prog.name_of(fid), argc)
        elif nm == "METHOD":
            mid = code[pc]
            argc = code[pc + 1]
            pc += 2
            arg = "%s argc=%d" % (MNAMES[mid], argc)
        out.append("%6d  %-14s %s" % (start, nm, arg))
    return "\n".join(out)


def _next_pow2(n):
    c = 1
    while c < n:
        c = c * 2
    return c


def heap_alloc(roots, prog):
    """Estimator of the device C++ heap footprint.

    The MCU Value is 80 bytes (enum+pad, int64, double, std::string(32),
    shared_ptr(16), r1..r3(24)) and a list is a shared_ptr<vector<Value>> whose
    capacity doubles: a list of n elements costs next_pow2(n) * 96 bytes.
    Strings inside a Value cost len+9 only when longer than the SSO (15 bytes).
    The bytecode image (std::string) and the string table are counted too.

    roots = (globals_list, stack, frames) ; returns (total, {owner: cost}).
    """
    VALUE = 80
    LIST_HDR = 56
    STR_SSO = 15
    seen = set()

    def walk(v, acc):
        t = type(v)
        if t is list:
            i = id(v)
            if i in seen:
                return
            seen.add(i)
            acc[0] += LIST_HDR + (0 if not v else _next_pow2(len(v)) * VALUE)
            for x in v:
                walk(x, acc)
        elif t is str:
            if len(v) > STR_SSO:
                i = id(v)
                if i in seen:
                    return
                seen.add(i)
                acc[0] += len(v) + 9
        elif t is VIter:
            if v.obj is not None and not isinstance(v.obj, (int, float)):
                walk(v.obj, acc)
        elif t is VRange:
            pass

    globals_, stack, frames = roots
    total = 0
    owners = {}
    for k, v in enumerate(globals_):
        acc = [0]
        walk(v, acc)
        total += acc[0]
        if acc[0] > 0:
            owners[k] = acc[0]
    # the globals vector itself: one Value slot per global
    nn = len(globals_) * VALUE
    total += nn
    owners[-3] = nn
    acc = [0]
    for v in stack:
        walk(v, acc)
    # value-stack vector storage + its elements
    acc[0] += len(stack) * VALUE
    total += acc[0]
    owners[-1] = acc[0]
    acc = [0]
    for (retpc, loc) in frames:
        acc[0] += len(loc) * VALUE
        for v in loc:
            walk(v, acc)
    total += acc[0]
    owners[-2] = acc[0]
    # the bytecode image (one std::string) + in-place string/func tables
    # (strings are offset/len pairs into the image: 8 B each)
    total += prog.size + 9
    total += prog.nstr * 8 + 20 * prog.nfunc
    return total, owners


def run(prog, argv, stdin_lines=None, cover=False, stats=False, linemap=None,
        erpc=None, gdump=None, hist=None, heap=None, gnames=None):
    code = prog.code
    code_len = len(code)
    globals_ = [None] * prog.nglob
    if prog.nglob > 0:
        globals_[0] = list(argv)        # slot 0 is ARGV (see SPEC)
    if gdump is not None:
        gdump.append(globals_)
    stack = []
    frames = []
    depth = 0
    pc = 0
    charge = [0]
    peak = [0]
    heap_peak = [0]
    heap_frames = [None]
    heap_stack = [None]
    heap_at = [0]
    heap_own = [{}]
    stdin_lines = list(stdin_lines or [])
    stdin_pos = [0]
    out = sys.stdout.buffer
    seen_ops = set()
    ninst = 0
    max_stack = 0
    max_depth = 0
    trace = []
    lastpc = [0]

    def add_charge(n):
        charge[0] += n
        if charge[0] > peak[0]:
            peak[0] = charge[0]

    def read_line():
        if stdin_pos[0] >= len(stdin_lines):
            return ""
        ln = stdin_lines[stdin_pos[0]]
        stdin_pos[0] += 1
        return ln

    add_charge(prog.size + 512)
    watchpc = int(os.environ.get("PYB_WATCHPC", "-1"))
    watchg = [int(x) for x in os.environ.get("PYB_WATCHG", "").split(",")
              if x.strip()]
    prof = {} if os.environ.get("PYB_PROF") else None

    def do_method(mid, obj, args):
        """METHOD opcode 语义（与 interp_py.cpp::Interp::pybMethod / 源码解释器一致）"""
        if mid == 0:
            if type(obj) is not list or len(args) != 1:
                raise PyError("unknown method 'append'")
            obj.append(args[0])
            return None
        if 1 <= mid <= 10:
            if type(obj) is not str:
                raise PyError("unknown method (string expected)")
            if mid == 1:
                return upper(obj)
            if mid == 2:
                return lower(obj)
            if mid == 3:
                return obj.strip(" \t\r\n")
            if mid == 4:
                if not args:
                    return obj.split()
                sep = "%s" % (args[0],)
                add_charge(32 + 8 * (len(obj) + 1))
                return obj.split(sep)
            if mid == 5:
                if len(args) < 1 or len(args) > 2:
                    raise PyError("find() takes 1..2 arguments")
                return obj.find("%s" % (args[0],), 0 if len(args) == 1 else int(args[1]))
            if mid == 6:
                if len(args) != 2:
                    raise PyError("replace() takes 2 arguments")
                return obj.replace("%s" % (args[0],), "%s" % (args[1],))
            if mid == 7:
                return 1 if obj.startswith("%s" % (args[0],)) else 0
            if mid == 8:
                return 1 if obj.endswith("%s" % (args[0],)) else 0
            if mid == 9:
                return 1 if (obj != "" and obj.isdigit()) else 0
            if len(args) != 1 or type(args[0]) is not list:
                raise PyError("join(list)")
            return obj.join("%s" % (x,) for x in args[0])
        if type(obj) is not list:
            raise PyError("unknown method (list expected)")
        if mid == 11:
            if not obj:
                raise PyError("IndexError: pop from empty list")
            return obj.pop() if not args else obj.pop(int(args[0]))
        if mid == 12:
            if len(args) != 2:
                raise PyError("insert() takes 2 arguments")
            obj.insert(int(args[0]), args[1])
            return None
        if mid == 13:
            del obj[:]
            return None
        if mid == 14:
            obj.reverse()
            return None
        if mid == 15:
            obj.sort(key=lambda v: (0, str(v)) if isinstance(v, str) else (1, float(v)))
            return None
        if mid == 16:
            if len(args) != 1 or type(args[0]) is not list:
                raise PyError("extend(list)")
            obj.extend(args[0])
            return None
        if mid == 17:
            if len(args) != 1:
                raise PyError("count() takes 1 argument")
            return sum(1 for x in obj if x == args[0])
        if mid == 18:
            if len(args) != 1:
                raise PyError("remove() takes 1 argument")
            try:
                obj.remove(args[0])
            except ValueError:
                raise PyError("ValueError: list.remove(x): x not in list")
            return None
        if len(args) != 1:
            raise PyError("index() takes 1 argument")
        try:
            return obj.index(args[0])
        except ValueError:
            raise PyError("ValueError: value not in list")

    def done(rc):
        if prof is not None:
            with open(os.environ.get("PYB_PROF_OUT", "prof.txt"), "w") as pf:
                for k in sorted(prof):
                    pf.write("%d %d\n" % (k, prof[k]))
        tot, own = heap_alloc((globals_, stack, frames), prog)
        if tot > heap_peak[0]:
            heap_peak[0] = tot
            heap_at[0] = ninst
            heap_own[0] = own
        if heap is not None:
            heap.append((heap_peak[0], heap_at[0], heap_own[0], gnames,
                         heap_frames[0], heap_stack[0]))
        return finish(rc, charge, peak, ninst, seen_ops, cover, stats, max_stack,
                      max_depth, prog)

    while pc < code_len:
        instpc = pc
        if erpc is not None:
            erpc[0] = instpc
        if hist is not None:
            hist.append((instpc, code[pc]))
            if len(hist) > 400:
                del hist[0:200]
        if prof is not None:
            prof[instpc] = prof.get(instpc, 0) + 1
        op = code[pc]
        pc += 1
        ninst += 1
        if cover:
            seen_ops.add(op)
        if watchpc >= 0 and instpc == watchpc:
            gv = []
            for ws in watchg:
                x = globals_[ws] if ws < len(globals_) else None
                gv.append(len(x) if type(x) is list else x)
            sys.stderr.write("[W pc=%d g=%s frames=%d stk=%s]\n"
                             % (instpc, gv, len(frames),
                                [to_str(x)[:24] for x in stack[-3:]]))
        if heap is not None and (ninst % 500) == 0:
            tot, own = heap_alloc((globals_, stack, frames), prog)
            if tot > heap_peak[0]:
                heap_peak[0] = tot
                heap_at[0] = ninst
                heap_own[0] = own
                heap_frames[0] = [(len(loc), rp) for (rp, loc) in frames]
                heap_stack[0] = [(type(x).__name__, len(x) if type(x) is list else (len(x) if type(x) is str else x)) for x in stack]
        if op == 8:                                  # LOAD_LOCAL
            slot = code[pc] | (code[pc + 1] << 8)
            pc += 2
            if not frames or slot >= len(frames[-1][1]):
                raise PyError("bad local slot")
            stack.append(frames[-1][1][slot])
        elif op == 9:                                # STORE_LOCAL
            slot = code[pc] | (code[pc + 1] << 8)
            pc += 2
            if not frames or slot >= len(frames[-1][1]):
                raise PyError("bad local slot")
            if not stack:
                raise PyError("bytecode stack underflow")
            frames[-1][1][slot] = stack.pop()
        elif op == 10:                               # LOAD_GLOBAL
            slot = code[pc] | (code[pc + 1] << 8)
            pc += 2
            if slot >= len(globals_):
                raise PyError("bad global slot")
            stack.append(globals_[slot])
        elif op == 11:                               # STORE_GLOBAL
            slot = code[pc] | (code[pc + 1] << 8)
            pc += 2
            if slot >= len(globals_):
                raise PyError("bad global slot")
            if not stack:
                raise PyError("bytecode stack underflow")
            globals_[slot] = stack.pop()
        elif op == 3:                                # PUSH_I8
            v = code[pc]
            pc += 1
            stack.append(v - 256 if v >= 128 else v)
        elif op == 4:                                # PUSH_I16
            stack.append(struct.unpack_from("<h", code, pc)[0])
            pc += 2
        elif op == 5:                                # PUSH_I64
            stack.append(struct.unpack_from("<q", code, pc)[0])
            pc += 8
        elif op == 6:                                # PUSH_DBL
            stack.append(struct.unpack_from("<d", code, pc)[0])
            pc += 8
        elif op == 7:                                # PUSH_STR
            idx = code[pc] | (code[pc + 1] << 8)
            pc += 2
            if idx >= len(prog.strs):
                raise PyError("bad bytecode string index")
            s = prog.strs[idx]
            if len(s) > 24:
                add_charge(len(s))
            stack.append(s)
        elif op == 2:                                # PUSH_NONE
            stack.append(None)
        elif op == 15:                               # BIN
            bop = code[pc]
            pc += 1
            if bop >= 14:
                raise PyError("bad BIN op")
            if len(stack) < 2:
                raise PyError("bytecode stack underflow")
            b = stack.pop()
            a = stack.pop()
            stack.append(apply_bin(BOPNAMES[bop], a, b, add_charge))
        elif op == 18:                               # JMP_IF_FALSE
            tgt = struct.unpack_from("<I", code, pc)[0]
            pc += 4
            if not stack:
                raise PyError("bytecode stack underflow")
            if not truthy(stack.pop()):
                pc = tgt
        elif op == 19:                               # JMP_IF_TRUE
            tgt = struct.unpack_from("<I", code, pc)[0]
            pc += 4
            if not stack:
                raise PyError("bytecode stack underflow")
            if truthy(stack.pop()):
                pc = tgt
        elif op == 17:                               # JUMP
            pc = struct.unpack_from("<I", code, pc)[0]
        elif op == 21:                               # CALL_FUNC
            fid = code[pc] | (code[pc + 1] << 8)
            argc = code[pc + 2]
            pc += 3
            if fid >= len(prog.funcs):
                raise PyError("bad function id")
            entry, npar, nloc, _ni, _nl = prog.funcs[fid]
            if argc != npar:
                raise PyError("TypeError: wrong number of arguments")
            if len(stack) < argc:
                raise PyError("bytecode stack underflow")
            args = stack[len(stack) - argc:]
            del stack[len(stack) - argc:]
            if depth >= 64:
                raise PyError("RecursionError: too deep")
            depth += 1
            if depth > max_depth:
                max_depth = depth
            add_charge(128)
            nl = nloc if nloc >= npar else npar
            frames.append([pc, [None] * nl])
            for k in range(npar):
                frames[-1][1][k] = args[k]
            if entry > code_len:
                raise PyError("bad function entry")
            pc = entry
        elif op == 22:                               # CALL_BUILTIN
            idx = code[pc] | (code[pc + 1] << 8)
            argc = code[pc + 2]
            pc += 3
            if idx >= len(prog.strs):
                raise PyError("bad bytecode string index")
            if len(stack) < argc:
                raise PyError("bytecode stack underflow")
            args = stack[len(stack) - argc:]
            del stack[len(stack) - argc:]
            stack.append(call_builtin(prog.strs[idx], args, add_charge, read_line))
        elif op == 12:                               # MK_LIST
            n = code[pc] | (code[pc + 1] << 8)
            pc += 2
            if len(stack) < n:
                raise PyError("bytecode stack underflow")
            if n:
                lst = stack[len(stack) - n:]
                del stack[len(stack) - n:]
            else:
                lst = []
            add_charge(32 + 8 * n)
            stack.append(lst)
        elif op == 13:                               # GET_INDEX
            if len(stack) < 2:
                raise PyError("bytecode stack underflow")
            idx_v = stack.pop()
            obj = stack.pop()
            i = int_of(idx_v)
            if type(obj) is list:
                n = len(obj)
                if i < 0:
                    i += n
                if i < 0 or i >= n:
                    raise PyError("IndexError: list index out of range")
                stack.append(obj[i])
            elif type(obj) is str:
                n = len(obj)
                if i < 0:
                    i += n
                if i < 0 or i >= n:
                    raise PyError("IndexError: string index out of range")
                stack.append(obj[i])
            else:
                raise PyError("object is not subscriptable")
        elif op == 14:                               # SET_INDEX
            if len(stack) < 3:
                raise PyError("bytecode stack underflow")
            val = stack.pop()
            idx_v = stack.pop()
            obj = stack.pop()
            if type(obj) is not list:
                raise PyError("object is not subscriptable")
            i = int_of(idx_v)
            n = len(obj)
            if i < 0:
                i += n
            if i < 0 or i >= n:
                raise PyError("IndexError: list index out of range")
            obj[i] = val
        elif op == 16:                               # UNARY
            uop = code[pc]
            pc += 1
            if not stack:
                raise PyError("bytecode stack underflow")
            a = stack.pop()
            if uop == 0:
                if is_int(a):
                    stack.append(-a)
                elif type(a) is float:
                    stack.append(-a)
                else:
                    raise PyError("unsupported unary '-' operand")
            elif uop == 1:
                stack.append(a)
            elif uop == 2:
                stack.append(0 if truthy(a) else 1)
            else:
                raise PyError("bad UNARY op")
        elif op == 20:                               # TO_BOOL
            if not stack:
                raise PyError("bytecode stack underflow")
            stack.append(1 if truthy(stack.pop()) else 0)
        elif op == 23:                               # METHOD
            mid = code[pc]
            argc = code[pc + 1]
            pc += 2
            if mid >= 20:
                raise PyError("bad method id")
            if len(stack) < argc + 1:
                raise PyError("bytecode stack underflow")
            args = stack[len(stack) - argc:] if argc else []
            if argc:
                del stack[len(stack) - argc:]
            obj = stack.pop()
            stack.append(do_method(mid, obj, args))
        elif op == 27:                               # DUP
            if not stack:
                raise PyError("bytecode stack underflow")
            stack.append(stack[-1])
        elif op == 28:                               # POP
            if not stack:
                raise PyError("bytecode stack underflow")
            stack.pop()
        elif op == 24:                               # RETURN
            if not stack:
                raise PyError("bytecode stack underflow")
            v = stack.pop()
            if not frames:
                return done(0)
            retpc, _loc = frames.pop()
            if depth > 0:
                depth -= 1
            add_charge(-128)
            pc = retpc
            stack.append(v)
        elif op == 25:                               # GET_ITER
            if not stack:
                raise PyError("bytecode stack underflow")
            v = stack.pop()
            if hist is not None:
                if type(v) is VRange:
                    sys.stderr.write("[GET_ITER pc=%d range(%d,%d,%d)]\n"
                                     % (instpc, v.cur, v.end, v.step))
                else:
                    sys.stderr.write("[GET_ITER pc=%d %s]\n"
                                     % (instpc, to_str(v)[:80]))
            if type(v) is list:
                stack.append(VIter(0, list(v), 0))
            elif type(v) is str:
                stack.append(VIter(1, v, 0))
            elif type(v) is VRange:
                stack.append(VIter(2, None, 0, v.cur, v.end, v.step))
            else:
                raise PyError("for loop can only iterate range/list/str")
        elif op == 26:                               # ITER_NEXT
            endt = struct.unpack_from("<I", code, pc)[0]
            pc += 4
            if hist is not None and instpc == int(os.environ.get("PYB_WATCH", "-1")):
                sys.stderr.write("[WATCH pc=%d stack=[%s]]\n"
                                 % (instpc, ", ".join(to_str(x)[:40] for x in stack)))
            if endt > code_len:
                raise PyError("bad jump target")
            if not stack or type(stack[-1]) is not VIter:
                raise PyError("bad iterator")
            it = stack[-1]
            if hist is not None:
                sys.stderr.write("[ITER_NEXT pc=%d mode=%d idx=%d cur=%d end=%d step=%d stackdepth=%d]\n"
                                 % (instpc, it.mode, it.idx, it.cur, it.end, it.step,
                                    len(stack)))
            if it.mode == 0:
                if it.idx >= len(it.obj):
                    stack.pop()
                    pc = endt
                else:
                    v = it.obj[it.idx]
                    it.idx += 1
                    stack.append(v)
            elif it.mode == 1:
                if it.idx >= len(it.obj):
                    stack.pop()
                    pc = endt
                else:
                    ch = it.obj[it.idx]
                    it.idx += 1
                    stack.append(ch)
            else:
                if (it.step > 0 and it.cur >= it.end) or \
                        (it.step < 0 and it.cur <= it.end):
                    stack.pop()
                    pc = endt
                else:
                    cur = it.cur
                    it.cur += it.step
                    stack.append(cur)
        elif op == 1:                                # HALT
            return done(0)
        else:
            raise PyError("bad bytecode opcode %d" % op)
        if len(stack) > max_stack:
            max_stack = len(stack)
        if len(stack) > 4096:
            raise PyError("bytecode stack overflow")
    return done(0)


def upper(s):
    out = []
    for c in s:
        if "a" <= c <= "z":
            out.append(chr(ord(c) - 32))
        else:
            out.append(c)
    return "".join(out)


def lower(s):
    out = []
    for c in s:
        if "A" <= c <= "Z":
            out.append(chr(ord(c) + 32))
        else:
            out.append(c)
    return "".join(out)


def finish(rc, charge, peak, ninst, seen_ops, cover, stats, max_stack,
           max_depth, prog):
    if cover:
        sys.stderr.write("PYB_COVER " + " ".join(str(x) for x in sorted(seen_ops))
                         + "\n")
    if stats:
        sys.stderr.write("PYB_STATS size=%d instrs=%d stack=%d depth=%d "
                         "charge_peak=%d charge_end=%d ops=%d\n"
                         % (prog.size, ninst, max_stack, max_depth, peak[0],
                            charge[0], len(seen_ops)))
    return rc


def call_builtin(name, args, charge, read_line):
    if name == "print":
        parts = [to_str(a) for a in args]
        sys.stdout.buffer.write((" ".join(parts) + "\n").encode("latin-1"))
        sys.stdout.buffer.flush()
        return None
    if name == "len":
        if len(args) != 1:
            raise PyError("len() takes 1 argument")
        v = args[0]
        if type(v) is str:
            return len(v)
        if type(v) is list:
            return len(v)
        if type(v) is VRange:
            return range_count(v)
        raise PyError("len() unsupported type")
    if name == "range":
        if len(args) == 1:
            a, b, st = 0, int_of(args[0]), 1
        elif len(args) == 2:
            a, b, st = int_of(args[0]), int_of(args[1]), 1
        elif len(args) == 3:
            a, b, st = int_of(args[0]), int_of(args[1]), int_of(args[2])
        else:
            raise PyError("range() takes 1..3 arguments")
        if st == 0:
            raise PyError("range() step cannot be 0")
        return VRange(a, b, st)
    if name == "int":
        if len(args) != 1:
            raise PyError("int() takes 1 argument")
        if type(args[0]) is str:
            t = args[0].strip()
            try:
                return int(float(t))
            except ValueError:
                raise PyError("invalid literal for int(): '%s'" % args[0])
        return int_of(args[0])
    if name == "float":
        if len(args) != 1:
            raise PyError("float() takes 1 argument")
        if type(args[0]) is str:
            try:
                return float(args[0].strip())
            except ValueError:
                raise PyError("could not convert string to float: '%s'" % args[0])
        return float(num_of(args[0]))
    if name == "str":
        s = to_str(args[0]) if args else ""
        if len(s) > 24:
            charge(len(s))
        return s
    if name == "abs":
        if len(args) != 1:
            raise PyError("abs() takes 1 argument")
        if is_int(args[0]):
            return -args[0] if args[0] < 0 else args[0]
        return math.fabs(num_of(args[0]))
    if name == "min" or name == "max":
        if len(args) < 2:
            raise PyError("%s() needs at least 2 arguments" % name)
        want_max = name == "max"
        best = args[0]
        for k in range(1, len(args)):
            if type(best) is str and type(args[k]) is str:
                greater = args[k] > best
            else:
                greater = num_of(args[k]) > num_of(best)
            if want_max and greater or (not want_max and not greater):
                best = args[k]
        return best
    if name == "input":
        if args:
            sys.stdout.buffer.write(to_str(args[0]).encode("latin-1"))
            sys.stdout.buffer.flush()
        line = read_line()
        if len(line) > 24:
            charge(len(line))
        return line
    if name == "delay" or name == "sleep":
        if len(args) != 1:
            raise PyError("%s() takes 1 argument" % name)
        num_of(args[0])
        return None
    if name == "read_text":
        if len(args) != 1 or type(args[0]) is not str:
            raise PyError("read_text(path)")
        host = mini_shim.resolve(args[0])
        if not os.path.isfile(host):
            raise PyError("cannot read " + args[0])
        with open(host, "rb") as f:
            t = f.read().decode("latin-1")
        if len(t) > 24:
            charge(len(t))
        return t
    if name == "write_text" or name == "append_text":
        if len(args) != 2 or type(args[0]) is not str:
            raise PyError("%s(path, text)" % name)
        host = mini_shim.resolve(args[0], create=True)
        d = os.path.dirname(host)
        try:
            if d and not os.path.isdir(d):
                os.makedirs(d)
            mode = "wb" if name == "write_text" else "ab"
            with open(host, mode) as f:
                f.write(to_str(args[1]).encode("latin-1"))
            return 1
        except OSError:
            return 0
    if name == "file_exists":
        if len(args) != 1 or type(args[0]) is not str:
            raise PyError("file_exists(path)")
        return 1 if os.path.isfile(mini_shim.resolve(args[0])) else 0
    if name == "chr":
        if len(args) != 1:
            raise PyError("chr() takes 1 argument")
        return chr(int_of(args[0]) & 0xFF)
    if name == "join":
        if len(args) != 1 or type(args[0]) is not list:
            raise PyError("join(list)")
        r = "".join(to_str(x) for x in args[0])
        if len(r) > 24:
            charge(len(r))
        return r
    if name == "pack_u32":
        if len(args) != 1:
            raise PyError("pack_u32(n)")
        return struct.pack("<I", int_of(args[0]) & 0xFFFFFFFF).decode("latin-1")
    if name == "pack_i64":
        if len(args) != 1:
            raise PyError("pack_i64(n)")
        v = int_of(args[0])
        v &= 0xFFFFFFFFFFFFFFFF
        if v >= 0x8000000000000000:
            v -= 0x10000000000000000
        return struct.pack("<q", v).decode("latin-1")
    if name == "pack_double":
        if len(args) != 1:
            raise PyError("pack_double(x)")
        return struct.pack("<d", num_of(args[0])).decode("latin-1")
    if name == "error":
        m = to_str(args[0]) if args else "error"
        raise PyError(m)
    # ---- 设备内建的数学/转换函数（与 interp_py.cpp callBuiltin 同名同义）----
    if name in ("sqrt", "exp", "log", "log10", "sin", "cos", "tan", "asin",
                "acos", "atan", "floor", "ceil", "fabs", "trunc", "sinh",
                "cosh", "tanh", "log2", "cbrt"):
        if len(args) != 1:
            raise PyError("%s needs 1 argument" % name)
        fn = {"sqrt": math.sqrt, "exp": math.exp, "log": math.log,
              "log10": math.log10, "sin": math.sin, "cos": math.cos,
              "tan": math.tan, "asin": math.asin, "acos": math.acos,
              "atan": math.atan, "floor": math.floor, "ceil": math.ceil,
              "fabs": abs, "trunc": math.trunc, "sinh": math.sinh,
              "cosh": math.cosh, "tanh": math.tanh, "log2": math.log2,
              "cbrt": lambda v: (abs(v) ** (1.0 / 3.0)) * (1 if v >= 0 else -1),
              }[name]
        try:
            return float(fn(num_of(args[0])))
        except ValueError:
            raise PyError("%s: domain error" % name)
    if name in ("pow", "fmod", "atan2", "copysign"):
        if len(args) != 2:
            raise PyError("%s needs 2 arguments" % name)
        a = num_of(args[0])
        b = num_of(args[1])
        if name == "pow":
            return float(a ** b)
        if name == "fmod":
            return math.fmod(a, b)
        if name == "atan2":
            return math.atan2(a, b)
        return math.copysign(a, b)
    if name in ("isfinite", "isinf", "isnan"):
        if len(args) != 1:
            raise PyError("%s needs 1 argument" % name)
        v = num_of(args[0])
        if name == "isfinite":
            return 1 if (v == v and abs(v) != float("inf")) else 0
        if name == "isinf":
            return 1 if abs(v) == float("inf") else 0
        return 1 if v != v else 0
    if name == "ord":
        if len(args) != 1 or type(args[0]) is not str or len(args[0]) < 1:
            raise PyError("ord(s): need a string")
        return ord(args[0][0])
    raise PyError("NameError: function '%s' is not defined" % name)


def split_args(argv):
    """Device argv: ARGV[0] = script, the rest split on spaces/tabs."""
    out = []
    for a in argv:
        for part in a.replace("\t", " ").split(" "):
            if part != "":
                out.append(part)
    return out


def line_at(linemap, pc):
    """linemap is the monotonic [(pc, line)] list written by `pycomp.py --map`."""
    best = 0
    for (p, ln) in linemap:
        if p <= pc:
            best = ln
        else:
            break
    return best


def main(argv):
    if len(argv) < 2:
        sys.stdout.write("usage: pyb_sim.py <prog.pyb> [args...] "
                         "[--stdin LINE] [--cover] [--stats] [--disasm] "
                         "[--map FILE]\n")
        return 2
    path = argv[1]
    rest = []
    stdin_lines = []
    cover = False
    stats = False
    want_heap = False
    want_disasm = False
    mapfile = None
    i = 2
    while i < len(argv):
        a = argv[i]
        if a == "--stdin":
            i += 1
            stdin_lines.append(argv[i])
        elif a == "--cover":
            cover = True
        elif a == "--stats":
            stats = True
        elif a == "--heap":
            want_heap = True
        elif a == "--disasm":
            want_disasm = True
        elif a == "--map":
            i += 1
            mapfile = argv[i]
        else:
            rest.append(a)
        i += 1
    with open(path, "rb") as f:
        blob = f.read()
    try:
        prog = Program(blob)
    except PyError as e:
        sys.stdout.write("ERROR: %s (line 0)\n" % e.msg)
        return 1
    if want_disasm:
        sys.stdout.write(disasm(prog) + "\n")
        return 0
    linemap = None
    if mapfile:
        linemap = []
        with open(mapfile) as f:
            for ln in f:
                parts = ln.split()
                if len(parts) == 2:
                    linemap.append((int(parts[0]), int(parts[1])))
    argv_list = [path] + split_args(rest)
    rc = 0
    erpc = [0]
    gdump = []
    hist = [] if os.environ.get("PYB_TRACE") else None
    heap = [] if want_heap else None
    gnames = None
    if want_heap and mapfile and os.path.isfile(mapfile + ".gmap"):
        gnames = {0: "ARGV"}
        with open(mapfile + ".gmap") as f:
            for ln in f:
                pp = ln.split()
                if len(pp) == 2 and not pp[0].startswith("f"):
                    gnames[int(pp[0])] = pp[1]
    try:
        run(prog, argv_list, stdin_lines, cover, stats, linemap, erpc, gdump,
            hist, heap, gnames)
    except PyError as e:
        msg = "ERROR: %s (line 0)" % e.msg
        if linemap:
            msg += "  [pc=%d  %s:%d]" % (erpc[0], "source", line_at(linemap, erpc[0]))
        sys.stdout.buffer.write((msg + "\n").encode("latin-1"))
        sys.stdout.buffer.flush()
        if hist:
            st = {}
            for l in disasm(prog).split("\n"):
                l = l.strip()
                if l:
                    st[int(l.split()[0])] = l
            sys.stderr.write("trace tail:\n")
            for (p2, o2) in hist[-50:]:
                ln2 = line_at(linemap, p2) if linemap else 0
                sys.stderr.write("  %s   # line %d\n" % (st.get(p2, "?"), ln2))
        if linemap or os.environ.get("PYB_TRACE"):
            sys.stderr.write(disasm_around(prog, erpc[0], linemap) + "\n")
            if gdump and mapfile and os.path.isfile(mapfile + ".gmap"):
                gnames = {}
                with open(mapfile + ".gmap") as f:
                    for ln in f:
                        p = ln.split()
                        if len(p) == 2 and not p[0].startswith("f"):
                            gnames[int(p[0])] = p[1]
                for (slot, nm) in sorted(gnames.items()):
                    if slot < len(gdump[0]):
                        v = gdump[0][slot]
                        if v is not None:
                            sys.stderr.write("  g%d %s = %s\n"
                                             % (slot, nm, to_str(v)[:70]))
        rc = 1
    except RecursionError:
        sys.stdout.buffer.write(b"ERROR: RecursionError: too deep (line 0)\n")
        sys.stdout.buffer.flush()
        rc = 1
    if heap and heap[0]:
        tot, at, own, gnm = heap[0][0], heap[0][1], heap[0][2], heap[0][3]
        sys.stderr.write("PYB_HEAP peak=%d bytes at instr %d (~%dKB)\n"
                         % (tot, at, tot // 1024))
        rows = []
        for k, cost in own.items():
            if k == -1:
                nm = "<stack>"
            elif k == -2:
                nm = "<frames>"
            elif k == -3:
                nm = "<globals vector>"
            elif gnm and k in gnm:
                nm = gnm[k]
            else:
                nm = "global#%d" % k
            rows.append((cost, nm))
        rows.sort(reverse=True)
        for (cost, nm) in rows[:80]:
            sys.stderr.write("    %-22s %7d B  (%d%%)\n"
                             % (nm, cost, 100 * cost // max(1, tot)))
    return rc


def disasm_around(prog, pc, linemap, count=6):
    code = prog.code
    # walk instruction starts, keep the ones near pc
    starts = []
    p = 0
    n = len(code)
    while p < n:
        starts.append(p)
        op = code[p]
        nm = OPNAMES.get(op, "")
        p += 1
        if nm == "PUSH_I8" or nm in ("BIN", "UNARY"):
            p += 1
        elif nm == "PUSH_I16" or nm in ("PUSH_STR", "LOAD_LOCAL", "STORE_LOCAL",
                                        "LOAD_GLOBAL", "STORE_GLOBAL", "MK_LIST",
                                        "METHOD"):
            p += 2
        elif nm in ("JUMP", "JMP_IF_FALSE", "JMP_IF_TRUE", "ITER_NEXT"):
            p += 4
        elif nm == "PUSH_I64" or nm == "PUSH_DBL":
            p += 8
        elif nm in ("CALL_FUNC", "CALL_BUILTIN"):
            p += 3
    idx = 0
    for k, s in enumerate(starts):
        if s <= pc:
            idx = k
    lo = max(0, idx - count)
    hi = min(len(starts), idx + 2)
    lines = disasm(prog).split("\n")
    out = []
    for k in range(lo, hi):
        s = starts[k]
        ln = line_at(linemap, s) if linemap else 0
        mark = ">>" if s == starts[idx] else "  "
        out.append("%s %s   # line %d" % (mark, lines[k] if k < len(lines) else "", ln))
    return "\n".join(out)


if __name__ == "__main__":
    sys.exit(main(sys.argv))
