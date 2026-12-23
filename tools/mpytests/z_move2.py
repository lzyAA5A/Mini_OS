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
moves = [0, 0, 0, 0, 1, 1, 1, 2, 2, 3, 3]
print("n", len(moves), moves)
i = 0
while i < len(moves):
    r = move(b, 999, 0, moves[i])
    h = b[0]
    print("step", i, moves[i], r, h % COLS, h // COLS)
    if r < 0:
        break
    i += 1
