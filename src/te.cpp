#include "te.h"
#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include "config.h"
#include "screen.h"
#include "term.h"
#include "kbd.h"
#include "vfs.h"
#include "proc.h"
#include "script.h"

#define TE_BUF_MAX 4096

struct VisLine {
  int start;
  int len;
};

static bool hasDotInBase(const std::string &s) {
  size_t slash = s.find_last_of("\\/");
  std::string b = (slash == std::string::npos) ? s : s.substr(slash + 1);
  return b.find('.') != std::string::npos;
}

static std::string baseNameOf(const std::string &s) {
  size_t slash = s.find_last_of("\\/");
  return (slash == std::string::npos) ? s : s.substr(slash + 1);
}

static std::string trimStr(const std::string &s) {
  size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  size_t b = s.find_last_not_of(" \t\r\n");
  return s.substr(a, b - a + 1);
}

int te_proc_entry(Proc *p, void *argv) {
  ScriptArg *arg = (ScriptArg *)argv;
  std::string raw = arg ? trimStr(arg->path) : "";

  // 解析目标文件：文件名必须对上（大小写不敏感）；否则新建并打开
  std::vector<std::string> cands;
  if (raw.empty()) {
    raw = "UNTITLED.TXT";
    cands.push_back(raw);
  } else {
    cands.push_back(raw);
    if (!hasDotInBase(raw)) cands.push_back(raw + ".TXT");
  }
  std::string disp, chosen;
  for (auto &c : cands) {
    std::string d = vfs_resolve(c.c_str());
    if (d.empty()) continue;
    if (vfs_exists(d.c_str())) {
      if (vfs_is_dir(d.c_str())) {
        term_printf("ERROR: %s is a directory\n", c.c_str());
        return 1;
      }
      disp = d;
      chosen = c;
      break;
    }
  }
  if (disp.empty()) {
    chosen = cands.back();
    disp = vfs_resolve(chosen.c_str());
    if (disp.empty()) {
      term_printf("ERROR: invalid filename\n");
      return 1;
    }
    if (!vfs_write_all(disp.c_str(), "", 0)) {
      term_printf("ERROR: cannot create %s\n", disp.c_str());
      return 1;
    }
  }
  std::string showName = baseNameOf(chosen);

  char *buf = (char *)pm_alloc(p, TE_BUF_MAX);
  if (!buf) return 1;
  int len = 0;
  bool truncated = false;
  {
    MFile *f = vfs_open(disp.c_str(), "r");
    if (f) {
      char tmp[256];
      int n;
      while ((n = vfs_read(f, tmp, sizeof(tmp))) > 0) {
        for (int i = 0; i < n; i++) {
          char c = tmp[i];
          if (c == '\r') continue;
          if (len < TE_BUF_MAX - 1)
            buf[len++] = c;
          else
            truncated = true;
        }
        if (truncated) break;
      }
      vfs_close(f);
    }
  }
  buf[len] = 0;
  int cur = 0;
  bool modified = false;

  DisplayMode prevMode = g_screen.mode();
  g_screen.setMode(DM_TEXT);
  term_begin();

  int cols = g_screen.cols();
  int rows = g_screen.rows();
  int textRows = rows - 2;
  if (textRows < 1) textRows = 1;

  std::vector<VisLine> vls;
  int top = 0;

  auto computeLines = [&]() {
    vls.clear();
    const int W = cols - 1;
    int i = 0;
    for (;;) {
      int start = i;
      int n = 0;
      while (i < len && buf[i] != '\n' && n < W) {
        i++;
        n++;
      }
      vls.push_back({start, n});
      if (i < len && buf[i] == '\n') {
        i++;
        continue;
      }
      if (i >= len) break;
      // 自动折行：下一视觉行从 i 开始
    }
  };

  auto findCursorLine = [&]() -> int {
    int row = 0, col = 0;
    for (size_t r = 0; r < vls.size(); r++) {
      int s = vls[r].start, e = s + vls[r].len;
      if (cur >= s && cur <= e) {
        row = (int)r;
        col = cur - s;
      }
    }
    return row;
  };

  auto redraw = [&]() {
    computeLines();
    int curRow = findCursorLine();
    int curCol = cur - vls[curRow].start;
    if (curRow < top) top = curRow;
    if (curRow >= top + textRows) top = curRow - textRows + 1;
    if (top < 0) top = 0;
    if (top > (int)vls.size() - 1) top = (int)vls.size() > 0 ? (int)vls.size() - 1 : 0;

    g_screen.clearCells(COL_BLACK);
    // 标题栏（反色）
    std::string title = "TE  " + showName + (modified ? " *" : "");
    for (int c = 0; c < cols; c++) {
      char ch = c < (int)title.size() ? title[c] : ' ';
      g_screen.putCell(c, 0, (uint8_t)ch, COL_BLACK, COL_WHITE);
    }
    // 文本区
    for (int r = 0; r < textRows; r++) {
      int idx = top + r;
      if (idx > (int)vls.size() - 1) break;
      int s = vls[idx].start, n = vls[idx].len;
      for (int c = 0; c < n && c < cols; c++) {
        g_screen.putCell(c, 1 + r, (uint8_t)buf[s + c], COL_WHITE, COL_BLACK);
      }
    }
    // 光标（反色）
    if (curRow >= top && curRow < top + textRows) {
      int rr = curRow - top;
      char cc = (cur < len && buf[cur] != '\n') ? buf[cur] : ' ';
      g_screen.putCell(curCol, 1 + rr, (uint8_t)cc, COL_BLACK, COL_WHITE);
    }
    // 状态栏
    char st[64];
    snprintf(st, sizeof(st), "L%02d C%02d ^S Save ESC Exit%s", curRow + 1, curCol + 1,
             modified ? " *" : "");
    for (int c = 0; c < cols; c++) {
      char ch = c < (int)strlen(st) ? st[c] : ' ';
      g_screen.putCell(c, rows - 1, (uint8_t)ch, COL_YELLOW, COL_BLACK);
    }
    if (truncated) {
      // 覆盖状态栏提示截断
      const char *t = "TRUNCATED at 4KB";
      for (int c = 0; c < cols; c++) {
        char ch = c < (int)strlen(t) ? t[c] : ' ';
        g_screen.putCell(c, rows - 1, (uint8_t)ch, COL_RED, COL_BLACK);
      }
    }
    g_screen.commit();
  };

  auto saveFile = [&]() -> bool {
    bool ok = vfs_write_all(disp.c_str(), buf, (size_t)len);
    if (ok) modified = false;
    return ok;
  };

  auto moveVertical = [&](int dir) {
    computeLines();
    int curRow = findCursorLine();
    int curCol = cur - vls[curRow].start;
    int target = curRow + dir;
    if (target < 0) {
      cur = 0;
      return;
    }
    if (target >= (int)vls.size()) {
      cur = len;
      return;
    }
    int n = vls[target].len;
    if (curCol > n) curCol = n;
    cur = vls[target].start + curCol;
  };

  bool running = true;
  redraw();
  while (running) {
    KeyEvent ev;
    if (!kbd_get(&ev, 30)) {
      vTaskDelay(pdMS_TO_TICKS(1));
      continue;
    }
    bool ctrl = (ev.mods & KM_CTRL) != 0;
    if (ev.code == KC_CHAR) {
      char c = ev.ch;
      if (ctrl) {
        char lc = c;
        if (lc >= 'A' && lc <= 'Z') lc = lc - 'A' + 'a';
        if (lc == 's') {
          saveFile();
          redraw();
          continue;
        }
        if (lc == 'q') {
          // 同 ESC
          if (!modified) {
            running = false;
            break;
          }
          // 进入保存提示
          const char *pmsg = "Save changes? Y/N/ESC";
          for (int cc = 0; cc < cols; cc++) {
            char ch = cc < (int)strlen(pmsg) ? pmsg[cc] : ' ';
            g_screen.putCell(cc, rows - 1, (uint8_t)ch, COL_BLACK, COL_YELLOW);
          }
          g_screen.commit();
          int choice = 0;
          for (;;) {
            KeyEvent e2;
            if (!kbd_get(&e2, 50)) {
              vTaskDelay(pdMS_TO_TICKS(1));
              continue;
            }
            if (e2.code == KC_CHAR) {
              char x = e2.ch;
              if (x == 'y' || x == 'Y') {
                choice = 1;
                break;
              }
              if (x == 'n' || x == 'N') {
                choice = 2;
                break;
              }
            } else if (e2.code == KC_ESC) {
              choice = 0;
              break;
            }
          }
          if (choice == 1) {
            saveFile();
            running = false;
            break;
          } else if (choice == 2) {
            running = false;
            break;
          } else {
            redraw();
          }
          continue;
        }
        continue;
      }
      if (c >= 0x20 && c <= 0x7E) {
        if (len < TE_BUF_MAX - 1) {
          memmove(buf + cur + 1, buf + cur, (size_t)(len - cur));
          buf[cur] = c;
          len++;
          cur++;
          modified = true;
          redraw();
        }
      }
    } else if (ev.code == KC_ENTER) {
      if (len < TE_BUF_MAX - 1) {
        memmove(buf + cur + 1, buf + cur, (size_t)(len - cur));
        buf[cur] = '\n';
        len++;
        cur++;
        modified = true;
        redraw();
      }
    } else if (ev.code == KC_TAB) {
      for (int k = 0; k < 2; k++) {
        if (len < TE_BUF_MAX - 1) {
          memmove(buf + cur + 1, buf + cur, (size_t)(len - cur));
          buf[cur] = ' ';
          len++;
          cur++;
          modified = true;
        }
      }
      redraw();
    } else if (ev.code == KC_BS) {
      if (cur > 0) {
        memmove(buf + cur - 1, buf + cur, (size_t)(len - cur));
        len--;
        cur--;
        modified = true;
        redraw();
      }
    } else if (ev.code == KC_DEL) {
      if (cur < len) {
        memmove(buf + cur, buf + cur + 1, (size_t)(len - cur - 1));
        len--;
        modified = true;
        redraw();
      }
    } else if (ev.code == KC_LEFT) {
      if (cur > 0) {
        cur--;
        redraw();
      }
    } else if (ev.code == KC_RIGHT) {
      if (cur < len) {
        cur++;
        redraw();
      }
    } else if (ev.code == KC_UP) {
      moveVertical(-1);
      redraw();
    } else if (ev.code == KC_DOWN) {
      moveVertical(1);
      redraw();
    } else if (ev.code == KC_ESC) {
      if (!modified) {
        running = false;
        break;
      }
      const char *pmsg = "Save changes? Y/N/ESC";
      for (int cc = 0; cc < cols; cc++) {
        char ch = cc < (int)strlen(pmsg) ? pmsg[cc] : ' ';
        g_screen.putCell(cc, rows - 1, (uint8_t)ch, COL_BLACK, COL_YELLOW);
      }
      g_screen.commit();
      int choice = 0;
      for (;;) {
        KeyEvent e2;
        if (!kbd_get(&e2, 50)) {
          vTaskDelay(pdMS_TO_TICKS(1));
          continue;
        }
        if (e2.code == KC_CHAR) {
          char x = e2.ch;
          if (x == 'y' || x == 'Y') {
            choice = 1;
            break;
          }
          if (x == 'n' || x == 'N') {
            choice = 2;
            break;
          }
        } else if (e2.code == KC_ESC) {
          choice = 0;
          break;
        }
      }
      if (choice == 1) {
        saveFile();
        running = false;
        break;
      } else if (choice == 2) {
        running = false;
        break;
      } else {
        redraw();
      }
    }
  }

  pm_free(p, buf);
  // 恢复显示模式并清屏
  g_screen.setMode(prevMode);
  g_screen.clearCells(COL_BLACK);
  g_screen.clearFb(COL_BLACK);
  g_screen.commit();
  term_begin();
  return 0;
}
