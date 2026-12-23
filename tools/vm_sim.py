#!/usr/bin/env python3
"""PC reference VM for Mini_OS MINIEXE1 files (mirrors vm_proc_entry).

Usage:
    python vm_sim.py prog.exe [--stdin "line1" --stdin "line2"] [--cover]

stdin lines model the keyboard: READ_INT / READ_STR read a whole line and take
whitespace splitted tokens from it (exactly like nextInputToken in
compiler.cpp), while GETCHAR / READLINE consume single characters / a whole
line straight from the stream (no echo, no backspace).  --cover prints the list
of distinct opcodes executed (for ISA coverage checks).

Value model: ('i', int) / ('d', float) / ('s', str, where str is latin-1 so
one char == one byte).
"""

import math
import struct
import sys

# opcodes (must match enum Op in src/compiler.cpp)
(PUSH_I64, PUSH_DBL, PUSH_STR, LD_LOCAL, ST_LOCAL, LD_GLOBAL, ST_GLOBAL,
 LD_ARR_LOCAL, ST_ARR_LOCAL, ST_ARR_LOCAL_KEEP, LD_ARR_GLOBAL, ST_ARR_GLOBAL,
 ST_ARR_GLOBAL_KEEP, ADD, SUB, MUL, DIV, MOD, NEG, NOT, EQ, NE, LT, GT, LE, GE,
 JMP, JZ, JNZ, CALL, RET, DUP, POP, PRINT, PRINTNL, READ_INT, READ_STR,
 HALT, PRINTF, MATH1, MATH2, GETCHAR, READLINE, ASORT, AREV,
 AFIND, SLEN, SCHAR, SCHR, SSUB, SFIND, SPRINTF, TIME, RAND,
 ARRRED) = range(1, 56)

NOPCODES = 55

OPNAMES = {
    1: "PUSH_I64", 2: "PUSH_DBL", 3: "PUSH_STR", 4: "LD_LOCAL", 5: "ST_LOCAL",
    6: "LD_GLOBAL", 7: "ST_GLOBAL", 8: "LD_ARR_LOCAL", 9: "ST_ARR_LOCAL",
    10: "ST_ARR_LOCAL_KEEP", 11: "LD_ARR_GLOBAL", 12: "ST_ARR_GLOBAL",
    13: "ST_ARR_GLOBAL_KEEP", 14: "ADD", 15: "SUB", 16: "MUL", 17: "DIV",
    18: "MOD", 19: "NEG", 20: "NOT", 21: "EQ", 22: "NE", 23: "LT", 24: "GT",
    25: "LE", 26: "GE", 27: "JMP", 28: "JZ", 29: "JNZ", 30: "CALL", 31: "RET",
    32: "DUP", 33: "POP", 34: "PRINT", 35: "PRINTNL", 36: "READ_INT",
    37: "READ_STR", 38: "HALT", 39: "PRINTF", 40: "MATH1", 41: "MATH2",
    42: "GETCHAR", 43: "READLINE", 44: "ASORT", 45: "AREV", 46: "AFIND",
    47: "SLEN", 48: "SCHAR", 49: "SCHR", 50: "SSUB", 51: "SFIND",
    52: "SPRINTF", 53: "TIME", 54: "RAND", 55: "ARRRED",
}

# OP_MATH1 fn numbers
(M1_SQRT, M1_FABS, M1_FLOOR, M1_CEIL, M1_ROUND, M1_TRUNC, M1_SIN, M1_COS,
 M1_TAN, M1_ASIN, M1_ACOS, M1_ATAN, M1_EXP, M1_LOG, M1_LOG10,
 M1_SINH, M1_COSH, M1_TANH, M1_LOG2, M1_CBRT) = range(0, 20)

# OP_MATH2 fn numbers
(M2_POW, M2_FMOD, M2_ATAN2) = range(0, 3)


def out_write(text):
    """Write raw latin-1 bytes so Windows does not turn \\n into \\r\\n."""
    sys.stdout.flush()
    sys.stdout.buffer.write(text.encode("latin-1"))
    sys.stdout.buffer.flush()


def I(v):
    return ("i", int(v))


def D(v):
    return ("d", float(v))


def S(v):
    return ("s", v)


class VmError(Exception):
    pass


def truthy(v):
    if v[0] == "i":
        return v[1] != 0
    if v[0] == "d":
        return v[1] != 0.0
    return len(v[1]) != 0


def num(v):
    if v[0] == "i":
        return float(v[1])
    if v[0] == "d":
        return v[1]
    raise VmError("expected number")


def fmt(v):
    if v[0] == "i":
        return str(v[1])
    if v[0] == "d":
        return "%g" % v[1]
    return v[1]


def inum(v, what):
    """Integer operand (int, or double truncated toward zero)."""
    if v[0] == "i":
        return int(v[1])
    if v[0] == "d":
        return int(v[1])
    raise VmError(what)


U64 = 0xFFFFFFFFFFFFFFFF


def c_int(v):
    """Value used by the integer printf conversions (long long semantics)."""
    if v[0] == "i":
        return int(v[1])
    if v[0] == "d":
        return int(v[1])
    raise VmError("expected number for printf")


def c_printf(args):
    """Mini_OS printf: format spec of spec section 2, rendered through Python %."""
    if args[0][0] != "s":
        raise VmError("printf: format not a string")
    fs = args[0][1]
    nargs = len(args)
    ai = 1
    out = []
    i = 0
    m = len(fs)
    while i < m:
        ch = fs[i]
        if ch != "%":
            out.append(ch)
            i += 1
            continue
        i += 1
        if i < m and fs[i] == "%":
            out.append("%")
            i += 1
            continue
        flags = ""
        while i < m and fs[i] in "-+0 #":
            flags += fs[i]
            i += 1
        width = ""
        wc = 0
        while i < m and fs[i].isdigit() and wc < 3:
            width += fs[i]
            i += 1
            wc += 1
        hasp = False
        prec = ""
        if i < m and fs[i] == ".":
            hasp = True
            i += 1
            pc = 0
            while i < m and fs[i].isdigit() and pc < 3:
                prec += fs[i]
                i += 1
                pc += 1
            if prec == "":
                prec = "0"
        while i < m and fs[i] in "lhzjtL":
            i += 1
        if i >= m:
            raise VmError("printf: bad format specifier")
        conv = fs[i]
        i += 1
        if conv == "d" or conv == "i" or conv == "u" or conv == "x" or \
                conv == "X" or conv == "c" or conv == "s" or conv == "f" or \
                conv == "F" or conv == "e" or conv == "E" or conv == "g" or \
                conv == "G":
            pass
        else:
            raise VmError("printf: bad format specifier")
        if ai >= nargs:
            raise VmError("printf: not enough arguments")
        v = args[ai]
        ai += 1
        pyf = "%" + flags + width
        if hasp:
            pyf += "." + prec
        if conv == "s":
            if v[0] != "s":
                raise VmError("printf: %s expects string")
            out.append((pyf + "s") % v[1])
        elif conv == "c":
            out.append((pyf + "c") % chr(c_int(v) & 0xFF))
        elif conv == "d" or conv == "i":
            out.append((pyf + "d") % c_int(v))
        elif conv == "u":
            out.append((pyf + "d") % (c_int(v) & U64))
        elif conv == "x" or conv == "X":
            out.append((pyf + conv) % (c_int(v) & U64))
        elif conv == "f" or conv == "F" or conv == "g" or conv == "G":
            out.append((pyf + conv) % num(v))
        else:
            out.append((pyf + conv) % num(v))
    return "".join(out)


def m1(fn, x):
    """OP_MATH1: one double argument, one double result (C math semantics)."""
    fin = math.isfinite(x)
    if fn == M1_SQRT:
        return math.sqrt(x) if x >= 0 else float("nan")
    if fn == M1_FABS:
        return abs(x)
    if fn == M1_FLOOR:
        return float(math.floor(x)) if fin else x
    if fn == M1_CEIL:
        return float(math.ceil(x)) if fin else x
    if fn == M1_ROUND:
        if not fin:
            return x
        if x >= 0:
            return float(math.floor(x + 0.5))
        return float(math.ceil(x - 0.5))
    if fn == M1_TRUNC:
        return float(int(x)) if fin else x
    if fn == M1_SIN:
        return math.sin(x) if fin else float("nan")
    if fn == M1_COS:
        return math.cos(x) if fin else float("nan")
    if fn == M1_TAN:
        return math.tan(x) if fin else float("nan")
    if fn == M1_ASIN:
        return math.asin(x) if (x >= -1.0 and x <= 1.0) else float("nan")
    if fn == M1_ACOS:
        return math.acos(x) if (x >= -1.0 and x <= 1.0) else float("nan")
    if fn == M1_ATAN:
        return math.atan(x)
    if fn == M1_EXP:
        try:
            return math.exp(x)
        except OverflowError:
            return float("inf")
    if fn == M1_LOG:
        if x < 0:
            return float("nan")
        if x == 0:
            return float("-inf")
        return math.log(x)
    if fn == M1_LOG10:
        if x < 0:
            return float("nan")
        if x == 0:
            return float("-inf")
        return math.log10(x)
    if fn == M1_SINH:
        try:
            return math.sinh(x)
        except OverflowError:
            return math.copysign(float("inf"), x)
    if fn == M1_COSH:
        try:
            return math.cosh(x)
        except OverflowError:
            return float("inf")
    if fn == M1_TANH:
        return math.tanh(x)
    if fn == M1_LOG2:
        if x < 0:
            return float("nan")
        if x == 0:
            return float("-inf")
        return math.log2(x)
    if fn == M1_CBRT:
        if x == 0:
            return 0.0
        if x < 0:
            return -((-x) ** (1.0 / 3.0))
        return x ** (1.0 / 3.0)
    raise VmError("bad math1 fn %d" % fn)


def m2(fn, a, b):
    """OP_MATH2: two double arguments, one double result."""
    if fn == M2_POW:
        try:
            return math.pow(a, b)
        except OverflowError:
            return float("inf")
        except ValueError:
            if a == 0.0 and b < 0.0:
                return float("inf")
            return float("nan")
    if fn == M2_FMOD:
        try:
            return math.fmod(a, b)
        except ValueError:
            return float("nan")
    if fn == M2_ATAN2:
        return math.atan2(a, b)
    raise VmError("bad math2 fn %d" % fn)


def vcmp(a, b):
    """Sort comparator: strings compare lexicographically, numbers as double."""
    if a[0] == "s" or b[0] == "s":
        if a[0] == "s" and b[0] == "s":
            return (a[1] > b[1]) - (a[1] < b[1])
        raise VmError("sort: mixed types")
    x = num(a)
    y = num(b)
    return (x > y) - (x < y)


def isort(seq):
    """Insertion sort used by OP_ASORT (stable, raises on mixed types)."""
    i = 1
    while i < len(seq):
        v = seq[i]
        j = i - 1
        while j >= 0 and vcmp(seq[j], v) > 0:
            seq[j + 1] = seq[j]
            j -= 1
        seq[j + 1] = v
        i += 1
    return seq


class Vm(object):
    def __init__(self, data, stdin_lines=None):
        self.out = []
        self.cover = set()
        n = len(data)
        p = 0
        # header lines until "DATA"
        head = b""
        while True:
            e = data.find(b"\n", p)
            if e < 0:
                raise VmError("bad header")
            line = data[p:e]
            p = e + 1
            if line.strip() == b"DATA":
                break
            head += line + b"\n"
        self.header = head.decode("latin-1")
        self.minver, self.memkb = parse_exe_decl(self.header)

        def u32():
            nonlocal p
            if p + 4 > n:
                raise VmError("truncated file")
            v = struct.unpack("<I", data[p:p + 4])[0]
            p += 4
            return v

        ns = u32()
        if ns > 4096:
            raise VmError("too many strings")
        self.strs = []
        for _ in range(ns):
            ln = u32()
            if p + ln > n:
                raise VmError("truncated file")
            self.strs.append(data[p:p + ln].decode("latin-1"))
            p += ln
        ng = u32()
        if ng > 4000:
            raise VmError("too many globals")
        self.globals = [I(0) for _ in range(ng)]
        nf = u32()
        if nf > 512:
            raise VmError("too many functions")
        self.funcs = []
        for _ in range(nf):
            entry = u32()
            slots = u32()
            self.funcs.append((entry, slots))
        clen = u32()
        if p + clen > n:
            raise VmError("truncated file")
        self.code = data[p:p + clen]
        # The device terminal is one character queue (every --stdin line is
        # followed by '\n' == KC_ENTER).  READ_INT/READ_STR pull a WHOLE line
        # out of it and buffer that line's whitespace separated tokens
        # (nextInputToken in src/compiler.cpp), while GETCHAR/READLINE consume
        # characters straight from the keyboard -- so tokens left behind by a
        # token op are NOT seen by a following readline().
        self.in_chars = ""
        for ln in (stdin_lines or []):
            self.in_chars += ln.replace("\r", "") + "\n"
        self.ch_pos = 0
        self.in_tok = []
        self.in_pos = 0
        # OP_TIME / OP_RAND simulation state (deterministic, mirrors compiler.cpp)
        self.ms = 0
        self.rnd = 1

    # -- input -------------------------------------------------------------
    def next_ch(self):
        if self.ch_pos >= len(self.in_chars):
            return ""
        c = self.in_chars[self.ch_pos]
        self.ch_pos += 1
        return c

    def read_line(self):
        out = []
        while True:
            c = self.next_ch()
            if c == "" or c == "\n":
                break
            out.append(c)
        return "".join(out)

    def next_tok(self):
        while self.in_pos >= len(self.in_tok):
            line = self.read_line()
            if line == "" and self.ch_pos >= len(self.in_chars):
                raise VmError("no more input")
            self.in_tok = [t for t in line.split() if t != ""]
            self.in_pos = 0
        t = self.in_tok[self.in_pos]
        self.in_pos += 1
        return t

    def run(self):
        code = self.code
        pc = 0
        stack = []
        locals_ = None
        frames = []
        ret = 0

        def byte(off):
            if off < 0 or off >= len(code):
                raise VmError("pc out of range")
            return code[off]

        def u16(off):
            return byte(off) | (byte(off + 1) << 8)

        def u32a(off):
            return (byte(off) | (byte(off + 1) << 8) | (byte(off + 2) << 16)
                    | (byte(off + 3) << 24))

        while True:
            if pc >= len(code):
                raise VmError("pc out of range")
            op = code[pc]
            self.cover.add(op)
            if op == PUSH_I64:
                if pc + 9 > len(code):
                    raise VmError("pc out of range")
                stack.append(I(struct.unpack("<q", code[pc + 1:pc + 9])[0]))
                pc += 9
            elif op == PUSH_DBL:
                if pc + 9 > len(code):
                    raise VmError("pc out of range")
                stack.append(D(struct.unpack("<d", code[pc + 1:pc + 9])[0]))
                pc += 9
            elif op == PUSH_STR:
                idx = u32a(pc + 1)
                if idx >= len(self.strs):
                    raise VmError("string index out of range")
                stack.append(S(self.strs[idx]))
                pc += 5
            elif op == LD_LOCAL:
                k = u16(pc + 1)
                if locals_ is None or k >= len(locals_):
                    raise VmError("local index out of range")
                stack.append(locals_[k])
                pc += 3
            elif op == ST_LOCAL:
                k = u16(pc + 1)
                if locals_ is None or k >= len(locals_):
                    raise VmError("local index out of range")
                locals_[k] = stack.pop()
                pc += 3
            elif op == LD_GLOBAL:
                k = u16(pc + 1)
                if k >= len(self.globals):
                    raise VmError("global index out of range")
                stack.append(self.globals[k])
                pc += 3
            elif op == ST_GLOBAL:
                k = u16(pc + 1)
                if k >= len(self.globals):
                    raise VmError("global index out of range")
                self.globals[k] = stack.pop()
                pc += 3
            elif op == LD_ARR_LOCAL or op == ST_ARR_LOCAL or op == ST_ARR_LOCAL_KEEP:
                base = u16(pc + 1)
                if op == LD_ARR_LOCAL:
                    idx = stack.pop()
                    val = None
                else:
                    val = stack.pop()
                    idx = stack.pop()
                if idx[0] != "i":
                    raise VmError("array index not int")
                k = base + idx[1]
                if k < 0 or k >= (len(locals_) if locals_ else 0):
                    raise VmError("array index out of range")
                if op == LD_ARR_LOCAL:
                    stack.append(locals_[k])
                else:
                    locals_[k] = val
                    if op == ST_ARR_LOCAL_KEEP:
                        stack.append(val)
                pc += 3
            elif op == LD_ARR_GLOBAL or op == ST_ARR_GLOBAL or op == ST_ARR_GLOBAL_KEEP:
                base = u16(pc + 1)
                if op == LD_ARR_GLOBAL:
                    idx = stack.pop()
                    val = None
                else:
                    val = stack.pop()
                    idx = stack.pop()
                if idx[0] != "i":
                    raise VmError("array index not int")
                k = base + idx[1]
                if k < 0 or k >= len(self.globals):
                    raise VmError("array index out of range")
                if op == LD_ARR_GLOBAL:
                    stack.append(self.globals[k])
                else:
                    self.globals[k] = val
                    if op == ST_ARR_GLOBAL_KEEP:
                        stack.append(val)
                pc += 3
            elif op in (ADD, SUB, MUL):
                b = stack.pop()
                a = stack.pop()
                if op == ADD:
                    if a[0] == "s" and b[0] == "s":
                        stack.append(S(a[1] + b[1]))
                        pc += 1
                        continue
                    if a[0] == "i" and b[0] == "i":
                        stack.append(I(a[1] + b[1]))
                        pc += 1
                        continue
                    stack.append(D(num(a) + num(b)))
                elif op == SUB:
                    if a[0] == "i" and b[0] == "i":
                        stack.append(I(a[1] - b[1]))
                    else:
                        stack.append(D(num(a) - num(b)))
                else:
                    if a[0] == "i" and b[0] == "i":
                        stack.append(I(a[1] * b[1]))
                    else:
                        stack.append(D(num(a) * num(b)))
                pc += 1
            elif op == DIV:
                b = stack.pop()
                a = stack.pop()
                y = num(b)
                if y == 0.0:
                    raise VmError("division by zero")
                if a[0] == "i" and b[0] == "i" and b[1] != 0 and a[1] % b[1] == 0:
                    stack.append(I(a[1] // b[1]))
                else:
                    stack.append(D(num(a) / y))
                pc += 1
            elif op == MOD:
                b = stack.pop()
                a = stack.pop()
                if a[0] != "i" or b[0] != "i":
                    raise VmError("% needs integers")
                if b[1] == 0:
                    raise VmError("modulo by zero")
                stack.append(I(int(math.fmod(a[1], b[1]))))
                pc += 1
            elif op == NEG:
                a = stack.pop()
                if a[0] == "i":
                    stack.append(I(-a[1]))
                elif a[0] == "d":
                    stack.append(D(-a[1]))
                else:
                    raise VmError("expected number")
                pc += 1
            elif op == NOT:
                a = stack.pop()
                stack.append(I(0 if truthy(a) else 1))
                pc += 1
            elif op in (EQ, NE):
                b = stack.pop()
                a = stack.pop()
                eq = vm_eq(a, b)
                if op == NE:
                    eq = not eq
                stack.append(I(1 if eq else 0))
                pc += 1
            elif op in (LT, GT, LE, GE):
                b = stack.pop()
                a = stack.pop()
                if a[0] == "s" and b[0] == "s":
                    c = (a[1] > b[1]) - (a[1] < b[1])
                else:
                    x = num(a)
                    y = num(b)
                    c = (x > y) - (x < y)
                if op == LT:
                    r = c < 0
                elif op == GT:
                    r = c > 0
                elif op == LE:
                    r = c <= 0
                else:
                    r = c >= 0
                stack.append(I(1 if r else 0))
                pc += 1
            elif op == JMP:
                pc = u32a(pc + 1)
            elif op == JZ:
                tgt = u32a(pc + 1)
                a = stack.pop()
                pc = tgt if not truthy(a) else pc + 5
            elif op == JNZ:
                tgt = u32a(pc + 1)
                a = stack.pop()
                pc = tgt if truthy(a) else pc + 5
            elif op == CALL:
                fid = u16(pc + 1)
                argc = byte(pc + 3)
                if fid >= len(self.funcs):
                    raise VmError("bad function id")
                if len(frames) >= 32:
                    raise VmError("call depth exceeded")
                entry, slots = self.funcs[fid]
                newlocals = [I(0) for _ in range(slots)]
                for k in range(argc - 1, -1, -1):
                    if not stack:
                        raise VmError("stack underflow")
                    v = stack.pop()
                    if k < slots:
                        newlocals[k] = v
                frames.append((pc + 4, locals_))
                locals_ = newlocals
                pc = entry
            elif op == RET:
                if not stack:
                    raise VmError("stack underflow")
                v = stack.pop()
                if not frames:
                    raise VmError("ret without frame")
                stack.append(v)
                pc, locals_ = frames.pop()
            elif op == DUP:
                if not stack:
                    raise VmError("stack underflow")
                stack.append(stack[-1])
                pc += 1
            elif op == POP:
                if not stack:
                    raise VmError("stack underflow")
                stack.pop()
                pc += 1
            elif op == PRINT:
                if not stack:
                    raise VmError("stack underflow")
                self.out.append(fmt(stack.pop()))
                pc += 1
            elif op == PRINTNL:
                self.out.append("\n")
                pc += 1
            elif op == READ_INT:
                t = self.next_tok()
                try:
                    v = int(t, 10)
                except ValueError:
                    v = 0
                stack.append(I(v))
                pc += 1
            elif op == READ_STR:
                stack.append(S(self.next_tok()))
                pc += 1
            elif op == PRINTF:
                argc = byte(pc + 1)
                rev = []
                for _ in range(argc):
                    if not stack:
                        raise VmError("stack underflow")
                    rev.append(stack.pop())
                args = []
                for k in range(argc - 1, -1, -1):
                    args.append(rev[k])
                text = c_printf(args)
                self.out.append(text)
                stack.append(I(len(text)))
                pc += 2
            elif op == MATH1:
                fn = byte(pc + 1)
                a = stack.pop()
                stack.append(D(m1(fn, num(a))))
                pc += 2
            elif op == MATH2:
                fn = byte(pc + 1)
                b = stack.pop()
                a = stack.pop()
                stack.append(D(m2(fn, num(a), num(b))))
                pc += 2
            elif op == GETCHAR:
                c = self.next_ch()
                stack.append(I(10 if c == "" else ord(c)))
                pc += 1
            elif op == READLINE:
                stack.append(S(self.read_line()))
                pc += 1
            elif op == ASORT or op == AREV or op == AFIND:
                kind = byte(pc + 1)
                base = u16(pc + 2)
                if kind == 1:
                    arr = self.globals
                elif kind == 0:
                    arr = locals_ if locals_ is not None else []
                else:
                    raise VmError("bad array kind")
                alen = len(arr)
                if op == AFIND:
                    what = "find"
                    key = stack.pop() if stack else None
                    nv = stack.pop()
                    cnt = inum(nv, "find: range out of bounds")
                elif op == ASORT:
                    what = "sort"
                    nv = stack.pop()
                    cnt = inum(nv, "sort: range out of bounds")
                    key = None
                else:
                    what = "reverse"
                    nv = stack.pop()
                    cnt = inum(nv, "reverse: range out of bounds")
                    key = None
                if cnt < 0 or base < 0 or base + cnt > alen:
                    raise VmError(what + ": range out of bounds")
                if op == ASORT:
                    if cnt > 1:
                        sub = isort(arr[base:base + cnt])
                        arr[base:base + cnt] = sub
                    stack.append(I(0))
                elif op == AREV:
                    if cnt > 1:
                        sub = arr[base:base + cnt]
                        sub.reverse()
                        arr[base:base + cnt] = sub
                    stack.append(I(0))
                else:
                    idx = -1
                    for q in range(cnt):
                        if vm_eq(arr[base + q], key):
                            idx = q
                            break
                    stack.append(I(idx))
                pc += 4
            elif op == SLEN:
                a = stack.pop()
                if a[0] != "s":
                    raise VmError("slen: expected string")
                stack.append(I(len(a[1])))
                pc += 1
            elif op == SCHAR:
                idx = stack.pop()
                s = stack.pop()
                if s[0] != "s":
                    raise VmError("schar: expected string")
                if idx[0] != "i":
                    raise VmError("schar: index must be int")
                k = idx[1]
                if k < 0 or k >= len(s[1]):
                    stack.append(I(-1))
                else:
                    stack.append(I(ord(s[1][k])))
                pc += 1
            elif op == SCHR:
                a = stack.pop()
                if a[0] == "s":
                    raise VmError("chr: expected number")
                k = inum(a, "chr: expected number")
                if 1 <= k <= 255:
                    stack.append(S(chr(k)))
                else:
                    stack.append(S(""))
                pc += 1
            elif op == SSUB:
                lnv = stack.pop()
                stv = stack.pop()
                sv = stack.pop()
                if sv[0] != "s":
                    raise VmError("ssub: expected string")
                if lnv[0] != "i" or stv[0] != "i":
                    raise VmError("ssub: start/len must be int")
                st = stv[1]
                ln = lnv[1]
                n = len(sv[1])
                if st < 0:
                    st = 0
                if ln < 0:
                    ln = 0
                if st > n:
                    st = n
                if st + ln > n:
                    ln = n - st
                stack.append(S(sv[1][st:st + ln]))
                pc += 1
            elif op == SFIND:
                sub = stack.pop()
                sv = stack.pop()
                if sv[0] != "s" or sub[0] != "s":
                    raise VmError("sfind: expected string")
                stack.append(I(sv[1].find(sub[1])))
                pc += 1
            elif op == SPRINTF:
                argc = byte(pc + 1)
                rev = []
                for _ in range(argc):
                    if not stack:
                        raise VmError("stack underflow")
                    rev.append(stack.pop())
                args = []
                for k in range(argc - 1, -1, -1):
                    args.append(rev[k])
                stack.append(S(c_printf(args)))
                pc += 2
            elif op == TIME:
                fn = byte(pc + 1)
                if fn == 0:
                    stack.append(I(self.ms))
                elif fn == 1:
                    a = stack.pop()
                    if a[0] == "s":
                        raise VmError("delay: expected number")
                    ms = inum(a, "delay: expected number")
                    if ms > 0:
                        self.ms += ms
                    stack.append(I(0))
                else:
                    raise VmError("bad time fn")
                pc += 2
            elif op == RAND:
                fn = byte(pc + 1)
                if fn == 0:
                    self.rnd = (self.rnd * 1103515245 + 12345) & 0xFFFFFFFF
                    stack.append(I((self.rnd >> 16) & 0x7FFF))
                elif fn == 1:
                    a = stack.pop()
                    if a[0] == "s":
                        raise VmError("srand: expected number")
                    self.rnd = inum(a, "srand: expected number") & 0xFFFFFFFF
                    stack.append(I(0))
                else:
                    raise VmError("bad rand fn")
                pc += 2
            elif op == ARRRED:
                fn = byte(pc + 1)
                kind = byte(pc + 2)
                base = u16(pc + 3)
                if kind == 1:
                    arr = self.globals
                elif kind == 0:
                    arr = locals_ if locals_ is not None else []
                else:
                    raise VmError("bad array kind")
                alen = len(arr)
                what = ["arrsum", "arrcount", "arrmin", "arrmax"][fn] if fn < 4 else "arrred"
                key = None
                if fn == 1:
                    key = stack.pop() if stack else None
                nv = stack.pop()
                cnt = inum(nv, what + ": range out of bounds")
                if cnt < 0 or base < 0 or base + cnt > alen:
                    raise VmError(what + ": range out of bounds")
                if fn == 0:
                    acc = I(0)
                    for q in range(cnt):
                        e = arr[base + q]
                        if acc[0] == "i" and e[0] == "i":
                            acc = I(acc[1] + e[1])
                        else:
                            if acc[0] == "s" or e[0] == "s":
                                raise VmError("expected number")
                            acc = D(num(acc) + num(e))
                    stack.append(acc)
                elif fn == 1:
                    c = 0
                    for q in range(cnt):
                        if vm_eq(arr[base + q], key):
                            c += 1
                    stack.append(I(c))
                elif fn == 2 or fn == 3:
                    if cnt <= 0:
                        raise VmError(what + ": empty array")
                    best = arr[base]
                    for q in range(1, cnt):
                        c = vcmp(arr[base + q], best)
                        if (fn == 2 and c < 0) or (fn == 3 and c > 0):
                            best = arr[base + q]
                    stack.append(best)
                else:
                    raise VmError("bad arrred fn")
                pc += 5
            elif op == HALT:
                if stack and stack[-1][0] == "i":
                    ret = stack[-1][1]
                elif stack and stack[-1][0] == "d":
                    ret = int(stack[-1][1])
                break
            else:
                raise VmError("bad opcode %d" % op)
            if len(stack) > 512:
                raise VmError("stack overflow")
        self.ret = ret
        return ret


def vm_eq(a, b):
    if a[0] == "s" or b[0] == "s":
        return a[0] == "s" and b[0] == "s" and a[1] == b[1]
    if a[0] == "i" and b[0] == "i":
        return a[1] == b[1]
    return num(a) == num(b)


def parse_exe_decl(head):
    """Mirror parse_exe_decl() in src/proc.cpp (minver / mem of the first 512 bytes)."""
    h = head[:512].lower()
    minver = 1.0
    memkb = 60
    i = h.find("minver")
    if i >= 0:
        j = i + len("minver")
        while j < len(h) and h[j] in " \t":
            j += 1
        if j < len(h) and h[j] in ":=":
            j += 1
            while j < len(h) and h[j] in " \t":
                j += 1
            k = j
            while k < len(h) and h[k] not in " \t\r\n;,":
                k += 1
            try:
                v = float(h[j:k])
                if v > 0:
                    minver = v
            except ValueError:
                pass
    i = h.find("mem")
    if i >= 0:
        j = i + len("mem")
        while j < len(h) and h[j] in " \t":
            j += 1
        if j < len(h) and h[j] in ":=":
            j += 1
            while j < len(h) and h[j] in " \t":
                j += 1
            k = j
            if k < len(h) and h[k] in "+-":
                k += 1
            while k < len(h) and h[k].isdigit():
                k += 1
            try:
                kb = int(h[j:k])
            except ValueError:
                kb = 0
            if kb > 0:
                memkb = min(max(kb, 4), 320)
    return minver, memkb


def disasm(vm):
    """Dump the code section (for eyeballing against compiler.cpp's codegen)."""
    out = []
    out.append("header: minver=%.2f mem=%dKB strings=%d globals=%d funcs=%d code=%d"
               % (vm.minver, vm.memkb, len(vm.strs), len(vm.globals), len(vm.funcs),
                  len(vm.code)))
    for i, s in enumerate(vm.strs):
        out.append("  str[%d] = %r" % (i, s))
    for i, (e, sl) in enumerate(vm.funcs):
        out.append("  func[%d] entry=%d slots=%d" % (i, e, sl))
    pc = 0
    code = vm.code
    while pc < len(code):
        at = pc
        op = code[pc]
        name = OPNAMES.get(op, "?%d" % op)
        arg = ""
        size = 1
        if op == PUSH_I64:
            arg = str(struct.unpack("<q", code[pc + 1:pc + 9])[0])
            size = 9
        elif op == PUSH_DBL:
            arg = str(struct.unpack("<d", code[pc + 1:pc + 9])[0])
            size = 9
        elif op == PUSH_STR:
            k = struct.unpack("<I", code[pc + 1:pc + 5])[0]
            arg = "%d %r" % (k, vm.strs[k] if k < len(vm.strs) else "?")
            size = 5
        elif op in (LD_LOCAL, ST_LOCAL, LD_GLOBAL, ST_GLOBAL, LD_ARR_LOCAL,
                    ST_ARR_LOCAL, ST_ARR_LOCAL_KEEP, LD_ARR_GLOBAL, ST_ARR_GLOBAL,
                    ST_ARR_GLOBAL_KEEP):
            arg = str(struct.unpack("<H", code[pc + 1:pc + 3])[0])
            size = 3
        elif op in (JMP, JZ, JNZ):
            arg = str(struct.unpack("<I", code[pc + 1:pc + 5])[0])
            size = 5
        elif op == CALL:
            fid = struct.unpack("<H", code[pc + 1:pc + 3])[0]
            arg = "fid=%d argc=%d" % (fid, code[pc + 3])
            size = 4
        elif op == PRINTF:
            arg = "argc=%d" % code[pc + 1]
            size = 2
        elif op == MATH1:
            arg = "fn=%d" % code[pc + 1]
            size = 2
        elif op == MATH2:
            arg = "fn=%d" % code[pc + 1]
            size = 2
        elif op in (ASORT, AREV, AFIND):
            base = struct.unpack("<H", code[pc + 2:pc + 4])[0]
            arg = "kind=%d base=%d" % (code[pc + 1], base)
            size = 4
        elif op in (SPRINTF, TIME, RAND):
            arg = "arg=%d" % code[pc + 1]
            size = 2
        elif op == ARRRED:
            base = struct.unpack("<H", code[pc + 3:pc + 5])[0]
            arg = "fn=%d kind=%d base=%d" % (code[pc + 1], code[pc + 2], base)
            size = 5
        out.append("  %4d  %-18s %s" % (at, name, arg))
        pc += size
    return "\n".join(out)


def main(argv):
    if len(argv) < 2:
        sys.stdout.write("usage: vm_sim.py prog.exe [--stdin LINE]... [--cover] [--disasm]\n")
        return 2
    path = None
    stdin_lines = []
    cover = False
    dump = False
    i = 1
    while i < len(argv):
        a = argv[i]
        if a == "--cover":
            cover = True
        elif a == "--disasm":
            dump = True
        elif a == "--stdin":
            i += 1
            if i < len(argv):
                stdin_lines.append(argv[i])
        else:
            path = a
        i += 1
    if path is None:
        sys.stdout.write("no exe given\n")
        return 2
    with open(path, "rb") as f:
        data = f.read()
    if dump:
        vm = Vm(data, stdin_lines)
        out_write(disasm(vm) + "\n")
        return 0
    try:
        vm = Vm(data, stdin_lines)
        ret = vm.run()
    except VmError as e:
        out_write("Runtime error: %s\n" % e)
        return 1
    out_write("".join(vm.out))
    if cover:
        sys.stderr.write("COVER " + " ".join(str(x) for x in sorted(vm.cover)) + "\n")
        sys.stderr.write("MISSING " + " ".join(OPNAMES[x] for x in range(1, NOPCODES + 1)
                                                if x not in vm.cover) + "\n")
    return ret


if __name__ == "__main__":
    sys.exit(main(sys.argv) & 0xFF)
