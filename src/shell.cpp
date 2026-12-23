#include "shell.h"
#include <Arduino.h>
#include <FFat.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include <vector>
#include <string>
#include <algorithm>
#include "config.h"
#include "screen.h"
#include "term.h"
#include "kbd.h"
#include "vfs.h"
#include "sdcard.h"
#include "vmem.h"
#include "setupinfo.h"
#include "proc.h"
#include "script.h"
#include "te.h"
#include "interp_bat.h"
#include "interp_py.h"
#include "compiler.h"
#include "bench.h"
#include "ccedit.h"
#include "pyedit.h"
#include "pages.h"
#include "wifinet.h"

#define TE_MEM_KB 64

// ---------------------------------------------------------------------------
// 输出汇聚（支持 > / >> 文件重定向）
// ---------------------------------------------------------------------------
struct ShellOut {
  bool toFile = false;
  bool append = false;
  std::string fname;  // 已解析显示路径
  std::string buf;

  void write(const char *s, size_t n) {
    if (toFile) {
      buf.append(s, n);
      return;
    }
    for (size_t i = 0; i < n; i++) term_putc(s[i]);
  }
  void write(const char *s) { write(s, strlen(s)); }
  void print(const std::string &s) { write(s.c_str(), s.size()); }
  void printf(const char *fmt, ...) {
    char tmp[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    write(tmp);
  }
  void error(const char *fmt, ...) {
    char tmp[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (toFile) {
      buf += tmp;
    } else {
      term_setColor(COL_RED);
      write(tmp);
      term_setColor(COL_WHITE);
    }
  }
  void flush() {
    if (toFile) {
      bool ok = append ? vfs_append(fname.c_str(), buf.data(), buf.size())
                       : vfs_write_all(fname.c_str(), buf.data(), buf.size());
      if (!ok) {
        term_setColor(COL_RED);
        term_printf("write failed: %s\n", fname.c_str());
        term_setColor(COL_WHITE);
        term_flush();
      }
      buf.clear();
    } else {
      term_flush();
    }
  }
};

// ---------------------------------------------------------------------------
// 工具
// ---------------------------------------------------------------------------
static std::string upper(std::string s) {
  for (auto &c : s)
    if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
  return s;
}
static std::string lower(std::string s) {
  for (auto &c : s)
    if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
  return s;
}

static const char *pathErr() {
  const char *e = vfs_last_error();
  return (e && *e) ? e : "invalid path";
}

static std::string baseOf(const std::string &p) {
  size_t i = p.find_last_of("\\/");
  return (i == std::string::npos) ? p : p.substr(i + 1);
}

static std::string extOf(const std::string &p) {
  std::string b = baseOf(p);
  size_t d = b.find_last_of('.');
  if (d == std::string::npos) return "";
  return upper(b.substr(d + 1));
}

static std::string joinArgs(const std::vector<std::string> &a, size_t from) {
  std::string r;
  for (size_t i = from; i < a.size(); i++) {
    if (!r.empty()) r += " ";
    r += a[i];
  }
  return r;
}

static std::vector<std::string> tokenize(const std::string &line) {
  std::vector<std::string> out;
  size_t i = 0;
  while (i < line.size()) {
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) i++;
    if (i >= line.size()) break;
    if (line[i] == '>') {
      if (i + 1 < line.size() && line[i + 1] == '>') {
        out.push_back(">>");
        i += 2;
      } else {
        out.push_back(">");
        i++;
      }
      continue;
    }
    std::string tok;
    bool q = false;
    while (i < line.size()) {
      char c = line[i];
      if (q) {
        if (c == '"') {
          q = false;
          i++;
        } else {
          tok += c;
          i++;
        }
      } else if (c == '"') {
        q = true;
        i++;
      } else if (c == ' ' || c == '\t') {
        break;
      } else if (c == '>') {
        break;
      } else {
        tok += c;
        i++;
      }
    }
    if (!tok.empty()) out.push_back(tok);
  }
  return out;
}

static std::string readHead(const std::string &disp, size_t n) {
  MFile *f = vfs_open(disp.c_str(), "r");
  if (!f) return "";
  std::string out;
  char buf[256];
  while (out.size() < n) {
    size_t want = n - out.size();
    if (want > sizeof(buf)) want = sizeof(buf);
    int r = vfs_read(f, buf, want);
    if (r <= 0) break;
    out.append(buf, r);
  }
  vfs_close(f);
  return out;
}

// ---------------------------------------------------------------------------
// 命令实现
// ---------------------------------------------------------------------------
struct DirCtx {
  ShellOut *out;
  int files;
  int dirs;
  size_t bytes;
};

static void dirCb(const char *name, size_t size, bool isDir, void *vctx) {
  DirCtx *c = (DirCtx *)vctx;
  std::string nm(name);
  if (nm.size() > 13) nm = nm.substr(0, 13);
  if (isDir) {
    c->out->printf("%-13s %8s %-4s\n", nm.c_str(), "<DIR>", "DIR");
    c->dirs++;
  } else {
    c->out->printf("%-13s %8u %-4s\n", nm.c_str(), (unsigned)size, "FILE");
    c->files++;
    c->bytes += size;
  }
}

static void cmdDir(const std::vector<std::string> &a, ShellOut &out) {
  std::string target = a.size() > 1 ? a[1] : std::string(vfs_cwd());
  std::string disp = vfs_resolve(target.c_str());
  if (disp.empty()) {
    out.error("%s\n", pathErr());
    return;
  }
  bool isDir = false;
  size_t sz = 0;
  if (!vfs_stat(disp.c_str(), &sz, &isDir)) {
    out.error("not found: %s\n", target.c_str());
    return;
  }
  if (!isDir) {
    out.printf("\n %s  %u bytes\n", disp.c_str(), (unsigned)sz);
    return;
  }
  out.printf("\n Directory of %s\n", disp.c_str());
  out.printf("%-13s %8s %-4s\n", "NAME", "SIZE", "TYPE");
  DirCtx ctx{&out, 0, 0, 0};
  if (!vfs_list(disp.c_str(), dirCb, &ctx)) {
    out.error("cannot list %s\n", disp.c_str());
    return;
  }
  out.printf("%d file(s), %d dir(s), %u bytes\n", ctx.files, ctx.dirs, (unsigned)ctx.bytes);
  uint64_t tot = 0, used = 0;
  char drv = disp[0];
  if (vfs_drive_info(drv, &tot, &used) && tot > 0) {
    uint64_t freeb = tot > used ? tot - used : 0;
    if (drv == 'B')
      out.printf("Free: %uMB / %uMB\n", (unsigned)(freeb / (1024ULL * 1024ULL)),
                 (unsigned)(tot / (1024ULL * 1024ULL)));
    else
      out.printf("Free: %uKB / %uKB\n", (unsigned)(freeb / 1024), (unsigned)(tot / 1024));
  }
}

static void cmdCd(const std::vector<std::string> &a, ShellOut &out) {
  if (a.size() < 2) {
    out.printf("%s\n", vfs_cwd());
    return;
  }
  if (!vfs_chdir(a[1].c_str())) {
    const char *e = vfs_last_error();
    if (e && *e) out.error("%s\n", e);
    else out.error("cannot cd to %s\n", a[1].c_str());
  }
}

static void cmdType(const std::vector<std::string> &a, ShellOut &out) {
  if (a.size() < 2) {
    out.error("usage: TYPE file\n");
    return;
  }
  std::string disp = vfs_resolve(a[1].c_str());
  if (disp.empty()) {
    out.error("%s\n", pathErr());
    return;
  }
  if (vfs_is_dir(disp.c_str())) {
    out.error("%s is a directory\n", a[1].c_str());
    return;
  }
  MFile *f = vfs_open(disp.c_str(), "r");
  if (!f) {
    out.error("cannot open %s\n", a[1].c_str());
    return;
  }
  char buf[256];
  int n;
  size_t total = 0;
  while ((n = vfs_read(f, buf, sizeof(buf))) > 0) {
    out.write(buf, (size_t)n);
    total += n;
    if (total > 100 * 1024) break;
  }
  vfs_close(f);
  if (out.toFile) out.write("\n");
}

static void cmdCopy(const std::vector<std::string> &a, ShellOut &out) {
  if (a.size() < 3) {
    out.error("usage: COPY src dst\n");
    return;
  }
  std::string sd = vfs_resolve(a[1].c_str());
  if (sd.empty()) {
    out.error("%s\n", pathErr());
    return;
  }
  if (!vfs_exists(sd.c_str()) || vfs_is_dir(sd.c_str())) {
    out.error("source not found: %s\n", a[1].c_str());
    return;
  }
  std::string dd = vfs_resolve(a[2].c_str());
  if (dd.empty()) {
    out.error("%s\n", pathErr());
    return;
  }
  if (vfs_is_dir(dd.c_str())) dd = vfs_resolve((dd + "\\" + baseOf(a[1])).c_str());
  MFile *in = vfs_open(sd.c_str(), "r");
  MFile *outf = vfs_open(dd.c_str(), "w");
  if (!in || !outf) {
    if (in) vfs_close(in);
    if (outf) vfs_close(outf);
    out.error("copy failed\n");
    return;
  }
  char buf[512];
  int n;
  size_t total = 0;
  bool ok = true;
  while ((n = vfs_read(in, buf, sizeof(buf))) > 0) {
    if (vfs_write(outf, buf, (size_t)n) != n) {
      ok = false;
      break;
    }
    total += n;
    proc_check_kill(proc_current());
  }
  vfs_close(in);
  vfs_close(outf);
  if (ok)
    out.printf("1 file(s) copied (%u bytes)\n", (unsigned)total);
  else
    out.error("copy failed\n");
}

static void cmdDel(const std::vector<std::string> &a, ShellOut &out) {
  if (a.size() < 2) {
    out.error("usage: DEL file\n");
    return;
  }
  std::string disp = vfs_resolve(a[1].c_str());
  if (disp.empty()) {
    out.error("%s\n", pathErr());
    return;
  }
  if (!vfs_exists(disp.c_str())) {
    out.error("not found: %s\n", a[1].c_str());
    return;
  }
  if (vfs_is_dir(disp.c_str())) {
    out.error("%s is a directory (use RD)\n", a[1].c_str());
    return;
  }
  if (vfs_remove(disp.c_str()))
    out.printf("Deleted: %s\n", disp.c_str());
  else
    out.error("delete failed\n");
}

static void cmdRen(const std::vector<std::string> &a, ShellOut &out) {
  if (a.size() < 3) {
    out.error("usage: REN old new\n");
    return;
  }
  if (vfs_rename(a[1].c_str(), a[2].c_str()))
    out.printf("Renamed: %s -> %s\n", a[1].c_str(), a[2].c_str());
  else {
    const char *e = vfs_last_error();
    if (e && *e) out.error("%s\n", e);
    else out.error("rename failed\n");
  }
}

static void cmdMd(const std::vector<std::string> &a, ShellOut &out) {
  if (a.size() < 2) {
    out.error("usage: MD dir\n");
    return;
  }
  if (vfs_mkdir(a[1].c_str()))
    out.printf("Created dir: %s\n", a[1].c_str());
  else {
    const char *e = vfs_last_error();
    if (e && *e) out.error("%s\n", e);
    else out.error("mkdir failed\n");
  }
}

static void cmdRd(const std::vector<std::string> &a, ShellOut &out) {
  if (a.size() < 2) {
    out.error("usage: RD dir\n");
    return;
  }
  std::string disp = vfs_resolve(a[1].c_str());
  if (disp.empty()) {
    out.error("%s\n", pathErr());
    return;
  }
  if (!vfs_is_dir(disp.c_str())) {
    out.error("directory not found\n");
    return;
  }
  if (disp.size() == 3 && disp[1] == ':' && disp[2] == '\\') {
    out.error("cannot remove root\n");
    return;
  }
  // 检查空目录
  struct Cnt {
    int n;
  } cnt{0};
  vfs_list(disp.c_str(), [](const char *, size_t, bool, void *ctx) { ((Cnt *)ctx)->n++; }, &cnt);
  if (cnt.n > 0) {
    out.error("directory not empty\n");
    return;
  }
  if (vfs_remove(disp.c_str()))
    out.printf("Removed dir: %s\n", disp.c_str());
  else
    out.error("rd failed\n");
}

static void cmdVer(ShellOut &out) {
  // 只显示系统版本与制作日期（其余信息在开机 banner / SETUPINFO / MEM / DRIVES 里）
  out.printf("Mini_OS version %s\n", MINIOS_VERSION);
  out.printf("Build date: %s %s\n", __DATE__, __TIME__);
}

// 相对时钟：开机以来的运行时长（不碰 RTC 硬件）
static void cmdClock(ShellOut &out) {
  uint32_t ms = millis();
  uint32_t s = ms / 1000u;
  uint32_t d = s / 86400u;
  uint32_t h = (s / 3600u) % 24u;
  uint32_t m = (s / 60u) % 60u;
  uint32_t sec = s % 60u;
  if (d > 0) {
    out.printf("Uptime: %ud %02u:%02u:%02u  (%u s)\n", (unsigned)d, (unsigned)h, (unsigned)m,
               (unsigned)sec, (unsigned)s);
  } else {
    out.printf("Uptime: %02u:%02u:%02u  (%u s)\n", (unsigned)h, (unsigned)m, (unsigned)sec,
               (unsigned)s);
  }
  out.printf("millis: %u ms\n", (unsigned)ms);
}

static void cmdDrives(ShellOut &out) {
  out.print("Drives:\n");
  {
    uint64_t tot = 0, used = 0;
    if (vfs_drive_info('A', &tot, &used)) {
      uint64_t freeb = tot > used ? tot - used : 0;
      out.printf("A: %uKB total, %uKB free\n", (unsigned)(tot / 1024), (unsigned)(freeb / 1024));
    } else {
      out.error("A: not ready\n");
    }
  }
  if (vfs_drive_ready('B')) {
    uint64_t tot = 0, used = 0;
    if (vfs_drive_info('B', &tot, &used)) {
      uint64_t freeb = tot > used ? tot - used : 0;
      out.printf("B: %uMB total, %uMB free\n", (unsigned)(tot / (1024ULL * 1024ULL)),
                 (unsigned)(freeb / (1024ULL * 1024ULL)));
      uint64_t raw = sdcard_card_bytes();
      if (raw && raw != tot) {
        out.printf("B: card raw %uMB\n", (unsigned)(raw / (1024ULL * 1024ULL)));
      }
    }
  } else if (vfs_drive_present('B')) {
    out.error("B: SD card present, not formatted/ready\n");
  } else {
    out.print("B: no SD card\n");
  }
}

// 交互式 Y/N 询问（直接在键盘队列上等，超时视为否）
static int shellConfirm(ShellOut &out, const char *question, uint32_t timeout_ms) {
  out.print(question);
  out.flush();
  uint32_t t0 = millis();
  bool answered = false, yes = false;
  while (millis() - t0 < timeout_ms) {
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
  // 吃掉串口回 "y\r" 残留的回车，避免变成下一条空命令
  KeyEvent ev2;
  while (kbd_get(&ev2, 0)) {
    if (!(ev2.code == KC_ENTER || (ev2.code == KC_CHAR && (unsigned char)ev2.ch < 0x20))) break;
  }
  if (answered)
    out.write(yes ? "Y\n" : "N\n");
  else
    out.write("\n");
  out.flush();
  return answered ? (yes ? 1 : 0) : -1;
}

static void cmdFormat(const std::vector<std::string> &a, ShellOut &out) {
  if (a.size() > 1) {
    std::string d = upper(a[1]);
    if (d != "B:" && d != "B:\\") {
      out.error("usage: FORMAT B:  (only the SD card can be formatted)\n");
      return;
    }
  }
  if (!vfs_drive_present('B')) {
    if (!sdcard_ensure_mounted() && !vfs_drive_present('B')) {
      out.error("B: no SD card\n");
      return;
    }
  }
  int ans = shellConfirm(out, "Format B: SD card? ALL DATA ON CARD WILL BE ERASED (Y/N) ", 20000);
  if (ans != 1) {
    out.print(ans == 0 ? "Format cancelled.\n" : "Format cancelled (timeout).\n");
    out.flush();
    return;
  }
  out.print("Formatting B: as FAT32, please wait...\n");
  out.flush();
  bool ok = sdcard_format_fat32();
  if (!ok) {
    out.error("B: format failed\n");
    out.flush();
    return;
  }
  // 如果当前目录在 B: 上，格式化后回到 B:\ 根
  std::string cwd = vfs_cwd();
  if (cwd.size() >= 2 && (cwd[0] == 'B' || cwd[0] == 'b') && cwd[1] == ':') vfs_chdir("B:\\");
  uint64_t tot = 0, used = 0;
  vfs_drive_info('B', &tot, &used);
  uint64_t raw = sdcard_card_bytes();
  out.printf("Format OK: B: FAT32 %uMB total\n", (unsigned)(tot / (1024ULL * 1024ULL)));
  if (raw) out.printf("B: card raw %uMB\n", (unsigned)(raw / (1024ULL * 1024ULL)));
  out.flush();
}

// 串口原始字节上传：RECV <文件> <字节数>；打印 READY 后接收原始字节写入文件
static void cmdRecv(const std::vector<std::string> &a, ShellOut &out) {
  if (a.size() < 3) {
    out.error("usage: RECV file bytes\n");
    return;
  }
  int want = atoi(a[2].c_str());
  if (want < 0 || want > 300000) {
    out.error("RECV: bad size (max 300000)\n");
    return;
  }
  std::string disp = vfs_resolve(a[1].c_str());
  if (disp.empty()) {
    out.error("%s\n", pathErr());
    return;
  }
  g_kbd_serial_pause = true;
  vTaskDelay(pdMS_TO_TICKS(20));
  while (Serial.available()) Serial.read();
  MFile *f = vfs_open(disp.c_str(), "w");
  if (!f) {
    g_kbd_serial_pause = false;
    out.error("RECV: cannot open %s for write\n", disp.c_str());
    return;
  }
  out.printf("RECV %s %d bytes READY\n", disp.c_str(), want);
  out.flush();
  // 分块 + 逐块 ACK（'K'）：每块最多 256 字节，写完一块再回 ACK，主机等到 ACK 才发下一块。
  // 这样即使 FFat 写盘/擦除卡住几十毫秒，USB-Serial/JTAG 的接收 FIFO 也不会被主机冲爆丢字节
  // （旧协议固定 96B/4ms 连续发，19KB 文件实测会随机丢 400+ 字节）。
  int got = 0;
  unsigned char buf[256];
  while (got < want) {
    int need = want - got;
    if (need > (int)sizeof(buf)) need = (int)sizeof(buf);
    int r = Serial.readBytes(buf, need);
    if (r <= 0) break;
    int w = vfs_write(f, buf, r);
    if (w <= 0) break;
    got += w;
    if (r < need) break;
    Serial.write((uint8_t)'K');
    Serial.flush();
  }
  vfs_close(f);
  vTaskDelay(pdMS_TO_TICKS(10));
  while (Serial.available()) Serial.read();  // 丢弃残余尾字节
  g_kbd_serial_pause = false;
  // 落盘校验：FFat 关闭后重新 stat，字节数对不上就报错（否则主机只会看到 "RECV ok"，
  // 得到半截文件：A:\MAZE.PY 曾静默截断成 4856/4912 → 运行报 truncated bytecode code）
  size_t fsz = vfs_size(disp.c_str());
  if (got == want && (int)fsz == want)
    out.printf("RECV ok %d bytes -> %s\n", got, disp.c_str());
  else if (got == want)
    out.error("RECV error: wrote %d but file size is %u -> %s\n", got, (unsigned)fsz, disp.c_str());
  else
    out.error("RECV error: got %d / %d bytes\n", got, want);
  out.flush();
}

static void cmdSetipinfo(const std::vector<std::string> &a, ShellOut &out) {
  if (a.size() < 2) {
    out.print(setupinfo_text());
    out.printf("usage: SETIPINFO key=value ...\n");
    return;
  }
  bool dModeChanged = false;
  bool anyFail = false;
  for (size_t i = 1; i < a.size(); i++) {
    const std::string &kv = a[i];
    size_t sep = kv.find_first_of("=:");
    if (sep == std::string::npos || sep == 0) {
      out.error("invalid: %s (expected key=value)\n", kv.c_str());
      continue;
    }
    std::string key = kv.substr(0, sep);
    std::string val = kv.substr(sep + 1);
    std::string msg;
    bool ok = setupinfo_set(key.c_str(), val.c_str(), &msg);
    if (ok) {
      if (lower(key) == "display_mode") dModeChanged = true;
      if (msg.empty())
        out.printf("%s=%s OK\n", key.c_str(), val.c_str());
      else
        out.printf("%s=%s OK (%s)\n", key.c_str(), val.c_str(), msg.c_str());
    } else {
      anyFail = true;
      out.error("%s: %s\n", key.c_str(), msg.c_str());
    }
  }
  if (!dModeChanged) {
    if (anyFail) out.print("nothing saved to A:\\setupinfo.txt\n");
    else out.printf("saved to A:\\setupinfo.txt\n");
  }
}

static void cmdWifi(const std::vector<std::string> &a, ShellOut &out) {
#if !MINIOS_WIFI
  (void)a;
  out.print("WiFi not built in this firmware (build flag MINIOS_WIFI=0)\n");
  return;
#endif
  std::string sub = (a.size() > 1) ? upper(a[1]) : std::string("");
  if (sub.empty() || sub == "STATUS") {
    out.printf("WiFi: %s  active=%d  ip=%s  mac=%s\n", wifi_status_name(), wifi_active() ? 1 : 0,
               wifi_ip().c_str(), wifi_mac().c_str());
    if (wifi_is_connected())
      out.printf("  ssid=%s gw=%s mask=%s rssi=%d\n", wifi_ssid().c_str(), wifi_gw().c_str(),
                 wifi_netmask().c_str(), wifi_rssi());
    out.print("usage: WIFI [ON|OFF|SCAN|CONNECT ssid pass|DISCONNECT|TCP host port|HTTP host path]\n");
    return;
  }
  if (sub == "ON") {
    out.print(wifi_ensure() ? "WiFi on\n" : "WiFi init failed\n");
  } else if (sub == "OFF") {
    wifi_shutdown();
    out.print("WiFi off\n");
  } else if (sub == "SCAN") {
    out.print("Scanning...\n");
    out.flush();
    int n = wifi_scan_blocking();
    if (n < 0) {
      out.error("scan failed\n");
      return;
    }
    out.printf("%d network(s):\n", n);
    char line[110];
    for (int i = 0; i < n; i++) {
      std::string ssid;
      int rssi = 0, chan = 0, enc = 0;
      wifi_scan_item(i, &ssid, &rssi, &chan, &enc);
      snprintf(line, sizeof(line), "%2d rssi%4d ch%2d %-4s %s\n", i, rssi, chan,
               wifi_enc_name(enc), ssid.empty() ? "(hidden)" : ssid.c_str());
      out.print(line);
    }
  } else if (sub == "CONNECT") {
    if (a.size() < 3) {
      out.error("usage: WIFI CONNECT ssid [password]\n");
      return;
    }
    out.printf("Connecting to '%s' ...\n", a[2].c_str());
    out.flush();
    const char *pass = (a.size() > 3) ? a[3].c_str() : "";
    if (wifi_connect(a[2].c_str(), pass, 15000))
      out.printf("WiFi connected: ip=%s gw=%s rssi=%d\n", wifi_ip().c_str(), wifi_gw().c_str(),
                 wifi_rssi());
    else
      out.error("WiFi connect failed: %s\n", wifi_status_name());
  } else if (sub == "DISCONNECT") {
    wifi_disconnect();
    out.print("WiFi disconnected\n");
  } else if (sub == "TCP") {
    if (a.size() < 4) {
      out.error("usage: WIFI TCP host port\n");
      return;
    }
    uint32_t ms = 0;
    std::string ip;
    bool ok = wifi_tcp_test(a[2].c_str(), (uint16_t)atoi(a[3].c_str()), 5000, &ms, &ip);
    out.printf("TCP %s:%s dns=%s %s %ums\n", a[2].c_str(), a[3].c_str(), ip.c_str(),
               ok ? "OK" : "FAIL", (unsigned)ms);
  } else if (sub == "HTTP") {
    if (a.size() < 3) {
      out.error("usage: WIFI HTTP host [/path]\n");
      return;
    }
    std::string status, preview;
    int total = 0;
    bool ok = wifi_http_get(a[2].c_str(), a.size() > 3 ? a[3].c_str() : "/", &status, &preview,
                            &total, 8000);
    if (!ok) {
      out.error("HTTP failed (%s)\n", status.empty() ? "no response" : status.c_str());
      return;
    }
    out.printf("%s\n%s\n(%d bytes read)\n", status.c_str(), preview.c_str(), total);
  } else {
    out.error("unknown WIFI subcommand: %s\n", a[1].c_str());
  }
}

static void cmdPage(const std::vector<std::string> &a, ShellOut &out) {
  if (a.size() < 2) {
    out.printf("Page %d/%d  (Opt+1..9, Opt+0 = page 10)\n", pages_current(), TERM_PAGES);
    return;
  }
  int n = atoi(a[1].c_str());
  if (n < 1 || n > TERM_PAGES) {
    out.error("page out of range: %d (1..%d)\n", n, TERM_PAGES);
    return;
  }
  if (pages_switch(n)) out.printf("Page %d/%d\n", pages_current(), TERM_PAGES);
  else out.error("cannot switch to page %d (graph mode or out of memory)\n", n);
}

static void cmdHelp(ShellOut &out) {
  out.print(
      "Mini_OS commands:\n"
      "DIR [p]  CD [p]  CLS\n"
      "DRIVES  (A: flash, B: SD card + sizes)\n"
      "FORMAT B:  (erase SD card -> FAT32)\n"
      "RECV f n   (upload n raw bytes over serial)\n"
      "ECHO txt  TYPE f\n"
      "COPY s d  DEL f  REN a b\n"
      "MD d  RD d  DELTREE d (recursive delete)\n"
      "VER  CLOCK  MEM  PS  KILL pid\n"
      "BENCH [CPU|ALU|MEM|FP|CACHE|FLASH]\n"
      "SETIPINFO k=v ...\n"
      "SETUPINFO\n"
      "TE [file]  (TE.EXE)\n"
      "CCEDIT [f.cpp] (graph IDE)\n"
      "PYEDIT [f.py]  (graph IDE for MiniPython)\n"
      "REPL  (MiniPython interactive terminal; Ctrl+D or exit() quits)\n"
      "CC file.cpp\n"
      "PY file.py  RUN file\n"
      "Drives: A: internal FAT  B: SD card\n"
      "  type B: to switch, A: to switch back\n"
      "Devices: A:\\dev\\mem,fb,screen,console\n"
      "START file [args]  (background task; PS lists, KILL pid stops)\n"
      "PAGE [n]  Opt+1..9 / Opt+0  switch terminal page (10 pages)\n"
      "WIFI [SCAN|CONNECT ssid pass|TCP h p|HTTP h /|ON|OFF]\n"
      "Exec ext: .EXE .PY .BAT\n"
      "Decl: minver:1.0 mem:60KB\n"
      "Redirection: > file  >> file\n");
}

// DELTREE：递归删除目录树（先删文件、再删子目录、最后删自身）
struct TreeCtx {
  std::vector<std::string> names;
  std::vector<char> isdir;
};

static void deltreeWalk(const std::string &dir, int depth, int *nFiles, int *nDirs, std::string &err) {
  if (depth > 16 || !err.empty()) return;
  TreeCtx ctx;
  vfs_list(dir.c_str(), [](const char *name, size_t, bool isDir, void *c) {
    TreeCtx *x = (TreeCtx *)c;
    x->names.push_back(name);
    x->isdir.push_back(isDir ? 1 : 0);
  }, &ctx);
  bool needSep = !(dir.size() && dir.back() == '\\');
  for (size_t i = 0; i < ctx.names.size() && err.empty(); i++) {
    std::string full = dir + (needSep ? "\\" : "") + ctx.names[i];
    if (ctx.isdir[i]) {
      deltreeWalk(full, depth + 1, nFiles, nDirs, err);
    } else {
      if (vfs_remove(full.c_str()))
        (*nFiles)++;
      else
        err = "delete failed: " + full;
    }
    proc_check_kill(proc_current());
  }
  if (err.empty()) {
    if (vfs_remove(dir.c_str()))
      (*nDirs)++;
    else
      err = "rmdir failed: " + dir;
  }
}

static void cmdDeltree(const std::vector<std::string> &a, ShellOut &out) {
  if (a.size() < 2) {
    out.error("usage: DELTREE dir\n");
    return;
  }
  std::string disp = vfs_resolve(a[1].c_str());
  if (disp.empty()) {
    out.error("%s\n", pathErr());
    return;
  }
  if (!vfs_is_dir(disp.c_str())) {
    out.error("directory not found\n");
    return;
  }
  std::string up = upper(disp);
  if (up.size() == 3 && up[1] == ':' && up[2] == '\\') {
    out.error("cannot remove root\n");
    return;
  }
  if (up == "A:\\DEV" || up.compare(0, 7, "A:\\DEV\\") == 0) {
    out.error("cannot remove virtual device folder\n");
    return;
  }
  int nf = 0, nd = 0;
  std::string err;
  out.printf("Deleting tree %s ...\n", disp.c_str());
  out.flush();
  deltreeWalk(disp, 0, &nf, &nd, err);
  if (err.empty())
    out.printf("Deleted %d file(s), %d dir(s): %s\n", nf, nd, disp.c_str());
  else
    out.error("%s\n", err.c_str());
}

// ---------------------------------------------------------------------------
// 进程执行
// ---------------------------------------------------------------------------
// 前台程序跑起来时告诉 pages：此时终端页只切视图（叠加层），不改任何页的网格内容
struct FgAppScope {
  bool active;
  explicit FgAppScope(bool a) : active(a) {
    if (active) pages_app_enter();
  }
  ~FgAppScope() {
    if (active) pages_app_exit();
  }
};

static int runFile(const std::string &inputPath, const std::string &restArgs, ShellOut &out,
                   bool background = false) {
  std::string disp = vfs_resolve(inputPath.c_str());
  if (disp.empty()) {
    out.error("%s: %s\n", pathErr(), inputPath.c_str());
    return -1;
  }
  if (!vfs_exists(disp.c_str()) || vfs_is_dir(disp.c_str())) {
    out.error("file not found: %s\n", inputPath.c_str());
    return -1;
  }
  std::string ext = extOf(disp);
  if (ext != "EXE" && ext != "PY" && ext != "BAT") {
    out.error("not executable: unknown extension .%s (only .EXE .PY .BAT)\n", ext.c_str());
    return -1;
  }
  std::string head = readHead(disp, 512);
  ExeDecl decl = parse_exe_decl(head);
  // MINIPYB1 字节码：pycomp 生成的 .pyb 不带 minver:/mem: 头（注释在编译时被剥掉），
  // 而 VM 常驻内存 = 字节码镜像 + 字符串常量 + 全局/列表池（doom.pyb 24KB → 实占 ~75KB）。
  // 默认 60KB 不够，字节码脚本统一按 160KB 计（仍受软池 400KB + swap 约束）。
  if (head.compare(0, 8, "MINIPYB1") == 0 && decl.mem_kb < 160) decl.mem_kb = 160;
  if (decl.minver > MINIOS_SYSTEMVER + 0.001f) {
    out.error("requires Mini_OS >= %.2f (system is %.2f)\n", (double)decl.minver,
              (double)MINIOS_SYSTEMVER);
    return -1;
  }
  if (decl.mem_kb > pm_virt_free_kb()) {
    out.error("not enough memory: needs %dKB, free %dKB (RAM %d + swap %d)\n", decl.mem_kb,
              pm_virt_free_kb(), pm_free_kb(), vmem_free_kb());
    return -1;
  }
  ScriptArg localArg;
  ScriptArg *argp = &localArg;
  Proc *p = nullptr;
  if (background) {
    // 后台：arg 必须活到进程结束（runFile 立刻返回），堆分配 + 回收时释放
    argp = new ScriptArg();
  }
  argp->path = disp;
  argp->args = restArgs;
  ProcEntry entry = nullptr;
  const char *pname = "PROC";
  uint32_t stack = 10240;
  std::string runningName = baseOf(disp);
  if (ext == "EXE") {
    if (head.compare(0, 8, "MINIEXE1") != 0) {
      if (background) delete argp;
      out.error("bad .EXE format (missing MINIEXE1 magic): %s\n", baseOf(disp).c_str());
      return -1;
    }
    entry = vm_proc_entry;
    pname = "VM.EXE";
    stack = 12288;
  } else if (ext == "PY") {
    entry = py_proc_entry;
    pname = "PY.EXE";
    stack = 24576;  // 源码解释器 eval/exec 递归较深（每层含 Value 局部），10KB 会踩栈金丝雀
  } else {
    entry = bat_proc_entry;
    pname = "BAT.EXE";
    stack = 8192;
  }
  void (*argFree)(void *) = nullptr;
  if (background) argFree = [](void *a) { delete (ScriptArg *)a; };
  FgAppScope fgScope(!background);  // 前台进程独占文本网格，直到 proc_wait 返回
  p = proc_spawn(pname, disp.c_str(), decl.mem_kb, entry, argp, stack, false, background, argFree);
  if (!p) {
    if (background) delete argp;
    out.error("cannot spawn process (%s)\n", proc_spawn_error());
    return -1;
  }
  if (background) {
    out.printf("Started %s pid=%d mem=%dKB (background)\n", runningName.c_str(), p->pid,
               decl.mem_kb);
    out.flush();
    return 0;
  }
  int rc = proc_wait(p);
  if (rc == -2)
    out.error("process killed: %s\n", runningName.c_str());
  else if (rc != 0 && rc != -99)
    out.printf("exit code %d\n", rc);
  return rc;
}

static void cmdStart(const std::vector<std::string> &a, ShellOut &out) {
  if (a.size() < 2) {
    out.error("usage: START file [args]  (run in background; PS / KILL pid)\n");
    return;
  }
  std::string target = a[1];
  if (baseOf(target).find('.') == std::string::npos) {
    const char *exts[] = {"EXE", "BAT", "PY"};
    for (auto e : exts) {
      std::string cand = target + "." + e;
      std::string d = vfs_resolve(cand.c_str());
      if (!d.empty() && vfs_exists(d.c_str()) && !vfs_is_dir(d.c_str())) {
        target = cand;
        break;
      }
    }
  }
  runFile(target, joinArgs(a, 2), out, true);
}

static bool isBuiltin(const std::string &up) {
  static const char *names[] = {"DIR",  "CD",   "CHDIR", "CLS",     "ECHO",  "TYPE", "COPY",
                                "DEL",  "ERASE", "REN",  "RENAME", "MD",    "MKDIR", "RD",
                                "RMDIR", "VER", "MEM",  "PS",      "TASKS", "KILL", "SETIPINFO",
                                "SETUPINFO", "HELP", "TE", "TE.EXE", "CC", "PY", "RUN", "DRIVES",
                                "SCRDUMP", "FORMAT", "RECV", "BENCH", "CCEDIT", "PYEDIT",
                                "PYEDIT.EXE", "REPL", "DELTREE", "START", "PAGE", "WIFI", "CLOCK"};
  for (auto n : names)
    if (up == n) return true;
  return false;
}

static void benchOutCb(void *ctx, const char *line) { ((ShellOut *)ctx)->print(line); }

static void cmdBench(const std::vector<std::string> &a, ShellOut &out) {
  std::string sec = (a.size() > 1) ? upper(a[1]) : "ALL";
  bench_run(sec.c_str(), benchOutCb, &out);
  out.flush();
}

static void runTE(const std::vector<std::string> &a, ShellOut &out) {
  if (pm_virt_free_kb() < TE_MEM_KB) {
    out.error("not enough memory: TE.EXE needs %dKB, free %dKB\n", TE_MEM_KB, pm_virt_free_kb());
    return;
  }
  FgAppScope fgScope(true);
  ScriptArg arg;
  arg.path = a.size() > 1 ? a[1] : "";
  Proc *p = proc_spawn("TE.EXE", "builtin", TE_MEM_KB, te_proc_entry, &arg, 8192, true);
  if (!p) {
    out.error("cannot spawn TE.EXE\n");
    return;
  }
  int rc = proc_wait(p);
  (void)rc;
}

#define CCEDIT_MEM_KB 96
static void runCcEdit(const std::vector<std::string> &a, ShellOut &out) {
  if (pm_virt_free_kb() < CCEDIT_MEM_KB) {
    out.error("not enough memory: CCEDIT needs %dKB, free %dKB\n", CCEDIT_MEM_KB,
              pm_virt_free_kb());
    return;
  }
  FgAppScope fgScope(true);
  ScriptArg arg;
  arg.path = a.size() > 1 ? a[1] : "";
  Proc *p = proc_spawn("CCEDIT.EXE", "builtin", CCEDIT_MEM_KB, ccedit_proc_entry, &arg, 16384, true);
  if (!p) {
    out.error("cannot spawn CCEDIT.EXE\n");
    return;
  }
  int rc = proc_wait(p);
  (void)rc;
}

#define PYEDIT_MEM_KB 96
static void runPyEdit(const std::vector<std::string> &a, ShellOut &out) {
  if (pm_virt_free_kb() < PYEDIT_MEM_KB) {
    out.error("not enough memory: PYEDIT needs %dKB, free %dKB\n", PYEDIT_MEM_KB,
              pm_virt_free_kb());
    return;
  }
  FgAppScope fgScope(true);
  ScriptArg arg;
  arg.path = a.size() > 1 ? a[1] : "";
  Proc *p = proc_spawn("PYEDIT.EXE", "builtin", PYEDIT_MEM_KB, pyedit_proc_entry, &arg, 16384, true);
  if (!p) {
    out.error("cannot spawn PYEDIT.EXE\n");
    return;
  }
  int rc = proc_wait(p);
  (void)rc;
}

#define REPL_MEM_KB 128
static void runRepl(const std::vector<std::string> &a, ShellOut &out) {
  (void)a;
  if (pm_virt_free_kb() < REPL_MEM_KB) {
    out.error("not enough memory: REPL needs %dKB, free %dKB\n", REPL_MEM_KB, pm_virt_free_kb());
    return;
  }
  FgAppScope fgScope(true);
  Proc *p = proc_spawn("REPL.EXE", "builtin", REPL_MEM_KB, repl_proc_entry, nullptr, 24576, true);
  if (!p) {
    out.error("cannot spawn REPL.EXE\n");
    return;
  }
  int rc = proc_wait(p);
  (void)rc;
}

static void runCC(const std::vector<std::string> &a, ShellOut &out) {

  if (a.size() < 2) {
    out.error("usage: CC file.cpp\n");
    return;
  }
  // 编译器本体 = SD 卡上的独立可执行文件 B:\BIN\CC.PY（其次 A:\BIN\CC.PY）
  {
    const char *ccPaths[] = {"B:\\BIN\\CC.PY", "A:\\BIN\\CC.PY"};
    for (auto cp : ccPaths) {
      std::string cd = vfs_resolve(cp);
      if (!cd.empty() && vfs_exists(cd.c_str()) && !vfs_is_dir(cd.c_str())) {
        std::string cargs;
        for (size_t i = 1; i < a.size(); i++) {
          if (i > 1) cargs += " ";
          cargs += a[i];
        }
        runFile(cp, cargs, out);
        return;
      }
    }
  }
  std::string src = a[1];
  std::string disp = vfs_resolve(src.c_str());
  bool ok = !disp.empty() && vfs_exists(disp.c_str()) && !vfs_is_dir(disp.c_str());
  if (!ok && !disp.empty() && extOf(src).empty()) {
    std::string alt = src + ".CPP";
    std::string d2 = vfs_resolve(alt.c_str());
    if (!d2.empty() && vfs_exists(d2.c_str()) && !vfs_is_dir(d2.c_str())) {
      disp = d2;
      src = alt;
      ok = true;
    }
  }
  if (!ok) {
    const char *e = vfs_last_error();
    if (disp.empty() && e && *e) out.error("%s\n", e);
    else out.error("source not found: %s\n", a[1].c_str());
    return;
  }
  if (extOf(disp) != "CPP") {
    out.error("not a .CPP source: %s\n", baseOf(disp).c_str());
    return;
  }
  if (pm_virt_free_kb() < CC_MEM_KB) {
    out.error("not enough memory: CC.EXE needs %dKB, free %dKB\n", CC_MEM_KB, pm_virt_free_kb());
    return;
  }
  FgAppScope fgScope(true);
  ScriptArg arg;
  arg.path = disp;
  Proc *p = proc_spawn("CC.EXE", disp.c_str(), CC_MEM_KB, cc_proc_entry, &arg, 16384, true);
  if (!p) {
    out.error("cannot spawn CC.EXE\n");
    return;
  }
  int rc = proc_wait(p);
  if (rc == -2) out.error("CC killed\n");
}

static void runPy(const std::vector<std::string> &a, ShellOut &out) {
  if (a.size() < 2) {
    out.error("usage: PY file.py [args]\n");
    return;
  }
  std::string src = a[1];
  if (extOf(src).empty()) src += ".PY";
  std::string disp = vfs_resolve(src.c_str());
  if (disp.empty()) {
    out.error("%s\n", pathErr());
    return;
  }
  if (!vfs_exists(disp.c_str()) || vfs_is_dir(disp.c_str())) {
    out.error("file not found: %s\n", a[1].c_str());
    return;
  }
  if (extOf(disp) != "PY") {
    out.error("not a .PY file: %s\n", baseOf(disp).c_str());
    return;
  }
  runFile(src, joinArgs(a, 2), out);
}

static void runRun(const std::vector<std::string> &a, ShellOut &out) {
  if (a.size() < 2) {
    out.error("usage: RUN file\n");
    return;
  }
  std::string src = a[1];
  if (!extOf(src).empty()) {
    runFile(src, joinArgs(a, 2), out);
    return;
  }
  const char *exts[] = {"EXE", "BAT", "PY"};
  for (auto e : exts) {
    std::string cand = src + "." + e;
    std::string d = vfs_resolve(cand.c_str());
    if (!d.empty() && vfs_exists(d.c_str()) && !vfs_is_dir(d.c_str())) {
      runFile(cand, joinArgs(a, 2), out);
      return;
    }
  }
  out.error("file not found (tried .EXE .BAT .PY): %s\n", src.c_str());
}

static bool execTokens(std::vector<std::string> &a, ShellOut &out) {
  if (a.empty()) return true;
  proc_reap_background();
  std::string up = upper(a[0]);
  std::string base = baseOf(a[0]);
  bool dotted = base.find('.') != std::string::npos;
  // 盘符切换：A: / B:
  if (up.size() == 2 && up[1] == ':' && up[0] >= 'A' && up[0] <= 'Z') {
    std::string root;
    root += up[0];
    root += ":\\";
    std::string d = vfs_resolve(root.c_str());
    if (d.empty()) {
      out.error("%s\n", pathErr());
    } else if (!vfs_chdir(d.c_str())) {
      out.error("cannot switch to drive %c:\n", up[0]);
    }
    return true;
  }
  if (isBuiltin(up)) {
    if (up == "DIR") cmdDir(a, out);
    else if (up == "CD" || up == "CHDIR") cmdCd(a, out);
    else if (up == "CLS") { term_clear(); }
    else if (up == "ECHO") {
      for (size_t i = 1; i < a.size(); i++) {
        if (i > 1) out.write(" ");
        out.write(a[i].c_str());
      }
      out.write("\n");
    } else if (up == "TYPE") cmdType(a, out);
    else if (up == "COPY") cmdCopy(a, out);
    else if (up == "DEL" || up == "ERASE") cmdDel(a, out);
    else if (up == "REN" || up == "RENAME") cmdRen(a, out);
    else if (up == "MD" || up == "MKDIR") cmdMd(a, out);
    else if (up == "RD" || up == "RMDIR") cmdRd(a, out);
    else if (up == "DELTREE") cmdDeltree(a, out);
    else if (up == "VER") cmdVer(out);
    else if (up == "CLOCK") cmdClock(out);
    else if (up == "DRIVES") cmdDrives(out);
    else if (up == "FORMAT") cmdFormat(a, out);
    else if (up == "RECV") cmdRecv(a, out);
    else if (up == "BENCH") cmdBench(a, out);
    else if (up == "MEM") { out.print(pm_mem_text()); out.print(proc_ps_text()); }
    else if (up == "PS" || up == "TASKS") out.print(proc_ps_text());
    else if (up == "KILL") {
      if (a.size() < 2) out.error("usage: KILL pid\n");
      else if (proc_kill(atoi(a[1].c_str()))) out.printf("killed pid %d\n", atoi(a[1].c_str()));
      else out.error("no such process\n");
    } else if (up == "START") cmdStart(a, out);
    else if (up == "PAGE") cmdPage(a, out);
    else if (up == "WIFI") cmdWifi(a, out);
    else if (up == "SETIPINFO") cmdSetipinfo(a, out);
    else if (up == "SETUPINFO") out.print(setupinfo_text());
    else if (up == "HELP") cmdHelp(out);
    else if (up == "TE" || up == "TE.EXE") runTE(a, out);
    else if (up == "CCEDIT" || up == "CCEDIT.EXE") runCcEdit(a, out);
    else if (up == "PYEDIT" || up == "PYEDIT.EXE") runPyEdit(a, out);
    else if (up == "REPL") runRepl(a, out);
    else if (up == "CC") runCC(a, out);
    else if (up == "PY") runPy(a, out);
    else if (up == "RUN") runRun(a, out);
    else if (up == "SCRDUMP") {
      int ccols = g_screen.cols(), crows = g_screen.rows();
      TextCell *cells = g_screen.cells();
      std::string s;
      char hdr[96];
      snprintf(hdr, sizeof(hdr), "SCR %ux%u grid=%dx%d mode=%s\n", g_screen.width(),
               g_screen.height(), ccols, crows,
               g_screen.mode() == DM_GRAPH ? "graph" : "text");
      s += hdr;
      for (int r = 0; r < crows; r++) {
        for (int c = 0; c < ccols; c++) {
          uint16_t ch = cells[r * ccols + c].ch;
          s += (ch >= 0x20 && ch < 0x7F) ? (char)ch : ' ';
        }
        s += "\n";
      }
      int nz = 0;
      uint32_t sum = 0;
      uint16_t *fb = g_screen.fb();
      size_t total = (size_t)g_screen.width() * g_screen.height();
      for (size_t i = 0; i < total; i++)
        if (fb[i]) {
          nz++;
          sum += fb[i];
        }
      snprintf(hdr, sizeof(hdr), "FB nonblack=%d/%u sum=%u\n", nz, (unsigned)total, (unsigned)sum);
      s += hdr;
      out.print(s);
    }
    return true;
  }
  if (!dotted) {
    // 尝试补扩展名 .EXE .BAT .PY
    const char *exts[] = {"EXE", "BAT", "PY"};
    for (auto e : exts) {
      std::string cand = a[0] + "." + e;
      std::string d = vfs_resolve(cand.c_str());
      if (!d.empty() && vfs_exists(d.c_str()) && !vfs_is_dir(d.c_str())) {
        std::string old = a[0];
        a[0] = cand;
        runFile(a[0], joinArgs(a, 1), out);
        a[0] = old;
        return true;
      }
    }
    std::string d = vfs_resolve(a[0].c_str());
    if (d.empty()) {
      out.error("%s\n", pathErr());
      return false;
    }
    if (vfs_exists(d.c_str()) && !vfs_is_dir(d.c_str())) {
      out.error("not executable: '%s' has no extension (only .EXE .PY .BAT)\n", base.c_str());
    } else {
      out.error("command not found: %s\n", a[0].c_str());
    }
    return false;
  }
  // 带扩展名：按扩展名分派
  std::string d = vfs_resolve(a[0].c_str());
  if (d.empty()) {
    out.error("%s\n", pathErr());
    return false;
  }
  if (!vfs_exists(d.c_str()) || vfs_is_dir(d.c_str())) {
    out.error("file not found: %s\n", a[0].c_str());
    return false;
  }
  // 先检查扩展名是否被认可，避免对未知扩展又读又报
  std::string ext = extOf(d);
  if (ext != "EXE" && ext != "PY" && ext != "BAT") {
    out.error("not executable: unknown extension .%s (only .EXE .PY .BAT)\n", ext.c_str());
    return false;
  }
  runFile(a[0], joinArgs(a, 1), out);
  return true;
}

// ECHO 按原始文本输出（保留引号/缩进），只把引号外的 > / >> 当重定向
static bool tryRawEcho(const std::string &line) {
  if (line.size() < 4) return false;
  if (strncasecmp(line.c_str(), "echo", 4) != 0) return false;
  if (line.size() > 4 && line[4] != ' ' && line[4] != '\t') return false;
  std::string rest = (line.size() > 4) ? line.substr(5) : std::string();
  bool inQ = false;
  size_t rd = std::string::npos;
  bool app = false;
  for (size_t i = 0; i < rest.size(); i++) {
    char c = rest[i];
    if (c == '"') {
      inQ = !inQ;
      continue;
    }
    if (!inQ && c == '>') {
      rd = i;
      app = (i + 1 < rest.size() && rest[i + 1] == '>');
      break;
    }
  }
  std::string text = (rd == std::string::npos) ? rest : rest.substr(0, rd);
  while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.pop_back();
  if (text.size() >= 2 && text.front() == '"' && text.back() == '"')
    text = text.substr(1, text.size() - 2);
  if (rd == std::string::npos) {
    term_setColor(COL_WHITE);
    for (char c : text) term_putc(c);
    term_putc('\n');
    term_flush();
    return true;
  }
  std::string fn = rest.substr(rd + (app ? 2 : 1));
  size_t a = fn.find_first_not_of(" \t");
  size_t b = fn.find_last_not_of(" \t");
  fn = (a == std::string::npos) ? "" : fn.substr(a, b - a + 1);
  if (fn.empty()) {
    term_setColor(COL_RED);
    term_printf("redirection needs filename\n");
    term_setColor(COL_WHITE);
    term_flush();
    return true;
  }
  std::string d = vfs_resolve(fn.c_str());
  if (d.empty()) {
    term_setColor(COL_RED);
    term_printf("%s\n", pathErr());
    term_setColor(COL_WHITE);
    term_flush();
    return true;
  }
  std::string data = text;
  data += "\n";
  bool ok = app ? vfs_append(d.c_str(), data.data(), data.size())
                : vfs_write_all(d.c_str(), data.data(), data.size());
  if (!ok) {
    term_setColor(COL_RED);
    term_printf("write failed: %s\n", d.c_str());
    term_setColor(COL_WHITE);
    term_flush();
  }
  return true;
}

void shell_exec_line(const std::string &line) {
  size_t first = line.find_first_not_of(" \t");
  if (first == std::string::npos) return;
  std::string trimmed = line.substr(first);
  if (tryRawEcho(trimmed)) return;
  std::vector<std::string> a = tokenize(line);
  if (a.empty()) return;
  ShellOut out;
  // 提取重定向
  std::vector<std::string> b;
  for (size_t i = 0; i < a.size(); i++) {
    const std::string &t = a[i];
    bool redir = (t == ">" || t == ">>");
    bool attach = (!redir && (t.size() > 1) && t[0] == '>');
    if (redir || attach) {
      out.toFile = true;
      out.append = (t == ">>") || (attach && t.size() > 1 && t[1] == '>');
      std::string fn;
      if (!redir) {
        fn = attach ? (out.append ? t.substr(2) : t.substr(1)) : t;
      }
      if (fn.empty()) {
        if (i + 1 >= a.size()) {
          ShellOut err;
          err.error("redirection needs filename\n");
          err.flush();
          return;
        }
        fn = a[++i];
      }
      std::string d = vfs_resolve(fn.c_str());
      if (d.empty()) {
        ShellOut err;
        err.error("%s\n", pathErr());
        err.flush();
        return;
      }
      out.fname = d;
      break;
    }
    b.push_back(t);
  }
  if (b.empty()) return;
  execTokens(b, out);
  out.flush();
}

// ---------------------------------------------------------------------------
// 交互循环
// ---------------------------------------------------------------------------
void shell_print_prompt() {
  term_setColor(COL_CYAN);
  term_puts(vfs_cwd());
  term_putc('>');
  term_setColor(COL_WHITE);
  term_flush();
}

static std::string readLine() {
  std::string line;
  for (;;) {
    KeyEvent ev;
    if (!kbd_get(&ev, 50)) {
      vTaskDelay(pdMS_TO_TICKS(1));
      continue;
    }
    if (ev.code == KC_CHAR) {
      if (ev.mods & KM_CTRL) continue;  // Ctrl+字母 不是输入（避免串口控制键变出杂字符）
      if (line.size() < 120) {
        line += ev.ch;
        term_putc(ev.ch);
        term_flush();
      }
    } else if (ev.code == KC_ENTER) {
      term_putc('\n');
      term_flush();
      break;
    } else if (ev.code == KC_BS) {
      if (!line.empty()) {
        line.pop_back();
        term_putc('\b');
        term_putc(' ');
        term_putc('\b');
        term_flush();
      }
    } else if (ev.code == KC_ESC) {
      line.clear();
      term_putc('\n');
      term_flush();
      shell_print_prompt();
    }
  }
  return line;
}

void shell_begin() { proc_init_self(); }

void shell_run() {
  for (;;) {
    proc_reap_background();
    shell_print_prompt();
    std::string line = readLine();
    // 去掉首尾空白
    size_t a = line.find_first_not_of(" \t");
    if (a == std::string::npos) continue;
    std::string trimmed = line.substr(a);
    shell_exec_line(trimmed);
    term_flush();
  }
}

void shell_ensure_samples() {
  auto putIfMissing = [](const char *path, const char *text) {
    if (!vfs_exists(path)) vfs_write_all(path, text, strlen(text));
  };
  putIfMissing("A:\\readme.txt",
               "Mini_OS v1.0.0 - Cardputer\n"
               "Everything is a file. A: internal FAT, B: SD card.\n"
               "HELP for commands. DRIVES shows A: and B: sizes.\n"
               "B: switch to SD card, A: switch back\n"
               "FORMAT B: erase+format SD as FAT32\n"
               "RECV f n  upload n bytes (serial_put)\n"
               "DIR [p]  CD p  TYPE f  COPY s d\n"
               "DEL f  REN a b  MD d  RD d  DELTREE d\n"
               "ECHO txt > f   ECHO txt >> f\n"
               "VER MEM PS SETUPINFO DRIVES\n"
               "Opt+1..9 / Opt+0  switch page 1..10 (PAGE n)\n"
               "WIFI SCAN / CONNECT ssid pass / TCP / HTTP\n"
               "SETIPINFO memsize=400 (max 400)\n"
               "SETIPINFO name=MY-PC\n"
               "SETIPINFO display_mode=text|graph\n"
               "SETIPINFO screen_resolution=240*135\n"
               "SETIPINFO speaker=0..10 (0=off)\n"
               "SETIPINFO SD_SWAP=1024 (KB, 0=off)\n"
               "SETIPINFO FLASH_SWAP=256 (KB)\n"
               "Devices: DIR A:\\dev  TYPE A:\\dev\\mem\n"
               "TE [file]  (Ctrl+S save, ESC exit)\n"
               "CCEDIT [f.cpp]  PYEDIT [f.py]  graph IDE\n"
               "  (PYEDIT: ^T = MiniPython terminal)\n"
               "REPL  MiniPython interactive terminal\n"
               "CC hello.cpp  -> hello.EXE\n"
               "  (device compiler: B:\\BIN\\CC.PY)\n"
               "Stdlib: B:\\LIB IOSTREAM.H CSTDIO.H\n"
               "  CMATH.H ALGORITHM.H MINILIB.H\n"
               "  CSTRING.H STRING.H CCTYPE.H\n"
               "  CSTDLIB.H CTIME.H CLIMITS.H CASSERT.H\n"
               "  CFLOAT.H NUMERIC.H\n"
               "hello / hello.py / hello.bat\n"
               "Exec ext: .EXE .PY .BAT only\n"
               "Declare first line:\n"
               "  minver:1.0 mem:60KB\n"
               "  (mem over limit = kill + popup)\n"
               "See also: DOCS\\MANUAL.TXT and DOCS\\DEV.TXT\n");
  // 设备上的文档文件夹（PC 源工程/中文文档不随固件进 A:，这里放 ASCII 精简版）
  vfs_mkdir("A:\\DOCS");
  putIfMissing("A:\\DOCS\\MANUAL.TXT",
               "Mini_OS v1.0.0 QUICK MANUAL\n"
               "(Cardputer: ESP32-S3, 240x135)\n"
               "Source and full docs live on PC:\n"
               "  F:\\1231\\Mini_OS\\src\n"
               "  F:\\1231\\Mini_OS\\README.md\n"
               "  F:\\1231\\Mini_OS\\PROJECT_INTRO.md\n"
               "  F:\\1231\\Mini_OS\\DEVDOC.md\n"
               "A: is only the FAT runtime volume\n"
               "(ffat partition); B: is the SD card.\n"
               "(SD unformatted -> boot prompt Y/N;\n"
               " DRIVES shows A:/B: sizes.)\n"
               "the firmware is\n"
               "compiled into app0, so PC source\n"
               "folders do not appear in DIR.\n"
               "\n"
               "Commands:\n"
               "  DIR [p]  CD p  TYPE f  COPY s d\n"
               "  DEL f  REN a b  MD d  RD d  CLS\n"
               "  ECHO txt   ECHO txt > f (>> append)\n"
               "  VER MEM PS KILL pid  DRIVES\n"
               "  SETIPINFO key=value ...\n"
               "  SETUPINFO  HELP\n"
               "  Opt+1..9 / Opt+0  switch terminal pages\n"
               "Run:\n"
               "  TE [file]   text editor\n"
               "              Ctrl+S save, ESC exit\n"
               "  CC file.cpp compile to file.EXE\n"
               "     (runs B:\\BIN\\CC.PY on SD)\n"
               "  CCEDIT f.cpp  PYEDIT f.py  graph IDE\n"
               "  REPL  MiniPython interactive terminal\n"
               "  #include <iostream> <cstdio>\n"
               "    <cmath> <algorithm> <minilib.h>\n"
               "    <cstring> <string> <cctype>\n"
               "    <cstdlib> <ctime> <climits> <cassert>\n"
               "    headers live in B:\\LIB\n"
               "  printf/sprintf/sqrt/pow/sinh/log2\n"
               "    sort/reverse/find/arrsum/arrmin\n"
               "    slen/schar/chr/ssub/sfind/rand/millis\n"
               "    are compiler builtins\n"
               "  FORMAT B:  erase SD -> FAT32\n"
               "  RECV f n   serial upload\n"
               "  hello       runs .EXE/.BAT/.PY\n"
               "  RUN file    run by extension\n"
               "Exec ext: .EXE .PY .BAT only\n"
               "Declare first line in scripts:\n"
               "  minver:1.0 mem:60KB\n"
               "  (mem over limit -> kill + popup)\n"
               "Devices (files):\n"
               "  A:\\dev\\console  A:\\dev\\mem\n"
               "  A:\\dev\\screen   A:\\dev\\fb\n"
               "setupinfo keys:\n"
               "  screen_resolution memsize systemver\n"
               "  core_number MACW MACB WIFI_ON BT_ON\n"
               "  name display_mode PSRAM SPEAKER\n"
               "  SD_SWAP FLASH_SWAP (KB, 0 = off)\n"
               "  (SPEAKER 0..10, 0 = speaker off)\n"
               "Make folders with MD name; DIR\n"
               "shows them as <DIR> in TYPE col.\n");
  putIfMissing("A:\\DOCS\\DEV.TXT",
               "Mini_OS DEV QUICK REF (ASCII)\n"
               "PC project: F:\\1231\\Mini_OS\n"
               "Chinese docs (on PC): README.md,\n"
               "  PROJECT_INTRO.md, DEVDOC.md\n"
               "Modules under src/:\n"
               "  main screen term kbd vfs sdcard\n"
               "  setupinfo proc shell te\n"
               "  interp_bat interp_py compiler\n"
               "  config font5x7 script\n"
               "Drives: A: FFat, B: SD (SPI 40/39/14/12)\n"
               "  non-FAT SD -> boot prompt format Y/N\n"
               "  FORMAT B: erase+format FAT32\n"
               "vmem: SD_SWAP KB -> B:\\SWAP.SYS\n"
               "  FLASH_SWAP KB -> A:\\SWAP.SYS\n"
               "  (both 0 = swap off)\n"
               "  MEM shows SWAP + HEAP lines\n"
               "CC.PY = MINIPYB1 bytecode on SD\n"
               "  (tools/cc_mini.py + tools/pycomp.py)\n"
               "Build: F:\\1231\\Mini_OS\\build.ps1\n"
               "Firmware: .pio/build/minios/\n"
               "  firmware.bin\n"
               "Partitions: app0 0x10000 3MB;\n"
               "  ffat 0x310000 ~4.94MB;\n"
               "  nvs/otadata\n"
               "Boot: M5 begin -> FFat -> setupinfo\n"
               "  -> kbd task -> shell pid1 -> A:\\>\n"
               "Process: declare minver+mem in head;\n"
               "  soft memory pool; over limit ->\n"
               "  kill + red popup 2.8s\n"
               "Display: text 30x17 cells (6 bytes);\n"
               "  graph 240x135 RGB565 fb\n"
               "Devices: A:\\dev\\{console,screen,fb,mem}\n"
               "MiniEXE (.EXE):\n"
               "  MINIEXE1 / minver / mem / DATA\n"
               "  then strings, globals, funcs, code\n"
               "  stack VM opcodes 1..55\n"
               "Stdlib B:\\LIB:\n"
               "  IOSTREAM.H CSTDIO.H CMATH.H\n"
               "  ALGORITHM.H MINILIB.H\n"
               "  printf/math/sort/reverse/find\n"
               "  builtin; print/puts/min/max/\n"
               "  abs/... are MiniC++ source\n"
               "MiniC++ subset: functions, arrays,\n"
               "  if/while/for, cout/cin, int/double/\n"
               "  string; no class/pointer semantics\n"
               "MiniPython subset: def/if/for/while,\n"
               "  list/str, print/len/range/input,\n"
               "  read_text/write_text/delay...\n"
               "TE: 4KB buffer, Ctrl+S save, ESC exit\n"
               "Batch: set/if/goto/rem/%VAR%/%1..%9\n"
               "Test: tools/serial_run.py + plans\n");
  putIfMissing("A:\\hello.bat",
               "rem minver:1.0 mem:8KB\n"
               "@echo off\n"
               "echo Hello from Mini_OS batch!\n"
               "echo CPU cores: %CORES%\n"
               "echo Machine: %NAME%\n"
               "dir\n");
  putIfMissing("A:\\hello.py",
               "# minver:1.0 mem:24KB\n"
               "def sum10():\n"
               "    s = 0\n"
               "    for i in range(1, 11):\n"
               "        s += i\n"
               "    return s\n"
               "\n"
               "for i in range(1, 6):\n"
               "    print(\"Hello MiniPython:\", i)\n"
               "print(\"Sum 1..10 =\", sum10())\n");
  putIfMissing("A:\\hello.cpp",
               "// minver:1.0 mem:48KB\n"
               "#include <iostream>\n"
               "using namespace std;\n"
               "int main() {\n"
               "    cout << \"Hello from MiniC++!\" << endl;\n"
               "    int s = 0;\n"
               "    for (int i = 1; i <= 10; i++) {\n"
               "        s += i;\n"
               "    }\n"
               "    cout << \"Sum 1..10 = \" << s << endl;\n"
               "    return 0;\n"
               "}\n");
}
