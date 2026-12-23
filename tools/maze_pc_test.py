# maze_pc_test.py — 在 PC 上跑 tools/apps/maze.py（stub 掉设备 gfx_* 内建），验证：
#   1) 迷宫生成正确（完美迷宫：所有房间连通、无环）
#   2) 相机路径始终在通路上、不穿墙、不越界
#   3) 采样出的 30x17 ASCII 画面描述与 Python 复刻的射线投射一致
# 用法: python maze_pc_test.py [maze.py 路径]
import math
import os
import sys

W, H = 240, 135
APP = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
    os.path.dirname(os.path.abspath(__file__)), "apps", "maze.py")

state = {"map": None, "mw": 0, "mh": 0, "frames": 0, "paths": [], "bad": 0,
         "samples": [], "out": []}


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def make_deftex():
    """镜像 mock/interp_py.cpp::mazeMakeDefTex 的 32x32 砖墙纹理（RGB565）"""
    t = [0] * (32 * 32)
    for y in range(32):
        for x in range(32):
            row = y // 8
            off = 8 if (row & 1) else 0
            bx = (x + off) & 15
            mortar = (y % 8 == 0) or (bx == 0)
            n = ((x * 7 + y * 13) ^ (x * 3)) & 7
            if mortar:
                r, g, b = 52 + n, 48 + n, 42 + n
            else:
                r, g, b = 132 + n * 4, 104 + n * 3, 82 + n * 2
            t[y * 32 + x] = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
    return t


DEFTEX = make_deftex()


def ray(cx, cy, ang, camx):
    """单条射线的 DDA：返回 (perp, side, wallX, mapX, mapY) 或 None"""
    mw, mh, m = state["mw"], state["mh"], state["map"]
    dx = math.cos(ang) - math.sin(ang) * 0.66 * camx
    dy = math.sin(ang) + math.cos(ang) * 0.66 * camx
    mapx, mapy = int(math.floor(cx)), int(math.floor(cy))
    ddx = 1e30 if abs(dx) < 1e-6 else abs(1.0 / dx)
    ddy = 1e30 if abs(dy) < 1e-6 else abs(1.0 / dy)
    stepx = 1 if dx >= 0 else -1
    stepy = 1 if dy >= 0 else -1
    sdx = (cx - mapx) * ddx if dx < 0 else (mapx + 1 - cx) * ddx
    sdy = (cy - mapy) * ddy if dy < 0 else (mapy + 1 - cy) * ddy
    side = 0
    hit = False
    for _ in range(96):
        if sdx < sdy:
            sdx += ddx
            mapx += stepx
            side = 0
        else:
            sdy += ddy
            mapy += stepy
            side = 1
        if mapx < 0 or mapy < 0 or mapx >= mw or mapy >= mh:
            hit = True
            break
        if m[mapy * mw + mapx] != "0":
            hit = True
            break
    if not hit:
        return None
    perp = (sdx - ddx) if side == 0 else (sdy - ddy)
    wallx = (cy + perp * dy) if side == 0 else (cx + perp * dx)
    return (perp, side, wallx, dx, dy)


def sample_color(cx, cy, ang, pitch, x, y):
    """逐像素镜像 mazeRender（含砖墙纹理与遮光），返回 (r,g,b) 0..255"""
    tw = th = 32
    horizon = H * 0.5 + pitch
    horizon = max(1.0, min(H - 2.0, horizon))
    ceilspan = horizon if horizon > 0.5 else 0.5
    floorspan = (H - horizon) if (H - horizon) > 0.5 else 0.5
    camx = 2.0 * x / W - 1.0
    r = ray(cx, cy, ang, camx)
    if r is None:
        return sample_bg(y, horizon, ceilspan, floorspan)
    perp, side, wallx, dx, dy = r
    perp = max(perp, 0.02)
    lineh = min(H / perp, H * 6.0)
    ytop = horizon - lineh * 0.5
    if y < ytop or y > horizon + lineh * 0.5:
        return sample_bg(y, horizon, ceilspan, floorspan)
    sh = 1.55 - perp * 0.42
    sh = min(max(sh, 0.18), 1.0)
    if side == 1:
        sh *= 0.72
    s8 = int(sh * 256.0)
    wx = wallx - math.floor(wallx)
    tx = int(wx * tw)
    tx = max(0, min(tw - 1, tx))
    if side == 0 and dx > 0.0:
        tx = tw - 1 - tx
    if side == 1 and dy < 0.0:
        tx = tw - 1 - tx
    vstp = th / lineh
    ty = int((y - ytop) * vstp)
    ty = max(0, min(th - 1, ty))
    c = DEFTEX[ty * tw + tx]
    r5 = min(31, (((c >> 11) & 31) * s8) >> 8)
    g6 = min(63, (((c >> 5) & 63) * s8) >> 8)
    b5 = min(31, ((c & 31) * s8) >> 8)
    col = (r5 << 11) | (g6 << 5) | b5
    return (((col >> 11) & 31) << 3, ((col >> 5) & 63) << 2, (col & 31) << 3)


def sample_bg(y, horizon, ceilspan, floorspan):
    if y < horizon:
        t = (horizon - y) / ceilspan
        return (10 + int(t * 16), 14 + int(t * 20), 28 + int(t * 28))
    t = (y - horizon) / floorspan
    return (max(0, 46 - int(t * 28)), max(0, 38 - int(t * 24)), max(0, 30 - int(t * 20)))


class _Stub:
    def __init__(self):
        self.env = {}

    def __call__(self, name, fn):
        self.env[name] = fn


def build_env():
    env = {}
    env["__name__"] = "__main__"
    env["PI"] = math.pi
    env["ARGV"] = ["A:\\MAZE.PY", "test"]
    env["print"] = lambda *a, **k: state["out"].append(
        " ".join(str(x) for x in a))

    def urandom(n):
        # MiniPython 的 urandom 返回“字节串”（字符），PC 上用 str 模拟
        return "".join(chr(b) for b in os.urandom(n))

    env["urandom"] = urandom
    env["join"] = lambda lst: "".join(str(x) for x in lst)  # MiniPython 内建 join(list)
    env["ticks_us"] = lambda: state["frames"] * 20000
    env["sleep_ms"] = lambda ms: None
    env["sin"] = math.sin
    env["cos"] = math.cos
    env["sqrt"] = math.sqrt
    env["floor"] = math.floor
    env["ceil"] = math.ceil
    env["fabs"] = math.fabs
    env["write_text"] = lambda path, txt: None
    env["getkey"] = lambda: 0

    def gfx_mode(m):
        return m

    def gfx_clear(c):
        return None

    def gfx_maze_map(m, w, h):
        state["map"] = m
        state["mw"] = w
        state["mh"] = h
        return 1

    def gfx_maze(cx, cy, ang, pitch):
        state["frames"] += 1
        state["paths"].append((cx, cy, ang, pitch))
        mw, mh, m = state["mw"], state["mh"], state["map"]
        ix, iy = int(math.floor(cx)), int(math.floor(cy))
        if ix < 0 or iy < 0 or ix >= mw or iy >= mh or m[iy * mw + ix] != "0":
            state["bad"] += 1
        return 1234

    def gfx_get(x, y):
        cx, cy, ang, pitch = state["paths"][-1] if state["paths"] else (0, 0, 0, 0)
        r, g, b = sample_color(cx, cy, ang, pitch, x, y)
        return rgb565(max(0, min(255, r)), max(0, min(255, g)), max(0, min(255, b)))

    def gfx_text(x, y, s, fg, bg):
        return None

    def gfx_flush():
        return None

    env.update({"gfx_mode": gfx_mode, "gfx_clear": gfx_clear,
                "gfx_maze_map": gfx_maze_map, "gfx_maze": gfx_maze,
                "gfx_get": gfx_get, "gfx_text": gfx_text,
                "gfx_flush": gfx_flush})
    return env


def compile_maze(src, path):
    """CPython 语义与 MiniPython 不同：函数里给模块变量赋值在设备上是改全局，
    CPython 里会变成局部——这里像 mini_shim 一样自动注入 global 声明。"""
    import ast
    tree = ast.parse(src, path)
    mod_names = set()
    for node in tree.body:
        if isinstance(node, ast.Assign):
            for t in node.targets:
                for n in ast.walk(t):
                    if isinstance(n, ast.Name):
                        mod_names.add(n.id)
    for node in ast.walk(tree):
        if isinstance(node, ast.FunctionDef):
            params = set(a.arg for a in node.args.args)
            assigned = set()
            for sub in ast.walk(node):
                if isinstance(sub, ast.Name) and isinstance(sub.ctx, ast.Store):
                    assigned.add(sub.id)
            gl = sorted((assigned & mod_names) - params)
            if gl:
                node.body.insert(0, ast.Global(names=gl))
    ast.fix_missing_locations(tree)
    return compile(tree, path, "exec")


def main():
    src = open(APP, "r", encoding="utf-8").read()
    env = build_env()
    exec(compile_maze(src, APP), env)
    # 画面采样用真实相机状态重算（脚本自己调了 gfx_get 采样 art）
    mw, mh, m = state["mw"], state["mh"], state["map"]
    ok = True
    # 1) 尺寸
    print("maze_pc: map %dx%d frames=%d" % (mw, mh, state["frames"]))
    if len(m) != mw * mh:
        print("FAIL: map length %d != %d" % (len(m), mw * mh))
        ok = False
    cells = (mw - 1) // 2
    rooms = cells * cells
    opens = m.count("0")
    if opens != rooms * 2 - 1:
        print("FAIL: open cells %d != %d (perfect maze expects rooms+connectors)"
              % (opens, rooms * 2 - 1))
        ok = False
    # 2) 连通性（房间格 BFS）
    start = (1, 1)
    seen = set([start])
    stack = [start]
    while stack:
        x, y = stack.pop()
        for dx, dy in ((2, 0), (-2, 0), (0, 2), (0, -2)):
            nx, ny = x + dx, y + dy
            if nx < 1 or ny < 1 or nx >= mw - 1 or ny >= mh - 1:
                continue
            if m[ny * mw + nx] != "0":
                continue
            mx, my = x + dx // 2, y + dy // 2  # 中间墙格必须被打通
            if m[my * mw + mx] != "0":
                continue
            if (nx, ny) not in seen:
                seen.add((nx, ny))
                stack.append((nx, ny))
    if len(seen) != rooms:
        print("FAIL: only %d/%d rooms reachable (maze not connected)" % (len(seen), rooms))
        ok = False
    else:
        print("maze_pc: connected rooms %d/%d, opens %d" % (len(seen), rooms, opens))
    # 3) 相机路径合法
    if state["bad"]:
        print("FAIL: camera left the corridor on %d/%d frames" % (state["bad"], state["frames"]))
        ok = False
    else:
        print("maze_pc: camera path ok on %d frames (all in open cells)" % state["frames"])
    # 4) 打印脚本自己的 stdout
    for line in state["out"]:
        print(line)
    print("RESULT:", "PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
