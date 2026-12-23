#pragma once
#include <stdint.h>

enum KeyCode : uint8_t {
  KC_NONE = 0,
  KC_CHAR,
  KC_ENTER,
  KC_BS,
  KC_DEL,
  KC_TAB,
  KC_ESC,
  KC_UP,
  KC_DOWN,
  KC_LEFT,
  KC_RIGHT,
  KC_F1,
  KC_F2,
  KC_F3,
  KC_F4,
  KC_F5,
  KC_F6,
  KC_F7,
  KC_F8,
  KC_F9,
  KC_F10,
  KC_F11,
  KC_F12
};

enum KeyMod : uint8_t {
  KM_CTRL = 1,
  KM_FN = 2,
  KM_SHIFT = 4,
  KM_OPT = 8,
  KM_ALT = 16
};

struct KeyEvent {
  uint8_t code;
  char ch;
  uint8_t mods;
};

// 启动键盘扫描任务（需先完成 M5Cardputer.begin 与 screen.begin）
void kbd_begin();
// 取一个按键事件；timeout_ms=0 为非阻塞
bool kbd_get(KeyEvent *ev, uint32_t timeout_ms);
bool kbd_any();
// 轮询：该键当前是否按住（编码同 getkey：ASCII 32..126 / 13 / 8 / 9 / 27 / 301..304）
bool kbd_down(int code);

// 串口原始字节上传通道：为 true 时键盘任务暂停消费 Serial 字节（给 shell RECV 用）
extern volatile bool g_kbd_serial_pause;
