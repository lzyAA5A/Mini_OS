#pragma once
#include "proc.h"

// TE.EXE 文本编辑器进程入口（arg = ScriptArg*，path 为命令行给出的文件名原样）
int te_proc_entry(Proc *p, void *arg);
