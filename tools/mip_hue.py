"""分析内置砖墙纹理 + mip 混合在 perp 变化时的颜色/色相变化。"""


def clampi(v, lo, hi):
    return lo if v < lo else (hi if v > hi else v)


def pk(r, g, b):
    r = clampi(r, 0, 255)
    g = clampi(g, 0, 255)
    b = clampi(b, 0, 255)
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def unpack(c):
    return ((c >> 11) & 31, (c >> 5) & 63, c & 31)


def make_deftex():
    t = [0] * 1024
    for y in range(32):
        for x in range(32):
            row = y >> 4
            off = 8 if (row & 1) else 0
            bx = (x + off) & 15
            by = y & 15
            if by < 2 or bx < 2:
                r, g, b = 94, 84, 72
            else:
                bid = (((x + off) >> 4) * 3 + row) & 7
                v = (bid * 5) & 15
                r, g, b = 122 + v, 100 + v, 80 + v
                d = 14 - by
                if d > 0:
                    r += d // 3
                    g += d // 3
                    b += d // 4
            t[y * 32 + x] = pk(r, g, b)
    return t


def mipify(t, w, h):
    out = [0] * (w // 2 * h // 2)
    for y in range(h // 2):
        for x in range(w // 2):
            r = g = b = 0
            for dy in range(2):
                for dx in range(2):
                    c = t[(y * 2 + dy) * w + x * 2 + dx]
                    rr, gg, bb = unpack(c)
                    r += rr * 255 // 31
                    g += gg * 255 // 63
                    b += bb * 255 // 31
            out[y * (w // 2) + x] = pk(r // 4, g // 4, b // 4)
    return out


def shade(c, s8):
    r, g, b = unpack(c)
    r5 = (r * s8) >> 8
    g6 = (g * s8) >> 8
    b5 = (b * s8) >> 8
    return (clampi(r5, 0, 31), clampi(g6, 0, 63), clampi(b5, 0, 31))


def look(perp, wallX, lbl):
    lod = (perp - 1.0) * 1.25
    lod = clampi(lod, 0.0, 2.0)
    li = int(lod)
    if li > 1:
        li = 1
    wb = int((lod - li) * 256)
    if li == 0:
        tA, wA, hA = deftex, 32, 32
        tB, wB, hB = mip1, 16, 16
    else:
        tA, wA, hA = mip1, 16, 16
        tB, wB, hB = mip2, 8, 8
    txA = clampi(int(wallX * wA), 0, wA - 1)
    txB = clampi(int(wallX * wB), 0, wB - 1)
    if wb != 0:
        if wb < 40:
            wb = 0
        elif wb > 216:
            tA, wA, hA = tB, wB, hB
            txA = txB
            wb = 0
    sh = 1.25 - perp * 0.26
    sh = clampi(sh, 0.40, 1.0)
    s8 = int(sh * 256)
    # 取砖面中间一行（vn=0.5 附近）
    vn = 0.5
    tyA = clampi(int(vn * hA), 0, hA - 1)
    tyB = clampi(int(vn * hB), 0, hB - 1)
    c = tA[tyA * wA + txA]
    if wb == 0:
        r, g, b = shade(c, s8)
    else:
        cB = tB[tyB * wB + txB]
        a = unpack(c)
        bb_ = unpack(cB)
        ia = 256 - wb
        r = ((a[0] * ia + bb_[0] * wb) >> 8)
        g = ((a[1] * ia + bb_[1] * wb) >> 8)
        b = ((a[2] * ia + bb_[2] * wb) >> 8)
        r = clampi((r * s8) >> 8, 0, 31)
        g = clampi((g * s8) >> 8, 0, 63)
        b = clampi((b * s8) >> 8, 0, 31)
    # 转回 8bit 记法
    rr, gg, bb = r * 255 // 31, g * 255 // 63, b * 255 // 31
    print("%s perp=%.2f lod=%.2f li=%d wb=%3d   rgb8=(%3d,%3d,%3d)  0x%04X"
          % (lbl, perp, lod, li, wb, rr, gg, bb, (r << 11) | (g << 5) | b))


deftex = make_deftex()
mip1 = mipify(deftex, 32, 32)
mip2 = mipify(mip1, 16, 16)
for wx in (0.10, 0.30, 0.70):
    print("--- wallX = %.2f ---" % wx)
    for i in range(1, 26):
        look(i * 0.1, wx, "")
