#!/usr/bin/env python3
"""doom.py 三张关卡校验：行宽 32、出生点/敌人/道具在地板且从出生点 BFS 可达、敌人类型合法。"""
import re
import sys
from collections import deque

SRC = sys.argv[1] if len(sys.argv) > 1 else "apps/doom.py"
src = open(SRC, encoding="utf-8").read()
W = H = 32


def grab_rows(var):
    return re.findall(r"^%s\.append\(\"([^\"]+)\"\)" % var, src, re.M)


def grab_nums(name):
    m = re.search(r"^%s = \[([^\]]*)\]" % name, src, re.M)
    if not m:
        return []
    return [float(v) for v in m.group(1).split(",") if v.strip()]


def cell(mp, x, y):
    if x < 0 or y < 0 or x >= W or y >= H:
        return "#"
    return mp[y * W + x]


def stand_ok(mp, x, y, r=0.24):
    for dx in (-r, r):
        for dy in (-r, r):
            if cell(mp, int(x + dx), int(y + dy)) != ".":
                return False
    return True


def bfs(mp, sx, sy):
    seen = {(sx, sy)}
    q = deque([(sx, sy)])
    while q:
        x, y = q.popleft()
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            nx, ny = x + dx, y + dy
            if 0 <= nx < W and 0 <= ny < H and (nx, ny) not in seen and cell(mp, nx, ny) == ".":
                seen.add((nx, ny))
                q.append((nx, ny))
    return seen


spx = grab_nums("SPX")
spy = grab_nums("SPY")
spa = grab_nums("SPA")
bad = 0
for li in range(3):
    rows = grab_rows("M%d" % (li + 1))
    widths = sorted(set(len(r) for r in rows))
    mp = "".join(rows)
    floors = mp.count(".")
    sx = int(spx[li])
    sy = int(spy[li])
    seen = bfs(mp, sx, sy)
    ok_rows = (len(rows) == H and widths == [W])
    print("L%d rows=%d widths=%s floors=%d reach=%d spawn=(%.1f,%.1f) ang=%.2f spawn_ok=%s"
          % (li + 1, len(rows), widths, floors, len(seen), spx[li], spy[li], spa[li],
             cell(mp, sx, sy) == "." and stand_ok(mp, spx[li], spy[li])))
    if not ok_rows:
        bad += 1
    if len(seen) != floors:
        bad += 1
    ents = grab_nums("E%d" % (li + 1))
    items = grab_nums("I%d" % (li + 1))
    ne = len(ents) // 3
    ni = len(items) // 3
    bad_e = 0
    for i in range(ne):
        x, y, t = ents[i * 3], ents[i * 3 + 1], ents[i * 3 + 2]
        c = cell(mp, int(x), int(y))
        reach = (int(x), int(y)) in seen
        if c != "." or not reach or t not in (0, 1) or not stand_ok(mp, x, y):
            bad_e += 1
            print("  BAD enemy %d (%.1f,%.1f) t=%d cell=%s reach=%s" % (i, x, y, t, c, reach))
    bad_i = 0
    for i in range(ni):
        x, y, t = items[i * 3], items[i * 3 + 1], items[i * 3 + 2]
        c = cell(mp, int(x), int(y))
        reach = (int(x), int(y)) in seen
        if c != "." or not reach or t not in (0, 1):
            bad_i += 1
            print("  BAD item %d (%.1f,%.1f) t=%d cell=%s reach=%s" % (i, x, y, t, c, reach))
    nr = sum(1 for i in range(ne) if ents[i * 3 + 2] == 1)
    print("   enemies=%d (ranged=%d melee=%d) items=%d  bad_e=%d bad_i=%d"
          % (ne, nr, ne - nr, ni, bad_e, bad_i))
    if ne > 8 or ni > 6:
        print("   LIMIT VIOLATION ne=%d ni=%d" % (ne, ni))
        bad += 1
    bad += bad_e + bad_i
print("BAD=%d" % bad)
sys.exit(1 if bad else 0)
