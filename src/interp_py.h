#pragma once
#include "proc.h"

// .PY MiniPython 解释器进程入口（arg = ScriptArg*）
int py_proc_entry(Proc *p, void *arg);

// 交互式 MiniPython 终端（REPL）：`REPL` 命令 / PYEDIT 的 Ctrl+T 终端（arg 忽略）
int repl_proc_entry(Proc *p, void *arg);
