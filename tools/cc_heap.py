"""Peak C++-Value heap estimate for compiling a set of C++ sources.

    python cc_heap.py                 # devfiles/TESTS + cctests
    python cc_heap.py <file.cpp> ...  # explicit sources

Each source is compiled by the cc_mini.pyb bytecode (pyb_sim.py) with the
heap estimator enabled; the estimator models the device runtime:
  Value            = 96 B  (enum+pad, i64, double, std::string(32),
                            shared_ptr(16), r1..r3(24))
  list             = 56 B + next_pow2(len) * 96 B
  long string      = len + 9 B   (SSO is 15 B)
  globals vector   = nGlob * 96 B
  frame locals     = nLocals * 96 B per live frame
  bytecode image   = file size + 9 B (one std::string)
  string table     = 8 B per string, func table = 20 B per function
"""
import glob
import os
import subprocess
import sys

T = os.path.dirname(os.path.abspath(__file__))


def main():
    files = sys.argv[1:]
    if not files:
        files = sorted(glob.glob(os.path.join(T, 'cctests', '*.cpp')))
        dev = os.path.join(T, 'devfiles', 'TESTS')
        files += sorted(glob.glob(os.path.join(dev, '*.CPP')))
    rows = []
    for f in files:
        r = subprocess.run([sys.executable, 'pyb_sim.py', 'cc_mini.pyb', f,
                            '--heap', '--map', 'cc_mini.pyb.map'],
                           capture_output=True, cwd=T)
        peak = 0
        at = 0
        for ln in r.stderr.decode('utf-8', 'replace').split('\n'):
            if ln.startswith('PYB_HEAP'):
                pp = ln.split()
                peak = int(pp[1].split('=')[1])
                at = int(pp[5])
        so = r.stdout.decode('utf-8', 'replace').strip()
        rows.append((peak, at, os.path.basename(f), so[:48]))
    rows.sort(reverse=True)
    print('%-9s %-9s %-18s %s' % ('peak B', 'instr', 'source', 'result'))
    for (peak, at, nm, so) in rows:
        print('%-9d %-9d %-18s %s' % (peak, at, nm, so))
    if rows:
        print('worst peak: %d B (%.1f KB) in %s'
              % (rows[0][0], rows[0][0] / 1024.0, rows[0][2]))


main()
