#!/usr/bin/env python3
"""pycomp.py - offline MiniPython-subset -> MINIPYB1 bytecode compiler.

    python pycomp.py cc_mini.py                 # writes cc_mini.pyb
    python pycomp.py cc_mini.py -o out.pyb
    python pycomp.py cc_mini.py --stats

The format and the opcode table are specified in MINIPYB1_SPEC.md.
Device side executor: run_pyb() in src/interp_py.cpp.
PC reference VM: tools/pyb_sim.py.

Nothing here is MiniPython: this is a CPython tool that reads MiniPython *source*
through the CPython parser and emits bytecode that the device interpreter runs
without ever lexing or parsing the script on the 512KB SRAM MCU.
"""

import ast
import os
import struct
import sys

HDR = b"MINIPYB1\nminver:1.0\nmem:1024KB\nDATA\n"

OPS = {
    "HALT": 1, "PUSH_NONE": 2, "PUSH_I8": 3, "PUSH_I16": 4, "PUSH_I64": 5,
    "PUSH_DBL": 6, "PUSH_STR": 7, "LOAD_LOCAL": 8, "STORE_LOCAL": 9,
    "LOAD_GLOBAL": 10, "STORE_GLOBAL": 11, "MK_LIST": 12, "GET_INDEX": 13,
    "SET_INDEX": 14, "BIN": 15, "UNARY": 16, "JUMP": 17, "JMP_IF_FALSE": 18,
    "JMP_IF_TRUE": 19, "TO_BOOL": 20, "CALL_FUNC": 21, "CALL_BUILTIN": 22,
    "METHOD": 23, "RETURN": 24, "GET_ITER": 25, "ITER_NEXT": 26, "DUP": 27,
    "POP": 28,
}
OPNAMES = dict((v, k) for k, v in OPS.items())

# operand shapes, used by the built-in disassembler / verifier
IDSIZE = {"HALT": 0, "PUSH_NONE": 0, "GET_INDEX": 0, "SET_INDEX": 0, "TO_BOOL": 0,
          "RETURN": 0, "GET_ITER": 0, "DUP": 0, "POP": 0,
          "PUSH_I8": 1, "UNARY": 1, "BIN": 1,
          "PUSH_I16": 2, "PUSH_STR": 2, "LOAD_LOCAL": 2, "STORE_LOCAL": 2,
          "LOAD_GLOBAL": 2, "STORE_GLOBAL": 2, "MK_LIST": 2,
          "JUMP": 4, "JMP_IF_FALSE": 4, "JMP_IF_TRUE": 4, "ITER_NEXT": 4,
          "CALL_FUNC": 3, "METHOD": 2, "CALL_BUILTIN": 3}

BINOPS = {"+": 0, "-": 1, "*": 2, "/": 3, "//": 4, "%": 5,
          "==": 6, "!=": 7, "<": 8, ">": 9, "<=": 10, ">=": 11, "in": 12,
          "**": 13}
METHODS = {
    "append": 0, "upper": 1, "lower": 2, "strip": 3, "split": 4, "find": 5,
    "replace": 6, "startswith": 7, "endswith": 8, "isdigit": 9, "join": 10,
    "pop": 11, "insert": 12, "clear": 13, "reverse": 14, "sort": 15,
    "extend": 16, "count": 17, "remove": 18, "index": 19,
}
BUILTINS = frozenset([
    "print", "len", "range", "int", "float", "str", "abs", "min", "max",
    "input", "delay", "sleep", "read_text", "write_text", "append_text",
    "file_exists", "chr", "join", "pack_u32", "pack_i64", "pack_double",
    "error",
    # 标准库支撑 / 交互 / 图形内建（interp_py.cpp::callBuiltin）
    "ord", "sqrt", "exp", "log", "log10", "sin", "cos", "tan", "asin", "acos",
    "atan", "atan2", "pow", "fmod", "copysign", "floor", "ceil", "fabs",
    "trunc", "isfinite", "isinf", "isnan", "ticks_ms", "ticks_us", "ticks_add",
    "ticks_diff", "sleep_ms", "sleep_us", "time", "urandom", "listdir",
    "remove", "rename", "mkdir", "chdir", "getcwd", "heap_free", "heap_total",
    "getkey", "scr_cols", "scr_rows", "scr_clear", "scr_put", "scr_text",
    "scr_flush", "gfx_w", "gfx_h", "gfx_mode", "gfx_clear", "gfx_pixel",
    "gfx_get", "gfx_rect", "gfx_line", "gfx_text", "gfx_flush", "gfx_tex",
    "gfx_sphere", "gfx_maze_map", "gfx_maze",
    # Doom 风格 2.5D：精灵公告板 + 扬声器
    "spr_tex", "gfx_billboard", "beep", "volume", "keydown",
    "gfx_cell", "gfx_los", "gfx_walk",
])
AST_BINOPS = {ast.Add: "+", ast.Sub: "-", ast.Mult: "*", ast.Div: "/",
              ast.FloorDiv: "//", ast.Mod: "%", ast.Pow: "**"}
AST_CMPS = {ast.Eq: "==", ast.NotEq: "!=", ast.Lt: "<", ast.Gt: ">",
            ast.LtE: "<=", ast.GtE: ">=", ast.In: "in"}
ARGV_SLOT = 0          # global slot 0 is always ARGV (see SPEC)


class CompileError(Exception):
    def __init__(self, msg, line=0):
        Exception.__init__(self, msg)
        self.msg = msg
        self.line = line


class StrTab(object):
    def __init__(self):
        self.items = []
        self.seen = {}

    def add(self, s):
        i = self.seen.get(s)
        if i is not None:
            return i
        i = len(self.items)
        self.items.append(s)
        self.seen[s] = i
        return i


class Compiler(object):
    def __init__(self, tree, filename):
        self.filename = filename
        self.tree = tree
        self.code = bytearray()
        self.strs = StrTab()
        self.gnames = []        # global variable names, slot = 1 + index
        self.gmap = {"ARGV": ARGV_SLOT}
        self.fnames = []        # function ids, definition order
        self.fmap = {}
        self.fdefs = []
        self.lmap = None        # name -> slot of the function being compiled
        self.loops = []
        self.ninst = 0
        self.pcs = []           # (pc, line) of every statement, for --map

    # ---------------- emit helpers ----------------
    def here(self):
        return len(self.code)

    def u8(self, v):
        self.code += struct.pack("<B", v & 0xFF)

    def u16(self, v):
        self.code += struct.pack("<H", v & 0xFFFF)

    def u32(self, v):
        self.code += struct.pack("<I", v & 0xFFFFFFFF)

    def op(self, name):
        self.u8(OPS[name])
        self.ninst += 1

    def op_slot(self, name, slot):
        self.op(name)
        self.u16(slot)

    def op_u32(self, name, target):
        self.op(name)
        self.u32(target)

    def emit_int(self, v):
        if -128 <= v <= 127:
            self.op("PUSH_I8")
            self.code += struct.pack("<b", v)
        elif -32768 <= v <= 32767:
            self.op("PUSH_I16")
            self.code += struct.pack("<h", v)
        else:
            self.op("PUSH_I64")
            self.code += struct.pack("<q", v)

    def jump(self, name):
        """Emit a jump with a placeholder target; returns the patch position."""
        self.op(name)
        pos = len(self.code)
        self.u32(0)
        return pos

    def patch(self, pos, target):
        self.code[pos:pos + 4] = struct.pack("<I", target & 0xFFFFFFFF)

    # ---------------- name tables ----------------
    @staticmethod
    def _store_targets(stmt):
        """Names assigned by a module level statement (incl. nested blocks)."""
        out = []
        t = type(stmt).__name__
        if t == "Assign":
            for tg in stmt.targets:
                if isinstance(tg, ast.Name):
                    out.append((tg.id, stmt.lineno))
        elif t == "AugAssign":
            if isinstance(stmt.target, ast.Name):
                out.append((stmt.target.id, stmt.lineno))
        elif t == "For":
            if isinstance(stmt.target, ast.Name):
                out.append((stmt.target.id, stmt.lineno))
        return out

    def collect_module(self):
        def visit(stmts):
            for s in stmts:
                if isinstance(s, ast.FunctionDef):
                    if s.name in self.fmap:
                        raise CompileError("duplicate function definition: %s" % s.name,
                                           s.lineno)
                    self.fmap[s.name] = len(self.fnames)
                    self.fnames.append(s.name)
                    self.fdefs.append(s)
                    continue
                for (nm, ln) in self._store_targets(s):
                    if nm not in self.gmap:
                        self.gmap[nm] = 1 + len(self.gnames)
                        self.gnames.append(nm)
                if isinstance(s, (ast.If, ast.While, ast.For)):
                    visit(s.body)
                    visit(s.orelse)
                elif isinstance(s, (ast.AsyncFunctionDef, ast.ClassDef)):
                    raise CompileError("unsupported top level statement: %s"
                                       % type(s).__name__, s.lineno)
        visit(self.tree.body)

    def collect_locals(self, fn):
        a = fn.args
        if a.defaults or a.kw_defaults or a.vararg or a.kwarg or a.kwonlyargs \
                or a.posonlyargs:
            raise CompileError("unsupported argument form in %s()" % fn.name,
                               fn.lineno)
        lmap = {}
        for arg in a.args:
            if arg.arg not in lmap:
                lmap[arg.arg] = len(lmap)

        def add(nm):
            if nm in self.gmap:
                return          # MiniPython: existing global is updated
            if nm not in lmap:
                lmap[nm] = len(lmap)

        def visit(stmts):
            for s in stmts:
                if isinstance(s, ast.FunctionDef):
                    raise CompileError("nested function definition not supported",
                                       s.lineno)
                if isinstance(s, ast.Assign):
                    for tg in s.targets:
                        if isinstance(tg, ast.Name):
                            add(tg.id)
                elif isinstance(s, ast.AugAssign):
                    if isinstance(s.target, ast.Name):
                        add(s.target.id)
                elif isinstance(s, ast.For):
                    if isinstance(s.target, ast.Name):
                        add(s.target.id)
                    visit(s.body)
                    visit(s.orelse)
                elif isinstance(s, (ast.If, ast.While)):
                    visit(s.body)
                    visit(s.orelse)
        visit(fn.body)
        return lmap

    # ---------------- names ----------------
    def load_name(self, name, line):
        if self.lmap is not None and name in self.lmap:
            self.op_slot("LOAD_LOCAL", self.lmap[name])
        elif name in self.gmap:
            self.op_slot("LOAD_GLOBAL", self.gmap[name])
        else:
            raise CompileError("NameError: %s is not defined" % name, line)

    def store_name(self, name, line):
        if self.lmap is not None and name in self.lmap:
            self.op_slot("STORE_LOCAL", self.lmap[name])
        elif name in self.gmap:
            self.op_slot("STORE_GLOBAL", self.gmap[name])
        else:
            raise CompileError("cannot store to %s (unresolved name)" % name, line)

    # ---------------- expressions ----------------
    def c_expr(self, e):
        t = type(e).__name__
        if t == "Constant":
            self.c_const(e)
        elif t == "Name":
            self.load_name(e.id, e.lineno)
        elif t == "BinOp":
            op = AST_BINOPS.get(type(e.op))
            if op is None:
                raise CompileError("unsupported operator %s"
                                   % type(e.op).__name__, e.lineno)
            self.c_expr(e.left)
            self.c_expr(e.right)
            self.op("BIN")
            self.u8(BINOPS[op])
        elif t == "UnaryOp":
            self.c_expr(e.operand)
            if isinstance(e.op, ast.USub):
                self.op("UNARY")
                self.u8(0)
            elif isinstance(e.op, ast.UAdd):
                self.op("UNARY")
                self.u8(1)
            elif isinstance(e.op, ast.Not):
                self.op("UNARY")
                self.u8(2)
            else:
                raise CompileError("unsupported unary operator %s"
                                   % type(e.op).__name__, e.lineno)
        elif t == "BoolOp":
            self.c_boolop(e)
        elif t == "Compare":
            self.c_compare(e)
        elif t == "Call":
            self.c_call(e)
        elif t == "List":
            for x in e.elts:
                self.c_expr(x)
            self.op("MK_LIST")
            self.u16(len(e.elts))
        elif t == "Subscript":
            self.check_index(e.slice, e.lineno)
            self.c_expr(e.value)
            self.c_expr(e.slice)
            self.op("GET_INDEX")
        else:
            raise CompileError("unsupported expression: %s" % t, getattr(e, "lineno", 0))

    def c_const(self, e):
        v = e.value
        if isinstance(v, bool):
            self.emit_int(1 if v else 0)
        elif isinstance(v, int):
            self.emit_int(v)
        elif isinstance(v, float):
            self.op("PUSH_DBL")
            self.code += struct.pack("<d", v)
        elif isinstance(v, str):
            self.op("PUSH_STR")
            self.u16(self.strs.add(v))
        elif v is None:
            self.op("PUSH_NONE")
        else:
            raise CompileError("unsupported constant type %s"
                               % type(v).__name__, e.lineno)

    def c_boolop(self, e):
        """`and`/`or` return 0/1 in MiniPython and short-circuit."""
        isand = isinstance(e.op, ast.And)
        vals = e.values
        jumps = []
        for i, v in enumerate(vals):
            self.c_expr(v)
            if i < len(vals) - 1:
                jumps.append(self.jump("JMP_IF_FALSE" if isand else "JMP_IF_TRUE"))
                continue
            # last value: coerce to 0/1
            self.op("TO_BOOL")
        jend = self.jump("JUMP")
        land = self.here()
        self.emit_int(0 if isand else 1)
        self.patch(jend, self.here())
        for j in jumps:
            self.patch(j, land)

    def c_compare(self, e):
        """a op b [op c ...]：链式比较编译成 and 短路（中间项重复求值）。"""
        ops = []
        for o in e.ops:
            nm = AST_CMPS.get(type(o))
            if nm is None:
                raise CompileError("unsupported comparison %s" % type(o).__name__, e.lineno)
            ops.append(nm)
        vals = [e.left] + list(e.comparators)
        jumps = []
        for i, nm in enumerate(ops):
            self.c_expr(vals[i])
            self.c_expr(vals[i + 1])
            self.op("BIN")
            self.u8(BINOPS[nm])
            if i < len(ops) - 1:
                jumps.append(self.jump("JMP_IF_FALSE"))
        jend = self.jump("JUMP")
        land = self.here()
        self.emit_int(0)
        self.patch(jend, self.here())
        for j in jumps:
            self.patch(j, land)

    def c_call(self, e):
        if e.keywords or any(isinstance(a, ast.Starred) for a in e.args):
            raise CompileError("keyword/starred arguments are not supported", e.lineno)
        f = e.func
        if isinstance(f, ast.Name):
            name = f.id
            if name in BUILTINS:
                for a in e.args:
                    self.c_expr(a)
                self.op("CALL_BUILTIN")
                self.u16(self.strs.add(name))
                self.u8(len(e.args))
                return
            fid = self.fmap.get(name)
            if fid is None:
                raise CompileError("NameError: function '%s' is not defined" % name,
                                   e.lineno)
            for a in e.args:
                self.c_expr(a)
            self.op("CALL_FUNC")
            self.u16(fid)
            self.u8(len(e.args))
            return
        if isinstance(f, ast.Attribute):
            mid = METHODS.get(f.attr)
            if mid is None:
                raise CompileError("unknown method '%s'" % f.attr, e.lineno)
            self.c_expr(f.value)
            for a in e.args:
                self.c_expr(a)
            self.op("METHOD")
            self.u8(mid)
            self.u8(len(e.args))
            return
        raise CompileError("unsupported call target", e.lineno)

    def check_index(self, sl, line):
        if isinstance(sl, (ast.Slice, ast.Tuple, ast.ExtSlice)) or \
                type(sl).__name__ == "Slice":
            raise CompileError("slicing is not supported", line)

    # ---------------- statements ----------------
    def c_block(self, stmts):
        first = True
        for s in stmts:
            if first and isinstance(s, ast.Expr) and isinstance(s.value, ast.Constant) \
                    and isinstance(s.value.value, str):
                first = False
                continue        # behave as CPython docstring: no runtime effect
            first = False
            self.c_stmt(s)

    def c_stmt(self, s):
        t = type(s).__name__
        if hasattr(s, "lineno"):
            self.pcs.append((self.here(), s.lineno))
        if t == "Expr":
            self.c_expr(s.value)
            self.op("POP")
        elif t == "Assign":
            self.c_assign(s)
        elif t == "AugAssign":
            self.c_augassign(s)
        elif t == "If":
            self.c_if(s)
        elif t == "While":
            self.c_while(s)
        elif t == "For":
            self.c_for(s)
        elif t == "Return":
            # a `return` inside a for loop leaves that loop's iterator on the
            # value stack: drop the live iterators of this function first
            for lp in self.loops:
                if lp["kind"] == "for":
                    self.op("POP")
            if s.value is None:
                self.op("PUSH_NONE")
            else:
                self.c_expr(s.value)
            self.op("RETURN")
        elif t == "Break":
            if not self.loops:
                raise CompileError("'break' outside loop", s.lineno)
            lp = self.loops[-1]
            if lp["kind"] == "for":
                self.op("POP")          # drop the dead iterator
            j = self.jump("JUMP")
            lp["breaks"].append(j)
        elif t == "Continue":
            if not self.loops:
                raise CompileError("'continue' outside loop", s.lineno)
            self.op_u32("JUMP", self.loops[-1]["cont"])
        elif t == "Pass":
            pass
        elif t == "FunctionDef":
            if self.lmap is not None:
                raise CompileError("nested function definition not supported",
                                   s.lineno)
            # module level def: the body lives in the function table, the
            # module level code emits nothing for it
        else:
            raise CompileError("unsupported statement: %s" % t, s.lineno)

    def c_assign(self, s):
        targets = s.targets
        if len(targets) == 1:
            tg = targets[0]
            if isinstance(tg, ast.Name):
                self.c_expr(s.value)
                self.store_name(tg.id, s.lineno)
                return
            if isinstance(tg, ast.Subscript):
                self.check_index(tg.slice, s.lineno)
                self.c_expr(tg.value)
                self.c_expr(tg.slice)
                self.c_expr(s.value)
                self.op("SET_INDEX")
                return
            raise CompileError("unsupported assignment target", s.lineno)
        self.c_expr(s.value)
        for i, tg in enumerate(targets):
            if not isinstance(tg, ast.Name):
                raise CompileError("chained assignment needs plain name targets",
                                   s.lineno)
            if i < len(targets) - 1:
                self.op("DUP")
            self.store_name(tg.id, s.lineno)

    def c_augassign(self, s):
        op = AST_BINOPS.get(type(s.op))
        if op is None:
            raise CompileError("unsupported augmented operator %s"
                               % type(s.op).__name__, s.lineno)
        if not isinstance(s.target, ast.Name):
            raise CompileError("augmented assignment needs a plain variable",
                               s.lineno)
        self.load_name(s.target.id, s.lineno)
        self.c_expr(s.value)
        self.op("BIN")
        self.u8(BINOPS[op])
        self.store_name(s.target.id, s.lineno)

    def c_if(self, s):
        self.c_expr(s.test)
        jelse = self.jump("JMP_IF_FALSE")
        self.c_block(s.body)
        if s.orelse:
            jend = self.jump("JUMP")
            self.patch(jelse, self.here())
            self.c_block(s.orelse)
            self.patch(jend, self.here())
        else:
            self.patch(jelse, self.here())

    def c_while(self, s):
        if s.orelse:
            raise CompileError("while/else is not supported", s.lineno)
        start = self.here()
        self.c_expr(s.test)
        jend = self.jump("JMP_IF_FALSE")
        self.loops.append({"kind": "while", "breaks": [], "cont": start})
        self.c_block(s.body)
        self.op_u32("JUMP", start)
        lp = self.loops.pop()
        end = self.here()
        self.patch(jend, end)
        for j in lp["breaks"]:
            self.patch(j, end)

    def c_for(self, s):
        if s.orelse:
            raise CompileError("for/else is not supported", s.lineno)
        self.c_expr(s.iter)
        self.op("GET_ITER")
        start = self.here()
        jend = self.jump("ITER_NEXT")
        if isinstance(s.target, ast.Name):
            self.store_name(s.target.id, s.lineno)
        else:
            raise CompileError("for target must be a plain variable", s.lineno)
        self.loops.append({"kind": "for", "breaks": [], "cont": start})
        self.c_block(s.body)
        self.op_u32("JUMP", start)
        lp = self.loops.pop()
        end = self.here()
        self.patch(jend, end)
        for j in lp["breaks"]:
            self.patch(j, end)

    # ---------------- driver ----------------
    def compile(self):
        self.collect_module()
        # 1. module level code in source order (FunctionDef emits nothing)
        self.lmap = None
        self.c_block(self.tree.body)
        self.op("HALT")
        # 2. function bodies, in definition order (= function id order)
        funcs = []
        for fid, fn in enumerate(self.fdefs):
            self.lmap = self.collect_locals(fn)
            self.loops = []
            entry = self.here()
            self.pcs.append((entry, fn.lineno))
            self.c_block(fn.body)
            self.op("PUSH_NONE")
            self.op("RETURN")
            funcs.append((entry, len(fn.args.args), len(self.lmap), fn.name))
            self.lmap = None
        self.loops = []
        return funcs

    def serialize(self, funcs):
        # function names live in the string table (diagnostics only)
        fent = []
        for (entry, npar, nloc, name) in funcs:
            fent.append((entry, npar, nloc, self.strs.add(name), len(name)))
        out = bytearray(HDR)
        out += struct.pack("<I", len(self.strs.items))
        for s in self.strs.items:
            raw = s.encode("latin-1")
            out += struct.pack("<I", len(raw))
            out += raw
        out += struct.pack("<I", 1 + len(self.gnames))
        out += struct.pack("<I", len(fent))
        for (entry, npar, nloc, ni, nl) in fent:
            out += struct.pack("<IIIII", entry, npar, nloc, ni, nl)
        out += struct.pack("<I", len(self.code))
        out += self.code
        return bytes(out)


def compile_source(src, filename="<src>", verbose=False):
    tree = ast.parse(src, filename)
    c = Compiler(tree, filename)
    funcs = c.compile()
    blob = c.serialize(funcs)
    if verbose:
        print("pycomp: %s -> %d bytes, code=%d, %d instrs, %d strings, "
              "globals=%d, funcs=%d"
              % (filename, len(blob), len(c.code), c.ninst,
                 len(c.strs.items), 1 + len(c.gnames), len(funcs)))
    return blob, c


def main(argv):
    args = argv[1:]
    out = None
    src_path = None
    stats = False
    want_map = False
    i = 0
    while i < len(args):
        a = args[i]
        if a == "-o":
            i += 1
            out = args[i]
        elif a == "--stats":
            stats = True
        elif a == "--map":
            want_map = True
        elif a.startswith("-"):
            sys.stdout.write("usage: pycomp.py <script.py> [-o out.pyb] "
                             "[--stats] [--map]\n")
            return 2
        else:
            src_path = a
        i += 1
    if src_path is None:
        sys.stdout.write("usage: pycomp.py <script.py> [-o out.pyb] "
                         "[--stats] [--map]\n")
        return 2
    if out is None:
        out = os.path.splitext(src_path)[0] + ".pyb"
    with open(src_path, "rb") as f:
        src = f.read().decode("latin-1")
    try:
        blob, c = compile_source(src, src_path, verbose=stats)
    except CompileError as e:
        sys.stdout.write("%s:%d: compile error: %s\n"
                         % (src_path, e.line, e.msg))
        return 1
    except SyntaxError as e:
        sys.stdout.write("%s:%s: syntax error: %s\n"
                         % (src_path, e.lineno, e.msg))
        return 1
    with open(out, "wb") as f:
        f.write(blob)
    if want_map:
        with open(out + ".map", "w") as f:
            for (pc, ln) in c.pcs:
                f.write("%d %d\n" % (pc, ln))
        with open(out + ".map.gmap", "w") as f:
            f.write("0 ARGV\n")
            for (nm, slot) in sorted(c.gmap.items(), key=lambda kv: kv[1]):
                f.write("%d %s\n" % (slot, nm))
            for (fid, nm) in enumerate(c.fnames):
                f.write("f%d %s\n" % (fid, nm))
    sys.stdout.write("pycomp: %s -> %s (%d bytes, %d instrs, %d strings, "
                     "%d globals, %d funcs)\n"
                     % (src_path, out, len(blob), c.ninst, len(c.strs.items),
                        1 + len(c.gnames), len(c.fdefs)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
