#include "pages.h"
#include <Arduino.h>
#include <string.h>
#include <stdio.h>
#include <string>
#include "screen.h"
#include "term.h"
#include "vfs.h"

// 每页 = 自己的文本网格（MAX_CELLS 个 TextCell）+ 光标位置。
// 缓冲惰性分配（离开该页时才分配），最多 TERM_PAGES 张：10 × 3060B ≈ 30KB 堆。
struct PageSnap {
  TextCell *cells;
  int col;
  int row;
  bool used;  // 该页已有内容（否则是未用过的空页：顶部只有 cwd 提示符）
};

static PageSnap s_pages[TERM_PAGES];
static int s_cur = 0;      // 0..TERM_PAGES-1 → 页 1..10（shell 当前页）
static int s_overlay = 0;  // 0=无；否则正在显示的终端页叠加层页号
static int s_appDepth = 0; // 前台程序独占网格的嵌套计数（>0 = 网格属于程序）

void pages_app_enter() { s_appDepth++; }
void pages_app_exit() {
  if (s_appDepth > 0) s_appDepth--;
}

// 程序是否在独占网格：图形模式（DOOM/MAZE/EARTH/CCEDIT/PYEDIT）或前台进程在跑（TE/REPL/SNAKE/PY/BAT/CC）
static bool appOwnsGrid() { return g_screen.mode() != DM_TEXT || s_appDepth > 0; }

void pages_begin() {
  memset(s_pages, 0, sizeof(s_pages));
  s_cur = 0;
  s_overlay = 0;
  s_appDepth = 0;
}

int pages_current() { return s_cur + 1; }

static TextCell *pageBuf(int idx) {
  if (s_pages[idx].cells) return s_pages[idx].cells;
  const size_t bytes = sizeof(TextCell) * MAX_CELLS;
  TextCell *p = (TextCell *)heap_caps_malloc(bytes, MALLOC_CAP_8BIT);
  if (!p) p = (TextCell *)malloc(bytes);
  if (!p) return nullptr;
  memset(p, 0, bytes);
  s_pages[idx].cells = p;
  return p;
}

// 把当前文本网格存进 s_cur 槽（只有 shell 空闲真正切页时调用）
static bool snapshotCurrent() {
  TextCell *cur = pageBuf(s_cur);
  if (!cur) return false;
  memcpy(cur, g_screen.cells(), sizeof(TextCell) * MAX_CELLS);
  s_pages[s_cur].col = term_col();
  s_pages[s_cur].row = term_row();
  s_pages[s_cur].used = true;
  return true;
}

// 未用过的页 = 空白 + 顶部一行 cwd 提示符（如 `A:\>`），光标停在提示符后
static void freshPageContent(int idx) {
  TextCell *cells = pageBuf(idx);
  if (!cells) return;
  const int n = g_screen.cols() * g_screen.rows();
  for (int i = 0; i < n; i++) {
    cells[i].ch = 0;
    cells[i].fg = 0xFFFF;
    cells[i].bg = COL_BLACK;
  }
  const char *cwd = vfs_cwd();
  std::string pr = cwd ? cwd : "A:\\";
  pr += ">";
  int ccols = g_screen.cols();
  int plen = (int)pr.size();
  if (plen > ccols) plen = ccols;
  for (int c = 0; c < plen; c++) {
    cells[c].ch = (uint16_t)(uint8_t)pr[c];
    cells[c].fg = COL_CYAN;
    cells[c].bg = COL_BLACK;
  }
  s_pages[idx].col = plen;
  s_pages[idx].row = 0;
  s_pages[idx].used = true;
}

// 叠加层：把目标页的网格渲染进帧缓冲并冻结推屏（不改 g_screen._cells，也不改任何页的内容）
static bool overlayShow(int page) {
  int idx = page - 1;
  // 图形模式下 shell 那页的网格一直活在 g_screen._cells 里（游戏只改帧缓冲），先固化它
  if (idx == s_cur && !s_pages[s_cur].used && g_screen.mode() != DM_TEXT) snapshotCurrent();
  if (!s_pages[idx].used) freshPageContent(idx);
  TextCell *snap = s_pages[idx].cells;
  if (!snap) {
    Serial.printf("[PAGE] out of memory (need %uB)\n", (unsigned)(sizeof(TextCell) * MAX_CELLS));
    return false;
  }
  g_screen.setFrozen(true);  // 先冻结，避免程序在渲染途中把叠加层推掉
  g_screen.renderCellsFrom(snap);
  g_screen.pushNow();
  s_overlay = page;
  Serial.printf("[PAGE] %d (overlay)\n", page);
  return true;
}

// 关闭叠加层：解冻并把程序/shell 自己的画面推回屏幕
static void overlayOff() {
  if (!s_overlay) return;
  s_overlay = 0;
  g_screen.setFrozen(false);
  // 文本模式：commit() 会先用程序/shell 的网格重画帧缓冲；图形模式：只是把程序最新一帧推出去
  g_screen.commit();
  Serial.printf("[PAGE] overlay closed\n");
}

bool pages_overlay_active() {
  if (!s_overlay) return false;
  if (!appOwnsGrid()) {
    // 程序已经结束、回到 shell：叠加层失效（网格重新归 shell）
    s_overlay = 0;
    g_screen.setFrozen(false);
    return false;
  }
  return true;
}

void pages_overlay_close() { overlayOff(); }

bool pages_switch(int page) {
  if (page < 1 || page > TERM_PAGES) return false;
  int idx = page - 1;
  term_lock();
  if (appOwnsGrid()) {
    // 程序运行中：只切"看哪一页"，谁的网格就只属于谁
    if (idx == s_cur) {
      // 切回程序自己所在的页 = 关掉叠加层（回到程序画面）
      bool had = (s_overlay != 0);
      if (had) {
        s_overlay = 0;
        g_screen.setFrozen(false);
        g_screen.commit();
        Serial.printf("[PAGE] %d\n", page);
      } else {
        Serial.printf("[PAGE] %d\n", page);
      }
      term_unlock();
      return true;
    }
    bool ok = overlayShow(page);
    term_unlock();
    return ok;
  }
  if (idx == s_cur) {
    term_unlock();
    Serial.printf("[PAGE] %d\n", page);
    return true;
  }
  // shell 空闲：真正的切页 —— 保存当前页，恢复/新建目标页
  if (s_overlay) {
    s_overlay = 0;
    g_screen.setFrozen(false);
  }
  if (!snapshotCurrent()) {
    term_unlock();
    Serial.printf("[PAGE] out of memory (need %uB)\n", (unsigned)(sizeof(TextCell) * MAX_CELLS));
    return false;
  }
  bool fresh = !s_pages[idx].used;
  if (fresh) freshPageContent(idx);
  if (!s_pages[idx].cells) {
    term_unlock();
    Serial.printf("[PAGE] out of memory (need %uB)\n", (unsigned)(sizeof(TextCell) * MAX_CELLS));
    return false;
  }
  memcpy(g_screen.cells(), s_pages[idx].cells, sizeof(TextCell) * MAX_CELLS);
  s_cur = idx;
  term_goto(s_pages[idx].col, s_pages[idx].row);
  g_screen.commit();
  term_unlock();
  Serial.printf("[PAGE] %d\n", page);
  return true;
}
