#include "wifinet.h"
#include <Arduino.h>
#include "setupinfo.h"

#if !MINIOS_WIFI
// -DMINIOS_WIFI=0：不链 WiFi/lwIP，全部走桩（WIFI 命令会提示未编入）
bool wifi_ensure() { return false; }
bool wifi_active() { return false; }
void wifi_shutdown() {}
void wifi_autostart() {}
int wifi_scan_blocking() { return -1; }
int wifi_scan_count() { return 0; }
bool wifi_scan_item(int, std::string *, int *, int *, int *) { return false; }
const char *wifi_enc_name(int) { return "?"; }
bool wifi_connect(const char *, const char *, uint32_t) { return false; }
void wifi_disconnect() {}
const char *wifi_status_name() { return "NOT_BUILT"; }
bool wifi_is_connected() { return false; }
std::string wifi_ip() { return "-"; }
std::string wifi_gw() { return "-"; }
std::string wifi_netmask() { return "-"; }
std::string wifi_mac() { return std::string(g_setup.macw); }
int wifi_rssi() { return 0; }
std::string wifi_ssid() { return "-"; }
bool wifi_tcp_test(const char *, uint16_t, uint32_t, uint32_t *, std::string *) { return false; }
bool wifi_http_get(const char *, const char *, std::string *, std::string *, int *, uint32_t) {
  return false;
}
#else
#include <WiFi.h>
#include <esp_system.h>
#include <string.h>
#include <stdlib.h>

static bool s_active = false;

struct WifiScanItem {
  std::string ssid;
  int rssi;
  int chan;
  int enc;
};
static std::vector<WifiScanItem> s_scan;

const char *wifi_enc_name(int e) {
  switch (e) {
    case WIFI_AUTH_OPEN: return "OPEN";
    case WIFI_AUTH_WEP: return "WEP";
    case WIFI_AUTH_WPA_PSK: return "WPA";
    case WIFI_AUTH_WPA2_PSK: return "WPA2";
    case WIFI_AUTH_WPA_WPA2_PSK: return "WPA2";
    case WIFI_AUTH_WPA2_ENTERPRISE: return "WPA2E";
    case WIFI_AUTH_WPA3_PSK: return "WPA3";
    case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA3";
    case WIFI_AUTH_WAPI_PSK: return "WAPI";
    default: return "ENC";
  }
}

bool wifi_active() { return s_active; }

bool wifi_ensure() {
  if (s_active) return true;
  Serial.printf("[WIFI] init heap=%uKB\n", (unsigned)(esp_get_free_heap_size() / 1024));
  if (!WiFi.mode(WIFI_STA)) {
    Serial.println("[WIFI] mode(WIFI_STA) failed");
    return false;
  }
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  s_active = true;
  Serial.printf("[WIFI] ready mac=%s heap=%uKB\n", WiFi.macAddress().c_str(),
                (unsigned)(esp_get_free_heap_size() / 1024));
  return true;
}

void wifi_shutdown() {
  if (!s_active) return;
  WiFi.disconnect(true, false);
  WiFi.mode(WIFI_OFF);
  s_active = false;
  Serial.printf("[WIFI] off heap=%uKB\n", (unsigned)(esp_get_free_heap_size() / 1024));
}

void wifi_autostart() {
  if (!g_setup.wifiOn) return;
  if (wifi_ensure()) Serial.println("[WIFI] autostart (WIFI_ON=1)");
}

int wifi_scan_blocking() {
  if (!wifi_ensure()) return -1;
  s_scan.clear();
  int n = WiFi.scanNetworks(false, true);  // 阻塞扫描，包含隐藏 SSID
  if (n < 0) return -1;
  for (int i = 0; i < n; i++) {
    WifiScanItem it;
    it.ssid = WiFi.SSID(i).c_str();
    it.rssi = (int)WiFi.RSSI(i);
    it.chan = (int)WiFi.channel(i);
    it.enc = (int)WiFi.encryptionType(i);
    s_scan.push_back(it);
  }
  WiFi.scanDelete();
  // 按 RSSI 降序（插入排序）
  for (size_t i = 1; i < s_scan.size(); i++) {
    WifiScanItem k = s_scan[i];
    size_t j = i;
    while (j > 0 && s_scan[j - 1].rssi < k.rssi) {
      s_scan[j] = s_scan[j - 1];
      j--;
    }
    s_scan[j] = k;
  }
  return (int)s_scan.size();
}

int wifi_scan_count() { return (int)s_scan.size(); }

bool wifi_scan_item(int i, std::string *ssid, int *rssi, int *chan, int *enc) {
  if (i < 0 || i >= (int)s_scan.size()) return false;
  if (ssid) *ssid = s_scan[i].ssid;
  if (rssi) *rssi = s_scan[i].rssi;
  if (chan) *chan = s_scan[i].chan;
  if (enc) *enc = s_scan[i].enc;
  return true;
}

bool wifi_connect(const char *ssid, const char *pass, uint32_t timeout_ms) {
  if (!ssid || !*ssid) return false;
  if (!wifi_ensure()) return false;
  WiFi.disconnect(false, false);
  delay(60);
  WiFi.begin(ssid, pass ? pass : "");
  uint32_t t0 = millis();
  while (millis() - t0 < timeout_ms) {
    wl_status_t st = WiFi.status();
    if (st == WL_CONNECTED) return true;
    if (millis() - t0 > 2500 && (st == WL_NO_SSID_AVAIL || st == WL_CONNECT_FAILED)) {
      return false;  // 明确失败，不用等满超时
    }
    delay(120);
  }
  return WiFi.status() == WL_CONNECTED;
}

void wifi_disconnect() {
  if (!s_active) return;
  WiFi.disconnect(false, false);
}

const char *wifi_status_name() {
  switch (WiFi.status()) {
    case WL_IDLE_STATUS: return "IDLE";
    case WL_NO_SSID_AVAIL: return "NO_SSID";
    case WL_SCAN_COMPLETED: return "SCAN";
    case WL_CONNECTED: return "CONNECTED";
    case WL_CONNECT_FAILED: return "CONNECT_FAILED";
    case WL_CONNECTION_LOST: return "CONNECTION_LOST";
    case WL_DISCONNECTED: return "DISCONNECTED";
    case WL_STOPPED: return "STOPPED";
    default: return "?";
  }
}

bool wifi_is_connected() { return s_active && WiFi.status() == WL_CONNECTED; }
std::string wifi_ip() { return wifi_is_connected() ? std::string(WiFi.localIP().toString().c_str()) : std::string("-"); }
std::string wifi_gw() { return wifi_is_connected() ? std::string(WiFi.gatewayIP().toString().c_str()) : std::string("-"); }
std::string wifi_netmask() { return wifi_is_connected() ? std::string(WiFi.subnetMask().toString().c_str()) : std::string("-"); }
std::string wifi_mac() {
  if (s_active) {
    std::string m = WiFi.macAddress().c_str();
    if (m != "00:00:00:00:00:00") return m;
  }
  return std::string(g_setup.macw);
}
int wifi_rssi() { return wifi_is_connected() ? (int)WiFi.RSSI() : 0; }
std::string wifi_ssid() { return wifi_is_connected() ? std::string(WiFi.SSID().c_str()) : std::string("-"); }

bool wifi_tcp_test(const char *host, uint16_t port, uint32_t timeout_ms, uint32_t *ms_out,
                   std::string *ip_out) {
  if (!host || !*host) return false;
  if (!wifi_ensure()) return false;
  IPAddress ip;
  if (!WiFi.hostByName(host, ip)) {
    if (ip_out) *ip_out = "-";
    if (ms_out) *ms_out = 0;
    return false;
  }
  if (ip_out) *ip_out = std::string(ip.toString().c_str());
  WiFiClient c;
  uint32_t t0 = millis();
  int r = c.connect(ip, port, (int32_t)timeout_ms);
  uint32_t dt = millis() - t0;
  if (ms_out) *ms_out = dt;
  if (r == 1) c.stop();
  return r == 1;
}

bool wifi_http_get(const char *host, const char *path, std::string *status, std::string *preview,
                   int *total_bytes, uint32_t timeout_ms) {
  if (!host || !*host) return false;
  if (!wifi_ensure()) return false;
  if (!path || !*path) path = "/";
  WiFiClient c;
  IPAddress ip;
  if (!WiFi.hostByName(host, ip)) return false;
  if (c.connect(ip, 80, (int32_t)timeout_ms) != 1) return false;
  char req[300];
  snprintf(req, sizeof(req),
           "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: Mini_OS/1.0\r\nConnection: close\r\n\r\n",
           path, host);
  c.print(req);
  uint32_t t0 = millis();
  std::string all;
  all.reserve(1024);
  while (millis() - t0 < timeout_ms) {
    int avail = c.available();
    if (avail > 0) {
      char buf[256];
      int n = c.read((uint8_t *)buf, (size_t)(avail > (int)sizeof(buf) ? (int)sizeof(buf) : avail));
      if (n > 0) all.append(buf, (size_t)n);
      if (all.size() >= 4096) break;
    } else if (!c.connected()) {
      break;
    } else {
      delay(5);
    }
  }
  c.stop();
  if (total_bytes) *total_bytes = (int)all.size();
  if (all.empty()) return false;
  size_t eol = all.find('\n');
  std::string first = (eol == std::string::npos) ? all : all.substr(0, eol);
  while (!first.empty() && (first.back() == '\r' || first.back() == '\n')) first.pop_back();
  if (status) *status = first;
  size_t body = all.find("\r\n\r\n");
  size_t p = (body == std::string::npos) ? 0 : body + 4;
  if (preview) {
    std::string pv = all.substr(p, 200);
    for (char &ch : pv)
      if (ch == '\r' || ch == '\n' || ch == '\t') ch = ' ';
    *preview = pv;
  }
  return first.compare(0, 5, "HTTP/") == 0;
}
#endif  // MINIOS_WIFI
