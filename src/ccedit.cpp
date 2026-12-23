#include "ccedit.h"
#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <string>
#include <vector>
#include "config.h"
#include "screen.h"
#include "term.h"
#include "kbd.h"
#include "vfs.h"
#include "proc.h"
#include "script.h"
#include "shell.h"

// ---------------------------------------------------------------------------
// CCEDIT.EXE —— MiniC++ 图形 IDE
//   布局：240x135 帧缓冲，8x8 字格 → 30 列 x 16 行
//     行 0      标题（文件名 + 修改标记 + 行列号）     深蓝底
//     行 1..14  代码区（14 行 x 30 列）                 黑底
//     行 15     状态栏（快捷键提示 / 提示信息）          深灰底
//   配色类（pal 低 4 位，见 palColor）：
//     0 默认/标点 1 关键字 2 变量(标识符) 3 函数名 4 数字 5 字符串 6 注释 7 预处理
//     8..13 括号（按嵌套深度取色，彩虹括号；深度 % 6）
//   调色板类高两位：0x80 = 光标格（白底黑字），0x40 = 匹配括号格（括号色底黑字）
// ---------------------------------------------------------------------------
#define IDE_COLS 30
#define IDE_ROWS 16
#define IDE_CODE_ROWS 14
#define IDE_BUF_MAX 8192
#define IDE_INDENT 2

enum : uint8_t {
  CL_DEF = 0,
  CL_KW = 1,
  CL_ID = 2,
  CL_FN = 3,
  CL_NUM = 4,
  CL_STR = 5,
  CL_CMT = 6,
  CL_PP = 7,
  CL_BR = 8  // 8..13 = 括号深度 0..5
};

static uint16_t palColor(uint8_t i) {
  switch (i & 0x0F) {
    case CL_DEF: return rgb565(205, 205, 205);  // 标点/空白
    case CL_KW: return rgb565(0, 230, 255);    // 关键字/类型（青色）
    case CL_ID: return rgb565(130, 190, 255);  // 变量/标识符（浅蓝）
    case CL_FN: return rgb565(255, 240, 60);   // 函数名（黄）
    case CL_NUM: return rgb565(255, 150, 60);  // 数字（橙）
    case CL_STR: return rgb565(120, 255, 120); // 字符串/字符（绿）
    case CL_CMT: return rgb565(135, 135, 135); // 注释（灰）
    case CL_PP: return rgb565(255, 110, 255);  // 预处理/头文件（品红）
    case 8: return rgb565(255, 80, 80);        // 括号深度 0 红
    case 9: return rgb565(255, 205, 60);       // 深度 1 琥珀
    case 10: return rgb565(90, 255, 100);      // 深度 2 绿
    case 11: return rgb565(70, 200, 255);      // 深度 3 天蓝
    case 12: return rgb565(255, 100, 255);     // 深度 4 品红
    case 13: return rgb565(190, 140, 255);     // 深度 5 紫
    default: return 0xFFFF;
  }
}

static uint16_t bgForRow(int r, bool panel) {
  if (r == 0) return panel ? rgb565(150, 70, 0) : rgb565(0, 70, 140);
  if (r == 15) return rgb565(45, 45, 55);
  return 0x0000;
}

// ---------------------------------------------------------------------------
// 编辑器状态
// ---------------------------------------------------------------------------
struct IdeCell {
  char ch;
  uint8_t pal;
};

static std::string g_buf;            // 源码（'\n' 分隔，已去 CR）
static std::vector<uint8_t> g_col;   // 与 g_buf 等长的配色类
static int g_pos = 0;                // 光标（字符下标，0..size）
static int g_top = 0;                // 可见区第一行
static int g_xoff = 0;               // 水平滚动列
static bool g_mod = false;           // 有改动未保存
static std::string g_file;           // 显示路径 A:\MAIN.CPP
static std::string g_name;           // 基名
static IdeCell g_cells[IDE_ROWS][IDE_COLS];
static int g_panel = 0;              // 0 = 编辑器，1 = 输出面板
static std::string g_cap;            // 捕获到的输出（编译器/程序）
static uint32_t g_capLast = 0;
static int g_pscroll = 0;
static bool g_pfollow = true;
static std::vector<std::string> g_outLines;
static char g_msg[40] = "";
static uint32_t g_msgAt = 0;

// ---------------------------------------------------------------------------
// 基础工具
// ---------------------------------------------------------------------------
static std::string trimStr(const std::string &s) {
  size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  size_t b = s.find_last_not_of(" \t\r\n");
  return s.substr(a, b - a + 1);
}
static std::string baseNameOf(const std::string &s) {
  size_t slash = s.find_last_of("\\/");
  return (slash == std::string::npos) ? s : s.substr(slash + 1);
}
static bool hasDotInBase(const std::string &s) {
  return baseNameOf(s).find('.') != std::string::npos;
}
static std::string lowered(const std::string &s) {
  std::string r = s;
  for (auto &c : r)
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
  return r;
}
static char lcOf(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }

static void setMsg(const char *msg) {
  snprintf(g_msg, sizeof(g_msg), "%s", msg);
  g_msgAt = millis();
}

static bool isOpenBracket(char c) { return c == '(' || c == '[' || c == '{'; }
static bool isCloseBracket(char c) { return c == ')' || c == ']' || c == '}'; }
static bool isBracketChar(char c) { return isOpenBracket(c) || isCloseBracket(c); }
static char matchingClose(char c) {
  if (c == '(') return ')';
  if (c == '[') return ']';
  if (c == '{') return '}';
  return 0;
}
static bool isBrClass(uint8_t cls) { return cls >= CL_BR && cls < CL_BR + 6; }

static bool isIdentStart(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}
static bool isIdentCont(char c) { return isIdentStart(c) || (c >= '0' && c <= '9'); }
static bool isDigitC(char c) { return c >= '0' && c <= '9'; }

static const char *kKeywords[] = {
    "int",   "long",   "short",  "char",     "bool",    "void",   "unsigned", "signed",
    "float", "double", "auto",   "const",    "string",  "struct", "class",    "static",
    "inline","using",  "if",     "else",     "while",   "for",    "do",       "return",
    "break", "continue","switch","case",     "default", "true",   "false",    "null",
    "nullptr","endl",  "sizeof"};
static bool isKeyword(const std::string &w) {
  for (const char *k : kKeywords)
    if (w == k) return true;
  return false;
}

// ---------------------------------------------------------------------------
// 词法着色（每次编辑后重跑；全文件 ≤8KB，够快）
// ---------------------------------------------------------------------------
static void relex() {
  const int n = (int)g_buf.size();
  g_col.assign((size_t)n, (uint8_t)CL_DEF);
  int depth = 0;
  bool lineHasCode = false;
  int i = 0;
  while (i < n) {
    char c = g_buf[i];
    if (c == '\n') {
      lineHasCode = false;
      i++;
      continue;
    }
    if (c == ' ' || c == '\t' || c == '\r') {
      i++;
      continue;
    }
    if (c == '/' && i + 1 < n && g_buf[i + 1] == '/') {
      int j = i;
      while (j < n && g_buf[j] != '\n') g_col[j++] = CL_CMT;
      i = j;
      continue;
    }
    if (c == '/' && i + 1 < n && g_buf[i + 1] == '*') {
      int j = i;
      g_col[j++] = CL_CMT;
      g_col[j++] = CL_CMT;
      while (j < n) {
        g_col[j] = CL_CMT;
        if (g_buf[j] == '*' && j + 1 < n && g_buf[j + 1] == '/') {
          g_col[j + 1] = CL_CMT;
          j += 2;
          break;
        }
        j++;
      }
      i = j;
      continue;
    }
    if (c == '"' || c == '\'') {
      char q = c;
      int j = i;
      g_col[j++] = CL_STR;
      while (j < n && g_buf[j] != '\n') {
        if (g_buf[j] == '\\' && j + 1 < n) {
          g_col[j] = CL_STR;
          g_col[j + 1] = CL_STR;
          j += 2;
          continue;
        }
        g_col[j] = CL_STR;
        if (g_buf[j] == q) {
          j++;
          break;
        }
        j++;
      }
      i = j;
      continue;
    }
    if (c == '#' && !lineHasCode) {
      int j = i;
      while (j < n && g_buf[j] != '\n') g_col[j++] = CL_PP;
      i = j;
      continue;
    }
    if (isDigitC(c)) {
      int j = i;
      while (j < n) {
        char d = g_buf[j];
        if (isIdentCont(d) || d == '.') {
          g_col[j++] = CL_NUM;
        } else if ((d == '+' || d == '-') && j > i && (g_buf[j - 1] == 'e' || g_buf[j - 1] == 'E')) {
          g_col[j++] = CL_NUM;
        } else {
          break;
        }
      }
      lineHasCode = true;
      i = j;
      continue;
    }
    if (isIdentStart(c)) {
      int j = i;
      while (j < n && isIdentCont(g_buf[j])) j++;
      std::string w = g_buf.substr((size_t)i, (size_t)(j - i));
      uint8_t cls = CL_ID;
      if (isKeyword(w)) {
        cls = CL_KW;
      } else {
        int k = j;
        while (k < n && (g_buf[k] == ' ' || g_buf[k] == '\t')) k++;
        if (k < n && g_buf[k] == '(') cls = CL_FN;  // 标识符后跟 '(' → 函数
      }
      for (int t = i; t < j; t++) g_col[t] = cls;
      lineHasCode = true;
      i = j;
      continue;
    }
    if (isOpenBracket(c)) {
      g_col[i] = (uint8_t)(CL_BR + (depth % 6));
      depth++;
      lineHasCode = true;
      i++;
      continue;
    }
    if (isCloseBracket(c)) {
      if (depth > 0) depth--;
      g_col[i] = (uint8_t)(CL_BR + (depth % 6));
      lineHasCode = true;
      i++;
      continue;
    }
    lineHasCode = true;
    i++;
  }
}

// 括号配对（利用配色类自动跳过字符串/注释里的括号）：返回配对下标或 -1
static int findMatch(int pos) {
  const int n = (int)g_buf.size();
  if (pos < 0 || pos >= n) return -1;
  char c = g_buf[pos];
  if (!isBracketChar(c)) return -1;
  if (pos >= (int)g_col.size() || !isBrClass(g_col[(size_t)pos])) return -1;
  int dir;
  char want;
  if (isOpenBracket(c)) {
    dir = 1;
    want = matchingClose(c);
  } else {
    dir = -1;
    // 左括号 = 右括号的配对
    want = (c == ')') ? '(' : (c == ']') ? '[' : '{';
  }
  int depth = 0;
  for (int i = pos; i >= 0 && i < n; i += dir) {
    if (i >= (int)g_col.size() || !isBrClass(g_col[(size_t)i])) continue;
    char ch = g_buf[i];
    if (ch == c) {
      depth++;
    } else if (ch == want) {
      depth--;
      if (depth == 0) return i;
    }
  }
  return -1;
}

// ---------------------------------------------------------------------------
// 行/列换算
// ---------------------------------------------------------------------------
static int lineStartOf(int pos) {
  int i = pos;
  if (i > (int)g_buf.size()) i = (int)g_buf.size();
  while (i > 0 && g_buf[i - 1] != '\n') i--;
  return i;
}
static int lineEndOf(int pos) {
  int n = (int)g_buf.size();
  int i = pos;
  while (i < n && g_buf[i] != '\n') i++;
  return i;
}
static int lineIndexOf(int pos) {
  int l = 0;
  for (int i = 0; i < pos && i < (int)g_buf.size(); i++)
    if (g_buf[i] == '\n') l++;
  return l;
}
static int lineStartAt(int line) {
  if (line <= 0) return 0;
  int n = (int)g_buf.size(), l = 0, i = 0;
  while (i < n) {
    if (g_buf[i] == '\n') {
      l++;
      if (l == line) return i + 1;
    }
    i++;
  }
  return n;
}
static int lineCount() {
  int n = 1;
  for (char c : g_buf)
    if (c == '\n') n++;
  return n;
}

// ---------------------------------------------------------------------------
// 编辑操作
// ---------------------------------------------------------------------------
static void insertAt(int pos, const char *s, int n) {
  if (n <= 0) return;
  g_buf.insert((size_t)pos, s, (size_t)n);
  g_mod = true;
  relex();
}
static void eraseAt(int pos, int n) {
  if (n <= 0) return;
  if (pos < 0) pos = 0;
  if (pos + n > (int)g_buf.size()) n = (int)g_buf.size() - pos;
  if (n <= 0) return;
  g_buf.erase((size_t)pos, (size_t)n);
  g_mod = true;
  relex();
}

// 输入一个可见字符：括号/引号自动配对、右括号跳越、行首 '}' 自动回退一级缩进
static void typeChar(char c) {
  int n = (int)g_buf.size();
  if (c == '(' || c == '[' || c == '{') {
    if (n + 2 > IDE_BUF_MAX) return;
    char pair[2] = {c, matchingClose(c)};
    insertAt(g_pos, pair, 2);
    g_pos += 1;
    return;
  }
  if (c == ')' || c == ']' || c == '}') {
    if (g_pos < n && g_buf[g_pos] == c) {  // 光标处就是配对的右括号 → 直接跳过
      g_pos++;
      return;
    }
    if (c == '}') {
      int ls = lineStartOf(g_pos);
      int k = ls;
      while (k < g_pos && g_buf[k] == ' ') k++;
      if (k == g_pos && g_pos - ls >= IDE_INDENT) {  // 行首只有缩进 → 先回退一级
        g_pos -= IDE_INDENT;
        eraseAt(g_pos, IDE_INDENT);
      }
    }
    if ((int)g_buf.size() + 1 > IDE_BUF_MAX) return;
    char one = c;
    insertAt(g_pos, &one, 1);
    g_pos += 1;
    return;
  }
  if (c == '"' || c == '\'') {
    if (g_pos < n && g_buf[g_pos] == c) {  // 跳过已配对的引号
      g_pos++;
      return;
    }
    if (n + 2 > IDE_BUF_MAX) return;
    char pair[2] = {c, c};
    insertAt(g_pos, pair, 2);
    g_pos += 1;
    return;
  }
  if (n + 1 > IDE_BUF_MAX) return;
  insertAt(g_pos, &c, 1);
  g_pos += 1;
}

// 回车：保留当前行缩进；行尾是 ( [ { 再加一级；'{' 紧跟 '}' 时展开成三行
static void doEnter() {
  int n = (int)g_buf.size();
  if (n + 8 > IDE_BUF_MAX) return;
  int ls = lineStartOf(g_pos);
  int ind = 0;
  while (ls + ind < g_pos && g_buf[ls + ind] == ' ') ind++;
  int last = -1;
  for (int i = g_pos - 1; i >= ls; i--) {
    if (g_buf[i] != ' ') {
      last = i;
      break;
    }
  }
  char prev = (last >= 0) ? g_buf[last] : 0;
  int newInd = ind;
  if (prev == '{' || prev == '(' || prev == '[') newInd = ind + IDE_INDENT;
  if (prev == '{' && g_pos < n && g_buf[g_pos] == '}') {
    std::string ins = "\n";
    ins += std::string((size_t)newInd, ' ');
    ins += "\n";
    ins += std::string((size_t)ind, ' ');
    insertAt(g_pos, ins.data(), (int)ins.size());
    g_pos += 1 + newInd;
    return;
  }
  std::string ins = "\n";
  ins += std::string((size_t)newInd, ' ');
  insertAt(g_pos, ins.data(), (int)ins.size());
  g_pos += (int)ins.size();
}

static void doBackspace() {
  if (g_pos <= 0) return;
  int n = (int)g_buf.size();
  // 空括号/引号对中间：一起删
  if (g_pos < n) {
    char a = g_buf[g_pos - 1], b = g_buf[g_pos];
    bool pair = (isOpenBracket(a) && b == matchingClose(a)) || ((a == '"' || a == '\'') && b == a);
    if (pair) {
      eraseAt(g_pos - 1, 2);
      g_pos -= 1;
      return;
    }
  }
  if (g_buf[g_pos - 1] == '\n') {  // 行首退格：并到上一行，同时吞掉本行缩进
    int k = g_pos;
    while (k < n && g_buf[k] == ' ') k++;
    eraseAt(g_pos - 1, k - (g_pos - 1));
    g_pos -= 1;
    return;
  }
  eraseAt(g_pos - 1, 1);
  g_pos -= 1;
}

static void doDelete() {
  if (g_pos < (int)g_buf.size()) eraseAt(g_pos, 1);
}

static void doTab() {
  if ((int)g_buf.size() + IDE_INDENT > IDE_BUF_MAX) return;
  int col = g_pos - lineStartOf(g_pos);
  int k = IDE_INDENT - (col % IDE_INDENT);
  if (k <= 0) k = IDE_INDENT;
  std::string s((size_t)k, ' ');
  insertAt(g_pos, s.data(), k);
  g_pos += k;
}

static void moveVertical(int dir) {
  int cl = lineIndexOf(g_pos);
  int cc = g_pos - lineStartOf(g_pos);
  int total = lineCount();
  int tl = cl + dir;
  if (tl < 0) {
    g_pos = 0;
    return;
  }
  if (tl >= total) {
    g_pos = (int)g_buf.size();
    return;
  }
  int ts = lineStartAt(tl);
  int te = lineEndOf(ts);
  int tcc = cc;
  if (tcc > te - ts) tcc = te - ts;
  g_pos = ts + tcc;
}

// ---------------------------------------------------------------------------
// 屏幕模型 + 绘制
// ---------------------------------------------------------------------------
static void clearCells() {
  for (int r = 0; r < IDE_ROWS; r++)
    for (int c = 0; c < IDE_COLS; c++) {
      g_cells[r][c].ch = ' ';
      g_cells[r][c].pal = CL_DEF;
    }
}
static void putRowText(int row, const std::string &s, uint8_t pal) {
  for (int c = 0; c < IDE_COLS; c++) {
    g_cells[row][c].ch = (c < (int)s.size()) ? s[c] : ' ';
    g_cells[row][c].pal = pal;
  }
}
static void markCellAt(int p, uint8_t flag) {
  int l = lineIndexOf(p);
  int col = p - lineStartOf(p);
  int r = l - g_top;
  int c = col - g_xoff;
  if (r >= 0 && r < IDE_CODE_ROWS && c >= 0 && c < IDE_COLS) g_cells[1 + r][c].pal |= flag;
}

static void buildEditor() {
  clearCells();
  int n = (int)g_buf.size();
  int cl = lineIndexOf(g_pos);
  int cc = g_pos - lineStartOf(g_pos);
  // 滚动让光标可见
  if (cl < g_top) g_top = cl;
  if (cl >= g_top + IDE_CODE_ROWS) g_top = cl - IDE_CODE_ROWS + 1;
  if (g_top < 0) g_top = 0;
  if (cc < g_xoff) g_xoff = cc;
  if (cc >= g_xoff + IDE_COLS) g_xoff = cc - IDE_COLS + 1;
  if (g_xoff < 0) g_xoff = 0;
  // 标题
  char tb[48];
  snprintf(tb, sizeof(tb), "%s%s %d:%d", g_name.c_str(), g_mod ? "*" : "", cl + 1, cc + 1);
  putRowText(0, tb, CL_DEF);
  // 代码区
  int total = lineCount();
  for (int r = 0; r < IDE_CODE_ROWS && g_top + r < total; r++) {
    int s = lineStartAt(g_top + r);
    int e = lineEndOf(s);
    for (int c = 0; c < IDE_COLS; c++) {
      int p = s + g_xoff + c;
      if (p >= e) break;
      char ch = g_buf[p];
      if (ch == '\t') ch = ' ';
      g_cells[1 + r][c].ch = ch;
      g_cells[1 + r][c].pal = (p < (int)g_col.size()) ? g_col[(size_t)p] : (uint8_t)CL_DEF;
    }
  }
  // 光标格
  if (cl >= g_top && cl < g_top + IDE_CODE_ROWS) {
    int r = cl - g_top;
    int c = cc - g_xoff;
    if (r >= 0 && r < IDE_CODE_ROWS && c >= 0 && c < IDE_COLS) {
      char ch = (g_pos < n && g_buf[g_pos] != '\n') ? g_buf[g_pos] : ' ';
      if (ch == '\t') ch = ' ';
      g_cells[1 + r][c].ch = ch;
      g_cells[1 + r][c].pal |= 0x80;
    }
  }
  // 括号配对高亮：光标所在/紧邻的括号与其配对括号
  {
    int bp = -1;
    if (g_pos < n && isBracketChar(g_buf[g_pos]) && g_pos < (int)g_col.size() && isBrClass(g_col[(size_t)g_pos]))
      bp = g_pos;
    else if (g_pos > 0 && isBracketChar(g_buf[g_pos - 1]) && g_pos - 1 < (int)g_col.size() &&
             isBrClass(g_col[(size_t)(g_pos - 1)]))
      bp = g_pos - 1;
    if (bp >= 0) {
      markCellAt(bp, 0x40);
      int mp = findMatch(bp);
      if (mp >= 0) markCellAt(mp, 0x40);
    }
  }
  // 状态栏
  uint32_t now = millis();
  if (g_msg[0] && now - g_msgAt < 2500)
    putRowText(15, g_msg, CL_DEF);
  else
    putRowText(15, "Esc ^S save ^B build ^R run", CL_DEF);
}

static void wrapCapture() {
  g_outLines.clear();
  std::string cur;
  for (size_t i = 0; i < g_cap.size(); i++) {
    char c = g_cap[i];
    if (c == '\n') {
      g_outLines.push_back(cur);
      cur.clear();
      continue;
    }
    if (c == '\t') c = ' ';
    if ((int)cur.size() >= IDE_COLS) {
      g_outLines.push_back(cur);
      cur.clear();
    }
    cur += c;
  }
  g_outLines.push_back(cur);
  while (g_outLines.size() > 1 && g_outLines.back().empty()) g_outLines.pop_back();
}

static void buildOutput() {
  clearCells();
  wrapCapture();
  int lines = (int)g_outLines.size();
  int maxTop = lines > IDE_CODE_ROWS ? lines - IDE_CODE_ROWS : 0;
  if (g_pfollow) g_pscroll = maxTop;
  if (g_pscroll > maxTop) g_pscroll = maxTop;
  if (g_pscroll < 0) g_pscroll = 0;
  putRowText(0, "OUTPUT  Esc=back ^R=run", CL_DEF);
  for (int r = 0; r < IDE_CODE_ROWS; r++) {
    int li = g_pscroll + r;
    if (li >= lines) break;
    putRowText(1 + r, g_outLines[(size_t)li], CL_DEF);
  }
  char st[40];
  snprintf(st, sizeof(st), "%d lines  UP/DN scroll", lines);
  putRowText(15, st, CL_DEF);
}

static void paint() {
  screen_lock();
  g_screen.fillScreen(0);
  for (int r = 0; r < IDE_ROWS; r++) {
    uint16_t bg = bgForRow(r, g_panel != 0);
    int y = r * 8;
    for (int c = 0; c < IDE_COLS; c++) {
      IdeCell &cell = g_cells[r][c];
      uint8_t p = cell.pal;
      uint16_t fg = palColor((uint8_t)(p & 0x0F));
      uint16_t cbg = bg;
      uint16_t cfg = fg;
      if (p & 0x80) {  // 光标格：白底黑字
        cbg = 0xFFFF;
        cfg = 0x0000;
      } else if (p & 0x40) {  // 配对括号：括号色底黑字
        cbg = fg;
        cfg = 0x0000;
      }
      g_screen.drawGlyphRect(c * 8, y, c * 8 + 8, y + 8, (uint8_t)cell.ch, cfg, cbg);
    }
  }
  g_screen.flush();
  screen_unlock();
}

static void renderCurrent() {
  if (g_panel)
    buildOutput();
  else
    buildEditor();
  paint();
}

// ---------------------------------------------------------------------------
// 输出捕获（term sink）：把编译器/被运行程序的 term 输出收进 g_cap 并实时画到输出面板
// ---------------------------------------------------------------------------
static void capSink(void *ctx, const char *data, size_t len) {
  (void)ctx;
  bool nl = false;
  for (size_t i = 0; i < len; i++) {
    char c = data[i];
    // 注意：term_putc 已经先 Serial.write(c) 镜像到串口了，这里不要再写一遍（会每个字符重复一次）
    if (c == '\r') continue;
    if (c == '\b') {
      if (!g_cap.empty()) g_cap.pop_back();
      continue;
    }
    if (c == '\n') nl = true;
    g_cap += c;
  }
  if (g_cap.size() > 6000) g_cap.erase(0, g_cap.size() - 6000);
  uint32_t now = millis();
  if (nl || now - g_capLast >= 40) {
    g_capLast = now;
    if (g_panel == 1) {
      buildOutput();
      paint();
    }
  }
}

// ---------------------------------------------------------------------------
// 保存 / 编译 / 运行
// ---------------------------------------------------------------------------
static bool saveFile() {
  bool ok = vfs_write_all(g_file.c_str(), g_buf.data(), g_buf.size());
  if (ok) {
    g_mod = false;
    setMsg("Saved");
  } else {
    setMsg("Save FAILED");
  }
  return ok;
}

static void doBuild(bool runIt) {
  if (!saveFile()) {
    g_panel = 0;
    renderCurrent();
    return;
  }
  g_cap = std::string("Compiling ") + g_name + " ...\n";
  g_panel = 1;
  g_pfollow = true;
  g_pscroll = 0;
  renderCurrent();
  g_capLast = millis();
  term_set_sink(capSink, nullptr);
  std::string cc = std::string("CC ") + g_file;
  shell_exec_line(cc);  // 编译器本体 = B:\BIN\CC.PY（或 A:\BIN\CC.PY，最后回退固件内置）
  bool built = (g_cap.find("Compiled") != std::string::npos) &&
               (g_cap.find("ERROR") == std::string::npos);
  if (runIt) {
    if (built) {
      g_cap += "\n--- run ---\n";
      std::string exe = g_file;
      size_t dot = exe.find_last_of('.');
      if (dot != std::string::npos) exe = exe.substr(0, dot) + ".EXE";
      g_capLast = millis();
      buildOutput();
      paint();
      shell_exec_line(exe);
    } else {
      g_cap += "\n(build failed, not run)\n";
    }
  }
  term_set_sink(nullptr, nullptr);
  g_panel = 1;
  g_pfollow = true;
  g_pscroll = 0;
  renderCurrent();
}

// ---------------------------------------------------------------------------
// 事件处理
// ---------------------------------------------------------------------------
static int askSave() {
  putRowText(15, "Save changes? Y/N/ESC", CL_DEF);
  paint();
  for (;;) {
    KeyEvent e;
    if (!kbd_get(&e, 50)) {
      vTaskDelay(pdMS_TO_TICKS(1));
      continue;
    }
    if (e.code == KC_CHAR) {
      char x = e.ch;
      if (x == 'y' || x == 'Y') return 1;
      if (x == 'n' || x == 'N') return 2;
    } else if (e.code == KC_ESC) {
      return 0;
    }
  }
}

static void doQuit(bool &quit) {
  if (!g_mod) {
    quit = true;
    return;
  }
  int ch = askSave();
  if (ch == 1) {
    if (saveFile()) quit = true;
  } else if (ch == 2) {
    quit = true;
  }
  if (!quit) {
    buildEditor();
    paint();
  }
}

static void handleEvent(const KeyEvent &ev, bool &quit) {
  bool ctrl = (ev.mods & KM_CTRL) != 0;
  if (g_panel) {
    // 输出面板
    if (ev.code == KC_ESC || ev.code == KC_ENTER) {
      g_panel = 0;
      return;
    }
    if (ev.code == KC_UP) {
      g_pfollow = false;
      g_pscroll -= 1;
      buildOutput();
      return;
    }
    if (ev.code == KC_DOWN) {
      g_pfollow = false;
      g_pscroll += 1;
      buildOutput();
      return;
    }
    if (ev.code == KC_CHAR && ctrl) {
      char lc = lcOf(ev.ch);
      if (lc == 'r') {
        doBuild(true);
      } else if (lc == 'b') {
        doBuild(false);
      } else if (lc == 'e') {
        g_pfollow = true;
        buildOutput();
      } else if (lc == 'q') {
        g_panel = 0;
      }
    }
    return;
  }
  // 编辑器
  if (ev.code == KC_CHAR) {
    char c = ev.ch;
    if (ctrl) {
      char lc = lcOf(c);
      if (lc == 's') {
        saveFile();
      } else if (lc == 'q') {
        doQuit(quit);
      } else if (lc == 'b') {
        doBuild(false);
      } else if (lc == 'r') {
        doBuild(true);
      } else if (lc == 'a') {
        g_pos = lineStartOf(g_pos);
      } else if (lc == 'e') {
        g_pos = lineEndOf(g_pos);
      }
      return;
    }
    if (c >= 0x20 && c <= 0x7E) typeChar(c);
    return;
  }
  switch (ev.code) {
    case KC_ENTER: doEnter(); break;
    case KC_BS: doBackspace(); break;
    case KC_DEL: doDelete(); break;
    case KC_TAB: doTab(); break;
    case KC_LEFT:
      if (g_pos > 0) g_pos--;
      break;
    case KC_RIGHT:
      if (g_pos < (int)g_buf.size()) g_pos++;
      break;
    case KC_UP: moveVertical(-1); break;
    case KC_DOWN: moveVertical(1); break;
    case KC_ESC: doQuit(quit); break;
    default: break;
  }
}

// ---------------------------------------------------------------------------
// 自检（`CCEDIT test`）：不经图形界面，把编辑结果/配色类/屏幕模型打到串口
// ---------------------------------------------------------------------------
static void stEsc(const char *tag, const std::string &s) {
  Serial.printf("[ide] %s: ", tag);
  for (size_t i = 0; i < s.size(); i++) {
    char c = s[i];
    if (c == '\n')
      Serial.print("\\n");
    else if (c == '\r')
      Serial.print("\\r");
    else
      Serial.print(c);
  }
  Serial.println();
}
static void stReset(const std::string &s, int pos) {
  g_buf = s;
  g_pos = pos;
  g_mod = false;
  g_top = 0;
  g_xoff = 0;
  g_panel = 0;
  relex();
}
static void stType(const char *s) {
  for (const char *q = s; *q; q++) typeChar(*q);
}
static void stDumpScreen() {
  for (int r = 0; r < IDE_ROWS; r++) {
    Serial.printf("[ide] chr%02d:", r);
    for (int c = 0; c < IDE_COLS; c++) Serial.printf("%c", g_cells[r][c].ch);
    Serial.println();
    Serial.printf("[ide] pal%02d:", r);
    for (int c = 0; c < IDE_COLS; c++) Serial.printf("%02x", (unsigned)g_cells[r][c].pal);
    Serial.println();
  }
}

static int ccedit_selftest() {
  Serial.println("[ide] selftest start");
  // 1) 词法配色
  stReset("int main() {\n  cout << \"hi\" << 3.5 << endl; // c\n  foo(a[b]);\n}\n#include <x>\n", 0);
  Serial.print("[ide] cls:");
  for (int i = 0; i < (int)g_buf.size(); i++) {
    if (g_buf[i] == '\n')
      Serial.print("|");
    else
      Serial.printf("%x", (unsigned)g_col[(size_t)i]);
  }
  Serial.println();
  // 括号配对
  {
    int pb = 0;
    while (pb < (int)g_buf.size() && g_buf[pb] != '[') pb++;
    Serial.printf("[ide] match '['@%d -> %d (ch=%c)\n", pb, findMatch(pb),
                  findMatch(pb) >= 0 ? g_buf[findMatch(pb)] : '?');
    int pm = 0;
    while (pm < (int)g_buf.size() && g_buf[pm] != '{') pm++;
    Serial.printf("[ide] match '{'@%d -> %d (ch=%c)\n", pm, findMatch(pm),
                  findMatch(pm) >= 0 ? g_buf[findMatch(pm)] : '?');
  }
  // 2) 括号自动配对 / 跳越 / 成对删除
  stReset("", 0);
  stType("f");
  stType("(");
  stEsc("t1_after_open", g_buf);
  Serial.printf("[ide] pos=%d\n", g_pos);
  stType("a");
  stType(")");
  stEsc("t2_skip_close", g_buf);
  Serial.printf("[ide] pos=%d\n", g_pos);
  stType("(");
  doBackspace();
  stEsc("t3_pair_bs", g_buf);
  Serial.printf("[ide] pos=%d\n", g_pos);
  // 3) 自动缩进 / 大括号展开 / 行首 '}' 回退
  stReset("", 0);
  stType("int main() {");
  doEnter();
  stEsc("t4_brace_enter", g_buf);
  Serial.printf("[ide] pos=%d\n", g_pos);
  stType("cout << 1;");
  doEnter();
  stEsc("t5_cont_indent", g_buf);
  Serial.printf("[ide] pos=%d\n", g_pos);
  stType("}");
  stEsc("t6_dedent", g_buf);
  Serial.printf("[ide] pos=%d\n", g_pos);
  // 4) 屏幕模型（含颜色类与光标/配对标记）
  stReset("int add(int a, int b) {\n  if (a > b) { return f(a[0]); }\n  return a + b;\n}\n", 0);
  g_top = 0;
  g_xoff = 0;
  {
    int p0 = lineStartAt(1);
    while (p0 < (int)g_buf.size() && g_buf[p0] != '(') p0++;
    g_pos = p0;  // 停在第二行的 '(' 上：光标格与配对 ')' 都带标记
    Serial.printf("[ide] cursor_at=%d (ch=%c)\n", g_pos, g_pos < (int)g_buf.size() ? g_buf[g_pos] : '?');
  }
  buildEditor();
  stDumpScreen();
  // 5) 括号深度随嵌套变化的颜色（彩虹括号）
  Serial.print("[ide] depth_colors:");
  for (int d = 0; d < 8; d++) Serial.printf(" %d=#%04x", d, (unsigned)palColor((uint8_t)(CL_BR + (d % 6))));
  Serial.println();
  // 6) 输出面板（编译器/程序输出的捕获文本 → 30 列换行 → 面板行）
  g_cap = "Compiled IDET2.CPP -> IDET2.EXE (348 bytes)\n--- run ---\nHello IDE\n";
  g_panel = 1;
  g_pfollow = true;
  g_pscroll = 0;
  buildOutput();
  stDumpScreen();
  Serial.println("[ide] selftest done");
  return 0;
}

// ---------------------------------------------------------------------------
// 进程入口
// ---------------------------------------------------------------------------
int ccedit_proc_entry(Proc *p, void *argv) {
  (void)p;
  ScriptArg *arg = (ScriptArg *)argv;
  std::string raw = trimStr(arg ? arg->path : "");
  if (lowered(raw) == "test" || lowered(raw) == "selftest") return ccedit_selftest();

  // 解析文件名：无参 → A:\MAIN.CPP；无扩展名 → 补 .CPP；不存在 → 新建并写入模板
  std::vector<std::string> cands;
  if (raw.empty()) {
    cands.push_back("A:\\MAIN.CPP");
  } else {
    cands.push_back(raw);
    if (!hasDotInBase(raw)) cands.push_back(raw + ".CPP");
  }
  std::string disp;
  for (auto &c : cands) {
    std::string d = vfs_resolve(c.c_str());
    if (!d.empty() && vfs_exists(d.c_str()) && !vfs_is_dir(d.c_str())) {
      disp = d;
      break;
    }
  }
  if (disp.empty()) {
    std::string c = cands.back();
    disp = vfs_resolve(c.c_str());
    if (disp.empty()) {
      term_printf("ERROR: invalid filename\n");
      return 1;
    }
    // 新建文件：空文件（与 TE 一致；设备自带 hello.cpp 可当示例）
    if (!vfs_write_all(disp.c_str(), "", 0)) {
      term_printf("ERROR: cannot create %s\n", disp.c_str());
      return 1;
    }
  }
  g_file = disp;
  g_name = baseNameOf(disp);
  bool ok = false;
  g_buf = vfs_read_all(disp.c_str(), &ok);
  if (!ok) {
    term_printf("ERROR: cannot read %s\n", disp.c_str());
    return 1;
  }
  {
    std::string clean;
    clean.reserve(g_buf.size());
    for (char c : g_buf)
      if (c != '\r') clean += c;
    if ((int)clean.size() > IDE_BUF_MAX) clean.resize(IDE_BUF_MAX);
    g_buf.swap(clean);
  }
  g_mod = false;
  g_pos = 0;
  g_top = 0;
  g_xoff = 0;
  g_panel = 0;
  g_msg[0] = 0;
  relex();

  // 进入图形模式（240x135 帧缓冲直接绘制）
  DisplayMode prev = g_screen.mode();
  g_screen.setMode(DM_GRAPH);
  g_screen.fillScreen(0);
  buildEditor();
  paint();

  bool quit = false;
  while (!quit) {
    KeyEvent ev;
    if (!kbd_get(&ev, 30)) {
      vTaskDelay(pdMS_TO_TICKS(1));
      continue;
    }
    // 合并一批按键后统一重绘（串口整行粘贴/长输入时不卡在逐键刷新）
    int guard = 0;
    for (;;) {
      handleEvent(ev, quit);
      if (quit) break;
      if (++guard >= 250) break;
      if (!kbd_get(&ev, 0)) break;
    }
    if (!quit) renderCurrent();
  }

  // 恢复显示
  g_screen.setMode(prev);
  if (prev == DM_TEXT) {
    term_clear();
  } else {
    g_screen.flush();
  }
  return 0;
}
