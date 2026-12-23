import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pyb_sim as P

blob = open("cc_mini.pyb", "rb").read()
prog = P.Program(blob)
names = {}
for ln in open("cc_mini.pyb.map.gmap"):
    pp = ln.split()
    if len(pp) == 2 and not pp[0].startswith("f"):
        names[int(pp[0])] = pp[1]

src = sys.argv[1]
argv_list = ["cc_mini.pyb", src]
heap = []
try:
    P.run(prog, argv_list, [], False, False, None, [0], [], None, heap, names)
except P.PyError as e:
    print("ERROR", e.msg)
if heap and heap[0]:
    tot, at, own, gnm = heap[0]
    rows = []
    for k, cost in own.items():
        nm = names.get(k, "slot%d" % k) if k >= 0 else str(k)
        rows.append((cost, nm, k))
    rows.sort(reverse=True)
    print("peak=%d at instr %d" % (tot, at))
    s = 0
    for cost, nm, k in rows:
        s += cost
        print("  %-22s %7d" % (nm, cost))
