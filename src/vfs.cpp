#include "vfs.h"
#include <Arduino.h>
#include <FFat.h>
#include <SD.h>
#include <string.h>
#include <strings.h>
#include <vector>
#include <algorithm>
#include <stdlib.h>
#include "screen.h"
#include "kbd.h"
#include "term.h"
#include "sdcard.h"

// ---------------------------------------------------------------------------
// 内部路径工具
// ---------------------------------------------------------------------------

static std::vector<std::string> s_cwdParts;  // 不含 "X:" 的目录部件
static std::string s_cwd = "A:\\";
static std::string s_err;                    // 最近一次路径解析失败原因

static bool ieq(const std::string &a, const std::string &b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); i++) {
    char x = a[i], y = b[i];
    if (x >= 'A' && x <= 'Z') x = x - 'A' + 'a';
    if (y >= 'A' && y <= 'Z') y = y - 'A' + 'a';
    if (x != y) return false;
  }
  return true;
}

static std::string toLower(std::string s) {
  for (auto &c : s)
    if (c >= 'A' && c <= 'Z') c = c - 'A' + 'a';
  return s;
}

static std::string basename(const std::string &p) {
  size_t i = p.find_last_of("/\\");
  return (i == std::string::npos) ? p : p.substr(i + 1);
}

// 从显示路径取盘符大写字母；无盘符返回 0
static char driveOf(const std::string &disp) {
  if (disp.size() >= 2 && disp[1] == ':' && disp[0] != '\\' && disp[0] != '/') {
    char d = disp[0];
    if (d >= 'a' && d <= 'z') d = d - 'a' + 'A';
    if (d >= 'A' && d <= 'Z') return d;
  }
  return 0;
}

static std::string joinParts(char drive, const std::vector<std::string> &parts) {
  std::string r;
  r += drive;
  r += ":\\";
  for (size_t i = 0; i < parts.size(); i++) {
    if (i) r += "\\";
    r += parts[i];
  }
  return r;
}

static std::vector<std::string> splitDisp(const std::string &disp) {
  std::vector<std::string> parts;
  if (driveOf(disp) == 0 || disp.size() <= 3) return parts;  // "A:\"
  std::string rest = disp.substr(3);
  size_t i = 0;
  while (i < rest.size()) {
    size_t j = rest.find('\\', i);
    if (j == std::string::npos) j = rest.size();
    if (j > i) parts.push_back(rest.substr(i, j - i));
    i = j + 1;
  }
  return parts;
}

static bool driveReady(char drive) {
  if (drive == 'A') return true;
  if (drive == 'B') return sdcard_mounted();
  return false;
}

// 根据盘符取文件系统对象；未挂载返回 nullptr
static fs::FS *fsFor(char drive) {
  if (drive == 'A') return &FFat;
  if (drive == 'B' && sdcard_mounted()) return &SD;
  return nullptr;
}

// 判断是否虚拟设备目录/文件。返回: 0 非device路径, 1 device目录, 2 device文件
// devName 输出小写设备名；虚拟设备只在 A: 盘
static int parseDev(const std::string &disp, std::string &devName) {
  if (driveOf(disp) != 'A') return 0;
  std::vector<std::string> parts = splitDisp(disp);
  if (parts.empty() || !ieq(parts[0], "dev")) return 0;
  if (parts.size() == 1) return 1;
  if (parts.size() == 2) {
    devName = toLower(parts[1]);
    return 2;
  }
  return 0;
}

std::string vfs_resolve(const char *path) {
  s_err.clear();
  if (!path) return s_cwd;
  std::string p(path);
  // 去首尾空白
  while (!p.empty() && (p.front() == ' ' || p.front() == '\t')) p.erase(p.begin());
  while (!p.empty() && (p.back() == ' ' || p.back() == '\t' || p.back() == '\r' || p.back() == '\n'))
    p.pop_back();
  for (auto &c : p)
    if (c == '\\') c = '/';
  for (char c : p) {
    if ((unsigned char)c < 0x20) {
      s_err = "invalid path";
      return "";
    }
  }
  bool absolute = false;
  char drive = driveOf(s_cwd);
  if (p.size() >= 2 && p[1] == ':' &&
      ((p[0] >= 'A' && p[0] <= 'Z') || (p[0] >= 'a' && p[0] <= 'z'))) {
    char d = p[0];
    if (d >= 'a' && d <= 'z') d = d - 'a' + 'A';
    if (d != 'A' && d != 'B') {
      s_err = "invalid drive: ";
      s_err += d;
      s_err += ":";
      return "";
    }
    if (!driveReady(d) && d == 'B') sdcard_ensure_mounted();
    if (!driveReady(d)) {
      s_err = "drive ";
      s_err += d;
      s_err += ": not ready";
      return "";
    }
    drive = d;
    p = p.substr(2);
    absolute = true;
    if (p.empty() || p[0] != '/') p = "/" + p;
  }
  if (!p.empty() && p[0] == '/') absolute = true;
  if (p.empty()) {
    // 空路径 = 当前目录
    return s_cwd;
  }
  if (drive != driveOf(s_cwd) && !driveReady(drive)) {
    s_err = "drive ";
    s_err += drive;
    s_err += ": not ready";
    return "";
  }
  std::vector<std::string> parts;
  if (!absolute) parts = s_cwdParts;
  size_t i = 0;
  while (i < p.size()) {
    size_t j = p.find('/', i);
    if (j == std::string::npos) j = p.size();
    std::string tok = p.substr(i, j - i);
    i = j + 1;
    if (tok.empty() || tok == ".") continue;
    if (tok == "..") {
      if (!parts.empty()) parts.pop_back();
      continue;
    }
    if (tok.size() > 60) {
      s_err = "path too long";
      return "";
    }
    // 非法字符检查（Windows/FAT 风格）
    for (char c : tok) {
      if (c == ':' || c == '*' || c == '?' || c == '<' || c == '>' || c == '|' || c == '"') {
        s_err = "invalid path";
        return "";
      }
    }
    parts.push_back(tok);
  }
  return joinParts(drive, parts);
}

const char *vfs_cwd() { return s_cwd.c_str(); }

void vfs_cwd_set(const std::string &disp) {
  if (disp.empty()) return;
  char d = driveOf(disp);
  if (d == 0) return;
  s_cwdParts = splitDisp(disp);
  s_cwd = joinParts(d, s_cwdParts);
}

// 用磁盘上的真实大小写重建显示路径部件（A:\docs → A:\DOCS）
static void fatCanonicalParts(char drive, const std::vector<std::string> &in,
                              std::vector<std::string> &out);

bool vfs_chdir(const char *path) {
  std::string disp = vfs_resolve(path);
  if (disp.empty()) return false;
  if (!vfs_is_dir(disp.c_str())) return false;
  char d = driveOf(disp);
  std::vector<std::string> parts;
  fatCanonicalParts(d, splitDisp(disp), parts);
  s_cwdParts = parts;
  s_cwd = joinParts(d, s_cwdParts);
  return true;
}

// 把显示路径解析为文件系统相对路径（大小写不敏感匹配已存在项）
static bool fatResolve(const std::string &disp, bool createLast, std::string &out) {
  char drive = driveOf(disp);
  fs::FS *fs = fsFor(drive);
  if (!fs) {
    s_err = "drive not ready";
    return false;
  }
  std::vector<std::string> parts = splitDisp(disp);
  std::string cur = "";  // FS 路径以挂载点为根，FS 层会自动加挂载点前缀
  for (size_t i = 0; i < parts.size(); i++) {
    std::string cand = cur + "/" + parts[i];
    bool isLast = (i + 1 == parts.size());
    File f = fs->open(cand.c_str());
    bool exists = (bool)f;
    if (f) f.close();
    if (!exists) {
      std::string actual;
      File dir = fs->open(cur.empty() ? "/" : cur.c_str());
      if (dir && dir.isDirectory()) {
        File e = dir.openNextFile();
        while (e) {
          std::string base = basename(e.name());
          if (ieq(base, parts[i])) {
            actual = base;
            e.close();
            break;
          }
          e.close();
          e = dir.openNextFile();
        }
        dir.close();
      }
      if (!actual.empty()) {
        cand = cur + "/" + actual;
      } else if (isLast && createLast) {
        // 新文件/新目录，保留给定名字
      } else {
        return false;
      }
    }
    cur = cand;
  }
  out = cur.empty() ? "/" : cur;
  return true;
}

// 把显示路径的每个部件换成磁盘/虚拟目录里的真实大小写（cd docs → 提示符显示 A:\DOCS）
static void fatCanonicalParts(char drive, const std::vector<std::string> &in,
                              std::vector<std::string> &out) {
  out.clear();
  if (in.empty()) return;
  if (drive == 'A' && ieq(in[0], "dev")) {
    out.push_back("dev");  // A:\dev 是虚拟目录，显示名固定小写
    return;
  }
  fs::FS *fs = fsFor(drive);
  if (!fs) {
    out = in;
    return;
  }
  std::string cur;
  for (size_t i = 0; i < in.size(); i++) {
    std::string actual;
    File dir = fs->open(cur.empty() ? "/" : cur.c_str());
    if (dir && dir.isDirectory()) {
      File e = dir.openNextFile();
      while (e) {
        std::string base = basename(e.name());
        bool match = ieq(base, in[i]);
        e.close();
        if (match) {
          actual = base;
          break;
        }
        e = dir.openNextFile();
      }
      dir.close();
    }
    if (actual.empty()) actual = in[i];  // 列表里没找到：保留原样
    out.push_back(actual);
    cur += "/";
    cur += actual;
  }
}

static std::string devContentText(const std::string &name);  // fwd

// ---------------------------------------------------------------------------
// 虚拟设备实现
// ---------------------------------------------------------------------------

struct MFile {
  enum Kind { FAT = 0, CONSOLE, FB, SCREEN, MEMTXT } kind = FAT;
  File file;
  size_t pos = 0;
  std::string memText;
  bool readable = false, writable = false;
  std::string devName;
};

static size_t devSize(const std::string &name) {
  if (name == "fb") return g_screen.fbBytes();
  if (name == "screen") return (size_t)g_screen.cols() * g_screen.rows() * sizeof(TextCell);
  if (name == "console") return 0;
  if (name == "mem") return devContentText(name).size();
  return 0;
}

static std::string devContentText(const std::string &name) {
  (void)name;
  // proc.h 提供 pm_mem_text()
  extern std::string pm_mem_text();
  return pm_mem_text();
}

// ---------------------------------------------------------------------------
// 公共 API
// ---------------------------------------------------------------------------

bool vfs_begin() {
  s_cwdParts.clear();
  s_cwd = "A:\\";
  if (!FFat.begin(false)) {
    Serial.println("[vfs] FFat mount failed, formatting...");
    if (!FFat.begin(true)) {
      Serial.println("[vfs] FFat format/mount failed");
      return false;
    }
  }
  return true;
}

bool vfs_drive_ready(char drive) {
  if (drive >= 'a' && drive <= 'z') drive = drive - 'a' + 'A';
  if (drive == 'A') return true;
  if (drive == 'B') return sdcard_mounted();
  return false;
}

bool vfs_drive_present(char drive) {
  if (drive >= 'a' && drive <= 'z') drive = drive - 'a' + 'A';
  if (drive == 'A') return true;
  if (drive == 'B') return sdcard_present();
  return false;
}

bool vfs_drive_info(char drive, uint64_t *total, uint64_t *used) {
  if (drive >= 'a' && drive <= 'z') drive = drive - 'a' + 'A';
  if (total) *total = 0;
  if (used) *used = 0;
  if (drive == 'A') {
    if (total) *total = (uint64_t)FFat.totalBytes();
    if (used) *used = (uint64_t)FFat.usedBytes();
    return true;
  }
  if (drive == 'B') {
    if (!sdcard_mounted()) return false;
    if (total) *total = sdcard_total_bytes();
    if (used) *used = sdcard_used_bytes();
    return true;
  }
  return false;
}

const char *vfs_last_error() { return s_err.empty() ? "" : s_err.c_str(); }

bool vfs_is_dir(const char *path) {
  std::string disp = vfs_resolve(path);
  if (disp.empty()) return false;
  std::string dev;
  int dv = parseDev(disp, dev);
  if (dv == 1) return true;
  if (dv == 2) return false;
  fs::FS *fs = fsFor(driveOf(disp));
  if (!fs) return false;
  std::string fp;
  if (!fatResolve(disp, false, fp)) return false;
  File f = fs->open(fp.c_str());
  if (!f) return false;
  bool d = f.isDirectory();
  f.close();
  return d;
}

bool vfs_exists(const char *path) {
  std::string disp = vfs_resolve(path);
  if (disp.empty()) return false;
  std::string dev;
  int dv = parseDev(disp, dev);
  if (dv == 1) return true;
  if (dv == 2)
    return dev == "console" || dev == "fb" || dev == "screen" || dev == "mem";
  fs::FS *fs = fsFor(driveOf(disp));
  if (!fs) return false;
  std::string fp;
  if (!fatResolve(disp, false, fp)) return false;
  return fs->exists(fp.c_str());
}

bool vfs_stat(const char *path, size_t *size, bool *isDir) {
  std::string disp = vfs_resolve(path);
  if (disp.empty()) return false;
  std::string dev;
  int dv = parseDev(disp, dev);
  if (dv == 1) {
    if (size) *size = 0;
    if (isDir) *isDir = true;
    return true;
  }
  if (dv == 2) {
    if (dev == "console" || dev == "fb" || dev == "screen" || dev == "mem") {
      if (size) *size = devSize(dev);
      if (isDir) *isDir = false;
      return true;
    }
    return false;
  }
  fs::FS *fs = fsFor(driveOf(disp));
  if (!fs) return false;
  std::string fp;
  if (!fatResolve(disp, false, fp)) return false;
  File f = fs->open(fp.c_str());
  if (!f) return false;
  if (size) *size = f.isDirectory() ? 0 : f.size();
  if (isDir) *isDir = f.isDirectory();
  f.close();
  return true;
}

size_t vfs_size(const char *path) {
  size_t sz = 0;
  bool d = false;
  if (!vfs_stat(path, &sz, &d)) return 0;
  return sz;
}

bool vfs_remove(const char *path) {
  std::string disp = vfs_resolve(path);
  if (disp.empty()) return false;
  std::string dev;
  int dv = parseDev(disp, dev);
  if (dv) return false;
  fs::FS *fs = fsFor(driveOf(disp));
  if (!fs) return false;
  std::string fp;
  if (!fatResolve(disp, false, fp)) return false;
  return fs->remove(fp.c_str());
}

bool vfs_mkdir(const char *path) {
  std::string disp = vfs_resolve(path);
  if (disp.empty()) return false;
  std::string dev;
  int dv = parseDev(disp, dev);
  if (dv) return false;
  fs::FS *fs = fsFor(driveOf(disp));
  if (!fs) return false;
  std::string fp;
  if (!fatResolve(disp, true, fp)) return false;
  if (fs->exists(fp.c_str())) return true;
  return fs->mkdir(fp.c_str());
}

bool vfs_rename(const char *oldp, const char *newp) {
  std::string od = vfs_resolve(oldp), nd = vfs_resolve(newp);
  if (od.empty() || nd.empty()) return false;
  std::string dev;
  if (parseDev(od, dev) || parseDev(nd, dev)) return false;
  if (driveOf(od) != driveOf(nd)) {
    s_err = "cannot rename across drives";
    return false;
  }
  fs::FS *fs = fsFor(driveOf(od));
  if (!fs) return false;
  std::string ofp, nfp;
  if (!fatResolve(od, false, ofp)) return false;
  // 新名字：已存在则用其实际大小写，否则保留给定
  if (!fatResolve(nd, true, nfp)) return false;
  if (fs->exists(nfp.c_str())) return false;
  return fs->rename(ofp.c_str(), nfp.c_str());
}

std::string vfs_read_all(const char *path, bool *ok) {
  if (ok) *ok = false;
  std::string disp = vfs_resolve(path);
  if (disp.empty()) return "";
  std::string dev;
  int dv = parseDev(disp, dev);
  if (dv == 2) {
    if (dev == "mem") {
      if (ok) *ok = true;
      return devContentText(dev);
    }
    if (dev == "console") return "";
    MFile *f = vfs_open(disp.c_str(), "r");
    if (!f) return "";
    std::string out;
    char buf[512];
    int n;
    size_t total = 0;
    while ((n = vfs_read(f, buf, sizeof(buf))) > 0 && total < 96 * 1024) {
      out.append(buf, n);
      total += n;
    }
    vfs_close(f);
    if (ok) *ok = true;
    return out;
  }
  if (dv == 1) return "";
  fs::FS *fs = fsFor(driveOf(disp));
  if (!fs) return "";
  std::string fp;
  if (!fatResolve(disp, false, fp)) return "";
  File f = fs->open(fp.c_str());
  if (!f) return "";
  if (f.isDirectory()) {
    f.close();
    return "";
  }
  std::string out;
  out.reserve(f.size() < 96 * 1024 ? f.size() : 96 * 1024);
  char buf[512];
  while (f.available()) {
    int n = f.read((uint8_t *)buf, sizeof(buf));
    if (n <= 0) break;
    out.append(buf, n);
    if (out.size() > 96 * 1024) break;
  }
  f.close();
  if (ok) *ok = true;
  return out;
}

bool vfs_write_all(const char *path, const void *data, size_t len) {
  MFile *f = vfs_open(path, "w");
  if (!f) return false;
  int w = len ? vfs_write(f, data, len) : 0;
  vfs_close(f);
  return w == (int)len;
}

bool vfs_append(const char *path, const void *data, size_t len) {
  MFile *f = vfs_open(path, "a");
  if (!f) return false;
  int w = len ? vfs_write(f, data, len) : 0;
  vfs_close(f);
  return w == (int)len;
}

bool vfs_list(const char *path, VfsListCb cb, void *ctx) {
  std::string disp = vfs_resolve(path);
  if (disp.empty()) return false;
  std::string dev;
  int dv = parseDev(disp, dev);
  if (dv == 1) {
    cb("console", devSize("console"), false, ctx);
    cb("fb", devSize("fb"), false, ctx);
    cb("mem", devSize("mem"), false, ctx);
    cb("screen", devSize("screen"), false, ctx);
    return true;
  }
  if (dv == 2) return false;
  char drive = driveOf(disp);
  fs::FS *fs = fsFor(drive);
  if (!fs) return false;
  std::string fp;
  if (!fatResolve(disp, false, fp)) return false;
  File dir = fs->open(fp.c_str());
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return false;
  }
  struct Ent {
    std::string name;
    size_t size;
    bool isDir;
  };
  bool isRootA = (drive == 'A' && splitDisp(disp).empty());
  std::vector<Ent> ents;
  File e = dir.openNextFile();
  while (e) {
    std::string base = basename(e.name());
    if (!base.empty() && base != "." && base != "..") {
      // A: 根目录的虚拟设备目录 dev 会遮蔽同名 FAT 目录，避免重复列出
      if (!(isRootA && ieq(base, "dev")))
        ents.push_back({base, e.isDirectory() ? 0 : (size_t)e.size(), e.isDirectory()});
    }
    e.close();
    e = dir.openNextFile();
  }
  dir.close();
  if (isRootA) ents.push_back({"dev", 0, true});
  std::sort(ents.begin(), ents.end(),
            [](const Ent &a, const Ent &b) { return toLower(a.name) < toLower(b.name); });
  for (auto &en : ents) cb(en.name.c_str(), en.size, en.isDir, ctx);
  return true;
}

// ---------------------------------------------------------------------------
// 打开/读写/关闭
// ---------------------------------------------------------------------------

MFile *vfs_open(const char *path, const char *mode) {
  std::string disp = vfs_resolve(path);
  if (disp.empty() || !mode) return nullptr;
  bool rd = false, wr = false;
  for (const char *m = mode; *m; m++) {
    if (*m == 'r' || *m == '+') rd = true;
    if (*m == 'w' || *m == 'a' || *m == '+') wr = true;
  }
  std::string dev;
  int dv = parseDev(disp, dev);
  MFile *f = new MFile();
  f->readable = rd;
  f->writable = wr;
  f->devName = dev;
  if (dv == 2) {
    if (dev == "console") {
      f->kind = MFile::CONSOLE;
      if (!rd && !wr) {
        delete f;
        return nullptr;
      }
      return f;
    }
    if (dev == "fb") {
      f->kind = MFile::FB;
      return f;
    }
    if (dev == "screen") {
      f->kind = MFile::SCREEN;
      return f;
    }
    if (dev == "mem") {
      if (wr) {
        delete f;
        return nullptr;
      }
      f->kind = MFile::MEMTXT;
      f->memText = devContentText(dev);
      return f;
    }
    delete f;
    return nullptr;
  }
  if (dv == 1) {
    delete f;
    return nullptr;
  }
  fs::FS *fs = fsFor(driveOf(disp));
  if (!fs) {
    delete f;
    return nullptr;
  }
  std::string fp;
  if (!fatResolve(disp, wr, fp)) {
    delete f;
    return nullptr;
  }
  if (rd && !wr) {
    f->file = fs->open(fp.c_str(), "r");
  } else if (wr) {
    const char *fm = (strchr(mode, 'a')) ? "a" : "w";
    // 'w' 时若目标是目录会失败
    f->file = fs->open(fp.c_str(), fm);
  }
  if (!f->file) {
    delete f;
    return nullptr;
  }
  f->kind = MFile::FAT;
  return f;
}

int vfs_read(MFile *f, void *buf, size_t n) {
  if (!f || !f->readable || !buf || n == 0) return -1;
  switch (f->kind) {
    case MFile::FAT: {
      int r = f->file.read((uint8_t *)buf, n);
      return r;
    }
    case MFile::MEMTXT: {
      if (f->pos >= f->memText.size()) return 0;
      size_t c = f->memText.size() - f->pos;
      if (c > n) c = n;
      memcpy(buf, f->memText.data() + f->pos, c);
      f->pos += c;
      return (int)c;
    }
    case MFile::FB: {
      size_t total = g_screen.fbBytes();
      if (f->pos >= total) return 0;
      size_t c = total - f->pos;
      if (c > n) c = n;
      memcpy(buf, ((const uint8_t *)g_screen.fb()) + f->pos, c);
      f->pos += c;
      return (int)c;
    }
    case MFile::SCREEN: {
      size_t total = (size_t)g_screen.cols() * g_screen.rows() * sizeof(TextCell);
      if (f->pos >= total) return 0;
      size_t c = total - f->pos;
      if (c > n) c = n;
      memcpy(buf, ((const uint8_t *)g_screen.cells()) + f->pos, c);
      f->pos += c;
      return (int)c;
    }
    case MFile::CONSOLE: {
      // 从键盘/串口事件读取一个字符（阻塞超时 5s）
      KeyEvent ev;
      if (!kbd_get(&ev, 5000)) return 0;
      if (ev.code == KC_CHAR) {
        ((char *)buf)[0] = ev.ch;
      } else if (ev.code == KC_ENTER) {
        ((char *)buf)[0] = '\n';
      } else if (ev.code == KC_BS) {
        ((char *)buf)[0] = 0x08;
      } else if (ev.code == KC_ESC) {
        ((char *)buf)[0] = 0x1B;
      } else if (ev.code == KC_TAB) {
        ((char *)buf)[0] = '\t';
      } else {
        return 0;
      }
      f->pos++;
      return 1;
    }
    default:
      return -1;
  }
}

int vfs_write(MFile *f, const void *buf, size_t n) {
  if (!f || !f->writable || !buf || n == 0) return -1;
  switch (f->kind) {
    case MFile::FAT: {
      int w = f->file.write((const uint8_t *)buf, n);
      return w;
    }
    case MFile::CONSOLE: {
      const char *s = (const char *)buf;
      for (size_t i = 0; i < n; i++) {
        if (s[i] == '\n') term_putc('\r');
        term_putc(s[i]);
      }
      term_flush();
      return (int)n;
    }
    case MFile::FB: {
      size_t total = g_screen.fbBytes();
      if (f->pos >= total) return 0;
      size_t c = total - f->pos;
      if (c > n) c = n;
      memcpy(((uint8_t *)g_screen.fb()) + f->pos, buf, c);
      f->pos += c;
      g_screen.flush();
      return (int)c;
    }
    case MFile::SCREEN: {
      int cols = g_screen.cols(), rows = g_screen.rows();
      TextCell *cells = g_screen.cells();
      size_t total = (size_t)cols * rows * sizeof(TextCell);
      if (f->pos >= total) return 0;
      size_t c = total - f->pos;
      if (c > n) c = n;
      // 按整个 TextCell 对齐写入后刷新
      memcpy(((uint8_t *)cells) + f->pos, buf, c);
      f->pos += c;
      if (g_screen.mode() == DM_TEXT) {
        g_screen.commit();
      } else {
        for (int i = 0; i < cols * rows; i++) {
          TextCell &t = cells[i];
          g_screen.putCell(i % cols, i / cols, t.ch, t.fg, t.bg);
        }
        g_screen.flush();
      }
      return (int)c;
    }
    default:
      return -1;
  }
}

void vfs_close(MFile *f) {
  if (!f) return;
  if (f->kind == MFile::FAT && f->file) f->file.close();
  delete f;
}
