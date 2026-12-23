#include "kbd.h"
#include <Arduino.h>
#include <M5Cardputer.h>
#include "screen.h"
#include "pages.h"

static QueueHandle_t s_queue = nullptr;
volatile bool g_kbd_serial_pause = false;

static void pushKey(uint8_t code, char ch, uint8_t mods) {
  if (!s_queue) return;
  KeyEvent e;
  e.code = code;
  e.ch = ch;
  e.mods = mods;
  xQueueSend(s_queue, &e, 0);
}

static void kbdTask(void *arg) {
  (void)arg;
  bool lastCr = false;
  for (;;) {
    screen_lock();
    M5Cardputer.update();
    bool have = false;
    Keyboard_Class::KeysState ks;
    if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
      ks = M5Cardputer.Keyboard.keysState();
      have = true;
    }
    screen_unlock();

    if (have) {
      uint8_t mods = 0;
      if (ks.ctrl) mods |= KM_CTRL;
      if (ks.fn) mods |= KM_FN;
      if (ks.shift) mods |= KM_SHIFT;
      if (ks.opt) mods |= KM_OPT;
      if (ks.alt) mods |= KM_ALT;
      // Opt+1..9 / Opt+0 → 终端页面（不走按键队列，前台程序运行时也能切）
      bool optDigit = false;
      for (char c : ks.word) {
        if ((mods & KM_OPT) && c >= '0' && c <= '9') {
          pages_switch(c == '0' ? TERM_PAGES : (int)(c - '0'));
          optDigit = true;
        }
      }
      if (pages_overlay_active()) {
        // 正在看终端页叠加层：除 Opt+数字 外任意键 = 关掉叠加层，并且不投给程序
        if (!optDigit) pages_overlay_close();
      } else {
        if (ks.enter) pushKey(KC_ENTER, 0, mods);
        if (ks.backspace) pushKey(KC_BS, 0, mods);
        if (ks.del) pushKey(KC_DEL, 0, mods);
        if (ks.tab) pushKey(KC_TAB, 0, mods);
        if (ks.esc) pushKey(KC_ESC, 0, mods);
        // 空格键（卡带键盘的大空格）不在 ks.word 里，单独补一个 ' ' 事件，
        // 否则物理键盘打不出空格（shell 命令带空格、游戏开火都收不到）
        if (ks.space) pushKey(KC_CHAR, ' ', mods);
        if (ks.up) pushKey(KC_UP, 0, mods);
        if (ks.down) pushKey(KC_DOWN, 0, mods);
        if (ks.left) pushKey(KC_LEFT, 0, mods);
        if (ks.right) pushKey(KC_RIGHT, 0, mods);
        if (ks.f1) pushKey(KC_F1, 0, mods);
        if (ks.f2) pushKey(KC_F2, 0, mods);
        if (ks.f3) pushKey(KC_F3, 0, mods);
        if (ks.f4) pushKey(KC_F4, 0, mods);
        if (ks.f5) pushKey(KC_F5, 0, mods);
        if (ks.f6) pushKey(KC_F6, 0, mods);
        if (ks.f7) pushKey(KC_F7, 0, mods);
        if (ks.f8) pushKey(KC_F8, 0, mods);
        if (ks.f9) pushKey(KC_F9, 0, mods);
        if (ks.f10) pushKey(KC_F10, 0, mods);
        if (ks.f11) pushKey(KC_F11, 0, mods);
        if (ks.f12) pushKey(KC_F12, 0, mods);
        for (char c : ks.word) {
          unsigned char uc = (unsigned char)c;
          if (uc < 0x20 || uc == 0x7F) continue;
          if ((mods & KM_OPT) && c >= '0' && c <= '9') continue;  // 上面已处理
          pushKey(KC_CHAR, c, mods);
        }
      }
    }

    // 串口输入（用于自动化测试与调试终端）；上传通道打开时暂停消费
    while (!g_kbd_serial_pause && Serial.available()) {
      int ci = Serial.read();
      if (ci < 0) break;
      char c = (char)ci;
      if (c == '\n' && lastCr) {
        lastCr = false;
        continue;
      }
      lastCr = false;
      if (c == '\r' || c == '\n') {
        if (c == '\r') lastCr = true;
        if (pages_overlay_active()) { pages_overlay_close(); continue; }
        pushKey(KC_ENTER, 0, 0);
      } else if (c == 0x08 || c == 0x7F) {
        if (pages_overlay_active()) { pages_overlay_close(); continue; }
        pushKey(KC_BS, 0, 0);
      } else if (c == '\t') {
        if (pages_overlay_active()) { pages_overlay_close(); continue; }
        pushKey(KC_TAB, 0, 0);
      } else if (c == 0x1B) {
        delay(4);
        bool ov = pages_overlay_active();
        if (Serial.available()) {
          int b = Serial.read();
          if (b >= '1' && b <= '9') {
            // 串口 ESC + 数字 = 终端页面切换（与 Opt+数字 等效，便于自动化测试）
            pages_switch(b - '0');
          } else if (b == '0') {
            pages_switch(TERM_PAGES);
          } else if (b == '[') {
            int guard = 0;
            while (!Serial.available() && guard++ < 20) delay(1);
            if (Serial.available()) {
              int d = Serial.read();
              if (ov) pages_overlay_close();
              else if (d == 'A') pushKey(KC_UP, 0, 0);
              else if (d == 'B') pushKey(KC_DOWN, 0, 0);
              else if (d == 'C') pushKey(KC_RIGHT, 0, 0);
              else if (d == 'D') pushKey(KC_LEFT, 0, 0);
              else pushKey(KC_ESC, 0, 0);
            } else {
              if (ov) pages_overlay_close();
              else pushKey(KC_ESC, 0, 0);
            }
          } else {
            if (ov) pages_overlay_close();
            else pushKey(KC_ESC, 0, 0);
          }
        } else {
          if (ov) pages_overlay_close();
          else pushKey(KC_ESC, 0, 0);
        }
      } else if (pages_overlay_active()) {
        // 叠加层期间：除 ESC+数字 外的按键只用来关闭叠加层，不进程序队列
        pages_overlay_close();
      } else if (c == 0x03) {
        pushKey(KC_CHAR, 'c', KM_CTRL);
      } else if (c == 0x13) {
        pushKey(KC_CHAR, 's', KM_CTRL);
      } else if (c == 0x11) {
        pushKey(KC_CHAR, 'q', KM_CTRL);
      } else if (c >= 1 && c <= 26) {
        // 其余控制字符按 Ctrl+字母 处理（0x02=Ctrl+B、0x12=Ctrl+R、0x01=Ctrl+A、0x05=Ctrl+E ...）
        pushKey(KC_CHAR, (char)('a' + c - 1), KM_CTRL);
      } else if ((unsigned char)c >= 0x20) {
        pushKey(KC_CHAR, c, 0);
      }
    }

    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

void kbd_begin() {
  if (s_queue) return;
  s_queue = xQueueCreate(512, sizeof(KeyEvent));
  xTaskCreatePinnedToCore(kbdTask, "kbd", 4096, nullptr, 3, nullptr, 0);
}

bool kbd_get(KeyEvent *ev, uint32_t timeout_ms) {
  if (!s_queue) return false;
  TickType_t t = (timeout_ms == 0) ? 0 : pdMS_TO_TICKS(timeout_ms);
  return xQueueReceive(s_queue, ev, t) == pdTRUE;
}

bool kbd_any() {
  if (!s_queue) return false;
  return uxQueueMessagesWaiting(s_queue) > 0;
}

// 当前按住的键（轮询；不消费事件队列）——游戏式连续移动用
bool kbd_down(int code) {
  const auto &ks = M5Cardputer.Keyboard.keysState();
  if (code >= 32 && code <= 126) {
    for (char c : ks.word) {
      if (c == (char)code) return true;
      if (code >= 'a' && code <= 'z' && c == (char)(code - 'a' + 'A')) return true;
      if (code >= 'A' && code <= 'Z' && c == (char)(code - 'A' + 'a')) return true;
    }
    if (code == 32 && ks.space) return true;
    if (code == 13 && ks.enter) return true;
    if (code == 8 && ks.backspace) return true;
    if (code == 9 && ks.tab) return true;
    if (code == 27 && ks.esc) return true;
    return false;
  }
  switch (code) {
    case 301:
      return ks.up;
    case 302:
      return ks.down;
    case 303:
      return ks.left;
    case 304:
      return ks.right;
    default:
      return false;
  }
}
