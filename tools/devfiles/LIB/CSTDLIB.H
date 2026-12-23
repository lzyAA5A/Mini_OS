// Mini_OS MiniC++ cstdlib 头文件（B:\LIB\CSTDLIB.H）
// 用法：#include <cstdlib>      （C 风格：#include <stdlib.h>）
//
// 编译器内建（无需头文件）：
//   rand()          伪随机数 0..32767（LCG：state = state*1103515245 + 12345，
//                   取 (state>>16) & 0x7FFF；默认种子 1）
//   srand(seed)     设置随机种子（同种子 ⇒ 同序列）
//   exit(code)      立即结束程序（退出码 code）
//   abs(x)          见 <cmath>（int/double 都可用）
//
// 本文件提供：
//   atoi(s)            字符串 → 整数（跳过前导空白，可选 + / -，遇非数字停）
//   atof(s)            字符串 → double（支持小数点与 e 指数）
//   rand_range(lo, hi) 闭区间随机整数 [lo, hi]（lo > hi 自动交换）
//   rand_int(n)        0 .. n-1（n <= 1 返回 0）
//   randf()            0.0 .. 1.0 的 double 随机数
//   rand_uniform(a,b)  [a, b] 均匀随机 double
//   parse_hex(s)       十六进制字符串 → int（允许 0x 前缀与负号）
//   div_floor/mod_floor 向下取整的除/余（与数学定义一致，处理负数）

int atoi(string s) {
  int i = 0;
  int n = slen(s);
  int neg = 0;
  int v = 0;
  while (i < n && (schar(s, i) == 32 || (schar(s, i) >= 9 && schar(s, i) <= 13))) i = i + 1;
  if (i < n && (schar(s, i) == 45 || schar(s, i) == 43)) {
    if (schar(s, i) == 45) neg = 1;
    i = i + 1;
  }
  while (i < n) {
    int c = schar(s, i);
    if (c < 48 || c > 57) break;
    v = v * 10 + (c - 48);
    i = i + 1;
  }
  if (neg != 0) return -v;
  return v;
}

double atof(string s) {
  int i = 0;
  int n = slen(s);
  double sign = 1.0;
  double v = 0.0;
  double frac = 0.1;
  int seen = 0;
  while (i < n && (schar(s, i) == 32 || (schar(s, i) >= 9 && schar(s, i) <= 13))) i = i + 1;
  if (i < n && (schar(s, i) == 45 || schar(s, i) == 43)) {
    if (schar(s, i) == 45) sign = -1.0;
    i = i + 1;
  }
  while (i < n) {
    int c = schar(s, i);
    if (c < 48 || c > 57) break;
    v = v * 10.0 + (c - 48);
    seen = 1;
    i = i + 1;
  }
  if (i < n && schar(s, i) == 46) {
    i = i + 1;
    while (i < n) {
      int c = schar(s, i);
      if (c < 48 || c > 57) break;
      v = v + (c - 48) * frac;
      frac = frac * 0.1;
      seen = 1;
      i = i + 1;
    }
  }
  if (i < n && (schar(s, i) == 101 || schar(s, i) == 69)) {
    int j = i + 1;
    double esign = 1.0;
    int e = 0;
    if (j < n && (schar(s, j) == 45 || schar(s, j) == 43)) {
      if (schar(s, j) == 45) esign = -1.0;
      j = j + 1;
    }
    while (j < n) {
      int c = schar(s, j);
      if (c < 48 || c > 57) break;
      e = e * 10 + (c - 48);
      j = j + 1;
    }
    if (e > 0) v = v * pow(10.0, esign * e);
  }
  if (seen == 0) return 0.0;
  return sign * v;
}

int rand_range(int lo, int hi) {
  if (lo > hi) {
    int t = lo;
    lo = hi;
    hi = t;
  }
  int span = hi - lo + 1;
  if (span <= 1) return lo;
  return lo + rand() % span;
}

int rand_int(int n) {
  if (n <= 1) return 0;
  return rand() % n;
}

double randf() { return rand() / 32767.0; }

double rand_uniform(double lo, double hi) { return lo + (hi - lo) * randf(); }

int hex_digit(int c) {
  if (c >= 48 && c <= 57) return c - 48;
  if (c >= 65 && c <= 70) return c - 55;
  if (c >= 97 && c <= 102) return c - 87;
  return -1;
}

int parse_hex(string s) {
  int i = 0;
  int n = slen(s);
  int neg = 0;
  while (i < n && (schar(s, i) == 32 || (schar(s, i) >= 9 && schar(s, i) <= 13))) i = i + 1;
  if (i < n && (schar(s, i) == 45 || schar(s, i) == 43)) {
    if (schar(s, i) == 45) neg = 1;
    i = i + 1;
  }
  if (i + 1 < n) {
    if (schar(s, i) == 48 && (schar(s, i + 1) == 120 || schar(s, i + 1) == 88)) i = i + 2;
  }
  int v = 0;
  while (i < n) {
    int d = hex_digit(schar(s, i));
    if (d < 0) break;
    v = v * 16 + d;
    i = i + 1;
  }
  if (neg != 0) return -v;
  return v;
}

int div_floor(int a, int b) {
  if (b == 0) return 0;
  int r = a % b;
  int q = (a - r) / b;  // 整除 → 截断商
  if (r != 0) {
    if ((a < 0 && b > 0) || (a > 0 && b < 0)) q = q - 1;
  }
  return q;
}

int mod_floor(int a, int b) {
  if (b == 0) return 0;
  int r = a % b;
  if (r != 0) {
    if ((a < 0 && b > 0) || (a > 0 && b < 0)) r = r + b;
  }
  return r;
}
