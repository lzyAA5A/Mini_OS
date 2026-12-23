// Mini_OS MiniC++ cfloat 头文件（B:\LIB\CFLOAT.H）
// 用法：#include <cfloat>      （C 风格：#include <float.h>）
//
// MiniC++ 没有 #define，浮点字面量也不支持 e 指数写法（不能写 1e308），
// 所以这里的极限值用函数返回（内部用 10 的幂循环算出来）：
//   flt_max()  flt_min()  flt_eps()  flt_dig()
//   dbl_max()  dbl_min()  dbl_eps()  dbl_dig()
// 工具函数：
//   is_nan(x)  is_inf(x)  is_finite(x)
//   nearly_equal(a, b, eps)    |a-b| <= eps
//   lerp(a, b, t)              a + (b-a)*t
//   sign_of(x)                 -1 / 0 / 1

double cfloat_pow10(int n) {
  double x = 1.0;
  while (n >= 7) {
    x = x * 10000000.0;
    n = n - 7;
  }
  while (n > 0) {
    x = x * 10.0;
    n = n - 1;
  }
  return x;
}

double flt_max() { return 3.4 * cfloat_pow10(38); }
double flt_min() { return 1.175494351 / cfloat_pow10(38); }
double flt_eps() { return 1.192092896 / cfloat_pow10(7); }
int flt_dig() { return 6; }
double dbl_max() { return 1.79 * cfloat_pow10(308); }
double dbl_min() { return 2.2250738585072014 / cfloat_pow10(308); }
double dbl_eps() { return 2.2204460492503131 / cfloat_pow10(16); }
int dbl_dig() { return 15; }

double cfloat_inf() { return cfloat_pow10(308) * 10.0; }

bool is_nan(double x) { return x != x; }

bool is_inf(double x) {
  double i = cfloat_inf();
  if (x >= i) return true;
  if (x <= -i) return true;
  return false;
}

bool is_finite(double x) {
  if (is_nan(x)) return false;
  if (is_inf(x)) return false;
  return true;
}

bool nearly_equal(double a, double b, double eps) {
  double d = a - b;
  if (d < 0.0) d = -d;
  return d <= eps;
}

double lerp(double a, double b, double t) { return a + (b - a) * t; }

double sign_of(double x) {
  if (x > 0.0) return 1.0;
  if (x < 0.0) return -1.0;
  return 0.0;
}
