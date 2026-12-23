// Mini_OS MiniC++ 标准库（B:\LIB\MINILIB.H）
// 用法：源文件里写 #include <minilib.h>
// 本文件会带入 <cmath>（abs/hypot 等）与 <algorithm>（min/max/clamp 等），
// 再提供下面这些数值工具。MiniC++ 子集支持 int/bool/char/long/double/string/auto、
// 数组、函数、递归、if/while/for、break/continue、cout/cin/endl。
#include <cmath>
#include <algorithm>

int gcd(int a, int b) {
  if (a < 0) a = -a;
  if (b < 0) b = -b;
  while (b != 0) {
    int t = a % b;
    a = b;
    b = t;
  }
  return a;
}

int pow_i(int base, int exp) {
  int r = 1;
  for (int i = 0; i < exp; i++) r = r * base;
  return r;
}

int isqrt(int n) {
  if (n < 0) return -1;
  int r = 0;
  while ((r + 1) * (r + 1) <= n) r++;
  return r;
}

int sum_to(int n) {
  int s = 0;
  for (int i = 1; i <= n; i++) s += i;
  return s;
}

int is_prime(int n) {
  if (n < 2) return 0;
  for (int i = 2; i * i <= n; i++) {
    if (n % i == 0) return 0;
  }
  return 1;
}

int cmp_int(int a, int b) {
  if (a < b) return -1;
  if (a > b) return 1;
  return 0;
}
