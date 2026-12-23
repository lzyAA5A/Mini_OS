#include "term.h"
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <stdio.h>
#include <string.h>
#include "screen.h"

static int s_col = 0;
static int s_row = 0;
static uint16_t s_fg = COL_WHITE;
static uint16_t s_bg = COL_BLACK;
static TermSinkFn s_sink = nullptr;
static void *s_sinkCtx = nullptr;
static SemaphoreHandle_t s_term_mtx = nullptr;

static void termMtxInit() {
  if (!s_term_mtx) s_term_mtx = xSemaphoreCreateRecursiveMutex();
}

void term_lock() {
  termMtxInit();
  if (s_term_mtx) xSemaphoreTakeRecursive(s_term_mtx, portMAX_DELAY);
}

void term_unlock() {
  if (s_term_mtx) xSemaphoreGiveRecursive(s_term_mtx);
}

void term_set_sink(TermSinkFn fn, void *ctx) {
  s_sink = fn;
  s_sinkCtx = ctx;
}

void term_begin() {
  termMtxInit();
  s_col = 0;
  s_row = 0;
  s_fg = COL_WHITE;
  s_bg = COL_BLACK;
}

void term_clear() {
  term_lock();
  g_screen.clearCells(s_bg);
  if (g_screen.mode() == DM_GRAPH) g_screen.clearFb(s_bg);
  s_col = 0;
  s_row = 0;
  g_screen.commit();
  term_unlock();
}

void term_setColor(uint16_t fg, uint16_t bg) {
  term_lock();
  s_fg = fg;
  s_bg = bg;
  term_unlock();
}

void term_goto(int col, int row) {
  term_lock();
  int c = g_screen.cols(), r = g_screen.rows();
  if (col < 0) col = 0;
  if (row < 0) row = 0;
  if (col >= c) col = c - 1;
  if (row >= r) row = r - 1;
  s_col = col;
  s_row = row;
  term_unlock();
}

int term_col() { return s_col; }
int term_row() { return s_row; }
int term_cols() { return g_screen.cols(); }
int term_rows() { return g_screen.rows(); }

void term_scroll(int lines) {
  term_lock();
  if (lines <= 0) lines = 1;
  if (g_screen.mode() == DM_TEXT) {
    g_screen.scrollUpCells(lines);
  } else {
    g_screen.scrollUpPixels(lines * g_screen.gfxCellH());
  }
  term_unlock();
}

static void putGraphChar(int col, int row, uint16_t ch) {
  int cw = g_screen.gfxCellW(), chh = g_screen.gfxCellH();
  g_screen.drawGlyphRect(col * cw, row * chh, (col + 1) * cw, (row + 1) * chh, ch, s_fg, s_bg);
}

static void term_putc_locked(char c) {
  Serial.write(c);
  if (s_sink) {
    s_sink(s_sinkCtx, &c, 1);
    return;
  }
  if (c == '\r') {
    s_col = 0;
    return;
  }
  if (c == '\n') {
    s_col = 0;
    s_row++;
  } else if (c == '\b') {
    if (s_col > 0) {
      s_col--;
      if (g_screen.mode() == DM_TEXT) {
        g_screen.putCell(s_col, s_row, 0, s_fg, s_bg);
      } else {
        putGraphChar(s_col, s_row, ' ');
      }
    }
    return;
  } else if (c == '\t') {
    int next = (s_col + 4) & ~3;
    while (s_col < next && s_col < g_screen.cols()) {
      g_screen.putCell(s_col, s_row, ' ', s_fg, s_bg);
      s_col++;
    }
    return;
  } else {
    if (g_screen.mode() == DM_TEXT) {
      g_screen.putCell(s_col, s_row, (uint8_t)c, s_fg, s_bg);
    } else {
      putGraphChar(s_col, s_row, (uint8_t)c);
    }
    s_col++;
  }
  if (s_col >= g_screen.cols()) {
    s_col = 0;
    s_row++;
  }
  while (s_row >= g_screen.rows()) {
    term_scroll(1);
    s_row = g_screen.rows() - 1;
    s_col = 0;
  }
}

void term_putc(char c) {
  term_lock();
  term_putc_locked(c);
  term_unlock();
}

void term_puts(const char *s) {
  term_lock();
  while (s && *s) term_putc_locked(*s++);
  term_flush();
  term_unlock();
}

void term_printf(const char *fmt, ...) {
  char buf[256];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  term_puts(buf);
}

void term_flush() {
  term_lock();
  g_screen.commit();
  term_unlock();
}
