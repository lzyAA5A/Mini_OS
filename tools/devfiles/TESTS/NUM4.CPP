# minver:1.0 mem:1024KB
// <cstdlib> ??????
#include <cstdlib>

int main() {
  printf("hex %d %d %d\n", parse_hex("0x1F"), parse_hex("ff"), parse_hex("-10"));
  printf("div %d %d %d %d\n", div_floor(-7, 2), mod_floor(-7, 2), div_floor(7, 2), mod_floor(7, 2));
  srand(7);
  double r = randf();
  double u = rand_uniform(10.0, 20.0);
  printf("rand %d %d\n", r >= 0.0 && r <= 1.0, u >= 10.0 && u <= 20.0);
  printf("atoi %d atof %.2f\n", atoi("42"), atof("3.5"));
  return 0;
}
