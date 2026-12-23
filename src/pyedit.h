#pragma once
#include "proc.h"

// PYEDIT.EXE：MiniPython 图形 IDE（帧缓冲 240x135，8x8 字格 30 列 x 16 行）
//   语法高亮（关键字/内建/函数/变量/字符串/注释/数字）+ 彩虹括号
//   自动缩进（行尾 ':' 自动 +4，else/elif/except/finally 自动回退一级）+ 括号/引号自动配对
//   Ctrl+S 保存；Ctrl+R 保存并运行（输出面板）；Ctrl+T 进 MiniPython 终端（REPL）
int pyedit_proc_entry(Proc *p, void *argv);
