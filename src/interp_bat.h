#pragma once
#include "proc.h"

// .BAT 批处理解释器进程入口（arg = ScriptArg*）
int bat_proc_entry(Proc *p, void *arg);
