// STD_LIB2.CPP —— <cstdlib> <ctime> <climits> <algorithm> <cmath> <cassert> 新标准库验证
#include <cstdlib>
#include <ctime>
#include <climits>
#include <algorithm>
#include <cmath>
#include <cassert>
int ga[4] = {7, 8, 9, 10};
int main() {
  srand(1);
  printf("rand %d %d\n", rand(), rand());
  srand(1);
  printf("repro %d %d\n", rand(), rand());
  printf("atoi %d %d atof %.2f %.2f\n", atoi("  -123x"), atoi("+7"), atof("3.5"), atof("1.25e2"));
  srand(42);
  printf("rr %d %d\n", rand_range(1, 6), rand_int(100));
  int t0 = millis();
  delay(100);
  printf("time ok %d %d\n", millis() - t0 >= 100, seconds_since(t0) >= 0.1);
  printf("ticks %d\n", sleep_ms(5));
  printf("limits %d %d %d %d\n", INT_MAX, INT_MIN, CHAR_BIT, LONG_MAX > INT_MAX);
  int a[5] = {4, 1, 3, 5, 2};
  printf("arr sum %d min %d max %d cnt3 %d cnt9 %d\n", arrsum(a, 5), arrmin(a, 5), arrmax(a, 5),
         arrcount(a, 5, 3), arrcount(a, 5, 9));
  printf("garr sum %d min %d max %d\n", arrsum(ga, 4), arrmin(ga, 4), arrmax(ga, 4));
  double d[3] = {1.5, 2.5, 0.5};
  printf("darr sum %.1f min %.1f max %.1f\n", arrsum(d, 3), arrmin(d, 3), arrmax(d, 3));
  printf("math %.4f %.4f %.4f %.4f %.4f\n", sinh(1.0), cosh(1.0), tanh(1.0), log2(8.0),
         cbrt(-8.0));
  printf("math2 %.2f %.2f %.2f %d %d %d\n", fmin(1.5, 2.5), fmax(1.5, 2.5), clampf(9.0, 1.0, 4.0),
         min3(5, 2, 7), max3(5, 2, 9), hypot(3.0, 4.0) > 4.9);
  assert(1);
  assert(arrsum(a, 5) == 15);
  printf("assert ok\n");
  return 0;
}
