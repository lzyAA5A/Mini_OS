// t34_math_stdlib: <minilib.h> pulls in cmath+algorithm (include-once) plus its own tools
#include <cmath>
#include <algorithm>
#include <minilib.h>

int main() {
  printf("%d %d %d %d\n", abs(-12), min(5, 2), max(5, 2), clamp(20, 0, 10));
  printf("%d %d %d\n", gcd(48, 18), pow_i(2, 10), isqrt(50));
  printf("%d %d %d %d\n", sum_to(10), is_prime(97), is_prime(100), cmp_int(3, 9));
  printf("%.4f %.4f\n", sqrt(16.0), hypot(6.0, 8.0));
  int a[4] = {3, 1, 4, 2};
  sort(a, 4);
  printf("%d%d%d%d %d\n", a[0], a[1], a[2], a[3], find(a, 4, 4));
  string s[2];
  s[0] = "b";
  s[1] = "a";
  sort(s, 2);
  printf("[%s][%s]\n", s[0], s[1]);
  return 0;
}

// EXPECT
// 12 2 5 10
// 6 1024 7
// 55 1 0 -1
// 4.0000 10.0000
// 1234 3
// [a][b]
// ENDEXPECT
