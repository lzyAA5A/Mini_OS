#!/usr/bin/env python
"""mptest_pc.py — PC 侧校验 A:\\MPYLIB 里的 MiniPython 模块（不连设备）

模块源码是合法 Python，所以这里直接 exec 它们，注入设备端内建（error/pack_*/
heap_*/listdir/ticks_* 等），再用 CPython 标准库交叉验证结果。

用法： python tools/mptest_pc.py
"""
import base64 as py_base64
import binascii as py_binascii
import builtins
import datetime
import math as py_math
import os
import statistics as py_stats
import struct as py_struct
import sys
import types

HERE = os.path.dirname(os.path.abspath(__file__))
LIB = os.path.join(HERE, "mpylib")

FAILS = []
CHECKS = [0]


def check(cond, what):
    CHECKS[0] += 1
    if not cond:
        FAILS.append(what)
        print("FAIL:", what)


def eq(a, b, what):
    check(a == b, "%s: got %r want %r" % (what, a, b))


def close(a, b, what, tol=1e-9):
    check(abs(a - b) <= tol * max(1.0, abs(b)), "%s: got %r want %r" % (what, a, b))


class DeviceError(Exception):
    pass


def _error(msg):
    raise DeviceError(msg)


def _pack_u32(n):
    return py_struct.pack("<I", int(n) & 0xFFFFFFFF).decode("latin-1")


def _pack_i64(n):
    return py_struct.pack("<q", int(n)).decode("latin-1")


def _pack_double(x):
    return py_struct.pack("<d", float(x)).decode("latin-1")


FAKE_FS = {}
NORM_SEP = {}


def _norm(path):
    return str(path).replace("/", "\\").upper()


def _listdir(path="."):
    key = _norm(path)
    if key not in FAKE_FS:
        raise DeviceError("OSError: cannot list " + str(path))
    return list(FAKE_FS[key])


STUBS = {
    "error": _error,
    "pack_u32": _pack_u32,
    "pack_i64": _pack_i64,
    "pack_double": _pack_double,
    "heap_free": lambda: 190000,
    "heap_total": lambda: 320000,
    "listdir": _listdir,
    "ticks_ms": lambda: 12345,
    "ticks_us": lambda: 12345000,
    "time": lambda: 42.0,
    "sleep_ms": lambda ms: None,
    "sleep_us": lambda us: None,
    "sleep": lambda s: None,
    "urandom": lambda n: "".join(chr((i * 37 + 11) % 256) for i in range(int(n))),
    "getkey": lambda: 0,
    "heap_free": lambda: 190000,
}

LOADED = {}


def _import(name, globs=None, locs=None, fromlist=(), level=0):
    if name in LOADED:
        return LOADED[name]
    return builtins.__import__(name, globs, locs, fromlist, level)


def load_mod(name):
    path = os.path.join(LIB, name + ".py")
    with open(path, "r", encoding="utf-8") as f:
        src = f.read()
    mod = types.ModuleType("mp_" + name)
    bd = dict(vars(builtins))
    bd.update(STUBS)
    bd["__import__"] = _import
    mod.__dict__["__builtins__"] = bd
    exec(compile(src, path, "exec"), mod.__dict__)
    LOADED[name] = mod
    return mod


def t_binascii():
    m = load_mod("binascii")
    for s in ["", "A", "Hi", "hello world", chr(0) + chr(255) + "z"]:
        eq(m.hexlify(s), py_binascii.hexlify(s.encode("latin-1")).decode(),
           "binascii.hexlify(%r)" % s)
        eq(m.unhexlify(m.hexlify(s)), s, "binascii roundtrip(%r)" % s)
    eq(m.unhexlify("4869"), "Hi", "binascii.unhexlify")
    eq(m.unhexlify("AbCd"), chr(0xAB) + chr(0xCD), "binascii.unhexlify upper-case input")
    eq(m.b2a_hex("Hi"), "4869", "binascii.b2a_hex")
    eq(m.a2b_hex("4869"), "Hi", "binascii.a2b_hex")
    for bad in ["486", "zz"]:
        try:
            m.unhexlify(bad)
            check(False, "binascii.unhexlify(%r) should raise" % bad)
        except DeviceError:
            check(True, "")


def t_base64():
    m = load_mod("base64")
    for s in ["", "M", "Ma", "Man", "hello world!", chr(0) + "abc"]:
        got = m.b64encode(s)
        want = py_base64.b64encode(s.encode("latin-1")).decode()
        eq(got, want, "base64.b64encode(%r)" % s)
        eq(m.b64decode(got), s, "base64 roundtrip(%r)" % s)
    eq(m.b64decode("TWFu"), "Man", "base64.b64decode TWFu")
    eq(m.b64decode("TQ=="), "M", "base64.b64decode TQ==")
    up = m.urlsafe_b64encode("\xff\xfe\xfd??>")
    eq(up, py_base64.urlsafe_b64encode(b"\xff\xfe\xfd??>").decode(), "base64.urlsafe encode")
    eq(m.urlsafe_b64decode(up), "\xff\xfe\xfd??>", "base64.urlsafe roundtrip")


def t_struct():
    m = load_mod("struct")
    cases = [
        ("<i", [5], b"<i"),
        ("<i", [-123456], b"<i"),
        (">i", [0x12345678], b">i"),
        ("<h", [-2], b"<h"),
        ("<h", [300], b"<h"),
        (">h", [-2], b">h"),
        ("<H", [65535], b"<H"),
        ("b", [-128], b"<b"),
        ("B", [255], b"<B"),
        ("<q", [1234567890123], b"<q"),
        ("<q", [-5], b"<q"),
        (">q", [-5], b">q"),
        ("<q", [-9223372036854775808], b"<q"),
        ("<h", [-32768], b"<h"),
        ("<H", [0], b"<H"),
    ]
    for fmt, vals, pyfmt in cases:
        got = m.pack(fmt, vals)
        want = py_struct.pack(pyfmt, *vals).decode("latin-1")
        eq(got, want, "struct.pack(%s, %r)" % (fmt, vals))
        back = m.unpack(fmt, got)
        eq(back, vals, "struct.unpack(%s, %r)" % (fmt, vals))
    eq(m.pack("BB", [1, 2]), py_struct.pack("<BB", 1, 2).decode("latin-1"), "struct.pack multiple B")
    eq(m.unpack("<BB", m.pack("<BB", [1, 2])), [1, 2], "struct.unpack multiple B")
    eq(m.calcsize("<iihq"), 18, "struct.calcsize")
    eq(m.calcsize(">BBi"), 6, "struct.calcsize 2")
    eq(m.pack("<Bx", [7]), py_struct.pack("<Bx", 7).decode("latin-1"), "struct.pack pad x")
    eq(m.unpack("<Bx", m.pack("<Bx", [7])), [7], "struct.unpack pad x")
    eq(m.pack("<ii", [1, -2]), py_struct.pack("<ii", 1, -2).decode("latin-1"), "struct.pack 2 ints")
    eq(m.unpack("<ii", m.pack("<ii", [1, -2])), [1, -2], "struct.unpack 2 ints")
    eq(m.calcsize(">ii"), 8, "struct.calcsize >ii")


def t_statistics():
    m = load_mod("statistics")
    data = [2, 4, 4, 4, 5, 5, 7, 9]
    eq(m.sum(data), 40, "statistics.sum")
    close(m.mean(data), py_stats.mean(data), "statistics.mean")
    eq(m.median(data), py_stats.median(data), "statistics.median (even)")
    eq(m.median([3, 1, 2]), py_stats.median([3, 1, 2]), "statistics.median (odd)")
    eq(m.mode(data), py_stats.mode(data), "statistics.mode")
    close(m.pvariance(data), py_stats.pvariance(data), "statistics.pvariance")
    close(m.variance(data), py_stats.variance(data), "statistics.variance")
    close(m.pstdev(data), py_stats.pstdev(data), "statistics.pstdev")
    close(m.stdev(data), py_stats.stdev(data), "statistics.stdev")
    eq(m.sorted_asc([3, 1, 2]), [1, 2, 3], "statistics.sorted_asc")


def t_fnmatch():
    m = load_mod("fnmatch")
    eq(m.fnmatch("HELLO.TXT", "hello.*"), True, "fnmatch case-insensitive")
    eq(m.fnmatchcase("HELLO.TXT", "hello.*"), False, "fnmatchcase case-sensitive")
    eq(m.fnmatchcase("hello.txt", "hello.*"), True, "fnmatchcase match")
    eq(m.fnmatch("abc", "a?c"), True, "fnmatch ?")
    eq(m.fnmatch("ac", "a?c"), False, "fnmatch ? length")
    eq(m.fnmatch("abc", "a*"), True, "fnmatch *")
    eq(m.fnmatch("abc", "*b*"), True, "fnmatch *b*")
    eq(m.fnmatch("abc", "a*d"), False, "fnmatch no match")
    eq(m.fnmatch("x1", "[a-c]1"), False, "fnmatch class range no match")
    eq(m.fnmatch("b1", "[a-c]1"), True, "fnmatch class range")
    eq(m.fnmatch("b1", "[!a]1"), True, "fnmatch negated class")
    eq(m.fnmatch("a1", "[!a]1"), False, "fnmatch negated class miss")
    eq(m.fnmatch("*.py", "*"), True, "fnmatch star only")
    eq(m.filter(["a.py", "B.PY", "c.txt"], "*.py"), ["a.py", "B.PY"], "fnmatch.filter")


def t_glob():
    FAKE_FS["A:\\DOCS"] = ["readme.txt", "HELLO.CPP", "notes.md"]
    FAKE_FS["."] = ["a.py", "b.py", "c.txt", "DOCS"]
    FAKE_FS["B:\\GAMES"] = ["DOOM.PY"]
    osmod = load_mod("os")
    # os.py 里 `def listdir(): return listdir()` 依赖设备端"内建优先"；CPython 侧会自我递归
    osmod.__dict__["listdir"] = _listdir
    load_mod("fnmatch")
    m = load_mod("glob")
    eq(m.glob("A:\\DOCS\\*.txt"), ["A:\\DOCS\\readme.txt"], "glob A:\\DOCS\\*.txt")
    eq(m.glob("*.py"), ["a.py", "b.py"], "glob *.py")
    eq(m.glob("?.py"), ["a.py", "b.py"], "glob ?.py")
    eq(m.glob("B:\\GAMES\\*"), ["B:\\GAMES\\DOOM.PY"], "glob B:\\GAMES\\*")
    eq(m.glob("A:\\DOCS\\*.xyz"), [], "glob no match")


def t_time():
    m = load_mod("time")
    eq(m.ticks_add(3, 6), 9, "time.ticks_add")
    eq(m.ticks_diff(9, 3), 6, "time.ticks_diff")
    epoch = datetime.datetime(1970, 1, 1)
    for secs in [0, 1, 59, 60, 3599, 3600, 86399, 86400, 951782400, 1700000000, 4102444800]:
        dt = epoch + datetime.timedelta(seconds=secs)
        got = m.gmtime(secs)
        want = [dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second,
                dt.weekday(), dt.timetuple().tm_yday]
        eq(got, want, "time.gmtime(%d)" % secs)
        eq(m.mktime(got), secs, "time.mktime(gmtime(%d))" % secs)
        eq(m.strftime("%Y-%m-%d %H:%M:%S", got), dt.strftime("%Y-%m-%d %H:%M:%S"),
           "time.strftime(%d)" % secs)
        eq(m.strftime("%y/%j/%w %%", got), dt.strftime("%y/%j/%w %%"), "time.strftime extra")
    eq(m.localtime(0), m.gmtime(0), "time.localtime == gmtime")
    # gmtime() 无参 → 内部调内建 time()；CPython 侧模块名 time 会遮蔽内建，故跳过


def t_math():
    m = load_mod("math")
    eq(m.factorial(0), 1, "math.factorial(0)")
    eq(m.factorial(5), 120, "math.factorial(5)")
    eq(m.factorial(12), 479001600, "math.factorial(12)")
    for n, k in [(5, 2), (10, 3), (10, 0), (10, 10), (0, 0), (5, 7)]:
        eq(m.comb(n, k), py_math.comb(n, k), "math.comb(%d,%d)" % (n, k))
    eq(m.perm(5, 2), 20, "math.perm(5,2)")
    eq(m.perm(5), 120, "math.perm(5)")
    eq(m.gcd(12, 18), 6, "math.gcd")
    eq(m.gcd(-12, 18), 6, "math.gcd negative")
    eq(m.lcm(4, 6), 12, "math.lcm")
    eq(m.lcm(0, 6), 0, "math.lcm zero")
    eq(m.prod([2, 3, 4]), 24, "math.prod")
    close(m.fsum([0.1, 0.2, 0.3]), 0.6, "math.fsum")
    close(m.degrees(py_math.pi), 180.0, "math.degrees")
    close(m.isclose(1.0, 1.0 + 1e-12), True, "math.isclose")
    eq(m.isclose(1.0, 2.0), False, "math.isclose false")


def t_micropython():
    m = load_mod("micropython")
    eq(m.const(7), 7, "micropython.const")
    eq(m.mem_info(), None, "micropython.mem_info")
    eq(m.qstr_info(), None, "micropython.qstr_info")
    eq(m.opt_level(), 0, "micropython.opt_level")


def main():
    for fn in (t_binascii, t_base64, t_struct, t_statistics, t_fnmatch, t_glob,
               t_time, t_math, t_micropython):
        try:
            fn()
        except Exception as e:  # noqa: BLE001
            FAILS.append("%s raised %r" % (fn.__name__, e))
            print("FAIL:", fn.__name__, "raised", repr(e))
    print("checks:", CHECKS[0], "failures:", len(FAILS))
    if FAILS:
        for f in FAILS:
            print("  -", f)
        return 1
    print("ALL OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
