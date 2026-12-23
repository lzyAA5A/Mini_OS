// Mini_OS BENCH —— ESP32-S3 性能基准测试
//   BENCH [ALL|CPU|ALU|MEM|FP|CACHE|FLASH]
//
// 测量方法（DEVDOC §17 有完整说明）：
//   * 内核用内联汇编放进 IRAM（不受 I$ 16KB/cache 影响），指令数由写法固定，
//     注释里给出每条循环的指令数，IPC = 指令数 / 周期。
//   * 周期用 Xtensa CCOUNT 寄存器（rsr ccount）计，和 esp_timer 对表校验主频。
//   * 计时关键区关中断（portENTER_CRITICAL），重复 5 次取最小，避开 ISR 干扰。
//   * ESP32-S3 的 L1 D-cache（32KB 8way 32B行）只缓存外部存储（flash/PSRAM），
//     内部 SRAM 直接访问；所以 cache 命中/缺失/flash 延迟都用 flash 里的
//     const 表（src/bench_table.h，由 tools/gen_bench_table.py 生成）测，另用
//     DRAM 表做 SRAM 直访对照。
#include "bench.h"
#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdarg.h>
#include <esp_timer.h>
#include <esp_heap_caps.h>
#include <esp_flash.h>
#include <esp_chip_info.h>
#include "bench_table.h"

// ---------------------------------------------------------------------------
// 输出
// ---------------------------------------------------------------------------
struct Sink {
  void (*fn)(void *ctx, const char *line);
  void *ctx;
};
static void bprintf(Sink &sk, const char *fmt, ...) {
  char buf[200];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  sk.fn(sk.ctx, buf);
}

// ---------------------------------------------------------------------------
// 周期计数 / 计时关键区
// ---------------------------------------------------------------------------
static inline uint32_t IRAM_ATTR rdcc(void) {
  uint32_t v;
  asm volatile("rsr %0, ccount" : "=r"(v) : : "memory");
  return v;
}
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
static double s_mhz = 240.0;   // 主频（bench_cpu 里用 ccount/esp_timer 重新测）
static const int REPS = 5;     // 每个测量重复次数（取最小）

#define TIME_MIN_U32(cycvar, stmt)                     \
  do {                                                 \
    volatile uint32_t sink_ = 0;                       \
    uint32_t best_ = 0xFFFFFFFFu;                      \
    for (int rep_ = 0; rep_ < REPS; rep_++) {          \
      portENTER_CRITICAL(&s_mux);                      \
      uint32_t t0_ = rdcc();                           \
      sink_ = (uint32_t)(stmt);                        \
      uint32_t t1_ = rdcc();                           \
      portEXIT_CRITICAL(&s_mux);                       \
      uint32_t d_ = t1_ - t0_;                         \
      if (d_ < best_) best_ = d_;                      \
      vTaskDelay(1);                                   \
    }                                                  \
    (cycvar) = best_;                                  \
    (void)sink_;                                       \
  } while (0)

#define TIME_MIN_F(cycvar, stmt)                       \
  do {                                                 \
    volatile float sink_ = 0;                          \
    uint32_t best_ = 0xFFFFFFFFu;                      \
    for (int rep_ = 0; rep_ < REPS; rep_++) {          \
      portENTER_CRITICAL(&s_mux);                      \
      uint32_t t0_ = rdcc();                           \
      sink_ = (float)(stmt);                           \
      uint32_t t1_ = rdcc();                           \
      portEXIT_CRITICAL(&s_mux);                       \
      uint32_t d_ = t1_ - t0_;                         \
      if (d_ < best_) best_ = d_;                      \
      vTaskDelay(1);                                   \
    }                                                  \
    (cycvar) = best_;                                  \
    (void)sink_;                                       \
  } while (0)

#define TIME_MIN_D(cycvar, stmt)                       \
  do {                                                 \
    volatile double sink_ = 0;                         \
    uint32_t best_ = 0xFFFFFFFFu;                      \
    for (int rep_ = 0; rep_ < REPS; rep_++) {          \
      portENTER_CRITICAL(&s_mux);                      \
      uint32_t t0_ = rdcc();                           \
      sink_ = (double)(stmt);                          \
      uint32_t t1_ = rdcc();                           \
      portEXIT_CRITICAL(&s_mux);                       \
      uint32_t d_ = t1_ - t0_;                         \
      if (d_ < best_) best_ = d_;                      \
      vTaskDelay(1);                                   \
    }                                                  \
    (cycvar) = best_;                                  \
    (void)sink_;                                       \
  } while (0)

// ---------------------------------------------------------------------------
// IRAM 内核（内联汇编，指令数在注释里写明；objdump 可见）
// ---------------------------------------------------------------------------

// ALU 依赖链：8 条依赖 addi + 循环 2 条 = 10 条指令/迭代
static uint32_t __attribute__((noinline)) IRAM_ATTR k_alu_dep(uint32_t n) {
  uint32_t a = 0x12345u, c = n;
  asm volatile(
      "1:\n"
      "addi %0, %0, 1\n"
      "addi %0, %0, 1\n"
      "addi %0, %0, 1\n"
      "addi %0, %0, 1\n"
      "addi %0, %0, 1\n"
      "addi %0, %0, 1\n"
      "addi %0, %0, 1\n"
      "addi %0, %0, 1\n"
      "addi %1, %1, -1\n"
      "bnez %1, 1b\n"
      : "+r"(a), "+r"(c)
      :
      : "memory");
  return a;
}

// ALU 独立流：8 条互不依赖 addi + 循环 2 条 = 10 条指令/迭代（峰值 IPC）
static uint32_t __attribute__((noinline)) IRAM_ATTR k_alu_indep(uint32_t n) {
  uint32_t a = 1, b = 2, c = 3, d = 4, cnt = n;
  asm volatile(
      "1:\n"
      "addi %0, %0, 1\n"
      "addi %1, %1, 1\n"
      "addi %2, %2, 1\n"
      "addi %3, %3, 1\n"
      "addi %0, %0, 1\n"
      "addi %1, %1, 1\n"
      "addi %2, %2, 1\n"
      "addi %3, %3, 1\n"
      "addi %4, %4, -1\n"
      "bnez %4, 1b\n"
      : "+r"(a), "+r"(b), "+r"(c), "+r"(d), "+r"(cnt)
      :
      : "memory");
  return a ^ b ^ c ^ d;
}

// 空循环：2 条指令/迭代（循环开销基线）
static uint32_t __attribute__((noinline)) IRAM_ATTR k_loop(uint32_t n) {
  uint32_t cnt = n;
  asm volatile("1:\n" "addi %0, %0, -1\n" "bnez %0, 1b\n" : "+r"(cnt) : : "memory");
  return cnt;
}

// SRAM 顺序读：2 l32i + 2 add + addi p + addi cnt + bnez = 7 条/迭代，读 8 字节
static uint32_t __attribute__((noinline)) IRAM_ATTR k_ldsum(uint32_t base, uint32_t n) {
  uint32_t s = 0, cnt = n, p = base, t0, t1;
  asm volatile(
      "1:\n"
      "l32i %2, %4, 0\n"
      "l32i %3, %4, 4\n"
      "add %0, %0, %2\n"
      "add %0, %0, %3\n"
      "addi %4, %4, 8\n"
      "addi %1, %1, -1\n"
      "bnez %1, 1b\n"
      : "+r"(s), "+r"(cnt), "=&r"(t0), "=&r"(t1), "+r"(p)
      :
      : "memory");
  return s;
}

// SRAM 顺序写：2 s32i + addi p + addi cnt + bnez = 5 条/迭代，写 8 字节
static uint32_t __attribute__((noinline)) IRAM_ATTR k_stsum(uint32_t base, uint32_t n) {
  uint32_t v = 0x5a5a5a5au, cnt = n, p = base;
  asm volatile(
      "1:\n"
      "s32i %0, %2, 0\n"
      "s32i %0, %2, 4\n"
      "addi %2, %2, 8\n"
      "addi %1, %1, -1\n"
      "bnez %1, 1b\n"
      : "+r"(v), "+r"(cnt), "+r"(p)
      :
      : "memory");
  return v + p;
}

// SRAM 拷贝：2 l32i + 2 s32i + 2 addi p + addi cnt + bnez = 8 条/迭代，拷 8 字节
static uint32_t __attribute__((noinline)) IRAM_ATTR k_copy(uint32_t dst, uint32_t src, uint32_t n) {
  uint32_t cnt = n, s = src, d = dst, t0, t1;
  asm volatile(
      "1:\n"
      "l32i %3, %1, 0\n"
      "l32i %4, %1, 4\n"
      "s32i %3, %2, 0\n"
      "s32i %4, %2, 4\n"
      "addi %1, %1, 8\n"
      "addi %2, %2, 8\n"
      "addi %0, %0, -1\n"
      "bnez %0, 1b\n"
      : "+r"(cnt), "+r"(s), "+r"(d), "=&r"(t0), "=&r"(t1)
      :
      : "memory");
  return d + s;
}

// 指针追逐（依赖链）：每步 2 条指令（l32i + add），8 步/迭代 → 18 条/迭代
//   p = base + *(uint32_t*)p   （表里存的是相对表基址的字节偏移）
static uint32_t __attribute__((noinline)) IRAM_ATTR k_chase8(uint32_t base, uint32_t p, uint32_t n) {
  uint32_t cnt = n, t;
  asm volatile(
      "1:\n"
      "l32i %2, %1, 0\n"
      "add %1, %3, %2\n"
      "l32i %2, %1, 0\n"
      "add %1, %3, %2\n"
      "l32i %2, %1, 0\n"
      "add %1, %3, %2\n"
      "l32i %2, %1, 0\n"
      "add %1, %3, %2\n"
      "l32i %2, %1, 0\n"
      "add %1, %3, %2\n"
      "l32i %2, %1, 0\n"
      "add %1, %3, %2\n"
      "l32i %2, %1, 0\n"
      "add %1, %3, %2\n"
      "l32i %2, %1, 0\n"
      "add %1, %3, %2\n"
      "addi %0, %0, -1\n"
      "bnez %0, 1b\n"
      : "+r"(cnt), "+r"(p), "=&r"(t)
      : "r"(base)
      : "memory");
  return p;
}

// 跨步扫描（带 span 回绕）：4 次访问/迭代，每次 4 条指令（l32i/add/add/and）
//   base 必须是 2^k 对齐，span = 2^k（mask = base | (span-1)），stride 整除 span
static uint32_t __attribute__((noinline)) IRAM_ATTR k_stride_mask(uint32_t base, uint32_t stride,
                                                                  uint32_t mask, uint32_t n) {
  uint32_t s = 0, cnt = n, p = base, t0, t1;
  asm volatile(
      "1:\n"
      "l32i %3, %2, 0\n"
      "add %0, %0, %3\n"
      "add %2, %2, %5\n"
      "and %2, %2, %6\n"
      "l32i %4, %2, 0\n"
      "add %0, %0, %4\n"
      "add %2, %2, %5\n"
      "and %2, %2, %6\n"
      "l32i %3, %2, 0\n"
      "add %0, %0, %3\n"
      "add %2, %2, %5\n"
      "and %2, %2, %6\n"
      "l32i %4, %2, 0\n"
      "add %0, %0, %4\n"
      "add %2, %2, %5\n"
      "and %2, %2, %6\n"
      "addi %1, %1, -1\n"
      "bnez %1, 1b\n"
      : "+r"(s), "+r"(cnt), "+r"(p), "=&r"(t0), "=&r"(t1)
      : "r"(stride), "r"(mask)
      : "memory");
  return s;
}

// ---------------------------------------------------------------------------
// C 编译内核（也放 IRAM；每迭代 8 op，循环开销摊到每 op 上）
// 注意：GCC -O2 会把「a = a*k」重复 8 次折叠成 a *= k^8（循环也只算 1 次乘），
// 也会把「a = a+k」重复 n 次折叠成闭式 a + 8kn（整个循环消失）——必须每步用
// 空 volatile asm 把累加器钉住（"+r" 输出，无指令产生），才能量到真实的依赖链。
// ---------------------------------------------------------------------------
#define K32_OP(a, k)                                  \
  do {                                                \
    (a) = (a) * (k);                                  \
    asm volatile("" : "+r"(a));                       \
  } while (0)
#define K64_ADD(a, k)                                 \
  do {                                                \
    (a) = (a) + (k);                                  \
    uint32_t l_ = (uint32_t)(a), h_ = (uint32_t)((a) >> 32); \
    asm volatile("" : "+r"(l_), "+r"(h_));            \
    (a) = ((uint64_t)h_ << 32) | l_;                  \
  } while (0)
#define K64_MUL(a, k)                                 \
  do {                                                \
    (a) = (a) * (k);                                  \
    uint32_t l_ = (uint32_t)(a), h_ = (uint32_t)((a) >> 32); \
    asm volatile("" : "+r"(l_), "+r"(h_));            \
    (a) = ((uint64_t)h_ << 32) | l_;                  \
  } while (0)

// 运行期操作数（volatile 全局）：防止常量传播把除/乘/加变成特殊序列
static volatile uint32_t s_bk32 = 3u;
static volatile uint32_t s_bk64lo = 0x9e3779b9u;
static volatile uint32_t s_bk64hi = 0x7f4a7c15u;
static volatile float s_bf = 1.0000001f;
static volatile double s_bd = 1.0000001;

// int32 乘法依赖链：8 mul/迭代（objdump：8 mull + addi + bnez = 10 条/迭代）
static uint32_t __attribute__((noinline)) IRAM_ATTR k_mul32(uint32_t n, uint32_t k) {
  uint32_t a = 1;
  for (uint32_t i = 0; i < n; i++) {
    K32_OP(a, k); K32_OP(a, k); K32_OP(a, k); K32_OP(a, k);
    K32_OP(a, k); K32_OP(a, k); K32_OP(a, k); K32_OP(a, k);
  }
  return a;
}

// int32 除法依赖链：2 div/迭代（运行期除数 → 硬件 quou 指令；常量除数会被换成魔法乘）
static uint32_t __attribute__((noinline)) IRAM_ATTR k_div32(uint32_t n, uint32_t d) {
  uint32_t a = 1000000u;
  for (uint32_t i = 0; i < n; i++) {
    a = (a + 3u) / d;
    a = (a + 7u) / d;
  }
  return a;
}

// int32 除法依赖链，大被除数（0xFFFFFFFF/(a|1)）：检查除法延迟是否与操作数大小有关
// （先商 3，再商 1431655765，来回振荡 → 除数一大一小，被除数恒为最大值）
static uint32_t __attribute__((noinline)) IRAM_ATTR k_div32big(uint32_t n, uint32_t d) {
  uint32_t a = d | 1u;
  for (uint32_t i = 0; i < n; i++) {
    a = 0xFFFFFFFFu / (a | 1u);
    a = 0xFFFFFFFFu / (a | 1u);
  }
  return a;
}

// int64 加法依赖链：8 add/迭代（objdump：每条 64bit add = add/saltu/add/add 4 条）
static uint32_t __attribute__((noinline)) IRAM_ATTR k_add64(uint32_t n, uint32_t klo, uint32_t khi) {
  uint64_t a = 1;
  uint64_t k = ((uint64_t)khi << 32) | klo;
  for (uint32_t i = 0; i < n; i++) {
    K64_ADD(a, k); K64_ADD(a, k); K64_ADD(a, k); K64_ADD(a, k);
    K64_ADD(a, k); K64_ADD(a, k); K64_ADD(a, k); K64_ADD(a, k);
  }
  return (uint32_t)a ^ (uint32_t)(a >> 32);
}

// int64 乘法依赖链：4 mul/迭代（objdump：每次 64bit 乘 = 3 mull/muluh + 2 add）
static uint32_t __attribute__((noinline)) IRAM_ATTR k_mul64(uint32_t n, uint32_t klo, uint32_t khi) {
  uint64_t a = 1;
  uint64_t k = ((uint64_t)khi << 32) | klo | 1u;
  for (uint32_t i = 0; i < n; i++) {
    K64_MUL(a, k); K64_MUL(a, k); K64_MUL(a, k); K64_MUL(a, k);
  }
  return (uint32_t)a ^ (uint32_t)(a >> 32);
}

// float add / mul / div / sqrt 依赖链：8 op/迭代（sqrt 4 op/迭代）
static float __attribute__((noinline)) IRAM_ATTR k_fadd(uint32_t n, float k) {
  float a = 1.5f;
  for (uint32_t i = 0; i < n; i++) {
    a = a + k; a = a + k; a = a + k; a = a + k;
    a = a + k; a = a + k; a = a + k; a = a + k;
  }
  return a;
}
static float __attribute__((noinline)) IRAM_ATTR k_fmul(uint32_t n, float k) {
  float a = 1.5f;
  for (uint32_t i = 0; i < n; i++) {
    a = a * k; a = a * k; a = a * k; a = a * k;
    a = a * k; a = a * k; a = a * k; a = a * k;
  }
  return a;
}
static float __attribute__((noinline)) IRAM_ATTR k_fdiv(uint32_t n, float k) {
  float a = 1000.0f;
  for (uint32_t i = 0; i < n; i++) {
    a = a / k; a = a / k; a = a / k; a = a / k;
    a = a / k; a = a / k; a = a / k; a = a / k;
  }
  return a;
}
static float __attribute__((noinline)) IRAM_ATTR k_fsqrt(uint32_t n, float k) {
  float a = 2.0f;
  for (uint32_t i = 0; i < n; i++) {
    a = sqrtf(a + k); a = sqrtf(a + k); a = sqrtf(a + k); a = sqrtf(a + k);
  }
  return a;
}
// double add / mul 依赖链：8 op/迭代（S3 无 double FPU → 软浮点调用）
static double __attribute__((noinline)) IRAM_ATTR k_dadd(uint32_t n, double k) {
  double a = 1.5;
  for (uint32_t i = 0; i < n; i++) {
    a = a + k; a = a + k; a = a + k; a = a + k;
    a = a + k; a = a + k; a = a + k; a = a + k;
  }
  return a;
}
static double __attribute__((noinline)) IRAM_ATTR k_dmul(uint32_t n, double k) {
  double a = 1.5;
  for (uint32_t i = 0; i < n; i++) {
    a = a * k; a = a * k; a = a * k; a = a * k;
    a = a * k; a = a * k; a = a * k; a = a * k;
  }
  return a;
}
// libm：sinf / cosf 调用（代码在 flash，I$ 热起来之后测）
static float __attribute__((noinline)) IRAM_ATTR k_sincos(uint32_t n, float k) {
  float a = 0.5f, s = 0.0f;
  for (uint32_t i = 0; i < n; i++) {
    s += sinf(a);
    a += k;
    s += cosf(a);
    a += k;
  }
  return s;
}

// ---------------------------------------------------------------------------
// CPU 信息
// ---------------------------------------------------------------------------
static const char *flashModeName(FlashMode_t m) {
  switch (m) {
    case FM_QIO: return "QIO";
    case FM_QOUT: return "QOUT";
    case FM_DIO: return "DIO";
    case FM_DOUT: return "DOUT";
    case FM_FAST_READ: return "FAST_READ";
    case FM_SLOW_READ: return "SLOW_READ";
    default: return "?";
  }
}

static void bench_cpu(Sink &sk) {
  esp_chip_info_t ci;
  esp_chip_info(&ci);
  bprintf(sk, "[CPU]\n");
  bprintf(sk, "chip     : %s  cores=%d  freq=%u MHz  chip_rev=v%d.%d  idf=%s\n",
          ESP.getChipModel(), ci.cores, (unsigned)ESP.getCpuFreqMHz(), (int)(ci.revision / 100),
          (int)(ci.revision % 100), ESP.getSdkVersion());
  // ccount 与 esp_timer 对表（20ms 窗口）
  int64_t t0 = esp_timer_get_time();
  uint32_t c0 = rdcc();
  while (esp_timer_get_time() - t0 < 20000) {
  }
  uint32_t c1 = rdcc();
  int64_t t1 = esp_timer_get_time();
  s_mhz = (double)(c1 - c0) / (double)(t1 - t0);
  bprintf(sk, "ccount   : %.2f MHz (measured vs esp_timer over %u us)\n", s_mhz, (unsigned)(t1 - t0));
  bprintf(sk, "flash    : %u MB  mode=%s  speed=%u MHz  (image header)\n",
          (unsigned)(ESP.getFlashChipSize() >> 20), flashModeName(ESP.getFlashChipMode()),
          (unsigned)(ESP.getFlashChipSpeed() / 1000000));
  bprintf(sk, "cache cfg: I$=16KB 8-way line=32B, D$=32KB 8-way line=32B (sdkconfig)\n");
  bprintf(sk, "heap     : free=%uKB  largest=%uKB\n", (unsigned)(esp_get_free_heap_size() / 1024),
          (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT) / 1024));
}

// ---------------------------------------------------------------------------
// ALU（int32/int64 运算 + IPC）
// ---------------------------------------------------------------------------
static void bench_alu(Sink &sk) {
  uint32_t cyc = 0;
  bprintf(sk, "[ALU]  IRAM kernels, ccount, min of %d, irq off\n", REPS);

  // 循环基线（addi.n + bnez 的取分支代价）
  const uint32_t NL = 300000;  // k_loop: 2 条/迭代
  TIME_MIN_U32(cyc, k_loop(NL));
  double loopCyc = (double)cyc / NL;
  bprintf(sk, "loop addi.n+bnez : %6.2f cyc/iter  (2 instr; taken-branch penalty ~%.1f cyc)\n",
          loopCyc, loopCyc - 2.0);

  // int32 add：依赖链（循环开销已扣）
  const uint32_t N = 150000;
  TIME_MIN_U32(cyc, k_alu_dep(N));
  double depIter = (double)cyc / N;
  double addLat = (depIter - loopCyc) / 8.0;
  bprintf(sk, "add  dep x8      : %6.2f cyc/iter -> add latency ~%.2f cyc/op\n", depIter, addLat);

  // int32 add：独立流（峰值 IPC）
  TIME_MIN_U32(cyc, k_alu_indep(N));
  double indIter = (double)cyc / N;
  double indOp = (indIter - loopCyc) / 8.0;
  bprintf(sk, "add  indep x8    : %6.2f cyc/iter -> %.2f cyc/op  IPC %.2f (loop-corrected; raw 10/iter = %.2f)"
               "  %.1f M instr/s\n",
          indIter, indOp, 1.0 / indOp, 10.0 / indIter, s_mhz / indOp);

  // int32 mul：8 mul/迭代（mull，含 1 条 mov/迭代）
  const uint32_t NM = 100000;
  TIME_MIN_U32(cyc, k_mul32(NM, s_bk32));
  double mulIter = (double)cyc / NM;
  double mulOp = (mulIter - loopCyc) / 8.0;
  bprintf(sk, "mul32 dep x8     : %6.2f cyc/iter -> %.2f cyc/op (mull, +1 mov/8op)  %.1f M ops/s\n",
          mulIter, mulOp, s_mhz / mulOp);

  // int32 div（硬件 loop，无循环开销）：2 div/迭代
  const uint32_t ND = 15000;
  TIME_MIN_U32(cyc, k_div32(ND, s_bk32));
  double divIter = (double)cyc / ND;
  double divOp = divIter / 2.0;
  bprintf(sk, "div32 dep x2     : %6.2f cyc/iter -> %.2f cyc/op (quou + 1 addi/op)  %.1f M ops/s\n",
          divIter, divOp, s_mhz / divOp);

  // 大被除数除法（延迟是否跟数值大小有关）
  TIME_MIN_U32(cyc, k_div32big(ND, s_bk32));
  double divBIter = (double)cyc / ND;
  double divBOp = divBIter / 2.0;
  bprintf(sk, "div32big dep x2  : %6.2f cyc/iter -> %.2f cyc/op (0xFFFFFFFF/(a|1), or+quou)\n", divBIter,
          divBOp);

  // int64 add：8 add/迭代
  const uint32_t N64 = 80000;
  TIME_MIN_U32(cyc, k_add64(N64, s_bk64lo, s_bk64hi));
  double a64Iter = (double)cyc / N64;
  double a64 = (a64Iter - loopCyc) / 8.0;
  bprintf(sk, "add64 dep x8     : %6.2f cyc/iter -> %.2f cyc/op (add/saltu/add/add 4 instr)  %.1f M ops/s\n",
          a64Iter, a64, s_mhz / a64);

  // int64 mul：4 mul/迭代
  const uint32_t NM64 = 6000;
  TIME_MIN_U32(cyc, k_mul64(NM64, s_bk64lo, s_bk64hi));
  double m64Iter = (double)cyc / NM64;
  double m64 = (m64Iter - loopCyc) / 4.0;
  bprintf(sk, "mul64 dep x4     : %6.2f cyc/iter -> %.2f cyc/op (3 mull/muluh + 2 add)  %.2f M ops/s\n",
          m64Iter, m64, s_mhz / m64);
}

// ---------------------------------------------------------------------------
// MEM（SRAM 带宽）
// ---------------------------------------------------------------------------
static void bench_mem(Sink &sk) {
  const size_t SZ = 32 * 1024;
  uint32_t *a = (uint32_t *)heap_caps_malloc(SZ, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  uint32_t *b = (uint32_t *)heap_caps_malloc(SZ, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  if (!a || !b) {
    bprintf(sk, "[MEM] alloc 2x32KB failed, skipped\n");
    if (a) heap_caps_free(a);
    if (b) heap_caps_free(b);
    return;
  }
  for (size_t i = 0; i < SZ / 4; i++) a[i] = (uint32_t)i * 2654435761u;
  uint32_t ab = (uint32_t)(uintptr_t)a, bb = (uint32_t)(uintptr_t)b;
  const uint32_t NW = (uint32_t)(SZ / 8);  // 每次迭代 8 字节
  uint32_t cyc = 0;

  bprintf(sk, "[MEM] SRAM (IRAM kernels, %d bytes buffer, ccount, min of %d)\n", (int)SZ, REPS);
  bprintf(sk, "  (MB/s = bytes/iter ÷ cycles/iter；net = 扣掉 4 cyc 循环开销后的净带宽)\n");

  TIME_MIN_U32(cyc, k_ldsum(ab, NW));
  double c = (double)cyc / NW;
  bprintf(sk, "ldsum  read  8B/iter : %6.3f cyc/iter  (7 instr)  %6.1f MB/s  net %6.1f MB/s\n", c,
          s_mhz * 8.0 / c, s_mhz * 8.0 / (c - 4.0));

  TIME_MIN_U32(cyc, k_stsum(ab, NW));
  c = (double)cyc / NW;
  bprintf(sk, "stsum  write 8B/iter : %6.3f cyc/iter  (5 instr)  %6.1f MB/s  net %6.1f MB/s\n", c,
          s_mhz * 8.0 / c, s_mhz * 8.0 / (c - 4.0));

  TIME_MIN_U32(cyc, k_copy(bb, ab, NW));
  c = (double)cyc / NW;
  bprintf(sk, "copy   8B/iter       : %6.3f cyc/iter  (8 instr)  %6.1f MB/s  net %6.1f MB/s\n", c,
          s_mhz * 8.0 / c, s_mhz * 8.0 / (c - 4.0));

  // libc memcpy：8 次 32KB 拷贝
  {
    uint32_t best = 0xFFFFFFFFu;
    for (int rep = 0; rep < REPS; rep++) {
      portENTER_CRITICAL(&s_mux);
      uint32_t t0 = rdcc();
      for (int k = 0; k < 8; k++) memcpy(b, a, SZ);
      uint32_t t1 = rdcc();
      portEXIT_CRITICAL(&s_mux);
      uint32_t d = t1 - t0;
      if (d < best) best = d;
      vTaskDelay(1);
    }
    double cycPerCopy = (double)best / 8.0;
    bprintf(sk, "memcpy (libc 32KB)   : %8.0f cyc/copy   %6.1f MB/s  (%.2f cyc/byte)\n",
            cycPerCopy, s_mhz * SZ / cycPerCopy, cycPerCopy / (double)SZ);
  }
  heap_caps_free(a);
  heap_caps_free(b);
}

// ---------------------------------------------------------------------------
// FP（float/double/libm）
// ---------------------------------------------------------------------------
static void bench_fp(Sink &sk) {
  uint32_t cyc = 0;
  double c;
  bprintf(sk, "[FP]  IRAM kernels, ccount, min of %d\n", REPS);

  const uint32_t N = 100000;
  TIME_MIN_F(cyc, k_fadd(N, s_bf));
  c = (double)cyc / (8.0 * N);
  bprintf(sk, "fadd  dep x8  : %6.2f cyc/op   (%.1f M ops/s)\n", c, s_mhz / c);

  TIME_MIN_F(cyc, k_fmul(N, s_bf));
  c = (double)cyc / (8.0 * N);
  bprintf(sk, "fmul  dep x8  : %6.2f cyc/op   (%.1f M ops/s)\n", c, s_mhz / c);

  const uint32_t ND = 15000;
  TIME_MIN_F(cyc, k_fdiv(ND, s_bf));
  c = (double)cyc / (8.0 * ND);
  bprintf(sk, "fdiv  dep x8  : %6.2f cyc/op   (%.2f M ops/s)\n", c, s_mhz / c);

  const uint32_t NS = 20000;  // sqrtf(+add) 4 组/迭代
  TIME_MIN_F(cyc, k_fsqrt(NS, s_bf));
  c = (double)cyc / (4.0 * NS);
  bprintf(sk, "sqrtf (+add)  : %6.2f cyc/op   (%.2f M ops/s)\n", c, s_mhz / c);

  const uint32_t NQ = 3000;
  TIME_MIN_F(cyc, k_sincos(NQ, s_bf));
  c = (double)cyc / (2.0 * NQ);
  bprintf(sk, "sinf/cosf     : %6.2f cyc/call (libm, I$ warm)\n", c);

  const uint32_t D = 15000;
  TIME_MIN_D(cyc, k_dadd(D, s_bd));
  c = (double)cyc / (8.0 * D);
  bprintf(sk, "dadd  dep x8  : %6.2f cyc/op   (%.2f M ops/s, soft float)\n", c, s_mhz / c);

  TIME_MIN_D(cyc, k_dmul(D, s_bd));
  c = (double)cyc / (8.0 * D);
  bprintf(sk, "dmul  dep x8  : %6.2f cyc/op   (%.2f M ops/s, soft float)\n", c, s_mhz / c);
}

// ---------------------------------------------------------------------------
// CACHE / FLASH（D-cache 命中/缺失、容量拐点、行大小、flash 原始读）
// ---------------------------------------------------------------------------
static double s_hitCyc = 0;        // 4KB flash 表指针追逐：D$ 命中
static double s_sramCyc = 0;       // 4KB DRAM 表指针追逐：SRAM 直访
static double s_missCyc = 0;       // 64KB span stride32：每次访问都是 miss（行填充延迟）
static double s_hitAccCyc = 0;     // 4KB span stride32：每次访问都命中
static double s_seq4Cyc = 0;       // 64KB span stride4：顺序读每 4 字节周期
static bool s_cacheDone = false;
static double s_hit32KB = 0;       // 32KB span stride32

static uint32_t span_iters(uint32_t base, uint32_t stride, uint32_t mask, double target_cyc) {
  // 试跑 512 迭代（2048 次访问）估每次访问周期，再挑总周期≈target 的迭代数
  portENTER_CRITICAL(&s_mux);
  uint32_t t0 = rdcc();
  volatile uint32_t s = k_stride_mask(base, stride, mask, 512);
  uint32_t t1 = rdcc();
  portEXIT_CRITICAL(&s_mux);
  (void)s;
  double cost = (double)(t1 - t0) / (4.0 * 512.0);
  double iters = target_cyc / (4.0 * cost);
  if (iters < 100) iters = 100;
  if (iters > 300000) iters = 300000;
  return (uint32_t)iters;
}
static uint32_t chase_iters(uint32_t base, uint32_t start, double target_cyc) {
  portENTER_CRITICAL(&s_mux);
  uint32_t t0 = rdcc();
  uint32_t p = k_chase8(base, start, 256);
  uint32_t t1 = rdcc();
  portEXIT_CRITICAL(&s_mux);
  (void)p;
  double cost = (double)(t1 - t0) / (8.0 * 256.0);
  double iters = target_cyc / (8.0 * cost);
  if (iters < 100) iters = 100;
  if (iters > 300000) iters = 300000;
  return (uint32_t)iters;
}

// 跑一次 stride 扫描，返回每次访问周期
static double run_span(uint32_t base, uint32_t stride, uint32_t mask, double target_cyc) {
  uint32_t n = span_iters(base, stride, mask, target_cyc);
  volatile uint32_t w = k_stride_mask(base, stride, mask, 64);  // 预热
  (void)w;
  uint32_t cyc = 0;
  TIME_MIN_U32(cyc, k_stride_mask(base, stride, mask, n));
  return (double)cyc / (4.0 * (double)n);
}

// 跑一次指针追逐，返回每步（l32i+add）周期
static double run_chase(uint32_t base, uint32_t start, double target_cyc) {
  uint32_t n = chase_iters(base, start, target_cyc);
  volatile uint32_t w = k_chase8(base, start, 128);  // 预热整条环（1024 步）
  (void)w;
  uint32_t cyc = 0;
  TIME_MIN_U32(cyc, k_chase8(base, start, n));
  return (double)cyc / (8.0 * (double)n);
}

// 构建 4KB 单环随机置换表（tab[i] = 下一个字的字节偏移）；返回 tab 指针
static uint32_t *build_dram_chase(uint32_t *tab, uint32_t *perm, uint32_t nwords) {
  for (uint32_t i = 0; i < nwords; i++) perm[i] = i;
  uint32_t x = 0x1234567u;
  for (uint32_t i = nwords - 1; i > 0; i--) {
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    uint32_t j = x % (i + 1);
    uint32_t t = perm[i];
    perm[i] = perm[j];
    perm[j] = t;
  }
  for (uint32_t i = 0; i < nwords; i++) tab[perm[i]] = perm[(i + 1) % nwords] * 4u;
  return tab;
}

static void cache_core(bool print, Sink &sk) {
  if (s_cacheDone && !print) return;
  s_cacheDone = true;
  const double TARGET = 1500000.0;  // ~6ms @240MHz

  uint32_t fseq = (uint32_t)(uintptr_t)kBenchSeq;      // 64KB flash 表（64KB 对齐）
  uint32_t chase = (uint32_t)(uintptr_t)kBenchChase4k; // 4KB flash 随机表

  // 4KB flash 表指针追逐 = D$ 命中延迟（load 链 2 条指令/步）
  s_hitCyc = run_chase(chase, chase, TARGET);
  // 4KB DRAM 表指针追逐 = SRAM 直访延迟（不经 cache）
  {
    uint32_t *tab = (uint32_t *)heap_caps_malloc(4096, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    uint32_t *perm = (uint32_t *)heap_caps_malloc(4096, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    if (tab && perm) {
      build_dram_chase(tab, perm, 1024);
      uint32_t b = (uint32_t)(uintptr_t)tab;
      s_sramCyc = run_chase(b, b, TARGET);
    }
    if (tab) heap_caps_free(tab);
    if (perm) heap_caps_free(perm);
  }

  // 容量拐点：span 4KB..64KB，步进 32B（每次访问一条新 cache 行）
  if (print) bprintf(sk, "[CACHE] D$ 32KB 8way line 32B；flash 表扫描（ccount, min of %d）\n", REPS);
  struct Span {
    const char *name;
    uint32_t bytes;
  } spans[] = {{"4KB", 4096}, {"8KB", 8192}, {"16KB", 16384}, {"32KB", 32768}, {"64KB", 65536}};
  double cost[5];
  for (int i = 0; i < 5; i++) {
    uint32_t mask = fseq | (spans[i].bytes - 1);
    cost[i] = run_span(fseq, 32, mask, TARGET);
  }
  s_hitAccCyc = cost[0];
  s_hit32KB = cost[3];
  s_missCyc = cost[4];
  if (print) {
    bprintf(sk, "chase 4KB flash   : %6.2f cyc/step   (l32i+add, D$ hit; load-use ~%.1f cyc)\n",
            s_hitCyc, s_hitCyc - 1.0);
    bprintf(sk, "chase 4KB DRAM    : %6.2f cyc/step   (SRAM direct, no D$)\n", s_sramCyc);
    for (int i = 0; i < 5; i++) {
      bprintf(sk, "scan %-4s stride32 : %6.2f cyc/access %s\n", spans[i].name, cost[i],
              (spans[i].bytes <= 16384) ? "(all hit)" :
              (spans[i].bytes == 32768 ? "(fits 32KB D$, ~all hit)" : "(64KB > D$ -> miss)"));
    }
  }

  // 行大小：64KB span，步进 4/8/16/32/64/128B（4B 步进即顺序读）
  if (print) bprintf(sk, "--- line size (64KB span, stride 4..128B) ---\n");
  const uint32_t strides[] = {4, 8, 16, 32, 64, 128};
  double sc[6];
  for (int i = 0; i < 6; i++) sc[i] = run_span(fseq, strides[i], fseq | 65535u, TARGET);
  s_seq4Cyc = sc[0];
  if (print) {
    for (int i = 0; i < 6; i++) {
      if (strides[i] == 4)
        bprintf(sk, "stride  %3uB : %6.2f cyc/access    seq read %.1f MB/s (via D$)\n", strides[i], sc[i],
                s_mhz * 4.0 / sc[i]);
      else
        bprintf(sk, "stride  %3uB : %6.2f cyc/access\n", strides[i], sc[i]);
    }
  }

  // SRAM 直访对照（DRAM 64KB 表，同样 stride 扫描）：与 cache 无关
  {
    uint32_t *d = (uint32_t *)heap_caps_malloc(65536, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    if (d) {
      for (uint32_t i = 0; i < 16384; i++) d[i] = i * 2654435761u;
      // 64KB 对齐不保证，用低 16 位掩码? 直接用 span 64KB 需要 base 对齐 64KB，做不到就用 4KB span
      // （SRAM 不走 cache，span 大小不影响结果）：取一个 4KB 对齐子区间做 4KB span 扫描
      uint32_t base = (uint32_t)(uintptr_t)d;
      uint32_t aligned = (base + 4095u) & ~4095u;
      double sram4 = run_span(aligned, 32, aligned | 4095u, TARGET);
      double sram4s4 = run_span(aligned, 4, aligned | 4095u, TARGET);
      if (print) {
        bprintf(sk, "DRAM scan 4KB stride32 : %6.2f cyc/access  (SRAM direct)\n", sram4);
        bprintf(sk, "DRAM scan 4KB stride 4 : %6.2f cyc/access  (SRAM direct)\n", sram4s4);
      }
      heap_caps_free(d);
    }
  }
}

static void bench_cache(Sink &sk) {
  cache_core(true, sk);
}

// flash 原始读（不经过 D-cache 映射读路径的对照）
static void bench_flash(Sink &sk) {
  cache_core(false, sk);  // 复用缓存测量结果（s_missCyc / s_seq4Cyc）
  bprintf(sk, "[FLASH] flash 表（D-cache 行填充 miss = scan 64KB stride32 每次访问）\n");
  bprintf(sk, "line-fill miss   : %6.2f cyc/access  (每 32B 一行；~%.1f us @%.0fMHz)\n", s_missCyc,
          s_missCyc / s_mhz, s_mhz);
  bprintf(sk, "miss penalty     : %6.2f cyc  (miss access - hit access)\n", s_missCyc - s_hitAccCyc);
  bprintf(sk, "cache seq read   : %6.2f cyc/4B = %6.1f MB/s  (stride 4B, via D$)\n", s_seq4Cyc,
          s_mhz * 4.0 / s_seq4Cyc);

  // memcpy 从 flash 映射区到 DRAM（64KB）
  uint32_t *d = (uint32_t *)heap_caps_malloc(65536, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  if (d) {
    uint32_t fseq = (uint32_t)(uintptr_t)kBenchSeq;
    uint32_t best = 0xFFFFFFFFu;
    for (int rep = 0; rep < REPS; rep++) {
      portENTER_CRITICAL(&s_mux);
      uint32_t t0 = rdcc();
      memcpy(d, (const void *)(uintptr_t)fseq, 65536);
      uint32_t t1 = rdcc();
      portEXIT_CRITICAL(&s_mux);
      uint32_t dd = t1 - t0;
      if (dd < best) best = dd;
      vTaskDelay(1);
    }
    bprintf(sk, "memcpy flash->DRAM 64KB : %8u cyc = %6.1f MB/s (%.2f cyc/32B)\n", (unsigned)best,
            s_mhz * 65536.0 / (double)best, (double)best / 2048.0);
    heap_caps_free(d);
  }

  // esp_flash_read API：4B 单次延迟 + 64KB 批量
  {
    const uint32_t addr = 0x100000;  // app 区内的合法 flash 地址
    uint32_t w = 0;
    esp_err_t e = ESP_OK;
    int64_t t0 = esp_timer_get_time();
    for (int i = 0; i < 200; i++) e |= esp_flash_read(NULL, &w, addr + (uint32_t)(i & 0xFF) * 4u, 4);
    int64_t t1 = esp_timer_get_time();
    double us4 = (double)(t1 - t0) / 200.0;
    bprintf(sk, "esp_flash_read 4B       : %6.2f us/call  (err=0x%x, val=0x%08x)\n", us4, (unsigned)e, (unsigned)w);

    uint32_t *buf = (uint32_t *)heap_caps_malloc(65536, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    if (buf) {
      int64_t u0 = esp_timer_get_time();
      for (int k = 0; k < 8; k++) esp_flash_read(NULL, buf, 0x10000, 65536);
      int64_t u1 = esp_timer_get_time();
      double us = (double)(u1 - u0) / 8.0;
      bprintf(sk, "esp_flash_read 64KB     : %6.1f us = %6.1f MB/s\n", us, 65536.0 / us);
      heap_caps_free(buf);
    }
  }
}

// ---------------------------------------------------------------------------
// 入口
// ---------------------------------------------------------------------------
void bench_run(const char *section, void (*out)(void *ctx, const char *line), void *ctx) {
  Sink sk;
  sk.fn = out;
  sk.ctx = ctx;
  s_mhz = (double)ESP.getCpuFreqMHz();
  s_cacheDone = false;

  char sec[16];
  int i = 0;
  for (const char *p = section ? section : ""; *p && i < 15; p++) {
    char c = *p;
    if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
    sec[i++] = c;
  }
  sec[i] = 0;
  bool all = (sec[0] == 0) || (strcmp(sec, "ALL") == 0);
  bool any = false;
  bprintf(sk, "== BENCH %s == (xtensa ccount, IRAM loops, irq off, min of %d)\n", all ? "ALL" : sec,
          REPS);
  if (all || !strcmp(sec, "CPU")) { bench_cpu(sk); any = true; }
  if (all || !strcmp(sec, "ALU")) { bench_alu(sk); any = true; }
  if (all || !strcmp(sec, "MEM")) { bench_mem(sk); any = true; }
  if (all || !strcmp(sec, "FP")) { bench_fp(sk); any = true; }
  if (all || !strcmp(sec, "CACHE")) { bench_cache(sk); any = true; }
  if (all || !strcmp(sec, "FLASH")) { bench_flash(sk); any = true; }
  if (!any) {
    bprintf(sk, "usage: BENCH [ALL|CPU|ALU|MEM|FP|CACHE|FLASH]\n");
  }
  bprintf(sk, "== BENCH done ==\n");
}
