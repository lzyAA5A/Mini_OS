#pragma once
// Mini_OS 全局配置常量
#ifndef MINIOS_VERSION
#define MINIOS_VERSION "1.0.0"
#endif

#define MINIOS_SYSTEMVER 1.0f

// 物理屏 (Cardputer ST7789V2)
#define PANEL_W 240
#define PANEL_H 135

// 基础字模 8x8 单元格（5x7 点阵）
#define FONT_W 8
#define FONT_H 8
#define MAX_COLS 30
#define MAX_ROWS 17
#define MAX_CELLS (MAX_COLS * MAX_ROWS)

// 处理器声明里的内存字段: 最低系统版本 (minver) + 内存需求 (KB)
// 软内存池（setupinfo memsize）默认/上限 400KB（总内存严格按 setupinfo，不得超过此上限）；
// 进程申明上限在交换区启用后可到 1024KB（超出物理软池的部分走 swap）
#define EXE_DEFAULT_MEM_KB 60
#define SYS_MEM_MAX_KB 400
#define EXE_MAX_MEM_KB 1024

// 进程表
#define PROC_MAX 8

// 常用颜色 (RGB565)
#define COL_BLACK 0x0000
#define COL_WHITE 0xFFFF
#define COL_CYAN 0x07FF
#define COL_YELLOW 0xFFE0
#define COL_GREEN 0x07E0
#define COL_RED 0xF800
#define COL_GRAY 0x8410
#define COL_DIM 0xC618
