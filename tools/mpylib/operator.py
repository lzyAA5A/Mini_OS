# operator (A:\MPYLIB\operator.py) — 运算的函数形式
# 未移植：attrgetter/itemgetter/methodcaller（无函数值与高阶层）、and_/or_（MiniPython 的 and/or 返回 0/1）。


def add(a, b):
    return a + b


def sub(a, b):
    return a - b


def mul(a, b):
    return a * b


def truediv(a, b):
    return a / b


def floordiv(a, b):
    return a // b


def mod(a, b):
    return a % b


def neg(a):
    return -a


def pos(a):
    return +a


def not_(a):
    return not a


def truth(a):
    if a:
        return 1
    return 0


def is_(a, b):
    if a == b:
        return 1
    return 0


def is_not(a, b):
    if a != b:
        return 1
    return 0


def abs_(a):
    return abs(a)


def eq(a, b):
    return a == b


def ne(a, b):
    return a != b


def lt(a, b):
    return a < b


def le(a, b):
    return a <= b


def gt(a, b):
    return a > b


def ge(a, b):
    return a >= b


def concat(a, b):
    return a + b


def contains(a, b):
    return b in a


def indexOf(a, b):
    return a.find(b)
