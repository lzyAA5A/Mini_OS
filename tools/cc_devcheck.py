"""Compile devfiles in BOTH modes and compare .EXE bytes (source vs bytecode)."""
import hashlib
import io
import os
import subprocess
import sys

T = os.path.dirname(os.path.abspath(__file__))
PY = sys.executable
FILES = ['devfiles/TESTS/STD_TEST.CPP', 'devfiles/TESTS/ISA.CPP',
         'devfiles/TESTS/STD_STR2.CPP', 'devfiles/TESTS/STD_LIB2.CPP']


def run(args):
    r = subprocess.run([PY] + args, capture_output=True, cwd=T)
    return (r.returncode, r.stdout.decode('utf-8', 'replace').strip(),
            r.stderr.decode('utf-8', 'replace').strip())


def sha(path):
    if not os.path.isfile(path):
        return 'MISSING'
    return hashlib.sha256(open(path, 'rb').read()).hexdigest()[:16]


for f in FILES:
    exe = os.path.join(T, f)
    exe = os.path.splitext(exe)[0] + '.EXE'
    if os.path.isfile(exe):
        os.remove(exe)
    rc1, out1, err1 = run(['mini_shim.py', 'cc_mini.py', f])
    h1 = sha(exe)
    if os.path.isfile(exe):
        os.remove(exe)
    rc2, out2, err2 = run(['pyb_sim.py', 'cc_mini.pyb', f, '--stats'])
    h2 = sha(exe)
    print('%-28s src=%-6s pyb=%-6s same=%s' % (os.path.basename(f), h1, h2,
                                               h1 == h2))
    print('   src: %s' % out1)
    print('   pyb: %s' % out2)
    print('   pyb stats: %s' % err2.split('\n')[-1])
