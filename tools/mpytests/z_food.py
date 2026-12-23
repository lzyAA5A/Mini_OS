import random
COLS = 30
def place(body):
    while True:
        r = random.randrange(1, 16)
        c = random.randrange(1, 29)
        idx = r * COLS + c
        if idx in body:
            continue
        return idx
random.seed(42)
print("food", place([0, 1, 2]))
