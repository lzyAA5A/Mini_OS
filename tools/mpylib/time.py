# MiniPython time (A:\MPYLIB\time.py)
# 本机没有 RTC 电池走时/网络对时：time() 为开机以来的秒数（esp_timer 64 位微秒）。
# 未移植（无 tuple/struct_time）：localtime/gmtime/mktime。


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
