#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include "config.h"

// 终端层：字符网格（文本模式）或像素直接绘制（图形模式），并镜像到串口
void term_begin();
void term_clear();
void term_setColor(uint16_t fg, uint16_t bg = COL_BLACK);
void term_goto(int col, int row);
int term_col();
int term_row();
int term_cols();
int term_rows();
void term_putc(char c);
void term_puts(const char *s);
void term_printf(const char *fmt, ...);
void term_flush();
void term_scroll(int lines = 1);

// 终端输出锁（递归互斥）：多任务并发打印时保证整行不被别的任务插入（term_* 内部已自动加锁）
void term_lock();
void term_unlock();

// 输出捕获（给 CCEDIT 图形 IDE 把编译器/程序的输出收进面板用）：
// 装了 sink 后 term_putc 不再画屏，而是把字符交给 sink（仍镜像到串口）；fn=nullptr 解除
typedef void (*TermSinkFn)(void *ctx, const char *data, size_t len);
void term_set_sink(TermSinkFn fn, void *ctx);
