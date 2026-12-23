# snake.py — Mini_OS 贪吃蛇（文本网格 30x17，240x135 屏）
# 运行: SNAKE   （或 RUN A:\SNAKE.PY / PY A:\SNAKE.PY）
# 操作: W/A/S/D 或方向键移动；Q 或 ESC 退出；GAME OVER 后 SPACE 重开
# 自检: RUN A:\SNAKE.PY test   （自动走一段并保留画面，配合 SCRDUMP 查看）
# 依赖: A:\MPYLIB\random.py（import random）；解释器内建 getkey/scr_cols/scr_rows/scr_put/scr_text/scr_clear/scr_flush
import random

COLS = 30
ROWS = 17
SPEED = 260
WHITE = 65535
GREEN = 2016
RED = 63488
YELLOW = 65504
CYAN = 2047


def new_body():
    b = []
    b.append(8 * COLS + 13)
    b.append(8 * COLS + 12)
    b.append(8 * COLS + 11)
    return b


def place_food(body):
    while True:
        r = random.randrange(1, 16)
        c = random.randrange(1, 29)
        idx = r * COLS + c
        if idx in body:
            continue
        return idx


def move_snake(body, food, score, d):
    h = body[0]
    hc = h % COLS
    hr = h // COLS
    if d == 0:
        hc += 1
    elif d == 1:
        hr += 1
    elif d == 2:
        hc -= 1
    else:
        hr -= 1
    if hc < 1 or hc > COLS - 2 or hr < 1 or hr > ROWS - 2:
        return -1
    nh = hr * COLS + hc
    if nh in body:
        return -1
    body.insert(0, nh)
    if nh == food:
        return score + 1
    body.pop()
    return score


def draw(body, food, score):
    scr_clear()
    c = 0
    while c < COLS:
        scr_put(c, 0, 35, CYAN, 0)
        scr_put(c, ROWS - 1, 35, CYAN, 0)
        c += 1
    r = 1
    while r < ROWS - 1:
        scr_put(0, r, 35, CYAN, 0)
        scr_put(COLS - 1, r, 35, CYAN, 0)
        r += 1
    scr_text(2, 0, "SNAKE", YELLOW, 0)
    scr_text(10, 0, "SCORE", YELLOW, 0)
    scr_text(16, 0, str(score), YELLOW, 0)
    fr = food // COLS
    fc = food % COLS
    scr_put(fc, fr, 42, RED, 0)
    i = 0
    while i < len(body):
        idx = body[i]
        cc = idx % COLS
        rr = idx // COLS
        if i == 0:
            scr_put(cc, rr, 64, GREEN, 0)
        else:
            scr_put(cc, rr, 111, GREEN, 0)
        i += 1
    scr_flush()


def draw_over(score):
    scr_clear()
    scr_text(11, 7, "GAME OVER", RED, 0)
    scr_text(9, 9, "SCORE " + str(score), YELLOW, 0)
    scr_text(7, 11, "SPACE again  Q quit", WHITE, 0)
    scr_flush()


def wait_key():
    while True:
        k = getkey()
        if k != 0:
            return k
        sleep_ms(30)


def finish():
    scr_clear()
    scr_flush()
    write_text("A:\\dev\\console", "\n")


def play():
    random.seed()
    while True:
        body = new_body()
        food = place_food(body)
        score = 0
        d = 0
        over = 0
        draw(body, food, score)
        while over == 0:
            t0 = ticks_ms()
            while ticks_ms() - t0 < SPEED:
                k = getkey()
                if k != 0:
                    if k == 27 or k == 113 or k == 81:
                        return 0
                    nd = d
                    if k == 119 or k == 87 or k == 301:
                        nd = 3
                    elif k == 115 or k == 83 or k == 302:
                        nd = 1
                    elif k == 97 or k == 65 or k == 303:
                        nd = 2
                    elif k == 100 or k == 68 or k == 304:
                        nd = 0
                    if nd != (d + 2) % 4:
                        d = nd
                sleep_ms(5)
            r = move_snake(body, food, score, d)
            if r < 0:
                over = 1
            else:
                if r != score:
                    score = r
                    food = place_food(body)
                draw(body, food, score)
        draw_over(score)
        k = wait_key()
        if k == 32:
            continue
        return 0


def demo():
    random.seed(42)
    body = new_body()
    food = place_food(body)
    score = 0
    d = 0
    moves = [0, 0, 0, 0, 1, 1, 1, 2, 2, 3, 3]
    i = 0
    while i < len(moves):
        r = move_snake(body, food, score, moves[i])
        if r < 0:
            break
        if r != score:
            score = r
            food = place_food(body)
        i += 1
    h = body[0]
    print("demo score", score, "len", len(body), "head", h % COLS, h // COLS)
    print("demo food", food % COLS, food // COLS, "moves", i)
    draw(body, food, score)
    return 0


def _start():
    if len(ARGV) > 1:
        if ARGV[1] == "test":
            demo()
            return 0
    play()
    finish()
    return 0


_start()
