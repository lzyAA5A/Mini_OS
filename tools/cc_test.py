#!/usr/bin/env python3
"""PC test driver for cc_mini.py (MiniC++ compiler in MiniPython) + vm_sim.py.

    python cc_test.py            # run every tools/cctests/*.cpp
    python cc_test.py t01        # only tests whose name contains "t01"

Each test source may carry marker comment blocks:

    // EXPECT
    // expected stdout line
    // ENDEXPECT
    // STDIN
    // scripted stdin line
    // ENDSTDIN
    // EXIT 7                (expected process exit code, default 0)
    // COMPILE_ERROR         (the compile must fail with "Compile error")
"""

import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PY = sys.executable
SHIM = os.path.join(HERE, "mini_shim.py")
CC = os.path.join(HERE, "cc_mini.py")
VM = os.path.join(HERE, "vm_sim.py")
PYBCOMP = os.path.join(HERE, "pycomp.py")
PYBSIM = os.path.join(HERE, "pyb_sim.py")
PYBFILE = os.path.join(HERE, "cc_mini.pyb")
TESTDIR = os.path.join(HERE, "cctests")
ALL_OPS = [
    "PUSH_I64", "PUSH_DBL", "PUSH_STR", "LD_LOCAL", "ST_LOCAL", "LD_GLOBAL",
    "ST_GLOBAL", "LD_ARR_LOCAL", "ST_ARR_LOCAL", "ST_ARR_LOCAL_KEEP",
    "LD_ARR_GLOBAL", "ST_ARR_GLOBAL", "ST_ARR_GLOBAL_KEEP", "ADD", "SUB", "MUL",
    "DIV", "MOD", "NEG", "NOT", "EQ", "NE", "LT", "GT", "LE", "GE", "JMP", "JZ",
    "JNZ", "CALL", "RET", "DUP", "POP", "PRINT", "PRINTNL", "READ_INT",
    "READ_STR", "HALT", "PRINTF", "MATH1", "MATH2", "GETCHAR", "READLINE",
    "ASORT", "AREV", "AFIND", "SLEN", "SCHAR", "SCHR", "SSUB", "SFIND",
    "SPRINTF", "TIME", "RAND", "ARRRED",
]
NOPCODES = 55


def block(text, name):
    out = []
    inside = False
    for line in text.replace("\r\n", "\n").split("\n"):
        s = line.strip()
        if s in ("// " + name, "//" + name):
            inside = True
            continue
        if s in ("// END" + name, "//END" + name):
            inside = False
            continue
        if inside:
            t = line
            if t.startswith("// "):
                t = t[3:]
            elif t.startswith("//"):
                t = t[2:]
            out.append(t)
    return out


def marker(text, name):
    for line in text.replace("\r\n", "\n").split("\n"):
        s = line.strip()
        if s == "// " + name or s == "//" + name:
            return True
        if s.startswith("// " + name + " "):
            return True
    return False


def find_marker(text, name):
    for line in text.replace("\r\n", "\n").split("\n"):
        s = line.strip()
        if s.startswith("// " + name + " "):
            return s[len("// " + name) + 1:].strip()
    return None


def run(args, **kw):
    r = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       cwd=HERE, **kw)
    return r.returncode, r.stdout.decode("latin-1")


def run2(args):
    r = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE, cwd=HERE)
    return (r.returncode, r.stdout.decode("latin-1"), r.stderr.decode("latin-1"))


def ensure_pyb():
    """Compile cc_mini.py -> cc_mini.pyb when missing or stale."""
    if os.path.isfile(PYBFILE) and \
            os.path.getmtime(PYBFILE) >= os.path.getmtime(CC):
        return True
    rc, out = run([PY, PYBCOMP, CC, "-o", PYBFILE])
    sys.stdout.write(out.strip() + "\n")
    return rc == 0


def main(argv):
    flags = [a for a in argv[1:] if a.startswith("--")]
    rest = [a for a in argv[1:] if not a.startswith("--")]
    use_pyb = "--pyb" in flags
    compare = "--compare" in flags
    pat = rest[0] if rest else ""
    if (use_pyb or compare) and not ensure_pyb():
        print("cannot build cc_mini.pyb")
        return 2
    if compare:
        use_pyb = True
    files = sorted(f for f in os.listdir(TESTDIR) if f.endswith(".cpp"))
    if pat:
        files = [f for f in files if pat in f]
    npass = 0
    nfail = 0
    covered = set()
    for fname in files:
        path = os.path.join(TESTDIR, fname)
        with open(path, "rb") as f:
            text = f.read().decode("latin-1")
        expect_err = marker(text, "COMPILE_ERROR")
        expect = block(text, "EXPECT")
        stdin_lines = block(text, "STDIN")
        exp_exit = find_marker(text, "EXIT")
        exp_exit = int(exp_exit) if exp_exit else 0

        msgs = []
        ok = True
        if use_pyb:
            rc, out = run([PY, PYBSIM, PYBFILE, path])
        else:
            rc, out = run([PY, SHIM, CC, path])
        if expect_err:
            if rc == 0 or "Compile error" not in out:
                ok = False
                msgs.append("expected a compile error, got rc=%d out=%r" % (rc, out))
            else:
                sub = find_marker(text, "COMPILE_ERROR")
                if sub and sub != "" and sub.lower() not in out.lower():
                    ok = False
                    msgs.append("compile error text mismatch: want %r in %r" % (sub, out))
        else:
            if rc != 0:
                ok = False
                msgs.append("compile failed rc=%d:\n%s" % (rc, out))
            elif "Compiled " not in out:
                ok = False
                msgs.append("no Compiled banner:\n%s" % out)
            else:
                exe = os.path.splitext(path)[0] + ".EXE"
                if not os.path.isfile(exe):
                    ok = False
                    msgs.append("no exe produced")
                else:
                    args = [PY, VM, exe, "--cover"]
                    for l in stdin_lines:
                        args += ["--stdin", l]
                    rc2, out2, err2 = run2(args)
                    cov = []
                    for l in err2.split("\n"):
                        if l.startswith("COVER "):
                            cov = [int(x) for x in l[6:].split()]
                    body = out2.split("\n")
                    if body and body[-1] == "":
                        body.pop()
                    for c in cov:
                        covered.add(c)
                    if body != expect:
                        ok = False
                        msgs.append("output mismatch\n  want: %r\n  got : %r" % (expect, body))
                    if rc2 != exp_exit:
                        ok = False
                        msgs.append("exit code %d != %d" % (rc2, exp_exit))
                if compare:
                    # the bytecode compiler must produce a byte identical exe
                    with open(exe, "rb") as fh:
                        e1 = fh.read()
                    rc3, out3 = run([PY, SHIM, CC, path])
                    with open(exe, "rb") as fh:
                        e2 = fh.read()
                    if rc3 != 0:
                        ok = False
                        msgs.append("shim compile failed: %s" % out3)
                    elif e1 != e2:
                        ok = False
                        msgs.append("exe mismatch: bytecode %d bytes vs source "
                                    "%d bytes" % (len(e1), len(e2)))
                        n = min(len(e1), len(e2))
                        for k in range(n):
                            if e1[k] != e2[k]:
                                msgs.append("first diff at byte %d: %r vs %r"
                                            % (k, e1[k:k + 8], e2[k:k + 8]))
                                break
                # optional MINIEXE1 header checks against parse_exe_decl semantics
                want_mv = find_marker(text, "EXEMINVER")
                want_mem = find_marker(text, "EXEMEM")
                if (want_mv or want_mem) and os.path.isfile(exe):
                    with open(exe, "rb") as fh:
                        head = fh.read(512)
                    board = head.split(b"DATA\n")[0].decode("latin-1")
                    mv = 1.0
                    mem = 60
                    import re as _re
                    m = _re.search(r"minver:([0-9.]+)", board)
                    if m:
                        mv = float(m.group(1))
                    m = _re.search(r"mem:([0-9]+)KB", board)
                    if m:
                        mem = int(m.group(1))
                    if want_mv and abs(mv - float(want_mv)) > 1e-6:
                        ok = False
                        msgs.append("minver %r != %r (header %r)" % (mv, want_mv, board))
                    if want_mem and mem != int(want_mem):
                        ok = False
                        msgs.append("mem %r != %r (header %r)" % (mem, want_mem, board))
        if ok:
            npass += 1
            print("PASS %s" % fname)
        else:
            nfail += 1
            print("FAIL %s" % fname)
            for m in msgs:
                print("     " + m.replace("\n", "\n     "))
    missing = [ALL_OPS[x - 1] for x in range(1, NOPCODES + 1) if x not in covered]
    print("")
    print("tests: %d passed, %d failed, %d total" % (npass, nfail, npass + nfail))
    print("opcode coverage: %d/%d executed" % (len(covered), NOPCODES))
    print("compiler mode: %s" % ("MINIPYB1 bytecode (%s)" % os.path.basename(PYBFILE)
                                 if use_pyb else "MiniPython source"))
    if missing and not pat:
        print("NOT EXECUTED: " + " ".join(missing))
    return 1 if nfail else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
