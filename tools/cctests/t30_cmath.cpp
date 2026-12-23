// t30_cmath: OP_MATH1 (sqrt..log10) and OP_MATH2 (pow/fmod/atan2) via <cmath>
#include <cmath>

int main() {
  printf("%.4f\n", sqrt(2.0));
  printf("%.4f\n", fabs(-3.5));
  printf("%d\n", floor(2.7));
  printf("%d\n", ceil(2.1));
  printf("%d\n", ceil(-2.1));
  printf("%d\n", round(2.5));
  printf("%d\n", round(-2.5));
  printf("%d\n", trunc(-2.7));
  printf("%.4f\n", sin(1.0));
  printf("%.4f\n", cos(0.0));
  printf("%.4f\n", tan(0.7853981633974483));
  printf("%.4f\n", asin(1.0));
  printf("%.4f\n", acos(0.5));
  printf("%.4f\n", atan(1.0));
  printf("%.4f\n", exp(1.0));
  printf("%.4f\n", log(2.718281828459045));
  printf("%.4f\n", log10(1000.0));
  printf("%.4f\n", pow(2.0, 10.0));
  printf("%.4f\n", fmod(7.5, 2.0));
  printf("%.4f\n", atan2(1.0, 1.0));
  printf("%.4f\n", atan2(0.0, -1.0));
  printf("%.4f\n", hypot(3.0, 4.0));
  printf("%d\n", abs(-7));
  printf("%.4f\n", deg2rad(180.0));
  printf("%.4f\n", rad2deg(3.141592653589793));
  printf("%d\n", 1000 * sqrt(2.0));
  printf("%d\n", round(1000.0 * sqrt(2.0)));
  return 0;
}

// EXPECT
// 1.4142
// 3.5000
// 2
// 3
// -2
// 3
// -3
// -2
// 0.8415
// 1.0000
// 1.0000
// 1.5708
// 1.0472
// 0.7854
// 2.7183
// 1.0000
// 3.0000
// 1024.0000
// 1.5000
// 0.7854
// 3.1416
// 5.0000
// 7
// 3.1416
// 180.0000
// 1414
// 1414
// ENDEXPECT
