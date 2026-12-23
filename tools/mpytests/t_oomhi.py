# minver:1.0 mem:200KB
# 后台 OOM 测试：申明 200KB 却去占 400KB -> 被 OOM 杀掉（不影响别的任务）
print("oomhi alloc 400 KB (limit 200)")
i = 0
while i < 400:
    s = "0123456789" * 100
    i += 1
print("oomhi should not print")
