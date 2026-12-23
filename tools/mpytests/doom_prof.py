# doom perf probe: measure per-call costs of the builtins the game uses
MW = 32
MH = 32
BODY = "................................"
ROWS = []
ROWS.append("################################")
for i in range(30):
    ROWS.append("#" + BODY + "#")
ROWS.append("################################")
MAP = join(ROWS)

def wall_at(x, y):
    ix = int(x)
    iy = int(y)
    if ix < 0 or iy < 0 or ix >= MW or iy >= MH:
        return 1
    if MAP[iy * MW + ix] == ".":
        return 0
    return 1

def los(x0, y0, x1, y1):
    dx = x1 - x0
    dy = y1 - y0
    d = sqrt(dx * dx + dy * dy)
    if d < 0.05:
        return 1
    n = int(d / 0.18)
    if n < 1:
        n = 1
    if n > 80:
        n = 80
    sx = dx / n
    sy = dy / n
    x = x0
    y = y0
    for i in range(n):
        x = x + sx
        y = y + sy
        if wall_at(x, y) == 1:
            return 0
    return 1

def mk_spr():
    rows = []
    for y in range(8):
        line = []
        for x in range(8):
            line.append(chr(255) + chr(255))
        rows.append(join(line))
    return join(rows)

acc = 0
t0 = 0
t1 = 0

t0 = 0
t1 = 0

gfx_mode(1)
gfx_maze_map(MAP, MW, MH)
gfx_maze(2.5, 9.5, 0.0, 0.0)
spr_tex(0, 8, 8, mk_spr())

t0 = ticks_us()
for i in range(20000):
    acc = acc + i
t1 = ticks_us()
print("p loop20000 " + str(t1 - t0))

t0 = ticks_us()
for i in range(2000):
    acc = acc + wall_at(1.5, 9.5)
t1 = ticks_us()
print("p wall2000 " + str(t1 - t0))

t0 = ticks_us()
for i in range(200):
    acc = acc + los(2.5, 9.5, 28.5, 9.5)
t1 = ticks_us()
print("p los200 " + str(t1 - t0))

t0 = ticks_us()
for i in range(200):
    gfx_rect(0, 0, 4, 4, 0)
t1 = ticks_us()
print("p rect200 " + str(t1 - t0))

t0 = ticks_us()
for i in range(200):
    gfx_text(2, 2, "HP 100", 65535, 0)
t1 = ticks_us()
print("p text200 " + str(t1 - t0))

t0 = ticks_us()
for i in range(200):
    acc = acc + len(str(acc) + " fps")
t1 = ticks_us()
print("p str200 " + str(t1 - t0))

t0 = ticks_us()
for i in range(200):
    acc = acc + sqrt(9.0)
t1 = ticks_us()
print("p sqrt200 " + str(t1 - t0))

t0 = ticks_us()
for i in range(200):
    acc = acc + gfx_billboard(0, 3.5, 9.5, 0.6, 0.0)
t1 = ticks_us()
print("p bill200 " + str(t1 - t0))

t0 = ticks_us()
for i in range(10):
    gfx_maze(2.5, 9.5, 0.0, 0.0)
t1 = ticks_us()
print("p maze10 " + str(t1 - t0))

t0 = ticks_us()
for i in range(10):
    gfx_flush()
t1 = ticks_us()
print("p flush10 " + str(t1 - t0))

t0 = ticks_us()
for i in range(100):
    acc = acc + keydown(119)
t1 = ticks_us()
print("p key100 " + str(t1 - t0))

t0 = ticks_us()
for i in range(100):
    gfx_rect(0, 0, 240, 8, 0)
t1 = ticks_us()
print("p rectbar100 " + str(t1 - t0))

t0 = ticks_us()
for i in range(100):
    gfx_text(2, 128, "HP 100 AM 37 SC 0", 65535, 0)
t1 = ticks_us()
print("p text17x100 " + str(t1 - t0))

t0 = ticks_us()
for i in range(100):
    acc = acc + gfx_billboard(0, 13.5, 9.5, 0.85, 0.0)
t1 = ticks_us()
print("p billfar100 " + str(t1 - t0))

t0 = ticks_us()
for i in range(100):
    acc = acc + gfx_billboard(0, 4.5, 9.5, 0.85, 0.0)
t1 = ticks_us()
print("p billnear100 " + str(t1 - t0))

t0 = ticks_us()
for i in range(200):
    acc = acc + gfx_los(2.5, 9.5, 28.5, 9.5)
t1 = ticks_us()
print("p los200 " + str(t1 - t0))

t0 = ticks_us()
for i in range(200):
    acc = acc + gfx_walk(3.0, 9.5)
t1 = ticks_us()
print("p walk200 " + str(t1 - t0))

t0 = ticks_us()
for i in range(100):
    acc = acc + cos(1.0) + sin(1.0) + cos(2.0) + sin(2.0)
t1 = ticks_us()
print("p cos4x100 " + str(t1 - t0))

t0 = ticks_us()
for i in range(100):
    gfx_rect(119, 66, 2, 2, 0)
    gfx_rect(110, 113, 20, 13, 0)
    gfx_rect(117, 107, 6, 7, 0)
    gfx_rect(0, 0, 240, 3, 0)
    gfx_rect(0, 132, 240, 3, 0)
t1 = ticks_us()
print("p hud5rect100 " + str(t1 - t0))

gfx_mode(0)
gfx_clear(0)
write_text("A:\\dev\\console", "\n")
print("p acc " + str(acc % 1000))
