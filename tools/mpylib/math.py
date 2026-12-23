# MiniPython math (A:\MPYLIB\math.py)
# 函数直接转调解释器内建；角度换算、isclose、整数组合数学用 MiniPython 写。
# 另外提供：factorial(n) comb(n, k) perm(n, k) gcd(a, b) lcm(a, b) prod(data) fsum(data)
# 未移植：frexp/ldexp/modf（无 tuple）、erf/gamma（无该内建）、复数（cmath）。
pi = 3.141592653589793
e = 2.718281828459045
tau = 6.283185307179586
inf = float("inf")
nan = float("nan")


def sqrt(x):
    return sqrt(x)


def exp(x):
    return exp(x)


def log(x):
    return log(x)


def log10(x):
    return log10(x)


def sin(x):
    return sin(x)


def cos(x):
    return cos(x)


def tan(x):
    return tan(x)


def asin(x):
    return asin(x)


def acos(x):
    return acos(x)


def atan(x):
    return atan(x)


def atan2(y, x):
    return atan2(y, x)


def pow(x, y):
    return pow(x, y)


def fmod(x, y):
    return fmod(x, y)


def copysign(x, y):
    return copysign(x, y)


def floor(x):
    return floor(x)


def ceil(x):
    return ceil(x)


def fabs(x):
    return fabs(x)


def trunc(x):
    return trunc(x)


def isfinite(x):
    return isfinite(x)


def isinf(x):
    return isinf(x)


def isnan(x):
    return isnan(x)


def degrees(x):
    return x * 57.29577951308232


def radians(x):
    return x * 0.017453292519943295


def isclose(a, b, rel_tol=0.000000001, abs_tol=0.0):
    if a == b:
        return True
    d = a - b
    if d < 0:
        d = -d
    m = a
    if m < 0:
        m = -m
    bb = b
    if bb < 0:
        bb = -bb
    if bb > m:
        m = bb
    if d <= rel_tol * m:
        return True
    if d <= abs_tol:
        return True
    return False


def factorial(n):
    if n < 0:
        error("ValueError: factorial() not defined for negative values")
    r = 1
    i = 2
    while i <= n:
        r = r * i
        i += 1
    return r


def comb(n, k):
    if k < 0 or k > n:
        return 0
    kk = k
    if kk > n - kk:
        kk = n - kk
    r = 1
    i = 1
    while i <= kk:
        r = r * (n - kk + i) // i
        i += 1
    return r


def perm(n, k=None):
    if k == None:
        return factorial(n)
    if k < 0 or k > n:
        return 0
    r = 1
    i = 0
    while i < k:
        r = r * (n - i)
        i += 1
    return r


def gcd(a, b):
    x = a
    if x < 0:
        x = -x
    y = b
    if y < 0:
        y = -y
    while y != 0:
        t = x % y
        x = y
        y = t
    return x


def lcm(a, b):
    x = a
    if x < 0:
        x = -x
    y = b
    if y < 0:
        y = -y
    if x == 0 or y == 0:
        return 0
    return x // gcd(x, y) * y


def prod(data):
    r = 1
    i = 0
    while i < len(data):
        r = r * data[i]
        i += 1
    return r


def fsum(data):
    s = 0.0
    i = 0
    while i < len(data):
        s = s + data[i]
        i += 1
    return s
