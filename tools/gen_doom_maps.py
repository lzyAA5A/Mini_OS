"""生成 DOOM 的 3 张关卡地图 + 出生点/敌人/道具表，写回 tools/apps/doom.py 的标记区。

用法: python gen_doom_maps.py [doom.py 路径]
  默认目标 tools/apps/doom.py
地图 32x32 字符：'#' 墙，'.' 地板。校验：出生点/敌人/道具都在地板且从出生点 BFS 可达。
"""
import random
import sys

MW = 32
MH = 32
WALL = 1
FLOOR = 0


def new_grid():
    g = [[WALL] * MW for _ in range(MH)]
    return g


def carve(g, x, y):
    if 0 < x < MW - 1 and 0 < y < MH - 1:
        g[y][x] = FLOOR


def carve_rect(g, x0, y0, w, h):
    for y in range(y0, y0 + h):
        for x in range(x0, x0 + w):
            carve(g, x, y)


def carve_corridor(g, x0, y0, x1, y1):
    x, y = x0, y0
    while x != x1:
        carve(g, x, y)
        x += 1 if x1 > x else -1
    while y != y1:
        carve(g, x, y)
        y += 1 if y1 > y else -1
    carve(g, x, y)


def map1():
    """COOLING TUNNELS: 房间 + 走廊"""
    g = new_grid()
    rooms = [
        (2, 2, 6, 5), (11, 2, 7, 4), (21, 2, 8, 6),
        (3, 10, 7, 5), (13, 9, 7, 6), (23, 10, 6, 7),
        (4, 19, 8, 5), (15, 19, 8, 6), (25, 21, 5, 6),
        (9, 27, 12, 3),
    ]
    for r in rooms:
        carve_rect(g, *r)
    c = [(r[0] + r[2] // 2, r[1] + r[3] // 2) for r in rooms]
    links = [(0, 1), (1, 2), (0, 3), (3, 4), (4, 5), (2, 5),
             (3, 6), (6, 7), (7, 8), (5, 8), (6, 9), (7, 9), (1, 4)]
    for a, b in links:
        carve_corridor(g, c[a][0], c[a][1], c[b][0], c[b][1])
    return g


def map2():
    """DATA VAULT: 15x15 单元迷宫（回溯法）+ 两个小房间"""
    g = new_grid()
    CW = 15
    CH = 15
    vis = [[0] * CH for _ in range(CW)]
    rnd = random.Random(20240917)
    # 单元 (cx,cy) 的格坐标 = (2*cx+1, 2*cy+1)
    stack = [(0, 0)]
    vis[0][0] = 1
    carve(g, 1, 1)
    while stack:
        cx, cy = stack[-1]
        nb = []
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            nx, ny = cx + dx, cy + dy
            if 0 <= nx < CW and 0 <= ny < CH and vis[nx][ny] == 0:
                nb.append((nx, ny, dx, dy))
        if not nb:
            stack.pop()
            continue
        nx, ny, dx, dy = nb[rnd.randrange(len(nb))]
        vis[nx][ny] = 1
        carve(g, 2 * cx + 1 + dx, 2 * cy + 1 + dy)
        carve(g, 2 * nx + 1, 2 * ny + 1)
        stack.append((nx, ny))
    # 挖两个房间（3x3）让视野开一点
    for rx, ry in ((5, 5), (23, 19)):
        carve_rect(g, rx, ry, 5, 4)
    return g


def map3():
    """CORE CHAMBER: 大厅 + 柱阵 + 中央核心"""
    g = new_grid()
    carve_rect(g, 1, 1, 30, 30)
    for px in (5, 13, 21):
        for py in (5, 13, 21):
            if px == 13 and py == 13:
                continue
            for y in range(py, py + 3):
                for x in range(px, px + 3):
                    g[y][x] = WALL
    # 中央核心：5x5 墙块，四边各开一个 1 格门
    for y in range(13, 18):
        for x in range(13, 18):
            g[y][x] = WALL
    for d in (13, 14, 15, 16, 17):
        g[13][d] = FLOOR if d == 15 else g[13][d]
        g[17][d] = FLOOR if d == 15 else g[17][d]
    g[13][15] = WALL
    g[17][15] = WALL
    g[15][13] = WALL
    g[15][17] = WALL
    g[14][13] = WALL
    g[16][13] = WALL
    g[14][17] = WALL
    g[16][17] = WALL
    g[15][13] = FLOOR
    g[15][17] = FLOOR
    g[13][15] = FLOOR
    g[17][15] = FLOOR
    return g


def bfs(g, sx, sy):
    dist = [[-1] * MW for _ in range(MH)]
    dist[sy][sx] = 0
    q = [(sx, sy)]
    while q:
        x, y = q.pop(0)
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            nx, ny = x + dx, y + dy
            if 0 <= nx < MW and 0 <= ny < MH and g[ny][nx] == FLOOR and dist[ny][nx] < 0:
                dist[ny][nx] = dist[y][x] + 1
                q.append((nx, ny))
    return dist


def pick_cells(g, dist, n, dmin, dmax, rnd, taken):
    cand = []
    for y in range(1, MH - 1):
        for x in range(1, MW - 1):
            if g[y][x] == FLOOR and dmin <= dist[y][x] <= dmax:
                cand.append((x, y))
    out = []
    tries = 0
    while len(out) < n and cand and tries < 4000:
        tries += 1
        i = rnd.randrange(len(cand))
        x, y = cand[i]
        ok = True
        for tx, ty in taken:
            if abs(tx - x) + abs(ty - y) < 3:
                ok = False
                break
        if not ok:
            continue
        taken.append((x, y))
        out.append((x + 0.5, y + 0.5))
        cand.pop(i)
    return out


def face_angle(g, sx, sy):
    for a, (dx, dy) in ((0.0, (1, 0)), (1.5707963, (0, 1)),
                        (3.1415927, (-1, 0)), (4.7123890, (0, -1))):
        x, y = sx, sy
        ok = 0
        for _ in range(3):
            x += dx
            y += dy
            if 0 <= x < MW and 0 <= y < MH and g[y][x] == FLOOR:
                ok += 1
        if ok == 3:
            return a
    return 0.0


SPEC = [
    # (map fn, seed, 出生格, 敌人类型表, 道具类型表, 名字)
    (map1, 11, (5, 4), [0, 0, 1, 0, 1, 0], [0, 0, 0, 1], "COOLING TUNNELS"),
    (map2, 22, (1, 1), [0, 0, 1, 1, 0, 1, 0, 1], [0, 0, 1], "DATA VAULT"),
    (map3, 33, (2, 2), [0, 1, 1, 1, 0, 1, 0, 1], [0, 0, 1, 1], "CORE CHAMBER"),
]


def build():
    out = []
    stats = []
    for li, (fn, seed, spawn, etypes, itypes, name) in enumerate(SPEC):
        g = fn()
        sx, sy = spawn
        assert g[sy][sx] == FLOOR, "spawn %s not floor" % (spawn,)
        dist = bfs(g, sx, sy)
        rnd = random.Random(seed)
        taken = [(sx, sy)]
        enemies = pick_cells(g, dist, len(etypes), 6, 60, rnd, taken)
        items = pick_cells(g, dist, len(itypes), 4, 60, rnd, taken)
        assert len(enemies) == len(etypes), "enemy placement failed L%d" % (li + 1)
        assert len(items) == len(itypes), "item placement failed L%d" % (li + 1)
        ang = face_angle(g, sx, sy)
        reach = sum(1 for y in range(MH) for x in range(MW) if dist[y][x] >= 0)
        floors = sum(1 for y in range(MH) for x in range(MW) if g[y][x] == FLOOR)
        assert reach == floors, "L%d unreachable cells %d/%d" % (li + 1, floors - reach, floors)
        rows = ["".join("#" if g[y][x] == WALL else "." for x in range(MW)) for y in range(MH)]
        name_var = "M%d" % (li + 1)
        out.append("%s = []" % name_var)
        for r in rows:
            out.append('%s.append("%s")' % (name_var, r))
        out.append("")
        et = []
        for (ex, ey), t in zip(enemies, etypes):
            et += ["%.1f" % ex, "%.1f" % ey, str(t)]
        it = []
        for (ix, iy), t in zip(items, itypes):
            it += ["%.1f" % ix, "%.1f" % iy, str(t)]
        out.append("E%d = [%s]" % (li + 1, ", ".join(et)))
        out.append("I%d = [%s]" % (li + 1, ", ".join(it)))
        out.append("")
        stats.append((name, li + 1, floors, reach, len(enemies), len(items), spawn, ang))
    out.append("MAPS = [join(M1), join(M2), join(M3)]")
    out.append("LEVEL_NAMES = [\"%s\", \"%s\", \"%s\"]" % tuple(s[0] for s in stats))
    out.append("SPX = [%s]" % ", ".join("%.1f" % (s[6][0] + 0.5) for s in stats))
    out.append("SPY = [%s]" % ", ".join("%.1f" % (s[6][1] + 0.5) for s in stats))
    out.append("SPA = [%s]" % ", ".join("%.4f" % s[7] for s in stats))
    return "\n".join(out), stats


def main():
    target = sys.argv[1] if len(sys.argv) > 1 else r"F:\1231\Mini_OS\tools\apps\doom.py"
    block, stats = build()
    for s in stats:
        print("L%d %-16s floor=%d reach=%d enemies=%d items=%d spawn=%s ang=%.2f"
              % (s[1], s[0], s[2], s[3], s[4], s[5], s[6], s[7]))
    with open(target, "r", encoding="utf-8") as f:
        src = f.read()
    b = "# === MAPS BEGIN"
    e = "# === MAPS END"
    i = src.find(b)
    j = src.find(e)
    if i < 0 or j < 0 or j < i:
        print("marker not found in", target)
        return 1
    new = src[:i] + b + "\n" + block + "\n" + src[j:]
    with open(target, "w", encoding="utf-8", newline="\n") as f:
        f.write(new)
    print("written maps into", target, "(%d chars block)" % len(block))
    return 0


if __name__ == "__main__":
    sys.exit(main())
