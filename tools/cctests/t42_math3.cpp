// EXPECT
// log2 3.0000 cbrt 3.0000 cbrt- -2.0000
// sinh 1.1752 cosh 1.5431 tanh 0.7616
// fmin 1.5000 fmax 2.5000 clampf 4.0000 1.0000
// min3 2 max3 9
// hypot 5.0000
// ENDEXPECT
#include <cmath>
#include <algorithm>
#include <cstdio>
int main() {
  printf("log2 %.4f cbrt %.4f cbrt- %.4f\n", log2(8.0), cbrt(27.0), cbrt(-8.0));
  printf("sinh %.4f cosh %.4f tanh %.4f\n", sinh(1.0), cosh(1.0), tanh(1.0));
  printf("fmin %.4f fmax %.4f clampf %.4f %.4f\n", fmin(1.5, 2.5), fmax(1.5, 2.5),
         clampf(9.0, 1.0, 4.0), clampf(0.5, 1.0, 4.0));
  printf("min3 %d max3 %d\n", min3(5, 2, 7), max3(5, 2, 9));
  printf("hypot %.4f\n", hypot(3.0, 4.0));
  return 0;
}
