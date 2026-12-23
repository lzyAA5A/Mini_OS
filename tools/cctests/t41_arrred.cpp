// EXPECT
// sum 15 min 1 max 5
// count 3=1 count 9=0
// sum0 0 count0 0
// dsum 4.5 dmin 0.5 dmax 2.5
// smin apple smax pear cnt 1
// gsum 24 gmin 7 gmax 9
// ENDEXPECT
#include <cstdio>
int ga[3] = {7, 8, 9};
int main() {
  int a[5] = {4, 1, 3, 5, 2};
  printf("sum %d min %d max %d\n", arrsum(a, 5), arrmin(a, 5), arrmax(a, 5));
  printf("count 3=%d count 9=%d\n", arrcount(a, 5, 3), arrcount(a, 5, 9));
  printf("sum0 %d count0 %d\n", arrsum(a, 0), arrcount(a, 0, 3));
  double d[3] = {1.5, 2.5, 0.5};
  printf("dsum %.1f dmin %.1f dmax %.1f\n", arrsum(d, 3), arrmin(d, 3), arrmax(d, 3));
  string s[3] = {"pear", "apple", "orange"};
  printf("smin %s smax %s cnt %d\n", arrmin(s, 3), arrmax(s, 3), arrcount(s, 3, "apple"));
  printf("gsum %d gmin %d gmax %d\n", arrsum(ga, 3), arrmin(ga, 3), arrmax(ga, 3));
  return 0;
}
