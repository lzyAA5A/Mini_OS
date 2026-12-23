// Mini_OS MiniC++ ctime 头文件（B:\LIB\CTIME.H）
// 用法：#include <ctime>       （C 风格：#include <time.h>）
//
// 编译器内建（无需头文件）：
//   millis()    开机以来的毫秒数（int；esp_timer 64 位微秒 / 1000）
//   delay(ms)   暂停 ms 毫秒并让出 CPU（ms <= 0 不等待）
//
// 本文件提供：
//   seconds()           开机以来的秒数（double）
//   sleep_ms(ms)        同 delay(ms)，返回 0
//   seconds_since(t0)   从 millis() 基准 t0 到现在的秒数（double）
//   uptime_s()          开机秒数（int）
//   uptime_str()        "H:MM:SS" 字符串（同 CLOCK 命令的时间格式）
//   ms_to_s(ms)         ms 转秒（double）
//   since_ms(t0)        距 t0 的毫秒数（int）

double seconds() {
  return millis() / 1000.0;
}

int uptime_s() {
  int m = millis();
  return (m - m % 1000) / 1000;  // 整除写法：MiniC++ 的 int/int 只有除得尽才返回 int
}

int uptime_ms() { return millis(); }

string uptime_str() {
  int s = uptime_s();
  int ss = s % 60;
  int t = (s - ss) / 60;
  int m = t % 60;
  int h = (t - m) / 60;
  return sprintf("%d:%02d:%02d", h, m, ss);
}

double ms_to_s(int ms) { return ms / 1000.0; }

int since_ms(int t0) { return millis() - t0; }

int sleep_ms(int ms) {
  delay(ms);
  return 0;
}

double seconds_since(int t0) {
  return (millis() - t0) / 1000.0;
}
