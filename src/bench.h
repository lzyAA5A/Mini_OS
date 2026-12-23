#pragma once
// Mini_OS BENCH —— ESP32-S3 性能基准（IPC / 运算速度 / 缓存延迟 / Flash 延迟）
// section: "" 或 "ALL"（全跑）或 CPU|ALU|MEM|FP|CACHE|FLASH（大小写不敏感）
// out(ctx, line): 每输出一行回调一次（line 以 '\n' 结尾）
void bench_run(const char *section, void (*out)(void *ctx, const char *line), void *ctx);
