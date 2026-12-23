// Mini_OS MiniC++ cmath 头文件（B:\LIB\CMATH.H）
// 用法：#include <cmath>       （C 风格：#include <math.h>）
//
// 编译器内建数学函数（参数与结果均为 double 语义，整数会自动提升）：
//   一元：sqrt(x)  fabs(x)  floor(x)  ceil(x)  round(x)  trunc(x)
//         sin(x)   cos(x)   tan(x)
//         asin(x)  acos(x)  atan(x)
//         exp(x)   log(x)   log10(x)  log2(x)  cbrt(x)
//         sinh(x)  cosh(x)  tanh(x)
//   二元：pow(x, y)   fmod(x, y)   atan2(y, x)
//
// 本文件补充：
//   abs(x)          绝对值（int 或 double 都可用）
//   hypot(a, b)     sqrt(a*a + b*b)
//   deg2rad(d) / rad2deg(r)   角度弧度互转
//   fmin(a, b) / fmax(a, b)   两个 double 的较小/较大者
//   clampf(x, lo, hi)         夹在 [lo, hi]（double）

int abs(int x) {
  if (x < 0) return -x;
  return x;
}

double hypot(double a, double b) {
  return sqrt(a * a + b * b);
}

double deg2rad(double d) {
  return d * 3.14159265358979323846 / 180.0;
}

double rad2deg(double r) {
  return r * 180.0 / 3.14159265358979323846;
}

double fmin(double a, double b) {
  if (a < b) return a;
  return b;
}

double fmax(double a, double b) {
  if (a > b) return a;
  return b;
}

double clampf(double x, double lo, double hi) {
  if (x < lo) return lo;
  if (x > hi) return hi;
  return x;
}
