#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "config.h"

struct Proc;
typedef int (*ProcEntry)(Proc *p, void *arg);

struct Proc {
  int pid;
  char name[28];
  char path[80];
  int mem_limit_kb;
  bool builtin;
  volatile bool used;
  volatile bool alive;
  volatile bool kill_req;
  volatile bool oom;
  int exit_code;
  size_t charged_bytes;
  size_t swap_bytes;  // 其中落在交换区的字节数（超过物理软池的部分）
  void *alloc_head;
  TaskHandle_t task;
  SemaphoreHandle_t done;
  ProcEntry entry;
  void *arg;
  char oom_msg[96];
  bool background;            // 后台进程：shell 不等待，由 proc_reap_background() 回收
  void (*arg_free)(void *);   // 后台进程结束回收槽位时释放 arg（堆分配的 ScriptArg）
};

struct ExeDecl {
  int mem_kb;
  float minver;
};

// ---- 内存池（软分配计费） ----
void pm_begin(int memsize_kb);
int pm_memsize_kb();
int pm_used_kb();
int pm_free_kb();
// 虚拟可用内存 = 软池空闲 + 交换区空闲（KB）
int pm_virt_free_kb();
void pm_set_total_kb(int kb);
std::string pm_mem_text();

// 计费：超进程申明或"物理池+交换区"总量时，立刻终止当前进程并记录报错（函数不返回）
void pm_charge(Proc *p, size_t bytes);
void pm_uncharge(Proc *p, size_t bytes);
void *pm_alloc(Proc *p, size_t bytes);
void pm_free(Proc *p, void *ptr);
void proc_release_memory(Proc *p);

// ---- 进程 ----
void proc_init_self();  // 把当前任务（shell）登记为 pid1
Proc *proc_current();
void proc_set_current(Proc *p);
Proc *proc_spawn(const char *name, const char *path, int mem_kb, ProcEntry entry, void *arg,
                 uint32_t stack, bool builtin = false, bool background = false,
                 void (*arg_free)(void *) = nullptr);
int proc_wait(Proc *p);  // 等待结束并回收；OOM 时弹报错
const char *proc_spawn_error();  // 最近一次 proc_spawn 失败原因
// 回收已结束的后台进程（非阻塞，可在 shell 循环里反复调用）：释放软内存/swap、打印 [BG] 行、释放 arg
int proc_reap_background();
void proc_exit_current(Proc *p, int code);  // 结束当前进程任务（不返回）
bool proc_check_kill(Proc *p);              // 有 kill 请求则退出（不返回）
void proc_oom_abort(Proc *p, const char *fmt, ...);  // 记录 OOM 并终止当前进程（不返回）
bool proc_kill(int pid);
Proc *proc_by_pid(int pid);
int proc_count(Proc *out[], int max);
std::string proc_ps_text();
ExeDecl parse_exe_decl(const std::string &head);
