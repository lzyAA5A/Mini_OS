#pragma once
#include <stdint.h>
#include <string>
#include "screen.h"

struct Setup {
  int resW = 240;
  int resH = 135;
  int memsize = 400;          // KB, 默认/上限 SYS_MEM_MAX_KB (400)，总内存严格按此值
  float systemver = 1.0f;
  int cores = 2;
  char macw[20] = "00:00:00:00:00:00";
  char macb[20] = "00:00:00:00:00:01";
  int wifiOn = 0;             // 蓝牙/WiFi 先不开
  int btOn = 0;
  char name[32] = "MINI-OS";
  DisplayMode dispMode = DM_TEXT;
  int psram = 0;              // 本机无 PSRAM，只能为 0
  int speaker = 5;            // 扬声器音量 0..10（0 = 关，10 = 最大）
  int sdSwap = 1024;          // SD 交换文件大小 KB（B:\SWAP.SYS；0 = 不用 SD 做 swap）
  int flashSwap = 256;        // Flash 交换文件大小 KB（A:\SWAP.SYS；SD 不可用或 SD_SWAP=0 时用）
};

// swap 大小上限（KB）：SD 卡很宽裕，internal flash (A: FFat ≈ 4.9MB) 留出文件空间
#define SD_SWAP_MAX_KB 16384
#define FLASH_SWAP_MAX_KB 2048

extern Setup g_setup;

// 挂载后调用：从 A:\setupinfo.txt 加载（缺失/损坏则用备份或默认值创建），并应用
bool setupinfo_begin();
// 生成默认内容（不写盘）
void setupinfo_make_default();
// 应用屏幕相关（在 g_screen.begin 之前用 setupinfo_apply_screen，或直接传参）
void setupinfo_apply_screen();
void setupinfo_apply_mem();
void setupinfo_apply_speaker();
// 修改并保存（写主文件 + 备份），key 大小写不敏感
bool setupinfo_set(const char *key, const char *value, std::string *msg = nullptr);
// 序列化为文本
std::string setupinfo_text();
// 最近一次加载/修改里的警告（如分辨率超限被钳制）
extern std::string g_setup_warn;
