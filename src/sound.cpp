#include "sound.h"
#include <Arduino.h>
#include <M5Cardputer.h>

// 音量档位 0..10 → M5Unified 0..255（0 档 = 完全静音，不出声也不开功放任务）
static int s_level = 5;

static uint8_t levelToRaw(int v) {
  if (v <= 0) return 0;
  if (v >= 10) return 255;
  return (uint8_t)(v * 25);
}

void sound_begin() {
  M5Cardputer.Speaker.stop();
  M5Cardputer.Speaker.setVolume(levelToRaw(s_level));
}

void sound_set_volume(int v) {
  if (v < 0) v = 0;
  if (v > 10) v = 10;
  s_level = v;
  M5Cardputer.Speaker.setVolume(levelToRaw(v));
  if (v == 0) M5Cardputer.Speaker.stop();
}

int sound_volume() { return s_level; }

void sound_beep(int freq, int ms) {
  if (s_level <= 0) return;  // 0 档：关
  if (freq < 60) freq = 60;
  if (freq > 12000) freq = 12000;
  if (ms <= 0) ms = 40;
  if (ms > 1500) ms = 1500;
  M5Cardputer.Speaker.tone((float)freq, (uint32_t)ms);
}

void sound_stop() { M5Cardputer.Speaker.stop(); }
