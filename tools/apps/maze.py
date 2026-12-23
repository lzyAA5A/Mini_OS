# maze.py — 3D 迷宫屏保（类似 Windows "3D Maze" 屏保，Mini_OS）
# 运行: MAZE  （或 RUN A:\MAZE.PY / PY A:\MAZE.PY；编译版 A:\MAZE.PY 为 MINIPYB1 字节码）
# 画面: 图形模式 240x135，砖墙纹理 + 透视走廊 + 天花板/地板渐变，相机自动在迷宫里漫游
# 按键: 任意键退出；`MAZE test` 自动跑 60 帧并把画面采样成 30x17 ASCII 画 + 打印性能统计
# 依赖: 解释器内建 gfx_*（gfx_mode/gfx_clear/gfx_maze_map/gfx_maze/gfx_text/gfx_flush/gfx_get）
# 不使用 WiFi / 蓝牙（不调用 WIFI 命令，射频保持关闭）
PI = 3.141592653589793
TWO_PI = 6.283185307179586

# ---- 随机数（自写 LCG，字节码 VM 不支持 import）----
_seed = 20240917


def rnd(m):
    _seed = (_seed * 1103515245 + 12345) % 2147483648
    return (_seed // 65536) % m


def seed_rand():
    u = urandom(4)
    v = ord(u[0]) * 16777216 + ord(u[1]) * 65536 + ord(u[2]) * 256 + ord(u[3])
    return v % 2147483648


# ---- 迷宫生成：递归回溯，网格 2*cells+1（奇数格=房间，偶数格=墙）----
# 房间自身的格子用来标记“已访问”（0=已访问，1=未访问），省掉一张 visited 表
def build_maze(cells):
    gw = cells * 2 + 1
    n = cells * cells
    wall = []
    i = 0
    while i < gw * gw:
        wall.append(1)
        i += 1
    stack = []
    i = 0
    while i < n:
        stack.append(0)
        i += 1
    wall[gw + 1] = 0
    sp = 0
    cur = 0
    while 1:
        ci = cur % cells
        cj = cur // cells
        gx = ci * 2 + 1
        gy = cj * 2 + 1
        cand = []
        if ci + 1 < cells:
            if wall[gy * gw + gx + 2] == 1:
                cand.append(0)
        if ci >= 1:
            if wall[gy * gw + gx - 2] == 1:
                cand.append(1)
        if cj + 1 < cells:
            if wall[(gy + 2) * gw + gx] == 1:
                cand.append(2)
        if cj >= 1:
            if wall[(gy - 2) * gw + gx] == 1:
                cand.append(3)
        if len(cand) == 0:
            if sp == 0:
                break
            sp = sp - 1
            cur = stack[sp]
            continue
        d = cand[rnd(len(cand))]
        nxt = cur
        if d == 0:
            wall[gy * gw + gx + 1] = 0
            wall[gy * gw + gx + 2] = 0
            nxt = cur + 1
        elif d == 1:
            wall[gy * gw + gx - 1] = 0
            wall[gy * gw + gx - 2] = 0
            nxt = cur - 1
        elif d == 2:
            wall[(gy + 1) * gw + gx] = 0
            wall[(gy + 2) * gw + gx] = 0
            nxt = cur + cells
        else:
            wall[(gy - 1) * gw + gx] = 0
            wall[(gy - 2) * gw + gx] = 0
            nxt = cur - cells
        stack[sp] = cur
        sp = sp + 1
        cur = nxt
    rows = []
    j = 0
    while j < gw:
        row = []
        i = 0
        while i < gw:
            if wall[j * gw + i] == 1:
                row.append("1")
            else:
                row.append("0")
            i += 1
        rows.append(join(row))
        j += 1
    return [join(rows), gw]


def rev_dir(d):
    if d == 0:
        return 1
    if d == 1:
        return 0
    if d == 2:
        return 3
    return 2


def dir_angle(d):
    if d == 0:
        return 0.0
    if d == 1:
        return PI
    if d == 2:
        return PI * 0.5
    return -PI * 0.5


# 当前格 (ci,cj) 里挑下一个方向：优先直行，否则随机转弯，死角回头
def pick_dir(maze, gw, cells, ci, cj, in_d):
    cand = []
    if ci + 1 < cells:
        if maze[(cj * 2 + 1) * gw + ci * 2 + 2] == "0":
            cand.append(0)
    if ci >= 1:
        if maze[(cj * 2 + 1) * gw + ci * 2] == "0":
            cand.append(1)
    if cj + 1 < cells:
        if maze[(cj * 2 + 2) * gw + ci * 2 + 1] == "0":
            cand.append(2)
    if cj >= 1:
        if maze[(cj * 2) * gw + ci * 2 + 1] == "0":
            cand.append(3)
    n = len(cand)
    if n == 0:
        return -1
    rev = -1
    if in_d >= 0:
        rev = rev_dir(in_d)
    cand2 = []
    i = 0
    while i < n:
        if cand[i] != rev:
            cand2.append(cand[i])
        i += 1
    if len(cand2) == 0:
        return rev
    if in_d >= 0:
        k = 0
        while k < len(cand2):
            if cand2[k] == in_d:
                if rnd(4) != 0:
                    return in_d
                break
            k += 1
    return cand2[rnd(len(cand2))]


def sample_art():
    art = []
    r = 0
    while r < 17:
        line = ""
        c = 0
        while c < 30:
            col = gfx_get(c * 8 + 4, r * 8 + 4)
            rr = col // 2048
            rem = col - rr * 2048
            gg = rem // 32
            bb = rem - gg * 32
            if rr + gg + bb == 0:
                ch = " "
            elif bb > rr:
                ch = "."
            elif rr >= 5:
                ch = "#"
            else:
                ch = ","
            line = line + ch
            c += 1
        art.append(line)
        r += 1
    return art


def run():
    cells = 10
    test = 0
    if len(ARGV) > 1:
        if ARGV[1] == "test":
            test = 1
    if test == 1:
        _seed = 20240917   # test 模式用固定种子，PC 参考实现可逐字符对比 ASCII 画
    else:
        _seed = seed_rand()
    t_b0 = ticks_us()
    mz = build_maze(cells)
    maze = mz[0]
    gw = mz[1]
    gfx_mode(1)
    gfx_clear(0)
    gfx_maze_map(maze, gw, gw)
    t_b1 = ticks_us()
    # 相机：格 (0,0) 中心起步，沿格中心连线滑动
    ci = 0
    cj = 0
    px0 = 1.5
    py0 = 1.5
    d = pick_dir(maze, gw, cells, ci, cj, -1)
    in_d = d
    ci2 = ci
    cj2 = cj
    if d == 0:
        ci2 = ci + 1
    elif d == 1:
        ci2 = ci - 1
    elif d == 2:
        cj2 = cj + 1
    else:
        cj2 = cj - 1
    px1 = ci2 * 2 + 1.5
    py1 = cj2 * 2 + 1.5
    ang = dir_angle(d)
    heading = ang
    u = 0.0
    phase = 0.0
    t0 = ticks_us()
    t_win = t0
    fps = 0
    f_win = 0
    frames = 0
    limit = 60
    if test == 0:
        limit = 1000000000
    sum_r = 0
    sum_f = 0
    npx = 0
    while frames < limit:
        t1 = ticks_us()
        dt = (t1 - t0) / 1000000.0
        t0 = t1
        if dt > 0.06:
            dt = 0.06
        if dt < 0.001:
            dt = 0.001
        # 视角平滑追上行进方向
        delta = heading - ang
        while delta > PI:
            delta = delta - TWO_PI
        while delta < -PI:
            delta = delta + TWO_PI
        step = 2.6 * dt
        if delta > step:
            ang = ang + step
        elif delta < -step:
            ang = ang - step
        else:
            ang = heading
        # 前进（0.75 格/秒 —— 屏保节奏，太快点亮细节会糊成一片）
        u = u + 0.75 * dt
        while u >= 1.0:
            u = u - 1.0
            ci = ci2
            cj = cj2
            px0 = px1
            py0 = py1
            nd = pick_dir(maze, gw, cells, ci, cj, in_d)
            if nd < 0:
                nd = in_d
            in_d = nd
            ci2 = ci
            cj2 = cj
            if nd == 0:
                ci2 = ci + 1
            elif nd == 1:
                ci2 = ci - 1
            elif nd == 2:
                cj2 = cj + 1
            else:
                cj2 = cj - 1
            px1 = ci2 * 2 + 1.5
            py1 = cj2 * 2 + 1.5
            heading = dir_angle(nd)
        px = px0 + (px1 - px0) * u
        py = py0 + (py1 - py0) * u
        # 不做上下浮动：地平线一移动，天花板/地板那一整行颜色会在两种色之间来回切，
        # 看起来就是整屏在闪。固定地平线后画面稳定。
        pitch = 0.0
        r0 = ticks_us()
        npx = gfx_maze(px, py, ang, pitch)
        r1 = ticks_us()
        if test == 0:
            gfx_text(3, 3, "3D MAZE", 65535, 0)
            gfx_text(74, 3, str(fps) + " fps", 2016, 0)
            gfx_text(3, 123, "any key to exit", 33808, 0)
        gfx_flush()
        r2 = ticks_us()
        frames += 1
        f_win += 1
        sum_r += r1 - r0
        sum_f += r2 - r1
        if r2 - t_win >= 500000:
            fps = f_win * 1000000 // (r2 - t_win)
            f_win = 0
            t_win = r2
        if test == 0:
            k = getkey()
            if k != 0:
                break
        sleep_ms(1)
    art = []
    if test == 1:
        # 采样前回到起点朝向来一帧：60 帧跑完后相机常正好停在墙前（整屏 '#'，看不出结构）
        gfx_maze(px0, py0, dir_angle(in_d), 0.0)
        art = sample_art()
    gfx_mode(0)
    gfx_clear(0)
    write_text("A:\\dev\\console", "\n")
    print("maze map", gw, "cells", cells, "build_us", t_b1 - t_b0)
    print("maze frames", frames, "px", npx)
    if frames > 0:
        print("maze render_us", sum_r // frames, "flush_us", sum_f // frames,
              "frame_us", (sum_r + sum_f) // frames)
        print("maze fps", (frames * 1000000) // (sum_r + sum_f))
    i = 0
    while i < len(art):
        print(art[i])
        i += 1
    return 0


run()
