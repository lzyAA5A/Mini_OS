"""Build tools/apps/earth.py from worldmap.txt (72x36 ASCII map).

Usage: python gen_earth.py [worldmap.txt] [out earth.py]
Embeds the map rows as MAPROWS string list and a deterministic star field STARS
(flat list x,y,color triples, RGB565 blue-dominant so the ASCII sampling shows
them as ocean '.').
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def rgb565(r, g, b):
    return ((r * 31 // 255) * 2048) + ((g * 63 // 255) * 32) + (b * 31 // 255)


def gen_stars():
    # deterministic LCG
    s = 12345
    stars = []
    n = 0
    while n < 26:
        s = (s * 1103515245 + 12345) % 2147483648
        x = s % 240
        s = (s * 1103515245 + 12345) % 2147483648
        y = s % 135
        s = (s * 1103515245 + 12345) % 2147483648
        if s % 3 == 0:
            c = rgb565(60, 110, 255)
        else:
            c = rgb565(40, 90, 200)
        stars.append(x)
        stars.append(y)
        stars.append(c)
        n += 1
    return stars


TEMPLATE = '''# earth.py — 图形模式旋转地球 + 帧率/性能测试（Mini_OS）
# 运行: EARTH            （或 RUN A:\\EARTH.PY / PY A:\\EARTH.PY）
# 按键: Q 或 ESC 退出；`EARTH test` 自动跑 80 帧后把画面采样成 30x17 ASCII 画并打印性能统计
# 依赖: 解释器内建 gfx_*（gfx_mode/gfx_clear/gfx_pixel/gfx_sphere/gfx_tex/gfx_text/gfx_flush/gfx_get）
MAPROWS = []
{maprows}
MAP = join(MAPROWS)
STARS = [{stars}]


def rgb(r, g, b):
    return ((r * 31 // 255) * 2048) + ((g * 63 // 255) * 32) + ((b * 31 // 255))


def build_texture():
    ocean = rgb(12, 40, 110)
    land = rgb(45, 140, 50)
    ice = rgb(230, 240, 250)
    tw = 72
    th = 36
    rows = []
    r = 0
    while r < th:
        cells = []
        c = 0
        while c < tw:
            col = ocean
            if r <= 1 or r >= 34:
                col = ice
            elif MAP[r * tw + c] == "#":
                col = land
            cells.append(chr(col % 256) + chr(col // 256))
            c += 1
        rows.append(join(cells))
        r += 1
        sleep_ms(1)
    return join(rows)


def classify(col):
    rr = col // 2048
    rem = col - rr * 2048
    gg = rem // 32
    bb = rem - gg * 32
    if rr + gg + bb == 0:
        return " "
    if bb > gg:
        return "."
    if rr > 22 and gg > 40:
        return "*"
    return "#"


def sample_art():
    art = []
    r = 0
    while r < 17:
        line = ""
        c = 0
        while c < 30:
            line = line + classify(gfx_get(c * 8 + 4, r * 8 + 4))
            c += 1
        art.append(line)
        r += 1
    return art


def run():
    tw = 72
    th = 36
    test = 0
    if len(ARGV) > 1:
        if ARGV[1] == "test":
            test = 1
    t_b0 = ticks_us()
    tex = build_texture()
    gfx_tex(tw, th, tex)
    t_b1 = ticks_us()
    gfx_mode(1)
    gfx_clear(0)
    ang = 0.0
    frames = 0
    fps = 0
    sum_r = 0
    sum_f = 0
    t_win = ticks_us()
    f_win = 0
    npx = 0
    limit = 80
    while True:
        if test == 0:
            k = getkey()
            if k == 27 or k == 113 or k == 81:
                break
        if test == 1:
            if frames >= limit:
                break
        t0 = ticks_us()
        gfx_clear(0)
        i = 0
        while i < len(STARS):
            gfx_pixel(STARS[i], STARS[i + 1], STARS[i + 2])
            i += 3
        npx = gfx_sphere(120, 67, 56, ang)
        t1 = ticks_us()
        gfx_text(3, 3, "FPS " + str(fps), 65535, 0)
        gfx_text(3, 123, "EARTH  Q:quit", 33808, 0)
        gfx_flush()
        t2 = ticks_us()
        ang += 0.075
        if ang > 6.28318:
            ang -= 6.28318
        frames += 1
        f_win += 1
        sum_r += t1 - t0
        sum_f += t2 - t1
        if t2 - t_win >= 500000:
            fps = f_win * 1000000 // (t2 - t_win)
            f_win = 0
            t_win = t2
        sleep_ms(1)
    art = []
    if test == 1:
        art = sample_art()
    gfx_mode(0)
    gfx_clear(0)
    write_text("A:\\\\dev\\\\console", "\\n")
    print("earth tex_ms (build+upload)", (t_b1 - t_b0) // 1000)
    print("earth frames", frames, "px", npx)
    if frames > 0:
        print("earth render_us", sum_r // frames, "flush_us", sum_f // frames, "frame_us", (sum_r + sum_f) // frames)
        print("earth fps", (frames * 1000000) // (sum_r + sum_f))
    i = 0
    while i < len(art):
        print(art[i])
        i += 1
    return 0


run()
'''


def main():
    mapfile = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "worldmap.txt")
    outfile = sys.argv[2] if len(sys.argv) > 2 else os.path.join(HERE, "apps", "earth.py")
    rows = []
    with open(mapfile) as f:
        for line in f:
            line = line.rstrip("\n").rstrip("\r")
            if len(line) == 72:
                rows.append(line)
    if len(rows) != 36:
        print("bad map rows:", len(rows))
        return 1
    for r in rows:
        if any(ch not in "# " for ch in r):
            print("bad map chars")
            return 1
    maprows = "\n".join('MAPROWS.append("%s")' % r for r in rows)
    stars = ", ".join(str(v) for v in gen_stars())
    src = TEMPLATE.replace("{maprows}", maprows).replace("{stars}", stars)
    with open(outfile, "w", newline="\n") as f:
        f.write(src)
    print("wrote", outfile, len(src), "bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
