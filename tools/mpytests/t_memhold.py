# minver:1.0 mem:800KB
# 多任务/swap 测试：占住软内存（每轮字符串 1000B 计费），然后长睡等 KILL
# 用法：START A:\MPYT\t_memhold.py <KB> [tag]
kb = 300
if len(ARGV) > 1:
    kb = int(ARGV[1])
tag = "hold"
if len(ARGV) > 2:
    tag = ARGV[2]
print(tag, "alloc", kb, "KB")
i = 0
while i < kb:
    s = "0123456789" * 100
    i += 1
    if i == kb // 2:
        print(tag, "half", i, "KB")
print(tag, "ready", kb, "KB")
while True:
    sleep_ms(50)
print(tag, "exit")
