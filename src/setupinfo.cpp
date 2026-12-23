#include "setupinfo.h"
#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <strings.h>
#include "vfs.h"
#include "config.h"
#include "proc.h"
#include "term.h"
#include "sound.h"
#include "vmem.h"
#include "esp_mac.h"

Setup g_setup;
std::string g_setup_warn;

static const char *SETUP_PATH = "A:\\setupinfo.txt";
static const char *SETUP_BAK = "A:\\setupinfo.bak";

static void toLowerStr(std::string &s) {
  for (auto &c : s)
    if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
}

static std::string trim(const std::string &s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
  return s.substr(a, b - a);
}

static void readMac(uint8_t mac[6], esp_mac_type_t type) {
  memset(mac, 0, 6);
  esp_read_mac(mac, type);
}
static void formatMac(const uint8_t m[6], char out[20]) {
  snprintf(out, 20, "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
}

void setupinfo_make_default() {
  g_setup.resW = 240;
  g_setup.resH = 135;
  g_setup.memsize = SYS_MEM_MAX_KB;
  g_setup.systemver = MINIOS_SYSTEMVER;
  g_setup.cores = 2;
  uint8_t wm[6], bm[6];
  readMac(wm, ESP_MAC_WIFI_STA);
  readMac(bm, ESP_MAC_BT);
  formatMac(wm, g_setup.macw);
  formatMac(bm, g_setup.macb);
  g_setup.wifiOn = 0;
  g_setup.btOn = 0;
  strncpy(g_setup.name, "MINI-OS", sizeof(g_setup.name) - 1);
  g_setup.name[sizeof(g_setup.name) - 1] = 0;
  g_setup.dispMode = DM_TEXT;
  g_setup.psram = 0;
  g_setup.speaker = 5;
  g_setup.sdSwap = 1024;
  g_setup.flashSwap = 256;
}

static bool parseResolution(const std::string &v, int *w, int *h) {
  int a = 0, b = 0;
  if (sscanf(v.c_str(), "%d*%d", &a, &b) == 2 || sscanf(v.c_str(), "%dx%d", &a, &b) == 2 ||
      sscanf(v.c_str(), "%dX%d", &a, &b) == 2) {
    if (a > 0 && b > 0) {
      *w = a;
      *h = b;
      return true;
    }
  }
  return false;
}

// 解析文本到 g_setup；未知键忽略；返回解析到的键数量
static int parseIntoSetup(const std::string &txt) {
  int count = 0;
  size_t pos = 0;
  while (pos <= txt.size()) {
    size_t nl = txt.find('\n', pos);
    if (nl == std::string::npos) nl = txt.size();
    std::string line = trim(txt.substr(pos, nl - pos));
    pos = nl + 1;
    if (line.empty() || line[0] == '#') continue;
    size_t sep = line.find_first_of(":=");
    if (sep == std::string::npos) continue;
    std::string key = trim(line.substr(0, sep));
    std::string val = trim(line.substr(sep + 1));
    toLowerStr(key);
    if (key == "screen_resolution") {
      int w, h;
      if (parseResolution(val, &w, &h)) {
        g_setup.resW = w;
        g_setup.resH = h;
        count++;
      }
    } else if (key == "memsize") {
      int kb = atoi(val.c_str());
      if (kb <= 0) kb = SYS_MEM_MAX_KB;
      if (kb > SYS_MEM_MAX_KB) kb = SYS_MEM_MAX_KB;
      if (kb < 32) kb = 32;
      g_setup.memsize = kb;
      count++;
    } else if (key == "systemver") {
      g_setup.systemver = MINIOS_SYSTEMVER;  // 系统版本由固件决定
      count++;
    } else if (key == "core_number") {
      int c = atoi(val.c_str());
      if (c < 1) c = 1;
      if (c > 2) c = 2;
      g_setup.cores = c;
      count++;
    } else if (key == "macw") {
      strncpy(g_setup.macw, val.c_str(), sizeof(g_setup.macw) - 1);
      g_setup.macw[sizeof(g_setup.macw) - 1] = 0;
      count++;
    } else if (key == "macb") {
      strncpy(g_setup.macb, val.c_str(), sizeof(g_setup.macb) - 1);
      g_setup.macb[sizeof(g_setup.macb) - 1] = 0;
      count++;
    } else if (key == "wifi_on") {
      g_setup.wifiOn = atoi(val.c_str()) ? 1 : 0;
      count++;
    } else if (key == "bt_on") {
      g_setup.btOn = atoi(val.c_str()) ? 1 : 0;
      count++;
    } else if (key == "name") {
      strncpy(g_setup.name, val.c_str(), sizeof(g_setup.name) - 1);
      g_setup.name[sizeof(g_setup.name) - 1] = 0;
      count++;
    } else if (key == "display_mode") {
      if (strcasecmp(val.c_str(), "graph") == 0 || strcmp(val.c_str(), "1") == 0)
        g_setup.dispMode = DM_GRAPH;
      else
        g_setup.dispMode = DM_TEXT;
      count++;
    } else if (key == "psram") {
      int kb = atoi(val.c_str());
      if (kb != 0) {
        g_setup_warn += "PSRAM not present, forced 0; ";
        kb = 0;
      }
      g_setup.psram = kb;
      count++;
    } else if (key == "speaker") {
      int v = atoi(val.c_str());
      if (v < 0) v = 0;
      if (v > 10) v = 10;
      g_setup.speaker = v;
      count++;
    } else if (key == "sd_swap") {
      int kb = atoi(val.c_str());
      if (kb < 0) kb = 0;
      g_setup.sdSwap = kb;
      count++;
    } else if (key == "flash_swap") {
      int kb = atoi(val.c_str());
      if (kb < 0) kb = 0;
      g_setup.flashSwap = kb;
      count++;
    }
  }
  return count;
}

std::string setupinfo_text() {
  char buf[512];
  snprintf(buf, sizeof(buf),
           "screen_resolution:%d*%d\n"
           "memsize:%d\n"
           "systemver:%.1f\n"
           "core_number:%d\n"
           "MACW:%s\n"
           "MACB:%s\n"
           "WIFI_ON:%d\n"
           "BT_ON:%d\n"
           "name:%s\n"
           "display_mode:%s\n"
           "PSRAM:%d\n"
           "SPEAKER:%d\n"
           "SD_SWAP:%d\n"
           "FLASH_SWAP:%d\n",
           g_setup.resW, g_setup.resH, g_setup.memsize, (double)MINIOS_SYSTEMVER, g_setup.cores,
           g_setup.macw, g_setup.macb, g_setup.wifiOn, g_setup.btOn, g_setup.name,
           g_setup.dispMode == DM_GRAPH ? "graph" : "text", g_setup.psram, g_setup.speaker,
           g_setup.sdSwap, g_setup.flashSwap);
  return std::string(buf);
}

static void sanitizeSetup() {
  if (g_setup.resW > PANEL_W) {
    g_setup.resW = PANEL_W;
    g_setup_warn += "resolution width over panel, clamped; ";
  }
  if (g_setup.resH > PANEL_H) {
    g_setup.resH = PANEL_H;
    g_setup_warn += "resolution height over panel, clamped; ";
  }
  if (g_setup.resW < 8) g_setup.resW = 8;
  if (g_setup.resH < 8) g_setup.resH = 8;
  if (g_setup.memsize > SYS_MEM_MAX_KB) {
    g_setup.memsize = SYS_MEM_MAX_KB;
    g_setup_warn += "memsize over max 400KB, clamped; ";
  }
  if (g_setup.memsize < 32) g_setup.memsize = 32;
  if (g_setup.psram != 0) {
    g_setup.psram = 0;
    g_setup_warn += "PSRAM not present, forced 0; ";
  }
  if (g_setup.cores < 1) g_setup.cores = 1;
  if (g_setup.cores > 2) g_setup.cores = 2;
  if (g_setup.speaker < 0) g_setup.speaker = 0;
  if (g_setup.speaker > 10) g_setup.speaker = 10;
  if (g_setup.sdSwap < 0) g_setup.sdSwap = 0;
  if (g_setup.sdSwap > SD_SWAP_MAX_KB) {
    g_setup.sdSwap = SD_SWAP_MAX_KB;
    g_setup_warn += "SD_SWAP over max 16384KB, clamped; ";
  }
  if (g_setup.flashSwap < 0) g_setup.flashSwap = 0;
  if (g_setup.flashSwap > FLASH_SWAP_MAX_KB) {
    g_setup.flashSwap = FLASH_SWAP_MAX_KB;
    g_setup_warn += "FLASH_SWAP over max 2048KB, clamped; ";
  }
}

bool setupinfo_begin() {
  g_setup_warn.clear();
  bool ok1 = false, ok2 = false;
  std::string t1 = vfs_read_all(SETUP_PATH, &ok1);
  std::string t2;
  if (ok1 && parseIntoSetup(t1) > 0) {
    sanitizeSetup();
    return true;
  }
  // 主文件缺失或无法解析 -> 备份
  t2 = vfs_read_all(SETUP_BAK, &ok2);
  if (ok2 && parseIntoSetup(t2) > 0) {
    sanitizeSetup();
    std::string txt = setupinfo_text();
    vfs_write_all(SETUP_PATH, txt.c_str(), txt.size());
    return true;
  }
  // 默认值
  setupinfo_make_default();
  sanitizeSetup();
  std::string txt = setupinfo_text();
  vfs_write_all(SETUP_PATH, txt.c_str(), txt.size());
  vfs_write_all(SETUP_BAK, txt.c_str(), txt.size());
  Serial.println("[setupinfo] created default setupinfo.txt");
  return true;
}

void setupinfo_apply_screen() {
  g_screen.begin((uint16_t)g_setup.resW, (uint16_t)g_setup.resH, g_setup.dispMode);
}

void setupinfo_apply_mem() { pm_begin(g_setup.memsize); }

void setupinfo_apply_speaker() { sound_set_volume(g_setup.speaker); }

bool setupinfo_set(const char *key_, const char *value, std::string *msg) {
  std::string key = trim(key_ ? key_ : "");
  std::string val = trim(value ? value : "");
  toLowerStr(key);
  bool changed = true;
  bool swapChanged = false;
  if (key == "screen_resolution") {
    int w, h;
    if (!parseResolution(val, &w, &h)) {
      if (msg) *msg = "invalid resolution (expected W*H)";
      return false;
    }
    if (w > PANEL_W || h > PANEL_H) {
      if (msg) *msg = "over panel limit 240*135, clamped";
      if (w > PANEL_W) w = PANEL_W;
      if (h > PANEL_H) h = PANEL_H;
    }
    g_setup.resW = w;
    g_setup.resH = h;
    g_screen.setResolution((uint16_t)w, (uint16_t)h);
    g_screen.clearCells(0);
    if (g_screen.mode() == DM_GRAPH) g_screen.clearFb(0);
    term_begin();
    g_screen.commit();
  } else if (key == "memsize") {
    int kb = atoi(val.c_str());
    if (kb <= 0) {
      if (msg) *msg = "invalid memsize";
      return false;
    }
    if (kb > SYS_MEM_MAX_KB) {
      kb = SYS_MEM_MAX_KB;
      if (msg) *msg = "memsize max 400KB, clamped";
    }
    if (kb < 32) {
      kb = 32;
      if (msg) *msg = "memsize min 32KB, clamped";
    }
    g_setup.memsize = kb;
    pm_set_total_kb(kb);
  } else if (key == "core_number") {
    int c = atoi(val.c_str());
    if (c < 1 || c > 2) {
      if (msg) *msg = "core_number must be 1 or 2";
      return false;
    }
    g_setup.cores = c;
  } else if (key == "name") {
    if (val.empty() || val.size() > 31) {
      if (msg) *msg = "name length 1..31";
      return false;
    }
    strncpy(g_setup.name, val.c_str(), sizeof(g_setup.name) - 1);
    g_setup.name[sizeof(g_setup.name) - 1] = 0;
  } else if (key == "display_mode") {
    if (strcasecmp(val.c_str(), "text") == 0) {
      g_setup.dispMode = DM_TEXT;
      g_screen.setMode(DM_TEXT);
      g_screen.clearCells(0);
      g_screen.commit();
    } else if (strcasecmp(val.c_str(), "graph") == 0) {
      g_setup.dispMode = DM_GRAPH;
      g_screen.setMode(DM_GRAPH);
      g_screen.commit();
    } else {
      if (msg) *msg = "display_mode must be text or graph";
      return false;
    }
  } else if (key == "wifi_on") {
    g_setup.wifiOn = atoi(val.c_str()) ? 1 : 0;
    if (g_setup.wifiOn && msg) *msg = "WIFI_ON=1 saved (radio starts at next boot; WIFI ON now)";
  } else if (key == "bt_on") {
    g_setup.btOn = atoi(val.c_str()) ? 1 : 0;
    if (g_setup.btOn && msg) *msg = "BT_ON=1 saved (BT stack not enabled in this build)";
  } else if (key == "psram") {
    int kb = atoi(val.c_str());
    if (kb != 0) {
      if (msg) *msg = "no PSRAM on this board, must be 0";
      return false;
    }
    g_setup.psram = 0;
  } else if (key == "speaker") {
    char *endp = nullptr;
    long lv = strtol(val.c_str(), &endp, 10);
    if (endp == val.c_str() || (endp && *endp != 0)) {
      if (msg) *msg = "speaker must be a number 0..10";
      return false;
    }
    int v = (int)lv;
    if (v < 0) {
      v = 0;
      if (msg) *msg = "speaker range 0..10, clamped";
    }
    if (v > 10) {
      v = 10;
      if (msg) *msg = "speaker range 0..10, clamped";
    }
    g_setup.speaker = v;
    sound_set_volume(v);  // 立即生效
    if (v > 0) sound_beep(880, 60);  // 试听提示音（0 档静音）
  } else if (key == "sd_swap" || key == "flash_swap") {
    char *endp = nullptr;
    long lv = strtol(val.c_str(), &endp, 10);
    if (endp == val.c_str() || (endp && *endp != 0)) {
      if (msg) *msg = "swap size must be a number in KB (0 = off)";
      return false;
    }
    int kb = (int)lv;
    int maxkb = (key == "sd_swap") ? SD_SWAP_MAX_KB : FLASH_SWAP_MAX_KB;
    if (kb < 0) {
      kb = 0;
      if (msg) *msg = "swap size range 0.." + std::to_string(maxkb) + "KB, clamped";
    }
    if (kb > maxkb) {
      kb = maxkb;
      if (msg) *msg = "swap size range 0.." + std::to_string(maxkb) + "KB, clamped";
    }
    if (key == "sd_swap")
      g_setup.sdSwap = kb;
    else
      g_setup.flashSwap = kb;
    swapChanged = true;
  } else if (key == "macw" || key == "macb" || key == "systemver") {
    if (msg) *msg = key + " is read-only";
    return false;
  } else {
    if (msg) *msg = "unknown key: " + key;
    return false;
  }
  if (!changed) return false;
  sanitizeSetup();
  std::string txt = setupinfo_text();
  bool ok = vfs_write_all(SETUP_PATH, txt.c_str(), txt.size());
  vfs_write_all(SETUP_BAK, txt.c_str(), txt.size());
  if (!ok && msg) *msg = "save failed";
  if (ok && swapChanged) {
    if (vmem_used_kb() > 0) {
      if (msg) *msg = "swap in use; new size applies at next boot";
    } else {
      vmem_begin();  // 立即按新大小重建交换文件（会打印 Swap: 行）
      char b[80];
      if (vmem_ready())
        snprintf(b, sizeof(b), "swap %dKB on %s", vmem_total_kb(), vmem_path());
      else
        snprintf(b, sizeof(b), "swap off");
      if (msg) {
        if (!msg->empty()) *msg += "; ";
        *msg += b;
      }
    }
  }
  return ok;
}
