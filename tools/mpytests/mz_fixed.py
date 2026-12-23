# minver:1.0 mem:300KB
# 固定相机固定地图的渲染自检（验证透视几何，不依赖随机迷宫）
def run():
    m = "#######" + "#.....#" + "#.###.#" + "#.#.#.#" + "#.#.#.#" + "#.....#" + "#######"
    gfx_mode(1)
    gfx_clear(0)
    gfx_maze_map(m, 7, 7)
    n = gfx_maze(1.5, 1.5, 0.0, 0.0)
    rows = []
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
        rows.append(line)
        r += 1
    gfx_mode(0)
    gfx_clear(0)
    write_text("A:\\dev\\console", "\n")
    print("mx ray px " + str(n))
    i = 0
    while i < 17:
        print("mx " + rows[i])
        i += 1
    return 0


run()
