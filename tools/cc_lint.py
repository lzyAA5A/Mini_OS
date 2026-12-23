#!/usr/bin/env python3
"""Static guard: verify a script only uses the MiniPython subset of syntax.

    python cc_lint.py cc_mini.py

Checks the AST for constructs interp_py.cpp does not implement (dict/tuple/set,
slicing, comprehensions, lambda, class, import, try/except, with, global/nonlocal,
bitwise and shift operators, `is`/`not in`, f-strings, default/keyword args,
tuple unpacking, chained comparison, and any method other than
list.append / str.upper / str.lower / str.strip).
"""

import ast
import sys

ALLOWED_METHODS = {"append", "upper", "lower", "strip"}
BAD_NODES = {
    ast.Dict: "dict literal",
    ast.Tuple: "tuple literal",
    ast.Set: "set literal",
    ast.SetComp: "set comprehension",
    ast.DictComp: "dict comprehension",
    ast.ListComp: "list comprehension",
    ast.GeneratorExp: "generator expression",
    ast.Lambda: "lambda",
    ast.ClassDef: "class",
    ast.Import: "import",
    ast.ImportFrom: "import",
    ast.Try: "try/except",
    ast.With: "with",
    ast.Raise: "raise",
    ast.Assert: "assert",
    ast.Global: "global statement",
    ast.Nonlocal: "nonlocal statement",
    ast.Delete: "del",
    ast.AsyncFunctionDef: "async",
    ast.Await: "await",
    ast.Yield: "yield",
    ast.IfExp: "conditional expression (x if c else y)",
    ast.Starred: "starred expression",
    ast.JoinedStr: "f-string",
    ast.AnnAssign: "annotated assignment",
    ast.AugAssign: "augmented assignment",  # MiniPython has += only for var/index
}
BAD_BINOPS = (ast.BitAnd, ast.BitOr, ast.BitXor, ast.LShift, ast.RShift,
              ast.MatMult, ast.Pow)
BAD_CMPOPS = (ast.Is, ast.IsNot, ast.NotIn)


def check(src, filename):
    tree = ast.parse(src, filename)
    problems = []

    def note(node, msg):
        problems.append("%s:%s %s" % (filename, getattr(node, "lineno", "?"), msg))

    # names defined at module level: a function assigning one of them writes the
    # global in MiniPython (that is the intended mechanism); a function assigning
    # an uppercase name that is NOT defined at module level would silently become
    # a local -- that is the bug this check guards against.
    module_names = set(_module_names(tree))

    for node in ast.walk(tree):
        t = type(node)
        if t in BAD_NODES:
            # `+=` / `-=` ... on a variable or index IS supported (S_AUG)
            if t is ast.AugAssign and isinstance(node.op, (ast.Add, ast.Sub,
                                                          ast.Mult, ast.Div,
                                                          ast.FloorDiv, ast.Mod)):
                continue
            note(node, "unsupported: " + BAD_NODES[t])
        if t is ast.Subscript:
            sl = node.slice
            if isinstance(sl, (ast.Slice, ast.Tuple)):
                note(node, "unsupported slicing/tuple subscript")
        if isinstance(node, ast.BinOp) and isinstance(node.op, BAD_BINOPS):
            note(node, "unsupported operator %s" % type(node.op).__name__)
        if isinstance(node, ast.Compare):
            for op in node.ops:
                if isinstance(op, BAD_CMPOPS):
                    note(node, "unsupported comparison %s" % type(op).__name__)
            if len(node.ops) > 1:
                note(node, "chained comparison")
        if isinstance(node, ast.Attribute):
            if node.attr not in ALLOWED_METHODS:
                note(node, "unsupported attribute/method '.%s'" % node.attr)
        if isinstance(node, ast.FunctionDef):
            a = node.args
            if a.defaults or a.kw_defaults:
                note(node, "default/keyword arguments")
            if a.vararg or a.kwarg or a.kwonlyargs:
                note(node, "varargs/kwonly arguments")
            for sub in ast.walk(node):
                if isinstance(sub, ast.Name) and isinstance(sub.ctx, ast.Store):
                    if sub.id.isupper() and sub.id not in module_names:
                        note(sub, "assigns to UPPERCASE name %r which is not a "
                                  "module level global (would become a local)" % sub.id)
        if isinstance(node, ast.Assign):
            if len(node.targets) != 1:
                note(node, "chained assignment")
            for tgt in node.targets:
                if isinstance(tgt, (ast.Tuple, ast.List)):
                    note(node, "tuple/list unpacking")
    # module level: every assigned name must be UPPERCASE
    for stmt in tree.body:
        if isinstance(stmt, ast.Assign):
            for tgt in stmt.targets:
                if isinstance(tgt, ast.Name) and not tgt.id.isupper():
                    note(stmt, "module level name %r is not UPPERCASE" % tgt.id)
        elif isinstance(stmt, ast.For):
            for sub in ast.walk(stmt):
                if isinstance(sub, ast.Name) and isinstance(sub.ctx, ast.Store):
                    if not sub.id.isupper():
                        note(stmt, "module level loop variable %r is not UPPERCASE" % sub.id)
    return problems


def _module_names(tree):
    out = []
    for stmt in tree.body:
        if isinstance(stmt, ast.FunctionDef):
            out.append(stmt.name)
        elif isinstance(stmt, ast.Assign):
            for tgt in stmt.targets:
                if isinstance(tgt, ast.Name):
                    out.append(tgt.id)
        elif isinstance(stmt, ast.For):
            for sub in ast.walk(stmt):
                if isinstance(sub, ast.Name) and isinstance(sub.ctx, ast.Store):
                    out.append(sub.id)
    return out


def main(argv):
    bad = 0
    for f in argv[1:]:
        with open(f, "rb") as fh:
            src = fh.read().decode("latin-1")
        probs = check(src, f)
        for p in probs:
            print(p)
            bad += 1
        if not probs:
            print("%s: OK (MiniPython subset clean)" % f)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
