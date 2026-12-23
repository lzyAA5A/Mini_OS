# minver:1.0 mem:1024KB
// <cfloat> ??????
#include <cfloat>

int main() {
  printf("dig %d %d\n", flt_dig(), dbl_dig());
  printf("nearly %d %d\n", nearly_equal(0.1 + 0.2, 0.3, 0.000001), nearly_equal(1.0, 2.0, 0.5));
  printf("lerp %.2f\n", lerp(10.0, 20.0, 0.25));
  printf("sign %.1f %.1f\n", sign_of(-3.0), sign_of(2.5));
  printf("finite %d %d\n", is_finite(dbl_max()), is_nan(1.0));
  printf("inf %d %d\n", is_inf(dbl_max() * 10.0), is_inf(1.0));
  printf("big %d %d %d\n", dbl_max() > 1.0, flt_max() > 1.0, dbl_min() > 0.0);
  printf("eps %d\n", dbl_eps() > 0.0 && dbl_eps() < 1.0);
  return 0;
}
