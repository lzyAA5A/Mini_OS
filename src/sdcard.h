#pragma once
#include <stdint.h>

// SD 卡（B: 盘，SPI: SCK=40 MISO=39 MOSI=14 CS=12）
// 启动时探测并挂载；文件系统不是 FAT 时交互提示是否格式化。
void sdcard_begin();
// 按需挂载（访问 B: 时调用）；true = B: 可用
bool sdcard_ensure_mounted();
bool sdcard_mounted();
bool sdcard_present();
uint64_t sdcard_total_bytes();
uint64_t sdcard_used_bytes();
// 卡报告的原生容量（SD.cardSize，字节；格式化后可对照卷容量判断卡是否足量）
uint64_t sdcard_card_bytes();
// 抹掉卡上全部内容并格式化为 FAT32（整卡），随后重新挂载；true = 成功
bool sdcard_format_fat32();
