// EXPECT
// rand1 16838 5758
// repro 16838 5758
// s42 19081 17033 15269
// atoi -123 456 0 7
// atof 3.5000 -22.5000 12.7500 0.0000
// rr 2 33
// ENDEXPECT
#include <cstdlib>
#include <cstdio>
int main() {
  srand(1);
  int a = rand();
  int b = rand();
  printf("rand1 %d %d\n", a, b);
  srand(1);
  printf("repro %d %d\n", rand(), rand());
  srand(42);
  printf("s42 %d %d %d\n", rand(), rand(), rand());
  printf("atoi %d %d %d %d\n", atoi("  -123x"), atoi("456"), atoi("x"), atoi("+7"));
  printf("atof %.4f %.4f %.4f %.4f\n", atof("3.5"), atof("-2.25e1"), atof("  12.75xyz"),
         atof("nope"));
  srand(42);
  printf("rr %d %d\n", rand_range(1, 6), rand_int(100));
  return 0;
}
