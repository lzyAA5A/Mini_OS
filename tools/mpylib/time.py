# MiniPython time (A:\MPYLIB\time.py)
# 本机没有 RTC 电池走时/网络对时：time() 为开机以来的秒数（esp_timer 64 位微秒）。
# 因此 gmtime/localtime 把"开机秒数"当作 1970-01-01 00:00:00 UTC 起的秒数换算
# （即 1970-01-01 + uptime），返回 8 元素列表：
#   [年, 月, 日, 时, 分, 秒, 星期(0=周一..6=周日, 1970-01-01=周四), 一年中的第几天(1..366)]
# mktime(t) 是它的逆运算；strftime(fmt, t) 支持 %Y %y %m %d %H %M %S %j %w %%
# （%w 按 C 惯例 0=周日；t[6] 是 0=周一，需要时自行换算）。
def time():
    return time()


def ticks_ms():
    return ticks_ms()


def ticks_us():
    return ticks_us()


def ticks_add(ticks, delta):
    return ticks + delta


def ticks_diff(end, start):
    return end - start


def sleep(seconds):
    sleep(seconds)


def sleep_ms(ms):
    sleep_ms(ms)


def sleep_us(us):
    sleep_us(us)


def _civil_to_days(y, m, d):
    yy = y
    if m <= 2:
        yy = yy - 1
    era = yy // 400
    yoe = yy - era * 400
    mp = m - 3
    if m <= 2:
        mp = m + 9
    doy = (153 * mp + 2) // 5 + d - 1
    doe = yoe * 365 + yoe // 4 - yoe // 100 + doy
    return era * 146097 + doe - 719468


def _days_to_civil(z):
    z = z + 719468
    era = z // 146097
    doe = z - era * 146097
    yoe = (doe - doe // 1460 + doe // 36524 - doe // 146096) // 365
    y = yoe + era * 400
    doy = doe - (365 * yoe + yoe // 4 - yoe // 100)
    mp = (5 * doy + 2) // 153
    d = doy - (153 * mp + 2) // 5 + 1
    m = mp + 3
    if mp >= 10:
        m = mp - 9
    if m <= 2:
        y += 1
    return [y, m, d]


def _from_secs(secs):
    s = int(secs)  # time() 内建返回 double（带小数秒），这里取整秒
    days = s // 86400
    rem = s - days * 86400
    ymd = _days_to_civil(days)
    hour = rem // 3600
    minute = (rem // 60) % 60
    second = rem % 60
    wd = (days + 3) % 7
    yd = days - _civil_to_days(ymd[0], 1, 1) + 1
    return [ymd[0], ymd[1], ymd[2], hour, minute, second, wd, yd]


def gmtime(secs=None):
    if secs == None:
        secs = time()
    return _from_secs(secs)


def localtime(secs=None):
    return gmtime(secs)


def mktime(t):
    days = _civil_to_days(t[0], t[1], t[2])
    return days * 86400 + t[3] * 3600 + t[4] * 60 + t[5]


def _pad2(v):
    if v < 0:
        v = -v
    if v < 10:
        return "0" + str(v)
    return str(v)


def _padn(v, n):
    r = str(v)
    while len(r) < n:
        r = "0" + r
    return r


def strftime(fmt, t):
    r = ""
    i = 0
    n = len(fmt)
    while i < n:
        ch = fmt[i]
        if ch == "%" and i + 1 < n:
            i += 1
            c = fmt[i]
            if c == "Y":
                r = r + _padn(t[0], 4)
            elif c == "y":
                r = r + _pad2(t[0] % 100)
            elif c == "m":
                r = r + _pad2(t[1])
            elif c == "d":
                r = r + _pad2(t[2])
            elif c == "H":
                r = r + _pad2(t[3])
            elif c == "M":
                r = r + _pad2(t[4])
            elif c == "S":
                r = r + _pad2(t[5])
            elif c == "j":
                r = r + _padn(t[7], 3)
            elif c == "w":
                r = r + str((t[6] + 1) % 7)
            elif c == "%":
                r = r + "%"
            else:
                r = r + "%" + c
        else:
            r = r + ch
        i += 1
    return r
