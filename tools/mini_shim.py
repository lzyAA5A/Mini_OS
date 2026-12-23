#!/usr/bin/env python3
"""PC runtime shim for scripts written in the MiniPython subset.

Usage:  python mini_shim.py <script.py> [args...]

Provides the MiniPython builtins (print/len/range/int/float/str/abs/min/max/
input/delay/sleep/read_text/write_text/append_text/file_exists plus the new
chr/join/pack_u32/pack_i64/pack_double/error and the ARGV list) on top of
CPython, with Mini_OS-like semantics:

  * strings are byte strings -> everything is latin-1 (one char == one byte),
    so chr(0..255), len(), indexing and comparisons behave like std::string.
  * paths: B:\\LIB\\X and A:\\LIB\\X map into the local test lib directory,
    B:\\... / A:\\... map into local sandbox roots; path lookups are
    case-insensitive like Mini_OS's fatResolve.
  * ARGV[0] is the script path, ARGV[1..] are the arguments.
  * error(msg) raises, and the runner prints "ERROR: msg (line N)".
"""

import ast
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LIB_DIR = os.path.join(HERE, "cclib")          # serves B:\LIB\ and A:\LIB\
LIB_DIRS = [LIB_DIR, os.path.join(HERE, "devfiles", "LIB")]
SD_ROOT = os.environ.get("MINI_SD_ROOT", os.path.join(HERE, "sdraw"))
A_ROOT = os.environ.get("MINI_A_ROOT", os.path.join(HERE, "araw"))


class MiniError(Exception):
    """Mirrors the interpreter's runtime error (py_proc_entry prints ERROR:)."""

    def __init__(self, msg):
        Exception.__init__(self, msg)
        self.msg = msg


# ---------------------------------------------------------------------------
# case-insensitive path handling
# ---------------------------------------------------------------------------
def _ci_join(base, rest):
    """Join base with a multi-component rest, matching components case-insensitively."""
    parts = []
    for comp in rest.replace("\\", "/").split("/"):
        if comp == "" or comp == ".":
            continue
        parts.append(comp)
    cur = base
    for i, comp in enumerate(parts):
        last = (i == len(parts) - 1)
        exact = os.path.join(cur, comp)
        if os.path.exists(exact):
            cur = exact
            continue
        found = None
        try:
            for name in os.listdir(cur):
                if name.lower() == comp.lower():
                    found = name
                    break
        except OSError:
            found = None
        if found is None:
            cur = os.path.join(cur, comp) if last else os.path.join(cur, comp)
            if not last:
                # remaining components cannot be resolved
                for cc in parts[i + 1:]:
                    cur = os.path.join(cur, cc)
                return cur
        else:
            cur = os.path.join(cur, found)
    return cur


def resolve(path, create=False):
    """Map a Mini_OS style path to a local host path."""
    p = str(path).strip()
    low = p.lower()
    # B:\LIB\ and A:\LIB\ both point at the local library directories
    if low.startswith("b:\\lib\\") or low.startswith("b:/lib/"):
        for d in LIB_DIRS:
            cand = _ci_join(d, p[7:])
            if os.path.isfile(cand):
                return cand
        return _ci_join(LIB_DIR, p[7:])
    if low.startswith("a:\\lib\\") or low.startswith("a:/lib/"):
        for d in LIB_DIRS:
            cand = _ci_join(d, p[7:])
            if os.path.isfile(cand):
                return cand
        return _ci_join(LIB_DIR, p[7:])
    if low.startswith("b:\\") or low.startswith("b:/"):
        return _ci_join(SD_ROOT, p[3:])
    if low.startswith("a:\\") or low.startswith("a:/"):
        return _ci_join(A_ROOT, p[3:])
    if low.startswith("c:\\") or low.startswith("c:/"):
        return _ci_join(HERE, p[3:])
    # plain host path
    if os.path.isabs(p):
        return _ci_join(os.path.splitdrive(p)[0] + os.sep if os.path.splitdrive(p)[0] else os.sep,
                        os.path.splitdrive(p)[1])
    return _ci_join(os.getcwd(), p)


# ---------------------------------------------------------------------------
# builtins (MiniPython semantics on top of CPython)
# ---------------------------------------------------------------------------
def _to_str(x):
    """Mirror interp_py.cpp::toStr (None/int/%g/double/str/[...])."""
    if x is None:
        return "None"
    if isinstance(x, bool):
        return "1" if x else "0"
    if isinstance(x, float):
        return "%g" % x
    if isinstance(x, int):
        return str(x)
    if isinstance(x, str):
        return x
    if isinstance(x, list):
        return "[" + ", ".join(_to_str(e) for e in x) + "]"
    if isinstance(x, range):
        return "range(...)"
    return str(x)


def _latin(o):
    return o.decode("latin-1")


def mk_globals(argv):
    def py_print(*args):
        out = []
        for a in args:
            out.append(_to_str(a))
        sys.stdout.write(" ".join(out) + "\n")

    def py_len(x):
        if isinstance(x, (str, list)):
            return len(x)
        raise MiniError("len needs a list or string")

    def py_range(a, b=None, c=None):
        if c is None:
            if b is None:
                return list(range(int(a)))
            return list(range(int(a), int(b)))
        return list(range(int(a), int(b), int(c)))

    def py_int(x):
        if isinstance(x, bool):
            return 1 if x else 0
        if isinstance(x, (int, float)):
            return int(x)
        if isinstance(x, str):
            s = x.lstrip(" \t")
            t = ""
            for ch in s:
                if ch.isdigit() or (ch in "+-" and t == ""):
                    t += ch
                else:
                    break
            try:
                return int(t) if t not in ("", "+", "-") else 0
            except ValueError:
                return 0
        raise MiniError("int() needs a number or string")

    def py_float(x):
        if isinstance(x, (int, float)):
            return float(x)
        raise MiniError("float() needs a number")

    def py_str(x):
        return _to_str(x)

    def py_abs(x):
        return abs(x)

    def py_min(*a):
        if len(a) == 1 and isinstance(a[0], list):
            return min(a[0])
        return min(a)

    def py_max(*a):
        if len(a) == 1 and isinstance(a[0], list):
            return max(a[0])
        return max(a)

    def py_chr(n):
        v = int(n)
        if v < 0 or v > 255:
            raise MiniError("chr range error")
        return chr(v)

    def py_join(lst):
        if not isinstance(lst, list):
            raise MiniError("join(list)")
        return "".join(_to_str(x) for x in lst)

    def py_pack_u32(n):
        return struct.pack("<I", int(n) & 0xFFFFFFFF).decode("latin-1")

    def py_pack_i64(n):
        v = int(n)
        v &= 0xFFFFFFFFFFFFFFFF
        if v >= 0x8000000000000000:
            v -= 0x10000000000000000
        return struct.pack("<q", v).decode("latin-1")

    def py_pack_double(x):
        if isinstance(x, bool) or not isinstance(x, (int, float)):
            raise MiniError("pack_double needs a number")
        return struct.pack("<d", float(x)).decode("latin-1")

    def py_error(msg):
        raise MiniError(str(msg))

    def py_read_text(path):
        host = resolve(path)
        if not os.path.isfile(host):
            raise MiniError("cannot read %s" % path)
        with open(host, "rb") as f:
            return _latin(f.read())

    def py_write_text(path, text):
        host = resolve(path, create=True)
        d = os.path.dirname(host)
        try:
            if d and not os.path.isdir(d):
                os.makedirs(d)
            with open(host, "wb") as f:
                f.write(text.encode("latin-1"))
            return 1
        except OSError:
            return 0

    def py_append_text(path, text):
        host = resolve(path, create=True)
        d = os.path.dirname(host)
        try:
            if d and not os.path.isdir(d):
                os.makedirs(d)
            with open(host, "ab") as f:
                f.write(text.encode("latin-1"))
            return 1
        except OSError:
            return 0

    def py_file_exists(path):
        return 1 if os.path.isfile(resolve(path)) else 0

    def py_input(prompt=None):
        if prompt is not None:
            sys.stdout.write(str(prompt))
            sys.stdout.flush()
        line = sys.stdin.readline()
        if line == "":
            return ""
        return line.rstrip("\n").rstrip("\r")

    def py_delay(ms):
        return 0

    def py_sleep(sec):
        return 0

    g = {
        "__name__": "__main__",
        "print": py_print,
        "len": py_len,
        "range": py_range,
        "int": py_int,
        "float": py_float,
        "str": py_str,
        "abs": py_abs,
        "min": py_min,
        "max": py_max,
        "chr": py_chr,
        "join": py_join,
        "pack_u32": py_pack_u32,
        "pack_i64": py_pack_i64,
        "pack_double": py_pack_double,
        "error": py_error,
        "read_text": py_read_text,
        "write_text": py_write_text,
        "append_text": py_append_text,
        "file_exists": py_file_exists,
        "input": py_input,
        "delay": py_delay,
        "sleep": py_sleep,
        "ARGV": list(argv),
        "True": True,
        "False": False,
        "None": None,
    }
    return g


def _module_level_names(tree):
    out = set()

    def walk(node):
        for child in ast.iter_child_nodes(node):
            if isinstance(child, (ast.FunctionDef, ast.AsyncFunctionDef,
                                  ast.ClassDef, ast.Lambda)):
                if isinstance(child, ast.FunctionDef):
                    out.add(child.name)
                continue
            if isinstance(child, ast.Name) and isinstance(child.ctx, ast.Store):
                out.add(child.id)
            walk(child)

    walk(tree)
    return out


def _inject_globals(tree, mod_names):
    """MiniPython: assigning to a name that exists at module level writes the
    global; assigning to a new name inside a function creates a local.  CPython
    instead makes every assigned name local, so declare the module level names
    `global` inside each function to reproduce the MiniPython rule."""
    for node in ast.walk(tree):
        if isinstance(node, ast.FunctionDef):
            params = set()
            args = node.args
            for a in (args.posonlyargs + args.args + args.kwonlyargs):
                params.add(a.arg)
            if args.vararg:
                params.add(args.vararg.arg)
            if args.kwarg:
                params.add(args.kwarg.arg)
            names = sorted(n for n in mod_names if n not in params)
            if names:
                node.body.insert(0, ast.Global(names=names))


def emu_compile(src, filename):
    """Compile MiniPython-subset source with MiniPython scoping semantics."""
    tree = ast.parse(src, filename)
    _inject_globals(tree, _module_level_names(tree))
    ast.fix_missing_locations(tree)
    return compile(tree, filename, "exec")


def run_script(script, args):
    """Exec a MiniPython-subset script; returns its exit code."""
    with open(script, "rb") as f:
        src = f.read().decode("latin-1")
    g = mk_globals([script] + list(args))
    # device simulator: MiniPython raises RecursionError at 64 nested calls
    lim = os.environ.get("MINI_RECURSION_LIMIT")
    if lim:
        sys.setrecursionlimit(int(lim))
    rc = 0
    calls = [0]
    if os.environ.get("MINI_COUNT"):
        # count builtin/python-level call traffic (rough proxy for device cost)
        for k in list(g.keys()):
            v = g[k]
            if callable(v) and not isinstance(v, type):
                def mk(f):
                    def wrapper(*a, **kw):
                        calls[0] += 1
                        return f(*a, **kw)
                    return wrapper
                g[k] = mk(v)
    try:
        code = emu_compile(src, script)
        if os.environ.get("MINI_PROFILE"):
            prof = [0]

            def _hook(frame, event, arg):
                if event == "call":
                    prof[0] += 1
            sys.setprofile(_hook)
            try:
                exec(code, g, g)
            finally:
                sys.setprofile(None)
                sys.stdout.write("PY_CALLS %d\n" % prof[0])
        else:
            exec(code, g, g)
    except MiniError as e:
        sys.stdout.write("ERROR: %s (line 0)\n" % e.msg)
        rc = 1
    except RecursionError:
        sys.stdout.write("ERROR: RecursionError: too deep (line 0)\n")
        rc = 1
    except Exception as e:  # noqa: BLE001 - mirror the device's error report
        name = type(e).__name__
        if name in ("IndexError", "TypeError", "NameError", "ZeroDivisionError"):
            msg = "%s: %s" % (name, e)
        else:
            msg = str(e)
        sys.stdout.write("ERROR: %s (line 0)\n" % msg)
        rc = 1
    finally:
        if lim:
            sys.setrecursionlimit(1000)
    if os.environ.get("MINI_COUNT"):
        sys.stdout.write("BUILTIN_CALLS %d\n" % calls[0])
    if os.environ.get("MINI_STATS"):
        # device Value is ~96 bytes per list element: report the live state size
        elems = 0
        lists = 0
        strs = 0
        for k, v in g.items():
            if isinstance(v, list):
                lists += 1
                elems += len(v)
                for x in v:
                    if isinstance(x, list):
                        lists += 1
                        elems += len(x)
            elif isinstance(v, str) and k.isupper():
                strs += len(v)
        sys.stdout.write("STATS lists=%d elems=%d (~%dKB of Value slots) strings=%d\n"
                         % (lists, elems, elems * 96 // 1024, strs))
    return rc


def script_argv(argv):
    """Split the device's argv line: ARGV[0]=script, rest = space separated args."""
    rest = []
    for a in argv:
        rest.extend(a.split(" "))
    return rest


def main(argv):
    if len(argv) < 2:
        sys.stdout.write("usage: mini_shim.py <script.py> [args...]\n")
        return 2
    script = argv[1]
    args = script_argv(argv[2:])
    return run_script(script, args)


if __name__ == "__main__":
    sys.exit(main(sys.argv))
