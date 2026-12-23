import time
t = time.gmtime(0)
print("t0", t)
print("fmt", time.strftime("%Y-%m-%d %H:%M:%S", t))
t2 = time.gmtime(1700000000)
print("t2", t2)
print("fmt2", time.strftime("%Y-%m-%d", t2), time.mktime(t2))
print("now", time.strftime("%H:%M:%S", time.gmtime()), time.ticks_add(1, 2))
