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

double seconds() {
  return millis() / 1000.0;
}

int sleep_ms(int ms) {
  delay(ms);
  return 0;
}

double seconds_since(int t0) {
  return (millis() - t0) / 1000.0;
}
