#include "sdcard.h"
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <string.h>
#include "config.h"
#include "term.h"
#include "kbd.h"
#include "ff.h"
#include "sd_diskio.h"

// Cardputer microSD 引脚（SPI）
static const int PIN_SD_SCK = 40;
static const int PIN_SD_MISO = 39;
static const int PIN_SD_MOSI = 14;
static const int PIN_SD_CS = 12;
static const uint32_t SD_FREQ = 25000000;
static const char *SD_MOUNT = "/sd";
static const uint8_t SD_MAX_FILES = 5;
static const uint32_t SD_PROMPT_TIMEOUT_MS = 20000;

static SPIClass s_spi;
static bool s_spi_on = false;
static bool s_mounted = false;
static bool s_present = false;
static bool s_busy = false;

// 无卡检测：Cardputer 没有卡检测开关，空座时 MISO 悬空，需要用上拉 + CMD0/CMD8 判定
static bool probeCard() {
  // 注意 pinMode 会把引脚复用重置为普通 GPIO，必须在 s_spi 首次 begin 之前调用；
  // 总线已启动时再 pinMode 会切断 MISO 的 SPI 复用 → 第二次探卡读不到卡响应（恒 0xFF）。
  if (!s_spi_on) {
    pinMode(PIN_SD_MISO, INPUT_PULLUP);
    s_spi.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
    s_spi_on = true;
  }
  pinMode(PIN_SD_CS, OUTPUT);
  digitalWrite(PIN_SD_CS, HIGH);

  s_spi.beginTransaction(SPISettings(400000, MSBFIRST, SPI_MODE0));
  // 上电/热插后的额外时钟（SD 规范要求 ≥74 个时钟，再接受命令）
  for (uint8_t i = 0; i < 20; i++) s_spi.transfer(0xFF);

  // CMD0 最多尝试 20 次（约 1 秒）：新卡/热插卡上电后可能还没退出内部初始化
  uint8_t cmd0 = 0xFF;
  for (int attempt = 0; attempt < 20 && cmd0 != 0x01; attempt++) {
    digitalWrite(PIN_SD_CS, HIGH);
    s_spi.transfer(0xFF);
    digitalWrite(PIN_SD_CS, LOW);
    s_spi.transfer(0x40);  // CMD0: GO_IDLE_STATE
    s_spi.transfer(0x00);
    s_spi.transfer(0x00);
    s_spi.transfer(0x00);
    s_spi.transfer(0x00);
    s_spi.transfer(0x95);
    for (uint8_t i = 0; i < 16; i++) {
      cmd0 = s_spi.transfer(0xFF);
      if ((cmd0 & 0x80) == 0) break;
    }
    digitalWrite(PIN_SD_CS, HIGH);
    s_spi.transfer(0xFF);
    if (cmd0 != 0x01) delay(50);
  }

  bool present = false;
  if (cmd0 == 0x01) {
    // CMD8: SEND_IF_COND，确认 v2 卡（R7 低 12 位应为 0x1AA）
    digitalWrite(PIN_SD_CS, LOW);
    s_spi.transfer(0x48);
    s_spi.transfer(0x00);
    s_spi.transfer(0x00);
    s_spi.transfer(0x01);
    s_spi.transfer(0xAA);
    s_spi.transfer(0x87);
    uint8_t r8 = 0xFF;
    for (uint8_t i = 0; i < 16; i++) {
      r8 = s_spi.transfer(0xFF);
      if ((r8 & 0x80) == 0) break;
    }
    uint8_t r7[4] = {0xFF, 0xFF, 0xFF, 0xFF};
    if (r8 == 0x01) {
      for (uint8_t i = 0; i < 4; i++) r7[i] = s_spi.transfer(0xFF);
      present = (r7[2] == 0x01 && r7[3] == 0xAA);
    } else if (r8 == 0x05) {
      // 旧版 v1 卡：CMD8 非法命令，但卡确实应答了 CMD0
      present = true;
    }
    digitalWrite(PIN_SD_CS, HIGH);
    s_spi.transfer(0xFF);
  }
  s_spi.endTransaction();
  // 不调用 s_spi.end()：CS 已抬高、引脚空闲，保持总线开启即可（停总线/解绑引脚会影响
  // 同芯片上其他 SPI 使用者的状态）。
  return present;
}

// 正常挂载（不格式化）
static bool mountNoFormat() {
  return SD.begin(PIN_SD_CS, s_spi, SD_FREQ, SD_MOUNT, SD_MAX_FILES, false);
}

// 假定当前卷未挂载（diskio 号空闲或已 SD.end()）：整卡 f_mkfs(FAT32) 后重新挂载
static bool mkfsFat32ThenMount() {
  delay(30);
  uint8_t pdrv = sdcard_init(PIN_SD_CS, &s_spi, SD_FREQ);
  Serial.printf("[SD] fmt: init pdrv=%u\n", (unsigned)pdrv);
  if (pdrv == 0xFF) return false;
  char drv[3] = {(char)('0' + pdrv), ':', 0};
  BYTE *work = (BYTE *)malloc(FF_MAX_SS);
  bool mkfs_ok = false;
  int fr = -1;
  if (work) {
    MKFS_PARM opt;
    memset(&opt, 0, sizeof(opt));
    opt.fmt = FM_FAT32;
    fr = (int)f_mkfs(drv, &opt, work, FF_MAX_SS);
    free(work);
    mkfs_ok = (fr == FR_OK);
  }
  sdcard_uninit(pdrv);
  Serial.printf("[SD] format FAT32 pdrv=%u -> %d\n", (unsigned)pdrv, fr);
  if (!mkfs_ok) return false;
  s_present = true;
  return SD.begin(PIN_SD_CS, s_spi, SD_FREQ, SD_MOUNT, SD_MAX_FILES, false);
}

// 交互询问是否格式化：1=是, 0=否, -1=超时
static int promptFormat() {
  term_setColor(COL_YELLOW);
  term_puts("B: SD card found but filesystem is not FAT/readable.\n");
  term_puts("Format SD card (all data will be erased)? (Y/N) ");
  term_setColor(COL_WHITE);
  term_flush();

  uint32_t t0 = millis();
  bool answered = false;
  bool yes = false;
  while (millis() - t0 < SD_PROMPT_TIMEOUT_MS) {
    KeyEvent ev;
    if (!kbd_get(&ev, 100)) continue;
    if (ev.code == KC_CHAR) {
      char c = ev.ch;
      if (c == 'y' || c == 'Y') {
        yes = true;
        answered = true;
        break;
      }
      if (c == 'n' || c == 'N') {
        answered = true;
        break;
      }
    } else if (ev.code == KC_ESC || ev.code == KC_ENTER) {
      answered = true;
      break;
    }
  }
  // 吃掉串口发送 "y\r" 残留的回车，避免变成一条空命令
  KeyEvent ev2;
  while (kbd_get(&ev2, 0)) {
    if (!(ev2.code == KC_ENTER || (ev2.code == KC_CHAR && (unsigned char)ev2.ch < 0x20))) break;
  }
  if (answered) {
    term_putc(yes ? 'Y' : 'N');
  }
  term_putc('\n');
  term_flush();
  if (!answered) {
    term_puts("B: timeout, SD not formatted\n");
    term_flush();
    return -1;
  }
  return yes ? 1 : 0;
}

bool sdcard_ensure_mounted() {
  if (s_mounted) return true;
  if (s_busy) return false;
  s_busy = true;
  bool ok = false;

  if (!s_present) {
    if (!probeCard()) {
      s_busy = false;
      return false;
    }
    s_present = true;
  }

  if (mountNoFormat()) {
    ok = true;
  } else {
    // 挂载失败时再确认一次卡是否还在（比如之前在“格式化?”提示处拒绝后卡被拔走），
    // 避免对空卡座误报格式化提示
    if (!probeCard()) {
      s_present = false;
      s_busy = false;
      return false;
    }
    int ans = promptFormat();
    if (ans == 1) {
      term_setColor(COL_YELLOW);
      term_puts("Formatting SD card (FAT32), please wait...\n");
      term_setColor(COL_WHITE);
      term_flush();
      ok = mkfsFat32ThenMount();
      if (!ok) {
        term_setColor(COL_RED);
        term_puts("B: SD format/mount failed (card error?)\n");
        term_setColor(COL_WHITE);
        term_flush();
      }
    } else {
      term_puts("B: SD not formatted, drive B: unavailable\n");
      term_flush();
    }
  }

  s_mounted = ok;
  s_busy = false;
  return ok;
}

void sdcard_begin() {
  bool ok = sdcard_ensure_mounted();
  if (ok) {
    uint64_t tot = sdcard_total_bytes();
    uint64_t used = sdcard_used_bytes();
    uint64_t freeb = tot > used ? tot - used : 0;
    uint64_t raw = sdcard_card_bytes();
    term_setColor(COL_GREEN);
    term_printf("B: SD card %uMB total, %uMB free\n", (unsigned)(tot / (1024ULL * 1024ULL)),
                (unsigned)(freeb / (1024ULL * 1024ULL)));
    if (raw && raw != tot) {
      term_printf("B: card raw %uMB (volume %uMB)\n", (unsigned)(raw / (1024ULL * 1024ULL)),
                  (unsigned)(tot / (1024ULL * 1024ULL)));
    }
    term_setColor(COL_WHITE);
    term_flush();
  } else if (!s_present) {
    term_printf("B: no SD card\n");
    term_flush();
  }
}

bool sdcard_mounted() { return s_mounted; }
bool sdcard_present() { return s_present; }

uint64_t sdcard_total_bytes() {
  if (!s_mounted) return 0;
  uint64_t t = SD.totalBytes();
  if (t == 0) t = SD.cardSize();
  return t;
}

uint64_t sdcard_used_bytes() {
  if (!s_mounted) return 0;
  return SD.usedBytes();
}

uint64_t sdcard_card_bytes() {
  if (!s_mounted) return 0;
  return SD.cardSize();
}

// 整卡重新格式化为 FAT32：
//   1) 卸载当前卷（VFS 路径与 diskio 由 SD.end() 释放）
//   2) 直接 sdcard_init 拿到 pdrv，用 FatFs f_mkfs(FM_FAT32) 重建卷
//   3) sdcard_uninit 释放磁盘号，再走正常 SD.begin() 挂载
bool sdcard_format_fat32() {
  Serial.println("[SD] fmt: end");
  SD.end();
  s_mounted = false;
  return mkfsFat32ThenMount();
}
