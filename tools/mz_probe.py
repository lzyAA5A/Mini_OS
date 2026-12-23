# mz_probe.py — 用 maze_pc_test 的环境跑 maze.py test 模式，打印地图与第 60 帧相机状态/各列 perp
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import maze_pc_test as H

src = open(H.APP, "r", encoding="utf-8").read()
env = H.build_env()
exec(H.compile_maze(src, H.APP), env)

state = H.state
mw, mh, m = state["mw"], state["mh"], state["map"]
print("frames", state["frames"])
cx, cy, ang, pitch = state["paths"][-1]
print("cam %.3f %.3f ang %.3f pitch %.3f" % (cx, cy, ang, pitch))
for y in range(mh):
    print("map %2d %s" % (y, m[y * mw:(y + 1) * mw]))
# 逐列 perp
perps = []
for x in range(H.W):
    camx = 2.0 * x / H.W - 1.0
    r = H.ray(cx, cy, ang, camx)
    perps.append(None if r is None else r[0])
finite = [p for p in perps if p is not None]
print("perp min %.3f max %.3f" % (min(finite), max(finite)))
lineh = [min(H.H / max(p, 0.02), H.H * 6.0) for p in finite]
print("lineH min %.1f max %.1f  (H=%d)" % (min(lineh), max(lineh), H.H))
rows = 0
for y in range(H.H):
    print("row %3d perp@center %s" % (y, "%.3f" % perps[H.W // 2]))
    if y >= 2:
        break
# 相机落在哪几帧接近墙
for i, (px, py, a, p) in enumerate(state["paths"]):
    if i in (0, 20, 40, 59):
        print("f%02d cam %.2f %.2f ang %.2f" % (i, px, py, a))
