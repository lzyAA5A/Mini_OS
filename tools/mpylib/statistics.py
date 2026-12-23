# statistics (A:\MPYLIB\statistics.py) — 基础统计（输入是列表）
#   sum(data)  mean(data)  median(data)  mode(data)
#   pvariance(data[, xbar])  variance(data[, xbar])   （总体 / 样本）
#   pstdev(data[, xbar])     stdev(data[, xbar])
#   min/max 是内建函数；sorted_asc(data) 返回升序副本
def sum(data):
    s = 0
    i = 0
    while i < len(data):
        s = s + data[i]
        i += 1
    return s


def sorted_asc(data):
    a = []
    i = 0
    while i < len(data):
        a.append(data[i])
        i += 1
    a.sort()
    return a


def mean(data):
    if len(data) == 0:
        error("StatisticsError: data is empty")
    return sum(data) / len(data)


def median(data):
    if len(data) == 0:
        error("StatisticsError: data is empty")
    a = sorted_asc(data)
    n = len(a)
    if n % 2 == 1:
        return a[n // 2]
    return (a[n // 2 - 1] + a[n // 2]) / 2


def mode(data):
    n = len(data)
    if n == 0:
        error("StatisticsError: data is empty")
    best = data[0]
    bestc = 0
    i = 0
    while i < n:
        c = 0
        j = 0
        while j < n:
            if data[j] == data[i]:
                c += 1
            j += 1
        if c > bestc:
            bestc = c
            best = data[i]
        i += 1
    return best


def pvariance(data, xbar=None):
    n = len(data)
    if n == 0:
        error("StatisticsError: data is empty")
    if xbar == None:
        xbar = mean(data)
    s = 0.0
    i = 0
    while i < n:
        d = data[i] - xbar
        s = s + d * d
        i += 1
    return s / n


def variance(data, xbar=None):
    n = len(data)
    if n < 2:
        error("StatisticsError: variance requires at least 2 data points")
    if xbar == None:
        xbar = mean(data)
    s = 0.0
    i = 0
    while i < n:
        d = data[i] - xbar
        s = s + d * d
        i += 1
    return s / (n - 1)


def pstdev(data, xbar=None):
    return pvariance(data, xbar) ** 0.5


def stdev(data, xbar=None):
    return variance(data, xbar) ** 0.5
