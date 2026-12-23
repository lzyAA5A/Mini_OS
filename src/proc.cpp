#include "proc.h"
#include <Arduino.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <string>
#include "screen.h"
#include "term.h"
#include "vmem.h"
#include "config.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include <new>

struct MemBlock {
  void *ptr;
  size_t size;
  MemBlock *next;
};

static Proc s_procs[PROC_MAX];
static int s_next_pid = 1;
static char s_spawn_err[96] = "";

const char *proc_spawn_error() { return s_spawn_err[0] ? s_spawn_err : "unknown"; }
static int s_total_kb = SYS_MEM_MAX_KB;
static size_t s_used_bytes = 0;

static void lowercase(std::string &s) {
  for (auto &c : s)
    if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
}

void pm_begin(int memsize_kb) { pm_set_total_kb(memsize_kb); }

int pm_memsize_kb() { return s_total_kb; }

int pm_used_kb() { return (int)((s_used_bytes + 1023) / 1024); }

int pm_free_kb() {
  int used = pm_used_kb();
  return used >= s_total_kb ? 0 : s_total_kb - used;
}

int pm_virt_free_kb() { return pm_free_kb() + vmem_free_kb(); }

void pm_set_total_kb(int kb) {
  if (kb < 32) kb = 32;
  if (kb > SYS_MEM_MAX_KB) kb = SYS_MEM_MAX_KB;
  int used = pm_used_kb();
  if (kb < used) kb = used < 32 ? 32 : used;  // 不能小于当前已用
  if (kb > SYS_MEM_MAX_KB) kb = SYS_MEM_MAX_KB;
  s_total_kb = kb;
}

std::string pm_mem_text() {
  char buf[200];
  snprintf(buf, sizeof(buf), "MEM: used %dKB / total %dKB / free %dKB (soft pool)\n", pm_used_kb(),
           s_total_kb, pm_free_kb());
  std::string r(buf);
  if (vmem_ready()) {
    snprintf(buf, sizeof(buf), "SWAP: used %dKB / %dKB on %s (out %uKB, in %uKB)\n",
             vmem_used_kb(), vmem_total_kb(), vmem_path(), (unsigned)vmem_out_total_kb(),
             (unsigned)vmem_in_total_kb());
    r += buf;
  } else {
    r += "SWAP: off (no swap file)\n";
  }
  snprintf(buf, sizeof(buf), "HEAP: free %uKB, min-free %uKB\n",
           (unsigned)(esp_get_free_heap_size() / 1024),
           (unsigned)(esp_get_minimum_free_heap_size() / 1024));
  r += buf;
  return r;
}

Proc *proc_current() {
  // 按任务句柄查进程表（多任务安全：s_current 单变量共享会让别的任务"变成"当前进程，
  // 曾导致 KILL 误判 p == s_current 而把 shell 自己删掉）
  TaskHandle_t me = xTaskGetCurrentTaskHandle();
  for (int i = 0; i < PROC_MAX; i++)
    if (s_procs[i].used && s_procs[i].task == me) return &s_procs[i];
  return nullptr;
}

void proc_set_current(Proc *p) {
  // 兼容旧接口：登记当前任务的进程槽（若任务句柄还没填上就补上）
  (void)p;
}

static void formatOom(Proc *p, const char *why) {
  if (!p) return;
  p->oom = true;
  if (why && why[0]) {
    strncpy(p->oom_msg, why, sizeof(p->oom_msg) - 1);
    p->oom_msg[sizeof(p->oom_msg) - 1] = 0;
  }
  Serial.printf("[OOM] %s\n", p->oom_msg);
}

void proc_exit_current(Proc *p, int code) {
  if (!p) return;
  p->exit_code = code;
  p->alive = false;
  if (p->done) xSemaphoreGive(p->done);
  vTaskDelete(NULL);
  for (;;) {
  }
}

void proc_oom_abort(Proc *p, const char *fmt, ...) {
  char msg[96];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(msg, sizeof(msg), fmt, ap);
  va_end(ap);
  if (p) {
    formatOom(p, msg);
    proc_exit_current(p, -99);
  }
  Serial.printf("[OOM] %s\n", msg);
  vTaskDelete(NULL);
  for (;;) {
  }
}

void pm_charge(Proc *p, size_t bytes) {
  if (!p || bytes == 0) return;
  size_t lim = (size_t)p->mem_limit_kb * 1024;
  size_t total = (size_t)s_total_kb * 1024;
  if (p->charged_bytes + bytes > lim) {
    char msg[96];
    snprintf(msg, sizeof(msg), "OUT OF MEMORY: %s killed (need %u > limit %dKB)", p->name,
             (unsigned)bytes, p->mem_limit_kb);
    proc_oom_abort(p, "%s", msg);
  }
  // 物理软池先记账；超出物理池的部分落入交换区（虚拟内存扩展）
  size_t phys_free = s_used_bytes >= total ? 0 : total - s_used_bytes;
  size_t phys = bytes <= phys_free ? bytes : phys_free;
  size_t spill = bytes - phys;
  if (spill > 0) {
    if (!vmem_alloc_swap(spill)) {
      char msg[96];
      snprintf(msg, sizeof(msg), "OUT OF MEMORY: %s killed (RAM %dKB + swap full)", p->name,
               s_total_kb);
      proc_oom_abort(p, "%s", msg);
    }
    p->swap_bytes += spill;
  }
  p->charged_bytes += bytes;
  s_used_bytes += phys;
}

void pm_uncharge(Proc *p, size_t bytes) {
  if (!p) return;
  if (bytes > p->charged_bytes) bytes = p->charged_bytes;
  size_t sp = bytes <= p->swap_bytes ? bytes : p->swap_bytes;
  p->swap_bytes -= sp;
  if (sp) vmem_free_swap(sp);
  size_t ph = bytes - sp;
  if (ph > s_used_bytes)
    s_used_bytes = 0;
  else
    s_used_bytes -= ph;
  p->charged_bytes -= bytes;
}

void *pm_alloc(Proc *p, size_t bytes) {
  if (!p) return nullptr;
  if (bytes == 0) bytes = 1;
  pm_charge(p, bytes);
  void *ptr = malloc(bytes);
  if (!ptr) proc_oom_abort(p, "OUT OF MEMORY: %s killed (malloc %u failed)", p->name,
                           (unsigned)bytes);
  MemBlock *b = (MemBlock *)malloc(sizeof(MemBlock));
  if (!b) {
    free(ptr);
    proc_oom_abort(p, "OUT OF MEMORY: %s killed (alloc table full)", p->name);
  }
  b->ptr = ptr;
  b->size = bytes;
  b->next = (MemBlock *)p->alloc_head;
  p->alloc_head = b;
  return ptr;
}

void pm_free(Proc *p, void *ptr) {
  if (!p || !ptr) return;
  MemBlock **pp = (MemBlock **)&p->alloc_head;
  while (*pp) {
    MemBlock *b = *pp;
    if (b->ptr == ptr) {
      *pp = b->next;
      pm_uncharge(p, b->size);
      free(b->ptr);
      free(b);
      return;
    }
    pp = &b->next;
  }
}

void proc_release_memory(Proc *p) {
  if (!p) return;
  if (p->charged_bytes) pm_uncharge(p, p->charged_bytes);
  p->charged_bytes = 0;
  p->swap_bytes = 0;
  MemBlock *b = (MemBlock *)p->alloc_head;
  p->alloc_head = nullptr;
  while (b) {
    MemBlock *n = b->next;
    free(b->ptr);
    free(b);
    b = n;
  }
}

// ---------------------------------------------------------------------------

static void procTrampoline(void *vp) {
  Proc *p = (Proc *)vp;
  proc_set_current(p);
  int rc = -1;
  try {
    rc = p->entry ? p->entry(p, p->arg) : -1;
  } catch (std::bad_alloc &) {
    strncpy(p->oom_msg, "OUT OF MEMORY: task aborted (heap exhausted)", sizeof(p->oom_msg) - 1);
    p->oom = true;
    rc = -99;
    Serial.printf("[OOM] %s\n", p->oom_msg);
  } catch (...) {
    strncpy(p->oom_msg, "task aborted (unhandled exception)", sizeof(p->oom_msg) - 1);
    p->oom = true;
    rc = -99;
    Serial.printf("[OOM] %s\n", p->oom_msg);
  }
  p->exit_code = rc;
  p->alive = false;
  if (p->done) xSemaphoreGive(p->done);
  vTaskDelete(NULL);
}

void proc_init_self() {
  Proc *p = &s_procs[0];
  memset(p, 0, sizeof(*p));
  p->pid = s_next_pid++;
  strncpy(p->name, "SHELL.EXE", sizeof(p->name) - 1);
  strncpy(p->path, "A:\\SHELL", sizeof(p->path) - 1);
  p->mem_limit_kb = 96;
  p->builtin = true;
  p->used = true;
  p->alive = true;
  p->task = xTaskGetCurrentTaskHandle();  // shell = loopTask
}

Proc *proc_spawn(const char *name, const char *path, int mem_kb, ProcEntry entry, void *arg,
                 uint32_t stack, bool builtin, bool background, void (*arg_free)(void *)) {
  Proc *slot = nullptr;
  for (int i = 0; i < PROC_MAX; i++) {
    if (!s_procs[i].used) {
      slot = &s_procs[i];
      break;
    }
  }
  if (!slot) {
    snprintf(s_spawn_err, sizeof(s_spawn_err), "process table full (%d/%d)", PROC_MAX, PROC_MAX);
    return nullptr;
  }
  // 真实堆检查：任务栈 + 解释器/VM 的堆需求都来自 ESP 堆（不是软内存池）。
  // 不检查就会在建任务后 bad_alloc → __cxa_allocate_exception 无堆 → abort 重启（实测 5 个并发 PY 任务触发）。
  {
    uint32_t freeh = esp_get_free_heap_size();
    uint32_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT);
    uint32_t need = stack + 40 * 1024;
    if (freeh < need || largest < stack + 16 * 1024) {
      snprintf(s_spawn_err, sizeof(s_spawn_err),
               "heap too low: free %uKB largest %uKB, need %uKB for %uB stack", (unsigned)(freeh / 1024),
               (unsigned)(largest / 1024), (unsigned)(need / 1024), (unsigned)stack);
      return nullptr;
    }
  }
  if (mem_kb < 4) mem_kb = 4;
  if (mem_kb > EXE_MAX_MEM_KB) mem_kb = EXE_MAX_MEM_KB;
  memset(slot, 0, sizeof(*slot));
  slot->pid = s_next_pid++;
  strncpy(slot->name, name ? name : "PROC", sizeof(slot->name) - 1);
  strncpy(slot->path, path ? path : "", sizeof(slot->path) - 1);
  slot->mem_limit_kb = mem_kb;
  slot->builtin = builtin;
  slot->background = background;
  slot->arg_free = arg_free;
  slot->used = true;
  slot->alive = true;
  slot->entry = entry;
  slot->arg = arg;
  slot->done = xSemaphoreCreateBinary();
  if (!slot->done) {
    slot->used = false;
    snprintf(s_spawn_err, sizeof(s_spawn_err), "no heap for semaphore, free %uKB",
             (unsigned)(esp_get_free_heap_size() / 1024));
    return nullptr;
  }
  BaseType_t ok = xTaskCreatePinnedToCore(procTrampoline, slot->name, stack, slot, 2, &slot->task,
                                          0);
  if (ok != pdPASS) {
    vSemaphoreDelete(slot->done);
    slot->done = nullptr;
    slot->used = false;
    snprintf(s_spawn_err, sizeof(s_spawn_err),
             "no heap for %uB task stack, heap free %uKB largest %uKB", (unsigned)stack,
             (unsigned)(esp_get_free_heap_size() / 1024),
             (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT) / 1024));
    return nullptr;
  }
  return slot;
}

int proc_wait(Proc *p) {
  if (!p) return -1;
  if (p->done) xSemaphoreTake(p->done, portMAX_DELAY);
  vTaskDelay(pdMS_TO_TICKS(20));
  int rc = p->exit_code;
  bool wasOom = p->oom;
  char msg[96];
  strncpy(msg, p->oom_msg, sizeof(msg) - 1);
  msg[sizeof(msg) - 1] = 0;
  char name[28];
  strncpy(name, p->name, sizeof(name) - 1);
  name[sizeof(name) - 1] = 0;
  proc_release_memory(p);
  if (p->done) {
    vSemaphoreDelete(p->done);
    p->done = nullptr;
  }
  p->task = nullptr;
  p->used = false;
  p->alive = false;
  if (wasOom) {
    g_screen.popup(msg, 2800);
  }
  return rc;
}

// 后台进程回收（shell 循环里调用）：把已经结束的后台进程释放软内存/swap、清槽位、打印报告。
int proc_reap_background() {
  int n = 0;
  for (int i = 0; i < PROC_MAX; i++) {
    Proc *p = &s_procs[i];
    if (!p->used || !p->background || p->alive) continue;
    int rc = p->exit_code;
    bool wasOom = p->oom;
    char msg[96];
    strncpy(msg, p->oom_msg, sizeof(msg) - 1);
    msg[sizeof(msg) - 1] = 0;
    char name[28];
    strncpy(name, p->name, sizeof(name) - 1);
    name[sizeof(name) - 1] = 0;
    int pid = p->pid;
    void (*af)(void *) = p->arg_free;
    void *arg = p->arg;
    proc_release_memory(p);
    if (p->done) {
      vSemaphoreDelete(p->done);
      p->done = nullptr;
    }
    p->task = nullptr;
    p->arg = nullptr;
    p->arg_free = nullptr;
    p->used = false;
    p->alive = false;
    if (af) af(arg);
    if (wasOom)
      term_printf("\n[BG] %s pid=%d KILLED (OOM): %s\n", name, pid, msg);
    else
      term_printf("\n[BG] %s pid=%d finished rc=%d\n", name, pid, rc);
    n++;
  }
  return n;
}

bool proc_check_kill(Proc *p) {
  if (p && p->kill_req) {
    proc_exit_current(p, -2);
  }
  return true;
}

bool proc_kill(int pid) {
  Proc *p = proc_by_pid(pid);
  if (!p || !p->alive) return false;
  if (p == proc_current()) {
    p->kill_req = true;
    proc_exit_current(p, -2);
  }
  p->kill_req = true;
  for (int i = 0; i < 30 && p->alive; i++) vTaskDelay(pdMS_TO_TICKS(10));
  if (p->alive && p->task) {
    vTaskDelete(p->task);
    p->task = nullptr;
    p->alive = false;
    if (p->done) xSemaphoreGive(p->done);
  }
  return true;
}

Proc *proc_by_pid(int pid) {
  for (int i = 0; i < PROC_MAX; i++)
    if (s_procs[i].used && s_procs[i].pid == pid) return &s_procs[i];
  return nullptr;
}

int proc_count(Proc *out[], int max) {
  int n = 0;
  for (int i = 0; i < PROC_MAX && n < max; i++)
    if (s_procs[i].used) out[n++] = &s_procs[i];
  return n;
}

std::string proc_ps_text() {
  std::string s;
  char line[128];
  s += "PID  NAME             MEM(used/limit)  STATE\n";
  for (int i = 0; i < PROC_MAX; i++) {
    Proc *p = &s_procs[i];
    if (!p->used) continue;
    int usedk = (int)((p->charged_bytes + 1023) / 1024);
    snprintf(line, sizeof(line), "%-4d %-16s %4d/%-4dKB      %s%s\n", p->pid, p->name, usedk,
             p->mem_limit_kb, p->alive ? "RUN" : "END", p->builtin ? " (builtin)" : "");
    s += line;
  }
  return s;
}

ExeDecl parse_exe_decl(const std::string &head) {
  ExeDecl d;
  d.mem_kb = EXE_DEFAULT_MEM_KB;
  d.minver = 1.0f;
  std::string h = head.substr(0, head.size() < 512 ? head.size() : 512);
  lowercase(h);
  auto readVal = [&](const char *tok, std::string &val) -> bool {
    size_t p = h.find(tok);
    if (p == std::string::npos) return false;
    p += strlen(tok);
    while (p < h.size() && (h[p] == ' ' || h[p] == '\t')) p++;
    if (p >= h.size() || (h[p] != ':' && h[p] != '=')) return false;
    p++;
    while (p < h.size() && (h[p] == ' ' || h[p] == '\t')) p++;
    size_t st = p;
    while (p < h.size() && h[p] != ' ' && h[p] != '\t' && h[p] != '\r' && h[p] != '\n' &&
           h[p] != ';' && h[p] != ',')
      p++;
    val = h.substr(st, p - st);
    return !val.empty();
  };
  std::string v;
  if (readVal("minver", v)) {
    float f = (float)atof(v.c_str());
    if (f > 0.0f) d.minver = f;
  }
  if (readVal("mem", v)) {
    int kb = atoi(v.c_str());
    if (kb > 0) {
      if (kb > EXE_MAX_MEM_KB) kb = EXE_MAX_MEM_KB;
      if (kb < 4) kb = 4;
      d.mem_kb = kb;
    }
  }
  return d;
}
