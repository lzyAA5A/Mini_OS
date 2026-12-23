// minver:1.0 mem:256KB
#include <iostream>
#include <cstdio>
#include <cmath>

int main() {
  printf("sqrt %.4f\n", sqrt(2.0));
  printf("pow %.1f\n", pow(2, 10));
  printf("fabs %.1f\n", fabs(-3.5));
  printf("floor %.1f ceil %.1f\n", floor(2.7), ceil(2.1));
  printf("round %.1f trunc %.1f\n", round(2.5), trunc(2.9));
  printf("fmod %.2f\n", fmod(10.5, 3.0));
  printf("atan2 %.4f\n", atan2(1.0, 1.0));
  printf("exp %.4f log %.4f log10 %.4f\n", exp(1.0), log(exp(2.0)), log10(1000.0));
  printf("sin %.4f cos %.4f tan %.4f\n", sin(0.0), cos(0.0), tan(0.0));
  printf("abs %d %.1f hypot %.2f\n", abs(-7), abs(-2.5), hypot(3, 4));
  printf("int %.0f\n", sqrt(16));
  return 0;
}
