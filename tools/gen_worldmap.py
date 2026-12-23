"""Generate a 72x36 ASCII equirectangular world map ('#' land, ' ' ocean).

Usage: python gen_worldmap.py [outfile]
Prints the 36 rows (72 chars each) and writes them to outfile (default worldmap.txt).
Polygons are rough lat/lon outlines; enough for a rotating globe texture.
"""

# (lon, lat) polygons; lon -180..180, lat -90..90
POLYS = [
    # North America
    [(-168, 65), (-160, 71), (-140, 70), (-125, 70), (-95, 72), (-80, 70), (-60, 60),
     (-55, 50), (-65, 45), (-70, 42), (-75, 35), (-81, 25), (-90, 29), (-97, 26),
     (-105, 20), (-110, 23), (-118, 32), (-125, 40), (-130, 55), (-150, 60)],
    # Greenland
    [(-55, 60), (-45, 75), (-25, 82), (-20, 70), (-35, 60)],
    # South America
    [(-80, 10), (-70, 12), (-60, 5), (-50, 0), (-35, -5), (-38, -15), (-48, -25),
     (-58, -35), (-65, -45), (-72, -52), (-75, -45), (-72, -30), (-80, -15)],
    # Europe
    [(-10, 36), (-5, 43), (0, 50), (10, 55), (20, 70), (35, 70), (40, 55), (40, 45),
     (30, 40), (20, 40), (10, 38), (0, 36)],
    # Africa
    [(-17, 15), (-10, 20), (0, 25), (10, 32), (25, 32), (35, 30), (42, 12), (50, 10),
     (42, -5), (40, -20), (30, -30), (20, -35), (15, -25), (12, -5), (8, 5), (-10, 5)],
    # Asia
    [(40, 70), (60, 75), (100, 75), (140, 70), (170, 65), (180, 60), (160, 50),
     (140, 45), (130, 35), (122, 25), (110, 20), (100, 10), (95, 5), (90, 20),
     (80, 25), (70, 22), (62, 25), (55, 15), (45, 12), (40, 25), (35, 30), (40, 45),
     (40, 55)],
    # India
    [(68, 8), (88, 8), (92, 22), (78, 30), (70, 22)],
    # Indonesia / SE Asia islands
    [(98, 5), (110, 5), (118, 0), (132, -2), (140, -8), (125, -9), (110, -7), (100, -2)],
    # Australia
    [(114, -22), (122, -18), (130, -12), (142, -11), (153, -25), (150, -38),
     (140, -38), (125, -33)],
    # New Zealand
    [(170, -35), (176, -46), (170, -47), (166, -42)],
    # Japan
    [(130, 31), (142, 40), (146, 44), (140, 36)],
]


def inside(lon, lat, poly):
    n = len(poly)
    j = n - 1
    c = False
    for i in range(n):
        xi, yi = poly[i]
        xj, yj = poly[j]
        if (yi > lat) != (yj > lat):
            xcross = (xj - xi) * (lat - yi) / (yj - yi) + xi
            if lon < xcross:
                c = not c
        j = i
    return c


def main():
    out = []
    W, H = 72, 36
    for r in range(H):
        lat = 90 - (r * 5 + 2.5)
        row = []
        for c in range(W):
            lon = -180 + (c * 5 + 2.5)
            land = False
            if lat <= -66:
                land = True
            else:
                for p in POLYS:
                    if inside(lon, lat, p):
                        land = True
                        break
            row.append("#" if land else " ")
        out.append("".join(row))
    text = "\n".join(out)
    path = sys.argv[1] if len(sys.argv) > 1 else "worldmap.txt"
    with open(path, "w") as f:
        f.write(text + "\n")
    for i, line in enumerate(out):
        print("%02d|%s|" % (i, line))


if __name__ == "__main__":
    import sys
    main()
