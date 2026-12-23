# MiniPython random (A:\MPYLIB\random.py)
# 无位运算的线性同余（mod 2^31）；种子取自真随机源 urandom。
# 未移植（无位运算/bytes）：getrandbits(k) 逐位生成很慢，仅用于 randrange 内部与大 k 的兼容。
_state = 0
_seeded = 0
_M = 2147483648


def seed(a=None):
    if a == None:
        b = urandom(4)
        s = 0
        i = 0
        while i < 4:
            s = s * 256 + ord(b[i])
            i += 1
        s = s % _M
        if s == 0:
            s = 1
        _state = s
    else:
        s = int(a) % _M
        if s < 0:
            s += _M
        if s == 0:
            s = 1
        _state = s
    _seeded = 1


def _autoseed():
    if _seeded == 0:
        seed()


def _next():
    _state = (_state * 1103515245 + 12345) % _M
    return _state


def random():
    _autoseed()
    return _next() / 2147483648.0


def getrandbits(k):
    _autoseed()
    n = 0
    i = 0
    while i < k:
        n = n * 2 + _next() % 2
        i += 1
    return n


def randrange(start, stop=None, step=1):
    if stop == None:
        stop = start
        start = 0
    if step <= 0:
        error("ValueError: step must be positive")
    n = (stop - start + step - 1) // step
    if n <= 0:
        error("ValueError: empty range for randrange")
    _autoseed()
    return start + (_next() % n) * step


def randint(a, b):
    return randrange(a, b + 1)


def choice(seq):
    if len(seq) == 0:
        error("IndexError: empty sequence for choice")
    return seq[randrange(0, len(seq))]


def uniform(a, b):
    return a + (b - a) * random()


def shuffle(seq):
    n = len(seq)
    i = n - 1
    while i > 0:
        j = randrange(0, i + 1)
        t = seq[i]
        seq[i] = seq[j]
        seq[j] = t
        i -= 1
