# bisect (A:\MPYLIB\bisect.py) — 有序列表二分查找/插入
# MicroPython 的模块里 insort 是 insort_right 的别名；MiniPython 没有函数别名（无函数值），
# 所以 insort 单独定义一个同样的函数。


def bisect_left(a, x, lo=0, hi=None):
    if hi == None:
        hi = len(a)
    while lo < hi:
        mid = (lo + hi) // 2
        if a[mid] < x:
            lo = mid + 1
        else:
            hi = mid
    return lo


def bisect_right(a, x, lo=0, hi=None):
    if hi == None:
        hi = len(a)
    while lo < hi:
        mid = (lo + hi) // 2
        if x < a[mid]:
            hi = mid
        else:
            lo = mid + 1
    return lo


def insort_left(a, x, lo=0, hi=None):
    i = bisect_left(a, x, lo, hi)
    a.insert(i, x)


def insort_right(a, x, lo=0, hi=None):
    i = bisect_right(a, x, lo, hi)
    a.insert(i, x)


def insort(a, x, lo=0, hi=None):
    i = bisect_right(a, x, lo, hi)
    a.insert(i, x)
