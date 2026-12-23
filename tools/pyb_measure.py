#!/usr/bin/env python3
"""pyb_measure.py - aggregate MINIPYB1 execution stats over the cc_mini test suite.

    python pyb_measure.py            # all tools/cctests/*.cpp
    python pyb_measure.py t22        # filter by substring

Prints per test and the worst case: instruction count, max value stack, max call
depth, peak soft memory charge (bytes), and the bytecode size of the compiler.
"""

import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PY = sys.executable
PYB = os.path.join(HERE, "cc_mini.pyb")
SIM = os.path.join(HERE, "pyb_sim.py")
TESTDIR = os.path.join(HERE, "cctests")


def main(argv):
    pat = argv[1] if len(argv) > 1 else ""
    files = sorted(f for f in os.listdir(TESTDIR) if f.endswith(".cpp"))
    if pat:
        files = [f for f in files if pat in f]
    if not os.path.isfile(PYB):
        subprocess.run([PY, os.path.join(HERE, "pycomp.py"),
                        os.path.join(HERE, "cc_mini.py"), "-o", PYB], cwd=HERE)
    worst = {"instrs": 0, "stack": 0, "depth": 0, "charge": 0}
    total_instrs = 0
    nrun = 0
    for f in files:
        path = os.path.join(TESTDIR, f)
        r = subprocess.run([PY, SIM, PYB, path, "--stats"],
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                           cwd=HERE)
        st = {}
        for line in r.stderr.decode("latin-1").split("\n"):
            if line.startswith("PYB_STATS "):
                for kv in line[10:].split():
                    k, v = kv.split("=")
                    st[k] = int(v)
        if not st:
            print("%-28s (no stats)" % f)
            continue
        nrun += 1
        total_instrs += st["instrs"]
        for k_src, k_dst in (("instrs", "instrs"), ("stack", "stack"),
                             ("depth", "depth"), ("charge_peak", "charge")):
            if st[k_src] > worst[k_dst]:
                worst[k_dst] = st[k_src]
        print("%-28s instrs=%-8d stack=%-3d depth=%-3d charge_peak=%d"
              % (f, st["instrs"], st["stack"], st["depth"], st["charge_peak"]))
    print("")
    print("runs=%d  bytecode=%d bytes  avg_instrs=%d" %
          (nrun, os.path.getsize(PYB), total_instrs // max(1, nrun)))
    print("worst: instrs=%d stack=%d depth=%d charge_peak=%d (limit 64 / 4096 / mem)"
          % (worst["instrs"], worst["stack"], worst["depth"], worst["charge"]))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
