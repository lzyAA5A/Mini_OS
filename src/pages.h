#pragma once
#include <stdint.h>
#include "config.h"

// 终端页面：10 张可切换的屏幕（Opt+1..9 → 页 1..9，Opt+0 → 页 10；串口 ESC+数字 同样走这里）
// 每页有自己独立的 30×17 文本网格快照（未用过的页 = 空白 + 顶部 cwd 提示符），
// 切页只换显示，输入仍是同一个 shell。
#define TERM_PAGES 10

void pages_begin();
// 切换到 page（1..TERM_PAGES）：
//  - shell 空闲（当前页就是 shell 的页）：真正切页（保存当前页 / 恢复目标页，各自独立内容）
//  - 有前台程序在跑（文本程序或图形程序）：只切"视图"（叠加层），不改任何页的网格
bool pages_switch(int page);
int pages_current();  // 当前页号 1..TERM_PAGES
bool pages_overlay_active();  // 是否正在显示终端页叠加层
void pages_overlay_close();   // 关闭叠加层，回到程序/shell 画面
// 前台程序（进程）独占文本网格的计数：shell 在 proc_spawn 前 enter、proc_wait 后 exit
void pages_app_enter();
void pages_app_exit();
