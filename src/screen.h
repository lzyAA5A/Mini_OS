#pragma once
#include <stdint.h>
#include <stddef.h>
#include "config.h"

enum DisplayMode : uint8_t { DM_TEXT = 0, DM_GRAPH = 1 };

struct TextCell {
  uint16_t ch;
  uint16_t fg;
  uint16_t bg;
};

class Screen {
 public:
  void begin(uint16_t resW, uint16_t resH, DisplayMode mode);
  void setResolution(uint16_t resW, uint16_t resH);
  void setMode(DisplayMode m);
  DisplayMode mode() const { return (DisplayMode)_mode; }
  uint16_t width() const { return _w; }
  uint16_t height() const { return _h; }
  int cols() const { return _cols; }
  int rows() const { return _rows; }
  int gfxCellW() const { return _w / _cols; }
  int gfxCellH() const { return _h / _rows; }
  TextCell *cells() { return _cells; }
  uint16_t *fb() { return _fb; }
  size_t fbBytes() const { return (size_t)_w * _h * 2; }

  void clearCells(uint16_t bg = 0);
  void clearFb(uint16_t color = 0);
  void putCell(int col, int row, uint16_t ch, uint16_t fg, uint16_t bg);
  void clearCell(int col, int row, uint16_t bg = 0);
  void drawGlyphRect(int x0, int y0, int x1, int y1, uint16_t ch, uint16_t fg, uint16_t bg);
  void drawGlyphPx(int x, int y, uint16_t ch, uint16_t fg, uint16_t bg) {
    drawGlyphRect(x, y, x + 8, y + 8, ch, fg, bg);
  }
  void drawPixel(int x, int y, uint16_t c);
  void fillRect(int x, int y, int w, int h, uint16_t c);
  void fillScreen(uint16_t c);
  void renderText();
  // 用外来文本网格渲染到帧缓冲（不改 _cells）——终端页叠加层用，避免覆盖 shell 那页的内容
  void renderCellsFrom(const TextCell *cells);
  void scrollUpCells(int lines);
  void scrollUpPixels(int dy);
  void commit();
  void flush();
  // 冻结推屏：图形程序运行中显示终端页叠加层时，程序的 flush() 不再覆盖屏幕
  void setFrozen(bool f) { _frozen = f; }
  bool frozen() const { return _frozen; }
  void pushNow();  // 无视冻结直接推屏
  void popup(const char *msg, uint32_t ms);

 private:
  void flushLocked();
  uint16_t _w = PANEL_W;
  uint16_t _h = PANEL_H;
  uint8_t _mode = DM_TEXT;
  bool _frozen = false;
  int _cols = 30;
  int _rows = 17;
  TextCell _cells[MAX_CELLS];
  uint16_t _fb[PANEL_W * PANEL_H];
};

extern Screen g_screen;

inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | (b >> 3));
}

// 屏幕/显示互斥（递归锁，keyboard 任务与渲染共用）
void screen_lock();
void screen_unlock();
