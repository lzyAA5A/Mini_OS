#pragma once
#include <stdint.h>
#include <string>
#include <vector>

// 构建开关：-DMINIOS_WIFI=0 时不链 WiFi/lwIP（白赚 ~36KB 堆：静态 .bss 少 25KB + 运行时开销），
// 代价是没有 WIFI 命令。默认 1。
#ifndef MINIOS_WIFI
#define MINIOS_WIFI 1
#endif

// WiFi 支持（STA 模式，ESP32-S3 单射频）：惰性初始化 —— 只有用到 WIFI 命令时才开射频。
// 注意 RAM：链入 WiFi 栈后开机堆 232KB → 195KB；WIFI ON 建射频时再吃 ~58KB（剩 ~136KB）；
// WIFI OFF 只还回 ~40KB（剩 ~177KB，库内部结构常驻）。
bool wifi_ensure();  // 开射频 + STA 模式
bool wifi_active();
void wifi_shutdown();
void wifi_autostart();  // 开机按 setupinfo WIFI_ON 决定是否启动

// 扫描（阻塞；结果缓存，按 RSSI 降序）。返回网络数，失败 -1。
int wifi_scan_blocking();
int wifi_scan_count();
bool wifi_scan_item(int i, std::string *ssid, int *rssi, int *chan, int *enc);
const char *wifi_enc_name(int enc);

// 连接 / 断开
bool wifi_connect(const char *ssid, const char *pass, uint32_t timeout_ms);
void wifi_disconnect();
const char *wifi_status_name();
bool wifi_is_connected();
std::string wifi_ip();
std::string wifi_gw();
std::string wifi_netmask();
std::string wifi_mac();
int wifi_rssi();
std::string wifi_ssid();

// 连通性测试：DNS + TCP 连接（port）
bool wifi_tcp_test(const char *host, uint16_t port, uint32_t timeout_ms, uint32_t *ms_out,
                   std::string *ip_out);

// 简易 HTTP/1.0 GET（明文 80 端口，不跟 3xx/HTTPS）
bool wifi_http_get(const char *host, const char *path, std::string *status, std::string *preview,
                   int *total_bytes, uint32_t timeout_ms);
