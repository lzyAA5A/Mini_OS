#pragma once
#include "proc.h"

// 内置 C++11 子集编译器进程入口（arg = ScriptArg*，path = .CPP 源文件）
int cc_proc_entry(Proc *p, void *arg);

// .EXE (MiniEXE 字节码) 虚拟机进程入口（arg = ScriptArg*）
int vm_proc_entry(Proc *p, void *arg);

// 编译器/VM 声明的内存（KB）
#define CC_MEM_KB 192
#define CC_MINVER 1.0f
