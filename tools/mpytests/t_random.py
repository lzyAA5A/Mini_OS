import random
random.seed(42)
a = random.random()
print("r1", a >= 0, a < 1)
random.seed(42)
b = random.random()
print("repro", a == b)
c = random.randint(1, 6)
print("randint", c >= 1, c <= 6)
v = 0
seq = [10, 20, 30]
k = 0
while k < 20:
    x = random.choice(seq)
    if x == 10 or x == 20 or x == 30:
        v += 1
    k += 1
print("choice", v)
random.seed(7)
lst = [1, 2, 3, 4, 5]
random.shuffle(lst)
s = 0
i = 0
while i < len(lst):
    s += lst[i]
    i += 1
print("shuffle_sum", s)
print("uniform", random.uniform(0, 1) >= 0)
