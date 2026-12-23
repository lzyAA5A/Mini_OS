#include "vmem.h"
#include <Arduino.h>
#include <string.h>
#include <string>
#include "config.h"
#include "term.h"
#include "vfs.h"
#include "sdcard.h"
#include "setupinfo.h"

static bool s_ready = false;
static bool s_on_sd = false;
static std::string s_path;
static int s_total_kb = 0;
static size_t s_used = 0;
static uint32_t s_out_kb = 0;
static uint32_t s_in_kb = 0;

static bool ensureSwapFile(const std::string &path, int kb) {
  size_t want = (size_t)kb * 1024;
  if (vfs_exists(path.c_str()) && vfs_size(path.c_str()) == want) return true;
  Serial.printf("[VMEM] create %s %dKB\n", path.c_str(), kb);
  MFile *f = vfs_open(path.c_str(), "w");
  if (!f) return false;
  static uint8_t zero[512];
  memset(zero, 0, sizeof(zero));
  size_t left = want;
  bool ok = true;
  while (left > 0) {
    size_t n = left > sizeof(zero) ? sizeof(zero) : left;
    if (vfs_write(f, zero, n) != (int)n) {
      ok = false;
      break;
    }
    left -= n;
  }
  vfs_close(f);
  if (!ok) return false;
  return vfs_size(path.c_str()) == want;
}

void vmem_begin() {
  s_ready = false;
  s_used = 0;
  s_out_kb = 0;
  s_in_kb = 0;
  s_path.clear();
  s_on_sd = false;
  s_total_kb = 0;
  // 交换区大小来自 setupinfo：SD_SWAP（B:\SWAP.SYS）优先；SD_SWAP=0 或无 SD 时用
  // FLASH_SWAP（A:\SWAP.SYS）；两者都 0 → 关闭 swap（只保留软内存池）
  int sd_kb = g_setup.sdSwap;
  int fl_kb = g_setup.flashSwap;
  if (sd_kb < 0) sd_kb = 0;
  if (fl_kb < 0) fl_kb = 0;
  if (sd_kb > SD_SWAP_MAX_KB) sd_kb = SD_SWAP_MAX_KB;
  if (fl_kb > FLASH_SWAP_MAX_KB) fl_kb = FLASH_SWAP_MAX_KB;
  if (vfs_drive_ready('B') && sd_kb > 0) {
    s_on_sd = true;
    s_total_kb = sd_kb;
    s_path = "B:\\SWAP.SYS";
  } else if (fl_kb > 0) {
    s_on_sd = false;
    s_total_kb = fl_kb;
    s_path = "A:\\SWAP.SYS";
  } else {
    term_setColor(COL_CYAN);
    term_printf("Swap: off (SD_SWAP=0, FLASH_SWAP=0)\n");
    term_setColor(COL_WHITE);
    term_flush();
    return;
  }
  if (!ensureSwapFile(s_path, s_total_kb)) {
    Serial.printf("[VMEM] swap file unavailable: %s\n", s_path.c_str());
    term_setColor(COL_RED);
    term_printf("Swap: unavailable (%s %dKB)\n", s_path.c_str(), s_total_kb);
    term_setColor(COL_WHITE);
    term_flush();
    s_total_kb = 0;
    s_path.clear();
    return;
  }
  s_ready = true;
  term_setColor(COL_CYAN);
  term_printf("Swap: %s %dKB (soft pool + swap)\n", s_path.c_str(), s_total_kb);
  term_setColor(COL_WHITE);
  term_flush();
}

bool vmem_ready() { return s_ready; }
const char *vmem_path() { return s_path.c_str(); }
int vmem_total_kb() { return s_total_kb; }
int vmem_used_kb() { return (int)((s_used + 1023) / 1024); }
int vmem_free_kb() {
  if (!s_ready) return 0;
  size_t total = (size_t)s_total_kb * 1024;
  if (s_used >= total) return 0;
  return (int)((total - s_used) / 1024);
}
uint32_t vmem_out_total_kb() { return s_out_kb; }
uint32_t vmem_in_total_kb() { return s_in_kb; }

bool vmem_alloc_swap(size_t bytes) {
  if (bytes == 0) return true;
  if (!s_ready) return false;
  size_t total = (size_t)s_total_kb * 1024;
  if (s_used + bytes > total) return false;
  s_used += bytes;
  s_out_kb += (uint32_t)((bytes + 1023) / 1024);
  return true;
}

void vmem_free_swap(size_t bytes) {
  if (bytes == 0) return;
  if (bytes > s_used) bytes = s_used;
  s_used -= bytes;
  s_in_kb += (uint32_t)((bytes + 1023) / 1024);
}
