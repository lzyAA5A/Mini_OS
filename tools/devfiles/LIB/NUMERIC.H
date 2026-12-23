// Mini_OS MiniC++ numeric 头文件（B:\LIB\NUMERIC.H）
// 用法：#include <numeric>     （也可以直接写 #include <numeric.H>）
//
// 纯整数/标量工具（不依赖数组，MiniC++ 没有容器类）：
//   lcm(a, b)              最小公倍数（a 或 b 为 0 返回 0）
//   absdiff(a, b)          |a - b|
//   is_even(x) is_odd(x)
//   between(x, lo, hi)     lo <= x <= hi
//   mid3(a, b, c)          三个 int 的中位数
//   ipow(base, exp)        int 幂（注意溢出）
//   digit_sum(n)           各位数字之和
//   digit_count(n)         十进制位数
//   reverse_int(n)         反转十进制（123 -> 321）
//   is_palindrome_int(n)   回文数
//   tri(n)                 1 + 2 + ... + n
//   fib(n)                 斐波那契第 n 项（迭代，n >= 0）

int lcm(int a, int b) {
  if (a < 0) a = -a;
  if (b < 0) b = -b;
  if (a == 0 || b == 0) return 0;
  int x = a;
  int y = b;
  while (y != 0) {
    int t = x % y;
    x = y;
    y = t;
  }
  return a / x * b;
}

int absdiff(int a, int b) {
  int d = a - b;
  if (d < 0) d = -d;
  return d;
}

bool is_even(int x) { return x % 2 == 0; }
bool is_odd(int x) { return x % 2 != 0; }

bool between(int x, int lo, int hi) { return x >= lo && x <= hi; }

int mid3(int a, int b, int c) {
  if (a > b) {
    int t = a;
    a = b;
    b = t;
  }
  if (b > c) {
    int t2 = b;
    b = c;
    c = t2;
  }
  if (a > b) {
    int t3 = a;
    a = b;
    b = t3;
  }
  return b;
}

int ipow(int base, int exp) {
  int r = 1;
  int i = 0;
  while (i < exp) {
    r = r * base;
    i = i + 1;
  }
  return r;
}

int digit_sum(int n) {
  if (n < 0) n = -n;
  int s = 0;
  while (n > 0) {
    int d = n % 10;
    s = s + d;
    n = (n - d) / 10;  // 减法后整除 → MiniC++ 的 int/int 才是 int
  }
  return s;
}

int digit_count(int n) {
  if (n < 0) n = -n;
  if (n == 0) return 1;
  int c = 0;
  while (n > 0) {
    c = c + 1;
    n = (n - n % 10) / 10;
  }
  return c;
}

int reverse_int(int n) {
  int neg = 0;
  if (n < 0) {
    neg = 1;
    n = -n;
  }
  int r = 0;
  while (n > 0) {
    int d = n % 10;
    r = r * 10 + d;
    n = (n - d) / 10;
  }
  if (neg != 0) return -r;
  return r;
}

bool is_palindrome_int(int n) { return n == reverse_int(n); }

int tri(int n) { return n * (n + 1) / 2; }

int fib(int n) {
  if (n <= 0) return 0;
  int a = 0;
  int b = 1;
  int i = 1;
  while (i < n) {
    int t = a + b;
    a = b;
    b = t;
    i = i + 1;
  }
  return b;
}
