#include <Arduino.h>
#include <esp_system.h>
#include <M5Cardputer.h>
#include "config.h"
#include "screen.h"
#include "term.h"
#include "kbd.h"
#include "vfs.h"
#include "setupinfo.h"
#include "proc.h"
#include "shell.h"
#include "sdcard.h"
#include "vmem.h"
#include "pages.h"
#include "wifinet.h"
#include "sound.h"

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);
  // 外设提前初始化：显示/键盘/电源/RTC/喇叭（M5Unified 统一初始化），WiFi/BT 不启动
  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  sound_begin();

  bool fsok = vfs_begin();
  setupinfo_begin();
  setupinfo_apply_mem();
  setupinfo_apply_speaker();
  setupinfo_apply_screen();
  term_begin();
  pages_begin();
  kbd_begin();
  shell_begin();
  shell_ensure_samples();

  if (g_setup.dispMode == DM_TEXT) {
    term_clear();
  } else {
    g_screen.clearFb(COL_BLACK);
    g_screen.commit();
  }
  term_setColor(COL_CYAN);
  term_printf("Mini_OS v%s\n", MINIOS_VERSION);
  term_setColor(COL_WHITE);
  term_printf("Display %dx%d %s  Mem %dKB\n", g_setup.resW, g_setup.resH,
              g_setup.dispMode == DM_GRAPH ? "graph" : "text", g_setup.memsize);
  term_printf("Machine %s  Cores %d\n", g_setup.name, g_setup.cores);
  term_printf("MACW %s\n", g_setup.macw);
  term_printf("Type HELP. Everything is a file.\n");
  if (!fsok) term_printf("WARN: FAT mount failed\n");
  if (!g_setup_warn.empty()) term_printf("NOTE: %s\n", g_setup_warn.c_str());
  term_flush();
  // B: 盘 = SD 卡（探测/挂载；文件系统不对时交互询问是否格式化）
  sdcard_begin();
  // 虚拟内存：软内存池 + 交换文件（SD 上 B:\SWAP.SYS，无 SD 时 A:\SWAP.SYS）
  vmem_begin();
  // WiFi 惰性：只有 setupinfo WIFI_ON=1 才开机启动射频（默认 0，省堆）
#if MINIOS_WIFI
  wifi_autostart();
#endif
  Serial.printf("[HEAP] boot free=%uKB\n", (unsigned)(esp_get_free_heap_size() / 1024));
  Serial.println("MINIOS-BOOT-OK");
  shell_run();
}

void loop() { delay(1000); }
