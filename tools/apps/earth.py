# earth.py — 图形模式旋转地球 + 帧率/性能测试（Mini_OS）
# 运行: EARTH            （或 RUN A:\EARTH.PY / PY A:\EARTH.PY）
# 按键: Q 或 ESC 退出；`EARTH test` 自动跑 80 帧后把画面采样成 30x17 ASCII 画并打印性能统计
# 依赖: 解释器内建 gfx_*（gfx_mode/gfx_clear/gfx_pixel/gfx_sphere/gfx_tex/gfx_text/gfx_flush/gfx_get）
MAPROWS = []
MAPROWS.append("                                                                        ")
MAPROWS.append("                                                                        ")
MAPROWS.append("                            ###                                         ")
MAPROWS.append("                           #####              ##############            ")
MAPROWS.append("   ##################     #####         ### #######################     ")
MAPROWS.append("    ###################  #####         #### ########################### ")
MAPROWS.append("        ################              ################################# ")
MAPROWS.append("          ###############            ################################   ")
MAPROWS.append("          ##############            ##############################      ")
MAPROWS.append("           ###########             ######## ###################         ")
MAPROWS.append("           ##########             ###      ###################          ")
MAPROWS.append("            #########                      ####################         ")
MAPROWS.append("             ####  #                 ########################           ")
MAPROWS.append("              ##                   #############  #########             ")
MAPROWS.append("                                 ########### ##   #######               ")
MAPROWS.append("                                 ###########      ######                ")
MAPROWS.append("                    ###           ############                          ")
MAPROWS.append("                    #####             #######           ###             ")
MAPROWS.append("                    #######           #######           #######         ")
MAPROWS.append("                    #########         ######               #####        ")
MAPROWS.append("                    #########          #####                  ###       ")
MAPROWS.append("                    ########           #####                 ####       ")
MAPROWS.append("                     ######            ####                #######      ")
MAPROWS.append("                     #####             ###                  ######      ")
MAPROWS.append("                     ####               #                    #####      ")
MAPROWS.append("                     ###                                        ##      ")
MAPROWS.append("                     ##                                              ## ")
MAPROWS.append("                     #                                                  ")
MAPROWS.append("                                                                        ")
MAPROWS.append("                                                                        ")
MAPROWS.append("                                                                        ")
MAPROWS.append("########################################################################")
MAPROWS.append("########################################################################")
MAPROWS.append("########################################################################")
MAPROWS.append("########################################################################")
MAPROWS.append("########################################################################")
MAP = join(MAPROWS)
STARS = [46, 95, 8920, 53, 83, 8920, 232, 33, 8920, 167, 84, 8920, 82, 61, 15231, 185, 131, 8920, 60, 116, 8920, 155, 24, 8920, 70, 107, 8920, 45, 34, 8920, 80, 88, 8920, 143, 106, 15231, 74, 17, 15231, 209, 17, 15231, 116, 69, 8920, 19, 22, 8920, 190, 27, 8920, 117, 107, 8920, 72, 75, 8920, 103, 58, 8920, 210, 40, 8920, 137, 110, 15231, 236, 107, 15231, 187, 10, 8920, 86, 16, 8920, 237, 90, 8920]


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
    write_text("A:\\dev\\console", "\n")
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
