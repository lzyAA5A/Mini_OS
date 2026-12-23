# DOOM-like 2.5D shooter v2 for Mini_OS (graphics mode, 240x135)
# Lives on the SD card: RUN B:\GAMES\DOOM.PY   (or CD B:\GAMES then DOOM)
#   RUN B:\GAMES\DOOM.PY test   -> benchmark + ASCII dump, no input needed
# Title screen: ENTER = new game   C = continue from save   ESC = quit
# Keys: W/S fwd/back  A/D strafe  Q/E or arrows turn  SPACE/ENTER fire
#       F save      R reload save (retry)      ESC quit (auto-save)
# Save file: B:\GAMES\DOOM.SAV  (sector, position, hp/ammo/score, enemies, items)
# 3 sectors (COOLING TUNNELS / DATA VAULT / CORE CHAMBER), story screens,
# ranged "cultist" enemies that shoot plasma fireballs (type 1).
# Builtins: gfx_maze / gfx_billboard / spr_tex / beep / keydown / getkey

MW = 32
MH = 32
NE_MAX = 8
NI_MAX = 6
NP_MAX = 8
NPIX = 24
SAVE_PATH = "B:\\GAMES\\DOOM.SAV"

# === MAPS BEGIN
M1 = []
M1.append("################################")
M1.append("################################")
M1.append("##......###.......###........###")
M1.append("##......###.......###........###")
M1.append("##...........................###")
M1.append("##......###.......###........###")
M1.append("##......########.####........###")
M1.append("######.#########.####........###")
M1.append("######.#########.#########.#####")
M1.append("######.######.......######.#####")
M1.append("###.......###.......###......###")
M1.append("###.......###.......###......###")
M1.append("###..........................###")
M1.append("###.......###.......###......###")
M1.append("###.......###.......###......###")
M1.append("########.##############......###")
M1.append("########.##############......###")
M1.append("########.##################.####")
M1.append("########.##################.####")
M1.append("####........###........####.####")
M1.append("####........###........####.####")
M1.append("####...................##.....##")
M1.append("####........###...............##")
M1.append("####........###........##.....##")
M1.append("###############........##.....##")
M1.append("###############.#########.....##")
M1.append("###############.#########.....##")
M1.append("#########............###########")
M1.append("#########............###########")
M1.append("#########............###########")
M1.append("################################")
M1.append("################################")

E1 = [22.5, 19.5, 0, 20.5, 22.5, 0, 10.5, 20.5, 1, 27.5, 19.5, 0, 17.5, 21.5, 1, 15.5, 23.5, 0]
I1 = [14.5, 9.5, 0, 26.5, 8.5, 0, 6.5, 21.5, 0, 4.5, 20.5, 1]

M2 = []
M2.append("################################")
M2.append("#...#...................#...#.##")
M2.append("###.#.###########.#####.#.#.#.##")
M2.append("#...#.#.........#.....#...#...##")
M2.append("#.###.#.#######.#.###.#.#####.##")
M2.append("#.#.#.......#...#...#.#.#...#.##")
M2.append("#.#.#.....#.#.#####.#.###.#.#.##")
M2.append("#.#.........#.#.#...#.....#.#.##")
M2.append("#.###.....###.#.#.#########.#.##")
M2.append("#.#...#...#...#.#.#.........#.##")
M2.append("#.#.#.#.###.###.#.#.#########.##")
M2.append("#...#.#.#.#...#...#.......#...##")
M2.append("#####.#.#.###.###########.######")
M2.append("#...#...#...#...........#.....##")
M2.append("#.#######.#############.#.###.##")
M2.append("#.........#...........#.#.#...##")
M2.append("#.#.#####.#.#.###.#####.#.#.#.##")
M2.append("#.#...#...#.#.#...#.....#.#.#.##")
M2.append("#.###.#####.#.###.#.#######.#.##")
M2.append("#...#...#...#...#.#.........#.##")
M2.append("#######.#.#####.#######.....#.##")
M2.append("#.......#.#...#.....#.......#.##")
M2.append("#.#######.#.#####.###.#.....#.##")
M2.append("#.........#.....#.....#...#.#.##")
M2.append("#.#############.###########.#.##")
M2.append("#.....#...#.....#.......#.#...##")
M2.append("#####.#.#.#.###.#####.#.#.######")
M2.append("#.#...#.#...#...#.....#...#...##")
M2.append("#.#.###.#####.###.#######.#.#.##")
M2.append("#.......#.........#.........#.##")
M2.append("################################")
M2.append("################################")

E2 = [11.5, 3.5, 0, 7.5, 5.5, 0, 7.5, 13.5, 1, 6.5, 8.5, 1, 27.5, 3.5, 0, 5.5, 3.5, 1, 27.5, 6.5, 0, 26.5, 1.5, 1]
I2 = [23.5, 4.5, 0, 17.5, 1.5, 0, 3.5, 6.5, 1]

M3 = []
M3.append("################################")
M3.append("#..............................#")
M3.append("#..............................#")
M3.append("#..............................#")
M3.append("#..............................#")
M3.append("#....###.....###.....###.......#")
M3.append("#....###.....###.....###.......#")
M3.append("#....###.....###.....###.......#")
M3.append("#..............................#")
M3.append("#..............................#")
M3.append("#..............................#")
M3.append("#..............................#")
M3.append("#..............................#")
M3.append("#....###.....##.##...###.......#")
M3.append("#....###.....#####...###.......#")
M3.append("#....###......###....###.......#")
M3.append("#............#####.............#")
M3.append("#............##.##.............#")
M3.append("#..............................#")
M3.append("#..............................#")
M3.append("#..............................#")
M3.append("#....###.....###.....###.......#")
M3.append("#....###.....###.....###.......#")
M3.append("#....###.....###.....###.......#")
M3.append("#..............................#")
M3.append("#..............................#")
M3.append("#..............................#")
M3.append("#..............................#")
M3.append("#..............................#")
M3.append("#..............................#")
M3.append("#..............................#")
M3.append("################################")

E3 = [20.5, 24.5, 0, 21.5, 8.5, 1, 25.5, 26.5, 1, 29.5, 10.5, 1, 15.5, 12.5, 0, 22.5, 20.5, 1, 19.5, 27.5, 0, 9.5, 23.5, 1]
I3 = [3.5, 22.5, 0, 25.5, 8.5, 0, 30.5, 26.5, 1, 30.5, 20.5, 1]

MAPS = [join(M1), join(M2), join(M3)]
LEVEL_NAMES = ["COOLING TUNNELS", "DATA VAULT", "CORE CHAMBER"]
SPX = [5.5, 1.5, 2.5]
SPY = [4.5, 1.5, 2.5]
SPA = [0.0000, 0.0000, 0.0000]
# === MAPS END

LEVEL_E = [E1, E2, E3]
LEVEL_I = [I1, I2, I3]

# ---------------- story text (<= 28 cols for gfx_text 8px font) ----------------
TITLE = []
TITLE.append("HELLGATE PROTOCOL")
TITLE.append("Three sectors went dark.")
TITLE.append("You are the last operator.")
TITLE.append("Purge all three to seal it.")
TITLE.append("")
TITLE.append("ENTER  new game")
TITLE.append("C      continue (save)")
TITLE.append("ESC    back to terminal")

BRIEF1 = []
BRIEF1.append("SECTOR 1   COOLING TUNNELS")
BRIEF1.append("")
BRIEF1.append("Six hostiles guard tunnels.")
BRIEF1.append("Later sectors shoot plasma.")
BRIEF1.append("")
BRIEF1.append("W/S  A/D  Q/E   SPACE fire")
BRIEF1.append("F save   R reload   ESC quit")

BRIEF2 = []
BRIEF2.append("SECTOR 2   DATA VAULT")
BRIEF2.append("")
BRIEF2.append("A maze of dead ends.")
BRIEF2.append("Cultists fire plasma bolts.")
BRIEF2.append("Keep moving, use corners.")
BRIEF2.append("")
BRIEF2.append("F save   R reload   ESC quit")

BRIEF3 = []
BRIEF3.append("SECTOR 3   CORE CHAMBER")
BRIEF3.append("")
BRIEF3.append("The Hellgate core feeds them.")
BRIEF3.append("Kill every last one")
BRIEF3.append("to seal the breach.")
BRIEF3.append("")
BRIEF3.append("F save   R reload   ESC quit")

ENDING = []
ENDING.append("HELLGATE SEALED")
ENDING.append("")
ENDING.append("The sectors go quiet.")
ENDING.append("The mainframe is yours again.")
ENDING.append("")
ENDING.append("Good hunting, operator.")

# ---------------- colors (RGB565: r5<<11 | g6<<5 | b5) ----------------
def rgb(r, g, b):
    return (r // 8) * 2048 + (g // 4) * 32 + (b // 8)

C_HP = rgb(80, 255, 120)
C_AM = rgb(255, 210, 80)
C_SC = rgb(200, 200, 255)
C_WHITE = rgb(255, 255, 255)
C_GUN = rgb(150, 150, 160)
C_GUN2 = rgb(95, 95, 105)
C_FLASH = rgb(255, 240, 120)
C_RED = rgb(220, 40, 40)
C_DIM = rgb(120, 120, 140)
C_ACC = rgb(255, 150, 60)
C_CYAN = rgb(90, 220, 255)

# ---------------- game state ----------------
LV = 0
PX = 5.5
PY = 4.5
PA = 0.0
HP = 100
AM = 40
SC = 0
TSECS = 0.0
DT = 0.0
FIRED = 0
FLASH = 0.0
HURT = 0.0
SHOT_CD = 0.0
FIREQ = 0
QUIT = 0
STATE = 0
FPS = 0
HUDTXT = ""
HUDKEY = -1
FPSTXT = ""
FPSV = -1
SAVET = 0.0
KMV = 0
KSG = 0
KTU = 0
TLAST = 0
TWIN = 0
FRAMES = 0
ART = []

EX = [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0]
EY = [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0]
ET = [0, 0, 0, 0, 0, 0, 0, 0]
EHP = [0, 0, 0, 0, 0, 0, 0, 0]
EAL = [0, 0, 0, 0, 0, 0, 0, 0]
ECD = [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0]

IX = [0.0, 0.0, 0.0, 0.0, 0.0, 0.0]
IY = [0.0, 0.0, 0.0, 0.0, 0.0, 0.0]
IT = [0, 0, 0, 0, 0, 0]
IAL = [0, 0, 0, 0, 0, 0]

QX = [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0]
QY = [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0]
QDX = [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0]
QDY = [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0]
QAL = [0, 0, 0, 0, 0, 0, 0, 0]
QLIFE = [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0]

SRT_D = [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0]
SRT_K = [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]

MAZE_US = 0
BILL_US = 0
FLUSH_US = 0
FRAME_US = 0
REND_US = 0
LOGIC_US = 0

# ---------------- sprite textures ----------------
def px2(c):
    return chr(c % 256) + chr(c // 256)

def tex_demon():
    TW = 24
    TH = 32
    rows = []
    for y in range(TH):
        line = []
        for x in range(TW):
            c = 0
            if x >= 6 and x <= 7 and y >= 1 and y <= 3:
                c = rgb(130, 120, 110)
            if x >= 16 and x <= 17 and y >= 1 and y <= 3:
                c = rgb(130, 120, 110)
            if x >= 8 and x <= 15 and y >= 3 and y <= 9:
                c = rgb(190, 55, 45)
            if y >= 5 and y <= 6 and ((x >= 10 and x <= 11) or (x >= 13 and x <= 14)):
                c = rgb(255, 235, 60)
            if x >= 6 and x <= 17 and y >= 10 and y <= 20:
                c = rgb(170, 42, 32)
            if ((x >= 3 and x <= 5) or (x >= 18 and x <= 20)) and y >= 12 and y <= 21:
                c = rgb(140, 34, 26)
            if ((x >= 7 and x <= 10) or (x >= 13 and x <= 16)) and y >= 21 and y <= 30:
                c = rgb(110, 28, 22)
            if ((x >= 2 and x <= 4) or (x >= 19 and x <= 21)) and y >= 22 and y <= 25:
                c = rgb(230, 220, 205)
            line.append(px2(c))
        rows.append(join(line))
    return join(rows)

def tex_cultist():
    TW = 24
    TH = 32
    rows = []
    for y in range(TH):
        line = []
        for x in range(TW):
            c = 0
            if (x == 20 or x == 21) and y >= 5 and y <= 31:
                c = rgb(120, 90, 50)
            if x >= 18 and x <= 22 and y >= 1 and y <= 4:
                c = rgb(90, 220, 255)
            if x >= 5 and x <= 18 and y >= 8 and y <= 31:
                c = rgb(110, 40, 150)
            if x >= 8 and x <= 15 and y >= 3 and y <= 9:
                c = rgb(70, 25, 100)
            if x >= 9 and x <= 14 and y >= 7 and y <= 12:
                c = rgb(25, 10, 35)
            if y >= 9 and y <= 10 and x >= 10 and x <= 13:
                c = rgb(255, 240, 60)
            if ((x >= 2 and x <= 5) or (x >= 18 and x <= 21)) and y >= 13 and y <= 22:
                c = rgb(140, 60, 180)
            if x >= 6 and x <= 17 and y >= 27 and y <= 31:
                c = rgb(70, 25, 100)
            line.append(px2(c))
        rows.append(join(line))
    return join(rows)

def tex_fireball():
    TW = 12
    TH = 12
    rows = []
    for y in range(TH):
        line = []
        for x in range(TW):
            dx = x - 5.5
            dy = y - 5.5
            d2 = dx * dx + dy * dy
            c = 0
            if d2 < 6.0:
                c = rgb(220, 60, 20)
            if d2 < 3.4:
                c = rgb(255, 170, 40)
            if d2 < 1.5:
                c = rgb(255, 250, 190)
            line.append(px2(c))
        rows.append(join(line))
    return join(rows)

def tex_health():
    TW = 16
    TH = 16
    rows = []
    for y in range(TH):
        line = []
        for x in range(TW):
            c = 0
            if x >= 2 and x <= 13 and y >= 3 and y <= 13:
                c = rgb(235, 235, 235)
            if x >= 2 and x <= 13 and (y == 3 or y == 13):
                c = rgb(150, 150, 160)
            if (x == 2 or x == 13) and y >= 3 and y <= 13:
                c = rgb(150, 150, 160)
            if x >= 7 and x <= 8 and y >= 5 and y <= 11:
                c = rgb(220, 30, 30)
            if y >= 7 and y <= 9 and x >= 4 and x <= 11:
                c = rgb(220, 30, 30)
            line.append(px2(c))
        rows.append(join(line))
    return join(rows)

def tex_ammo():
    TW = 16
    TH = 16
    rows = []
    for y in range(TH):
        line = []
        for x in range(TW):
            c = 0
            if x >= 3 and x <= 12 and y >= 5 and y <= 12:
                c = rgb(200, 160, 40)
            if x >= 3 and x <= 12 and (y == 5 or y == 12):
                c = rgb(120, 95, 20)
            if y >= 7 and y <= 10 and (x == 5 or x == 8 or x == 11):
                c = rgb(90, 70, 20)
            line.append(px2(c))
        rows.append(join(line))
    return join(rows)

def init_tex():
    spr_tex(0, 24, 32, tex_demon())
    spr_tex(1, 16, 16, tex_health())
    spr_tex(2, 16, 16, tex_ammo())
    spr_tex(3, 24, 32, tex_cultist())
    spr_tex(4, 12, 12, tex_fireball())

# ---------------- level / game state ----------------
def load_level(lv):
    LV = lv
    gfx_maze_map(MAPS[lv], MW, MH)
    PX = SPX[lv]
    PY = SPY[lv]
    PA = SPA[lv]
    for i in range(NE_MAX):
        EAL[i] = 0
        EHP[i] = 0
        ET[i] = 0
        EX[i] = 0.0
        EY[i] = 0.0
        ECD[i] = 0.0
    e = LEVEL_E[lv]
    n = len(e) // 3
    for i in range(n):
        EX[i] = e[i * 3]
        EY[i] = e[i * 3 + 1]
        ET[i] = e[i * 3 + 2]
        if ET[i] == 1:
            EHP[i] = 80
        else:
            EHP[i] = 100
        EAL[i] = 1
    for i in range(NI_MAX):
        IAL[i] = 0
        IT[i] = 0
        IX[i] = 0.0
        IY[i] = 0.0
    it = LEVEL_I[lv]
    m = len(it) // 3
    for i in range(m):
        IX[i] = it[i * 3]
        IY[i] = it[i * 3 + 1]
        IT[i] = it[i * 3 + 2]
        IAL[i] = 1
    for j in range(NP_MAX):
        QAL[j] = 0
        QLIFE[j] = 0.0

def new_game():
    HP = 100
    AM = 40
    SC = 0
    TSECS = 0.0
    FIRED = 0
    FLASH = 0.0
    HURT = 0.0
    SHOT_CD = 0.0
    FIREQ = 0
    KMV = 0
    KSG = 0
    KTU = 0
    STATE = 1
    load_level(0)

def save_game():
    out = "DOOMSAVE2\n"
    out = out + "L " + str(LV) + "\n"
    out = out + "P " + str(PX) + " " + str(PY) + " " + str(PA) + "\n"
    out = out + "S " + str(HP) + " " + str(AM) + " " + str(SC) + " " + str(TSECS) + "\n"
    for i in range(NE_MAX):
        out = out + "E " + str(i) + " " + str(EAL[i]) + " " + str(EHP[i]) + "\n"
    for i in range(NI_MAX):
        out = out + "I " + str(i) + " " + str(IAL[i]) + "\n"
    write_text(SAVE_PATH, out)
    SAVET = 1.4

def load_game():
    if file_exists(SAVE_PATH) == 0:
        return 0
    txt = read_text(SAVE_PATH)
    if len(txt) < 30:
        return 0
    lines = txt.split("\n")
    if len(lines) < 6:
        return 0
    if lines[0] != "DOOMSAVE2":
        return 0
    lv = 0
    px = 5.5
    py = 4.5
    pa = 0.0
    hp = 100
    am = 40
    sc = 0
    ts = 0.0
    for k in range(len(lines)):
        f = lines[k].split(" ")
        if len(f) >= 2:
            if f[0] == "L":
                lv = int(f[1])
        if len(f) >= 4:
            if f[0] == "P":
                px = float(f[1])
                py = float(f[2])
                pa = float(f[3])
        if len(f) >= 5:
            if f[0] == "S":
                hp = int(f[1])
                am = int(f[2])
                sc = int(f[3])
                ts = float(f[4])
    if lv < 0 or lv >= len(MAPS):
        return 0
    if hp <= 0:
        hp = 100
    HP = hp
    AM = am
    SC = sc
    TSECS = ts
    FLASH = 0.0
    HURT = 0.0
    SHOT_CD = 0.0
    FIREQ = 0
    STATE = 1
    load_level(lv)
    PX = px
    PY = py
    PA = pa
    for k in range(len(lines)):
        f = lines[k].split(" ")
        if len(f) >= 4:
            if f[0] == "E":
                i = int(f[1])
                if i >= 0 and i < NE_MAX:
                    EAL[i] = int(f[2])
                    EHP[i] = int(f[3])
        if len(f) >= 3:
            if f[0] == "I":
                i = int(f[1])
                if i >= 0 and i < NI_MAX:
                    IAL[i] = int(f[2])
    return 1

# ---------------- movement / combat ----------------
def ent_free(x, y):
    for i in range(NE_MAX):
        if EAL[i] == 1:
            ax = x - EX[i]
            ay = y - EY[i]
            if ax * ax + ay * ay < 0.42:
                return 0
    return 1

def move_by(dx, dy):
    nx = PX + dx
    if gfx_walk(nx, PY) == 1 and ent_free(nx, PY) == 1:
        PX = nx
    ny = PY + dy
    if gfx_walk(PX, ny) == 1 and ent_free(PX, ny) == 1:
        PY = ny

def do_move(mv, sg, tu):
    spd = 3.4
    trn = 2.4
    if mv != 0:
        move_by(cos(PA) * spd * DT * mv, sin(PA) * spd * DT * mv)
    if sg != 0:
        move_by(cos(PA + 1.5708) * spd * DT * sg, sin(PA + 1.5708) * spd * DT * sg)
    if tu != 0:
        PA = PA + trn * DT * tu

def do_fire():
    if SHOT_CD > 0.0:
        return
    if AM <= 0:
        SHOT_CD = 0.25
        beep(130, 40)
        return
    AM = AM - 1
    SHOT_CD = 0.32
    FLASH = 0.09
    beep(620, 55)
    dx0 = cos(PA)
    dy0 = sin(PA)
    best = -1
    bestd = 99.0
    for i in range(NE_MAX):
        if EAL[i] == 0:
            continue
        ex = EX[i] - PX
        ey = EY[i] - PY
        dd2 = ex * ex + ey * ey
        if dd2 > 144.0:
            continue
        dd = sqrt(dd2)
        if dd >= 0.1 and (ex * dx0 + ey * dy0) / dd < 0.975:
            continue
        if gfx_los(PX, PY, EX[i], EY[i]) == 0:
            continue
        if dd < bestd:
            bestd = dd
            best = i
    if best >= 0:
        EHP[best] = EHP[best] - 40
        beep(240, 60)
        if EHP[best] <= 0:
            EAL[best] = 0
            SC = SC + 100

def spawn_shot(i, dx, dy, d2):
    k = -1
    for j in range(NP_MAX):
        if QAL[j] == 0:
            k = j
            break
    if k < 0:
        return
    d = sqrt(d2)
    if d < 0.001:
        return
    QX[k] = EX[i]
    QY[k] = EY[i]
    QDX[k] = dx / d
    QDY[k] = dy / d
    QAL[k] = 1
    QLIFE[k] = 5.0
    FIRED = FIRED + 1

def update_enemies(dt):
    for i in range(NE_MAX):
        if EAL[i] == 0:
            continue
        if ECD[i] > 0.0:
            ECD[i] = ECD[i] - dt
            if ECD[i] < 0.0:
                ECD[i] = 0.0
        dx = PX - EX[i]
        dy = PY - EY[i]
        d2 = dx * dx + dy * dy
        if d2 > 100.0:
            continue
        if gfx_los(EX[i], EY[i], PX, PY) == 0:
            continue
        if ET[i] == 1:
            # 远程：保持 3..6 格距离，冷却好了就发一颗等离子弹
            if d2 > 36.0:
                d = sqrt(d2)
                if d > 0.001:
                    step = 1.1 * dt
                    nx = dx / d * step
                    ny = dy / d * step
                    if gfx_walk(EX[i] + nx, EY[i]) == 1:
                        EX[i] = EX[i] + nx
                    if gfx_walk(EX[i], EY[i] + ny) == 1:
                        EY[i] = EY[i] + ny
            if ECD[i] <= 0.0 and d2 < 64.0 and d2 > 2.25:
                ECD[i] = 1.7
                spawn_shot(i, dx, dy, d2)
                beep(300, 50)
        else:
            if d2 > 1.32:
                d = sqrt(d2)
                if d < 0.001:
                    d = 0.001
                step = 1.25 * dt
                nx = dx / d * step
                ny = dy / d * step
                if gfx_walk(EX[i] + nx, EY[i]) == 1:
                    EX[i] = EX[i] + nx
                if gfx_walk(EX[i], EY[i] + ny) == 1:
                    EY[i] = EY[i] + ny
            else:
                if ECD[i] <= 0.0:
                    ECD[i] = 1.2
                    HP = HP - 7
                    HURT = 0.25
                    beep(170, 140)

def update_shots(dt):
    sp = 4.2
    for j in range(NP_MAX):
        if QAL[j] == 0:
            continue
        QLIFE[j] = QLIFE[j] - dt
        if QLIFE[j] <= 0.0:
            QAL[j] = 0
            continue
        nx = QX[j] + QDX[j] * sp * dt
        ny = QY[j] + QDY[j] * sp * dt
        if gfx_walk(nx, ny, 0.12) == 0:
            QAL[j] = 0
            continue
        QX[j] = nx
        QY[j] = ny
        ddx = PX - nx
        ddy = PY - ny
        if ddx * ddx + ddy * ddy < 0.30:
            QAL[j] = 0
            HP = HP - 9
            HURT = 0.30
            beep(150, 120)

def update_items():
    for i in range(NI_MAX):
        if IAL[i] == 0:
            continue
        dx = PX - IX[i]
        dy = PY - IY[i]
        if dx * dx + dy * dy < 0.36:
            IAL[i] = 0
            if IT[i] == 0:
                HP = HP + 25
                if HP > 100:
                    HP = 100
                SC = SC + 25
                beep(880, 60)
            else:
                AM = AM + 20
                SC = SC + 25
                beep(1100, 60)

# ---------------- rendering ----------------
def draw_hud(fps):
    alive = 0
    for i in range(NE_MAX):
        if EAL[i] == 1:
            alive = alive + 1
    k = ((HP * 100 + AM) * 100 + alive) * 10 + LV
    if k != HUDKEY:
        HUDKEY = k
        HUDTXT = "HP" + str(HP) + " AM" + str(AM) + " L" + str(LV + 1) + " H" + str(alive) + " S" + str(SC)
    gfx_text(2, 126, HUDTXT, C_HP, 0)
    gfx_rect(119, 66, 2, 2, C_WHITE)
    gfx_rect(110, 113, 20, 13, C_GUN)
    gfx_rect(117, 107, 6, 7, C_GUN2)
    if FLASH > 0.0:
        gfx_rect(114, 100, 12, 8, C_FLASH)
    if HURT > 0.0:
        gfx_rect(0, 0, 240, 3, C_RED)
        gfx_rect(0, 132, 240, 3, C_RED)
    if SAVET > 0.0:
        gfx_text(100, 16, "SAVED", C_AM, 0)
    if fps != FPSV:
        FPSV = fps
        FPSTXT = str(fps) + " fps"
    gfx_text(188, 2, FPSTXT, C_DIM, 0)

def render_all(fps):
    gfx_maze(PX, PY, PA, 0.0)
    n = 0
    cdx = cos(PA)
    cdy = sin(PA)
    for i in range(NE_MAX):
        if EAL[i] == 1:
            dx = EX[i] - PX
            dy = EY[i] - PY
            fw = dx * cdx + dy * cdy
            if fw > 0.05:
                lt = dy * cdx - dx * cdy
                if lt < fw * 0.9 and lt > -fw * 0.9:
                    SRT_D[n] = dx * dx + dy * dy
                    SRT_K[n] = i
                    n = n + 1
    for i in range(NI_MAX):
        if IAL[i] == 1:
            dx = IX[i] - PX
            dy = IY[i] - PY
            fw = dx * cdx + dy * cdy
            if fw > 0.05:
                lt = dy * cdx - dx * cdy
                if lt < fw * 0.9 and lt > -fw * 0.9:
                    SRT_D[n] = dx * dx + dy * dy
                    SRT_K[n] = NE_MAX + i
                    n = n + 1
    for j in range(NP_MAX):
        if QAL[j] == 1:
            dx = QX[j] - PX
            dy = QY[j] - PY
            fw = dx * cdx + dy * cdy
            if fw > 0.05:
                lt = dy * cdx - dx * cdy
                if lt < fw * 0.9 and lt > -fw * 0.9:
                    SRT_D[n] = dx * dx + dy * dy
                    SRT_K[n] = NE_MAX + NI_MAX + j
                    n = n + 1
    for i in range(1, n):
        kd = SRT_D[i]
        kk = SRT_K[i]
        j = i - 1
        while j >= 0 and SRT_D[j] < kd:
            SRT_D[j + 1] = SRT_D[j]
            SRT_K[j + 1] = SRT_K[j]
            j = j - 1
        SRT_D[j + 1] = kd
        SRT_K[j + 1] = kk
    for i in range(n):
        kk = SRT_K[i]
        if kk < NE_MAX:
            if ET[kk] == 1:
                gfx_billboard(3, EX[kk], EY[kk], 0.90, 0.0)
            else:
                gfx_billboard(0, EX[kk], EY[kk], 0.85, 0.0)
        elif kk < NE_MAX + NI_MAX:
            j2 = kk - NE_MAX
            if IT[j2] == 0:
                gfx_billboard(1, IX[j2], IY[j2], 0.34, 0.06)
            else:
                gfx_billboard(2, IX[j2], IY[j2], 0.30, 0.06)
        else:
            j3 = kk - NE_MAX - NI_MAX
            gfx_billboard(4, QX[j3], QY[j3], 0.26, 0.44)
    draw_hud(fps)
    gfx_flush()

# ---------------- screens ----------------
def draw_page(lines, y0, fg):
    # 8×8 点阵：每行 10px 间距，y0 + (n-1)*10 + 8 必须 <= 135；每行 <= 28 字符（8+28*8=232）
    for i in range(len(lines)):
        gfx_text(8, y0 + i * 10, lines[i], fg, 0)

def show_title():
    gfx_clear(0)
    draw_page(TITLE, 34, C_WHITE)
    gfx_flush()
    print("DOOM2 title (ENTER new, C continue, ESC quit)")
    while 1:
        e = getkey()
        if e == 27:
            QUIT = 1
            return
        if e == 13:
            new_game()
            print("DOOM2 new game")
            return
        if e == 99 or e == 67:
            if load_game() == 1:
                print("DOOM2 loaded save lv " + str(LV + 1) + " hp " + str(HP))
                return
            new_game()
            print("DOOM2 no save, new game")
            return
        sleep_ms(5)

def show_brief():
    gfx_clear(0)
    if LV == 0:
        draw_page(BRIEF1, 28, C_WHITE)
    elif LV == 1:
        draw_page(BRIEF2, 28, C_WHITE)
    else:
        draw_page(BRIEF3, 28, C_WHITE)
    gfx_text(8, 122, LEVEL_NAMES[LV], C_ACC, 0)
    gfx_flush()
    print("DOOM2 sector " + str(LV + 1) + " " + LEVEL_NAMES[LV])
    t0 = ticks_us()
    while 1:
        e = getkey()
        if e != 0:
            break
        if ticks_us() - t0 > 1500000:
            break
        sleep_ms(5)

def show_dead():
    gfx_clear(0)
    gfx_text(84, 36, "YOU DIED", C_RED, 0)
    gfx_text(64, 56, "sector " + str(LV + 1), C_DIM, 0)
    gfx_text(60, 70, "score " + str(SC), C_WHITE, 0)
    gfx_text(40, 96, "R reload save", C_WHITE, 0)
    gfx_text(40, 108, "ESC quit", C_WHITE, 0)
    gfx_flush()
    print("DOOM2 died sector " + str(LV + 1) + " score " + str(SC))
    while 1:
        e = getkey()
        if e == 114:
            if load_game() == 0:
                load_level(LV)
                HP = 100
                AM = 40
                STATE = 2
            return
        if e == 27:
            QUIT = 1
            return
        if e == 13:
            STATE = 0
            return
        sleep_ms(5)

def show_clear():
    gfx_clear(0)
    gfx_text(44, 34, "SECTOR " + str(LV + 1) + " CLEAR", C_HP, 0)
    gfx_text(60, 54, LEVEL_NAMES[LV], C_DIM, 0)
    gfx_text(60, 70, "score " + str(SC), C_WHITE, 0)
    gfx_text(40, 96, "ENTER next sector", C_WHITE, 0)
    gfx_flush()
    print("DOOM2 sector " + str(LV + 1) + " clear score " + str(SC))
    while 1:
        e = getkey()
        if e == 27:
            QUIT = 1
            return
        if e == 13 or e == 32:
            break
        sleep_ms(5)
    LV = LV + 1
    if LV >= len(MAPS):
        STATE = 5
    else:
        load_level(LV)
        save_game()
        STATE = 1

def show_victory():
    gfx_clear(0)
    draw_page(ENDING, 26, C_WHITE)
    gfx_text(60, 86, "score " + str(SC), C_AM, 0)
    gfx_text(36, 110, "ESC back to terminal", C_DIM, 0)
    gfx_flush()
    print("DOOM2 victory score " + str(SC))
    remove(SAVE_PATH)
    while 1:
        e = getkey()
        if e == 27 or e == 13 or e == 32:
            QUIT = 1
            return
        sleep_ms(5)

# ---------------- test / benchmark mode ----------------
def pick_spot(ex, ey):
    # 在敌人四周找一个可站且有视线的点（测试用：把玩家挪过去）
    for k in range(4):
        a = k * 1.5708
        sx = ex + cos(a) * 1.7
        sy = ey + sin(a) * 1.7
        if gfx_walk(sx, sy) == 1 and gfx_los(sx, sy, ex, ey) == 1:
            PX = sx
            PY = sy
            return 1
    return 0

def sample_art():
    out = []
    for r in range(17):
        line = []
        for c in range(30):
            col = gfx_get(c * 8 + 4, r * 8 + 4)
            rr = col // 2048
            rem = col - rr * 2048
            gg = rem // 32
            bb = rem - gg * 32
            ch = "#"
            if col == 0:
                ch = " "
            elif rr > 22 and gg < 24 and bb < 24:
                ch = "E"
            elif rr > 20 and gg > 20 and bb > 20:
                ch = "W"
            elif rr > 14 and gg > 14 and bb > 14:
                ch = "G"
            elif bb > rr:
                ch = "."
            line.append(ch)
        out.append(join(line))
    return out

def run_test():
    gfx_mode(1)
    init_tex()
    new_game()
    DT = 0.033
    gfx_maze(PX, PY, PA, 0.0)
    gfx_flush()
    # 版面自检：标题页文本不得越过底边 y>=114 或右边 x>=236（8×8 字模）
    gfx_clear(0)
    draw_page(TITLE, 34, C_WHITE)
    OOB = 0
    for yy in range(114, 135):
        for xx in range(0, 240):
            if gfx_get(xx, yy) != 0:
                OOB = OOB + 1
    for yy in range(0, 114):
        for xx in range(236, 240):
            if gfx_get(xx, yy) != 0:
                OOB = OOB + 1
    MLINE = 0
    for i in range(len(TITLE)):
        if len(TITLE[i]) > MLINE:
            MLINE = len(TITLE[i])
    print("doom title_oob " + str(OOB) + " lines " + str(len(TITLE)) + " maxlen " + str(MLINE))
    t0 = ticks_us()
    for i in range(10):
        gfx_maze(PX, PY, PA, 0.0)
    t1 = ticks_us()
    MAZE_US = (t1 - t0) // 10
    t0 = ticks_us()
    for i in range(10):
        gfx_billboard(0, EX[0], EY[0], 0.85, 0.0)
    t1 = ticks_us()
    BILL_US = (t1 - t0) // 10
    t0 = ticks_us()
    for i in range(6):
        gfx_flush()
    t1 = ticks_us()
    FLUSH_US = (t1 - t0) // 6
    t0 = ticks_us()
    for i in range(10):
        render_all(0)
    t1 = ticks_us()
    REND_US = (t1 - t0) // 10
    t0 = ticks_us()
    for i in range(10):
        do_move(1, 0, 0.0)
        update_enemies(DT)
        update_shots(DT)
        update_items()
    t1 = ticks_us()
    LOGIC_US = (t1 - t0) // 10
    NF = 60
    t0 = ticks_us()
    for f in range(NF):
        if f == 10 or f == 20 or f == 30:
            do_fire()
        do_move(1, 0, 0.0)
        update_enemies(DT)
        update_shots(DT)
        update_items()
        if FLASH > 0.0:
            FLASH = FLASH - DT
        if HURT > 0.0:
            HURT = HURT - DT
        if SHOT_CD > 0.0:
            SHOT_CD = SHOT_CD - DT
        if SAVET > 0.0:
            SAVET = SAVET - DT
        render_all(0)
        sleep_ms(1)
    t1 = ticks_us()
    FRAME_US = (t1 - t0) // NF
    # 取景：回到出生点重新渲染（ASCII 画是稳定的入口走廊视野）
    PX = SPX[0]
    PY = SPY[0]
    PA = SPA[0]
    render_all(0)
    ART = sample_art()
    # 命中/击杀验证：把玩家挪到某个敌人旁边（有视线的位置），转过去连开 3 枪
    tgt = -1
    for i in range(NE_MAX):
        if EAL[i] == 1:
            if pick_spot(EX[i], EY[i]) == 1:
                PA = atan2(EY[i] - PY, EX[i] - PX)
                tgt = i
                break
    if tgt >= 0:
        SHOT_CD = 0.0
        do_fire()
        SHOT_CD = 0.0
        do_fire()
        SHOT_CD = 0.0
        do_fire()
    alive0 = 0
    for i in range(NE_MAX):
        if EAL[i] == 1:
            alive0 = alive0 + 1
    # 远程敌人验证：站到远程敌人附近跑 1.2 秒逻辑，看是否发等离子弹
    rng_ok = 0
    for i in range(NE_MAX):
        if EAL[i] == 1 and ET[i] == 1:
            rng_ok = 1
            if pick_spot(EX[i], EY[i]) == 1:
                for f in range(12):
                    update_enemies(0.1)
                    update_shots(0.1)
    shots = 0
    for j in range(NP_MAX):
        if QAL[j] == 1:
            shots = shots + 1
    hit_ok = 0
    if tgt >= 0:
        if EAL[tgt] == 0 or EHP[tgt] < 100:
            hit_ok = 1
    # 关卡切换验证：三张地图都能加载、出生点可站、敌人/道具表非空（表越界会在设备端报错）
    lv_ok = 0
    for lv in range(len(MAPS)):
        load_level(lv)
        ne = 0
        ni = 0
        for i in range(NE_MAX):
            if EAL[i] == 1:
                ne = ne + 1
        for i in range(NI_MAX):
            if IAL[i] == 1:
                ni = ni + 1
        if ne > 0 and ni > 0 and gfx_walk(SPX[lv], SPY[lv]) == 1:
            lv_ok = lv_ok + 1
    load_level(0)
    # 存档往返验证（用测试档 B:\GAMES\DOOMT.SAV，不动玩家存档）
    SAVE_PATH = "B:\\GAMES\\DOOMT.SAV"
    hp_saved = HP
    sc_saved = SC
    save_game()
    HP = 42
    SC = 999999
    r = load_game()
    save_ok = 0
    if r == 1 and HP == hp_saved and SC == sc_saved:
        save_ok = 1
    HP = hp_saved
    SC = sc_saved
    remove("B:\\GAMES\\DOOMT.SAV")
    SAVE_PATH = "B:\\GAMES\\DOOM.SAV"
    gfx_mode(0)
    gfx_clear(0)
    write_text("A:\\dev\\console", "\n")
    print("doom target " + str(tgt) + " alive " + str(alive0) + " score " + str(SC) + " hit " + str(hit_ok))
    print("doom levels " + str(len(MAPS)) + " lv_ok " + str(lv_ok) + " map " + str(MW) + "x" + str(MH) + " sector " + str(LV + 1) + " ranged " + str(rng_ok))
    print("doom maze_us " + str(MAZE_US) + " bill_us " + str(BILL_US) + " flush_us " + str(FLUSH_US))
    print("doom rend_us " + str(REND_US) + " logic_us " + str(LOGIC_US))
    print("doom frame_us " + str(FRAME_US) + " fps " + str(1000000 // FRAME_US))
    print("doom hp " + str(HP) + " ammo " + str(AM) + " fired " + str(FIRED) + " live_shots " + str(shots) + " save_ok " + str(save_ok))
    for i in range(17):
        print(ART[i])

# ---------------- play ----------------
def do_frame():
    while 1:
        e = getkey()
        if e == 0:
            break
        if e == 27:
            save_game()
            QUIT = 1
        if e == 32 or e == 13:
            FIREQ = 1
        if e == 102:
            save_game()
        if e == 114:
            if load_game() == 0:
                new_game()
        if e == 119:
            KMV = 1
        if e == 115:
            KMV = -1
        if e == 100:
            KSG = 1
        if e == 97:
            KSG = -1
        if e == 113:
            KTU = -1
        if e == 101:
            KTU = 1
    if QUIT == 1 or STATE != 2:
        return
    tnow = ticks_us()
    dt = (tnow - TLAST) / 1000000.0
    TLAST = tnow
    if dt > 0.08:
        dt = 0.08
    if dt < 0.0:
        dt = 0.0
    DT = dt
    TSECS = TSECS + dt
    mv = 0
    sg = 0
    tu = 0
    if keydown(119) == 1:
        mv = 1
    if keydown(115) == 1:
        mv = -1
    if keydown(100) == 1:
        sg = 1
    if keydown(97) == 1:
        sg = -1
    if keydown(113) == 1 or keydown(303) == 1:
        tu = -1
    if keydown(101) == 1 or keydown(304) == 1:
        tu = 1
    if keydown(32) == 1 or keydown(13) == 1:
        FIREQ = 1
    if mv == 0:
        mv = KMV
    if sg == 0:
        sg = KSG
    if tu == 0:
        tu = KTU
    KMV = 0
    KSG = 0
    KTU = 0
    do_move(mv, sg, tu)
    if FIREQ == 1:
        FIREQ = 0
        do_fire()
    update_enemies(dt)
    update_shots(dt)
    update_items()
    if FLASH > 0.0:
        FLASH = FLASH - dt
    if HURT > 0.0:
        HURT = HURT - dt
    if SHOT_CD > 0.0:
        SHOT_CD = SHOT_CD - dt
    if SAVET > 0.0:
        SAVET = SAVET - dt
    if HP <= 0:
        HP = 0
        STATE = 3
        beep(90, 400)
    else:
        alive = 0
        for i in range(NE_MAX):
            if EAL[i] == 1:
                alive = 1
        if alive == 0:
            STATE = 4
    render_all(FPS)
    FRAMES = FRAMES + 1
    if tnow - TWIN > 400000:
        FPS = FRAMES * 1000000 // (tnow - TWIN)
        FRAMES = 0
        TWIN = tnow
    sleep_ms(1)

def run_play():
    gfx_mode(1)
    init_tex()
    TLAST = ticks_us()
    TWIN = TLAST
    FRAMES = 0
    FPS = 0
    STATE = 0
    QUIT = 0
    while QUIT == 0:
        if STATE == 0:
            show_title()
        elif STATE == 1:
            show_brief()
            if QUIT == 0:
                STATE = 2
                TLAST = ticks_us()
                TWIN = TLAST
                FRAMES = 0
        elif STATE == 2:
            do_frame()
        elif STATE == 3:
            show_dead()
        elif STATE == 4:
            show_clear()
        elif STATE == 5:
            show_victory()
    gfx_mode(0)
    gfx_clear(0)
    write_text("A:\\dev\\console", "\n")
    print("DOOM2 exit sector " + str(LV + 1) + " score " + str(SC) + " hp " + str(HP))

# ---------------- entry ----------------
MODE = "play"
if len(ARGV) > 1:
    if ARGV[1] == "test":
        MODE = "test"
if MODE == "test":
    run_test()
else:
    run_play()
