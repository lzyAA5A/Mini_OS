#!/usr/bin/env python3
"""pyb_selftest.py - MiniPython semantics parity: source (mini_shim) vs bytecode.

    python pyb_selftest.py            # run every probe
    python pyb_selftest.py slice      # only probes whose name contains "slice"

Each probe is a tiny MiniPython-subset script. It is executed twice:
  * by mini_shim.py (CPython emulation of the device AST interpreter)
  * by pycomp.py -> .pyb -> pyb_sim.py (the bytecode compiler + reference VM)
and the two stdout/exit-code pairs must be identical. This is the guard for
pycomp/pyb_sim semantics (scoping, and/or short circuit, iterators, methods,
applyBin rules, strings/bytes, charging-relevant behaviour) independently of
the MiniC++ compiler test suite.
"""

import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PY = sys.executable

PROBES = {
    "basic_arith": """
print(1 + 2, 7 - 3, 4 * 5, 7 // 2, 7 % 3, 2 / 4)
print(-5 // 2, -5 % 2, 5 // -2, 5 % -2)
print(3.5 + 0.5, 1 / 3, 2 * 1.5, 7.0 // 2)
print(int(3.9), int("42"), int("-7"), str(1.5), str(7))
""",
    "bool_ops": """
def f(x):
    print("side", x)
    return x
if f(0) and f(1):
    print("A")
else:
    print("notA")
if f(2) or f(0):
    print("B")
if 1 and 0:
    print("bad")
if 0 or 0:
    print("bad2")
i = 0
while i < 5 and not (i == 3):
    i = i + 1
print("i", i)
if (1 and 2) != 0:
    print("and is truthy")
if (0 or 5) != 0:
    print("or is truthy")
""",
    "scoping": """
G = 1
H = []
def mod():
    G = G + 1
    H.append(7)
    loc = 5
    loc = loc + 1
    return loc
print(mod(), G, H, len(H))
def mod2(G):
    G = G + 100
    return G
print(mod2(1), G)
""",
    "strings": """
s = "hello"
print(s[0], s[4], s[len(s) - 1], len(s))
print(s.upper(), "AB".lower(), "  x  ".strip())
print("b" in s, "z" in s, 1 in [1, 2], 9 in [1, 2])
print("a" < "b", "abc" >= "abd", s == "hello", s != "hellp")
t = ""
for c in "abc":
    t = t + c + "."
print(t)
print(chr(65) + chr(66), len(chr(0)), chr(0) == "")
print("x" + "y" + "z" == "xyz")
""",
    "lists": """
L = []
for i in range(4):
    L.append(i * i)
print(L, len(L), L[0], L[-1])
M = L + [9]
print(M, len(M))
L[1] = 99
print(L)
tot = 0
for x in M:
    tot = tot + x
print("tot", tot)
N = []
N.append("a")
N.append("b")
print(N, join(N), len(join(N)))
""",
    "loops": """
out = []
for i in range(10):
    if i == 2:
        continue
    if i == 6:
        break
    out.append(i)
print(out)
j = 0
acc = []
while j < 6:
    j = j + 1
    if j == 3:
        continue
    if j == 5:
        break
    acc.append(j)
print(acc)
k = 0
for a in range(3):
    for b in range(3):
        if b == 1:
            continue
        if a == 2:
            break
        k = k + 1
print("k", k)
n = 0
for x in range(3, 0, -1):
    print("down", x)
cnt = 0
for x in range(0):
    cnt = cnt + 1
print("empty", cnt)
""",
    "funcs": """
def fact(n):
    if n <= 1:
        return 1
    return n * fact(n - 1)
print(fact(10))
def fib(n):
    if n < 2:
        return n
    return fib(n - 1) + fib(n - 2)
print(fib(12))
def many(a, b, c, d, e):
    return a + b * 2 + c * 3 + d * 4 + e * 5
print(many(1, 2, 3, 4, 5))
def noret(x):
    y = x + 1
print(noret(1))
def early(x):
    for i in range(10):
        if i == x:
            return i
    return -1
print(early(4), early(99))
""",
    "aug_and_chain": """
a = 1
a += 2
a -= 1
a *= 5
a //= 2
a %= 4
print(a)
b = 0
c = 0
b = c = 7
print(b, c)
L = [1, 2, 3]
i = 0
while i < 3:
    L[i] = L[i] * 2
    i += 1
print(L)
""",
    "numbers": """
print(127, 128, -128, -129, 32767, 32768, -32768, -32769)
print(1000000, -1000000, 1.5, -2.25, 0.5)
print(3 == 3.0, 3 < 3.5, 2.5 <= 2.5, 1 != 1.0)
print(abs(-3), abs(-3.5), min(3, 1, 2), max(3, 1, 2), min("a", "b"))
print(pack_u32(1) == chr(1) + chr(0) + chr(0) + chr(0))
print(len(pack_i64(-1)), len(pack_double(1.0)))
""",
    "errors": """
L = [1]
print(L[0])
print(L[5])
""",
    "deep_nest": """
def g(x):
    return x + 1
a = g(g(g(g(1))))
b = [1, [2, [3, [4]]]]
print(a, b[1][1][1][0], len(b))
print(((1 + 2) * (3 + 4)))
""",
}


def run(args):
    r = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                       cwd=HERE)
    out = r.stdout.decode("latin-1").replace("\r\n", "\n")
    return (r.returncode, out)


def main(argv):
    pat = argv[1] if len(argv) > 1 else ""
    names = sorted(n for n in PROBES if pat in n)
    npass = 0
    nfail = 0
    tmp = tempfile.mkdtemp(prefix="pybselftest")
    for name in names:
        src = PROBES[name].lstrip("\n")
        path = os.path.join(tmp, name + ".py")
        with open(path, "wb") as f:
            f.write(src.encode("latin-1"))
        pyb = path + "b"
        rc_c = subprocess.run([PY, os.path.join(HERE, "pycomp.py"), path,
                               "-o", pyb], stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, cwd=HERE)
        if rc_c.returncode != 0:
            print("FAIL %s (pycomp failed: %s)" % (name, rc_c.stdout.decode("latin-1").strip()))
            nfail += 1
            continue
        a = run([PY, os.path.join(HERE, "mini_shim.py"), path])
        b = run([PY, os.path.join(HERE, "pyb_sim.py"), pyb])
        if a != b:
            print("FAIL %s" % name)
            print("  shim rc=%d out=%r" % a)
            print("  pyb  rc=%d out=%r" % b)
            nfail += 1
        else:
            print("PASS %s" % name)
            npass += 1
    print("")
    print("selftest: %d passed, %d failed" % (npass, nfail))
    return 1 if nfail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
