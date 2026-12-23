import time
a = time.ticks_ms()
print("ticks_nonneg", a >= 0)
time.sleep_ms(50)
b = time.ticks_ms()
print("elapsed", b - a >= 45)
time.sleep(0.05)
print("time_pos", time.time() >= 0)
print("ticks_add", time.ticks_add(1, 2), time.ticks_diff(10, 4))
