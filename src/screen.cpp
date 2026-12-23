#include "screen.h"
#include <Arduino.h>
#include <M5Cardputer.h>
#include <string.h>
#include <stdio.h>
#include "font5x7.h"

Screen g_screen;

static SemaphoreHandle_t s_disp_mutex = nullptr;

void screen_lock() {
  if (!s_disp_mutex) s_disp_mutex = xSemaphoreCreateRecursiveMutex();
  xSemaphoreTakeRecursive(s_disp_mutex, portMAX_DELAY);
}
void screen_unlock() {
  if (s_disp_mutex) xSemaphoreGiveRecursive(s_disp_mutex);
}

static const uint8_t *glyphFor(uint16_t ch) {
  if (ch < 0x20 || ch > 0x7E) ch = '?';
  return mini_font5x7[ch - 0x20];
}

void Screen::begin(uint16_t resW, uint16_t resH, DisplayMode mode) {
  screen_lock();
  M5Cardputer.Display.setRotation(0);
  M5Cardputer.Display.setBrightness(160);
  M5Cardputer.Display.fillScreen(0x0000);
  screen_unlock();
  _mode = (uint8_t)mode;
  setResolution(resW, resH);
  clearCells(0);
  clearFb(0);
  if (_mode == DM_TEXT) renderText();
  flush();
}

void Screen::setResolution(uint16_t resW, uint16_t resH) {
  if (resW < 8) resW = 8;
  if (resH < 8) resH = 8;
  if (resW > PANEL_W) resW = PANEL_W;
  if (resH > PANEL_H) resH = PANEL_H;
  _w = resW;
  _h = resH;
  int c = ((int)resW + FONT_W / 2) / FONT_W;
  int r = ((int)resH + FONT_H / 2) / FONT_H;
  if (c < 1) c = 1;
  if (r < 1) r = 1;
  if (c > MAX_COLS) c = MAX_COLS;
  if (r > MAX_ROWS) r = MAX_ROWS;
  _cols = c;
  _rows = r;
}

void Screen::setMode(DisplayMode m) {
  if ((uint8_t)m == _mode) return;
  if (_mode == DM_TEXT && m == DM_GRAPH) {
    // 切到图形模式：把当前文本画面合成进帧缓冲，视觉上无缝
    renderText();
  }
  // 回到文本模式：解除叠加层冻结，否则 shell 的 commit() 会被挡住（屏幕停在终端页叠加层）
  if (m == DM_TEXT) _frozen = false;
  _mode = (uint8_t)m;
}

void Screen::clearCells(uint16_t bg) {
  for (int i = 0; i < _cols * _rows; i++) {
    _cells[i].ch = 0;
    _cells[i].fg = 0xFFFF;
    _cells[i].bg = bg;
  }
}

void Screen::clearFb(uint16_t color) {
  uint16_t *p = _fb;
  int n = _w * _h;
  for (int i = 0; i < n; i++) p[i] = color;
}

void Screen::fillScreen(uint16_t c) {
  fillRect(0, 0, _w, _h, c);
}

void Screen::drawPixel(int x, int y, uint16_t c) {
  if (x < 0 || y < 0 || x >= _w || y >= _h) return;
  _fb[y * _w + x] = c;
}

void Screen::fillRect(int x, int y, int w, int h, uint16_t c) {
  int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
  int x1 = x + w, y1 = y + h;
  if (x1 > _w) x1 = _w;
  if (y1 > _h) y1 = _h;
  for (int yy = y0; yy < y1; yy++) {
    uint16_t *row = _fb + yy * _w;
    for (int xx = x0; xx < x1; xx++) row[xx] = c;
  }
}

void Screen::drawGlyphRect(int x0, int y0, int x1, int y1, uint16_t ch, uint16_t fg, uint16_t bg) {
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > _w) x1 = _w;
  if (y1 > _h) y1 = _h;
  int w = x1 - x0, h = y1 - y0;
  if (w <= 0 || h <= 0) return;
  const uint8_t *g = glyphFor(ch);
  for (int py = 0; py < h; py++) {
    int ly = py * 8 / h;
    uint8_t lrow[6];
    for (int c = 0; c < 5; c++) lrow[c] = (g[c] >> ly) & 1u;
    lrow[5] = 0;
    uint16_t *row = _fb + (y0 + py) * _w;
    for (int px = 0; px < w; px++) {
      int lx = px * 6 / w;
      row[x0 + px] = lrow[lx] ? fg : bg;
    }
  }
}

void Screen::putCell(int col, int row, uint16_t ch, uint16_t fg, uint16_t bg) {
  if (col < 0 || row < 0 || col >= _cols || row >= _rows) return;
  if (_mode == DM_TEXT) {
    TextCell &c = _cells[row * _cols + col];
    c.ch = ch;
    c.fg = fg;
    c.bg = bg;
  } else {
    int cw = gfxCellW(), chh = gfxCellH();
    drawGlyphRect(col * cw, row * chh, (col + 1) * cw, (row + 1) * chh, ch, fg, bg);
  }
}

void Screen::clearCell(int col, int row, uint16_t bg) {
  putCell(col, row, 0, 0xFFFF, bg);
}

void Screen::renderText() { renderCellsFrom(_cells); }

void Screen::renderCellsFrom(const TextCell *cells) {
  if (!cells) return;
  clearFb(0);
  for (int r = 0; r < _rows; r++) {
    int y0 = r * (int)_h / _rows;
    int y1 = (r + 1) * (int)_h / _rows;
    for (int c = 0; c < _cols; c++) {
      const TextCell &cell = cells[r * _cols + c];
      if (cell.ch == 0 && cell.bg == 0) continue;
      if (cell.ch == 0 && cell.bg == 0 && cell.fg == 0) continue;
      int x0 = c * (int)_w / _cols;
      int x1 = (c + 1) * (int)_w / _cols;
      drawGlyphRect(x0, y0, x1, y1, cell.ch, cell.fg, cell.bg);
    }
  }
}

void Screen::scrollUpCells(int lines) {
  if (lines <= 0) return;
  if (lines >= _rows) {
    clearCells(0);
    return;
  }
  int keep = _rows - lines;
  memmove(_cells, _cells + lines * _cols, sizeof(TextCell) * keep * _cols);
  for (int i = 0; i < lines * _cols; i++) {
    TextCell &c = _cells[(_rows - lines) * _cols + i];
    c.ch = 0;
    c.fg = 0xFFFF;
    c.bg = 0;
  }
}

void Screen::scrollUpPixels(int dy) {
  if (dy <= 0) return;
  if (dy >= _h) {
    clearFb(0);
    return;
  }
  memmove(_fb, _fb + dy * _w, sizeof(uint16_t) * _w * (_h - dy));
  memset(_fb + (_h - dy) * _w, 0, sizeof(uint16_t) * _w * dy);
}

void Screen::flushLocked() {
  screen_lock();
  M5Cardputer.Display.pushImage(0, 0, (int32_t)_w, (int32_t)_h, (const uint16_t *)_fb);
  screen_unlock();
}

void Screen::flush() {
  if (_frozen) return;
  flushLocked();
}

void Screen::pushNow() { flushLocked(); }

void Screen::commit() {
  if (_mode == DM_TEXT) renderText();
  flush();
}

void Screen::popup(const char *msg, uint32_t ms) {
  Serial.print("[POPUP] ");
  Serial.println(msg);
  const int bandH = 26;
  int y0 = _h - bandH;
  if (y0 < 0) y0 = 0;
  static uint16_t save[PANEL_W * 32];
  int cols = _cols;
  screen_lock();
  // 保存底部带区
  for (int yy = y0; yy < (int)_h; yy++) {
    memcpy(save + (yy - y0) * _w, _fb + yy * _w, _w * 2);
  }
  fillRect(0, y0, _w, bandH, rgb565(180, 0, 0));
  // 画两行提示文字（每行最多 28 字符）
  char line[32];
  int len = strlen(msg);
  int total = (len + cols - 1) / cols;
  if (total > 2) total = 2;
  for (int li = 0; li < total; li++) {
    int n = len - li * cols;
    if (n > cols) n = cols;
    if (n < 0) n = 0;
    memcpy(line, msg + li * cols, n);
    line[n] = 0;
    int gy = y0 + 2 + li * 11;
    int cellh = 10, cellw = _w / (cols > 0 ? cols : 30);
    for (int i = 0; i < n; i++) {
      drawGlyphRect(i * cellw, gy, (i + 1) * cellw, gy + cellh, (uint8_t)line[i], 0xFFFF,
                    rgb565(180, 0, 0));
    }
  }
  if (!_frozen) flushLocked();
  screen_unlock();
  delay(ms);
  screen_lock();
  for (int yy = y0; yy < (int)_h; yy++) {
    memcpy(_fb + yy * _w, save + (yy - y0) * _w, _w * 2);
  }
  if (!_frozen) flushLocked();
  screen_unlock();
}
