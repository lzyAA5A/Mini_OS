COLS = 30
def move(body, food, score, d):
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
    if hc < 1 or hc > COLS - 2 or hr < 1 or hr > 15:
        return -1
    nh = hr * COLS + hc
    if nh in body:
        return -1
    body.insert(0, nh)
    if nh == food:
        return score + 1
    body.pop()
    return score
b = []
b.append(8 * COLS + 13)
b.append(8 * COLS + 12)
b.append(8 * COLS + 11)
r = move(b, 8 * COLS + 14, 0, 0)
print("eat", r, len(b), b[0])
b2 = []
b2.append(8 * COLS + 13)
b2.append(8 * COLS + 12)
b2.append(8 * COLS + 11)
k = 0
r2 = 0
while k < 20:
    r2 = move(b2, 999, 0, 1)
    if r2 < 0:
        break
    k += 1
print("wall down steps", k, "r", r2, "len", len(b2))
b3 = []
b3.append(8 * COLS + 13)
b3.append(8 * COLS + 12)
b3.append(8 * COLS + 11)
k = 0
r3 = 0
while k < 30:
    r3 = move(b3, 999, 0, 0)
    if r3 < 0:
        break
    k += 1
print("wall right steps", k, "r", r3, "len", len(b3))
