// t32_algorithm: min/max/clamp (user functions) + sort/reverse/find (builtins)
#include <algorithm>
#include <cstdio>

int main() {
  printf("%d %d %d\n", min(3, 7), max(3, 7), clamp(15, 0, 10));
  printf("%d %d\n", clamp(-5, 0, 10), clamp(5, 0, 10));
  int a[6] = {4, 1, 3, 6, 5, 2};
  int r = sort(a, 6);
  for (int i = 0; i < 6; i++) printf("%d", a[i]);
  printf(" r=%d\n", r);
  reverse(a, 6);
  for (int i = 0; i < 6; i++) printf("%d", a[i]);
  printf("\n");
  sort(a, 3);
  for (int i = 0; i < 6; i++) printf("%d", a[i]);
  printf("\n");
  printf("find=%d %d\n", find(a, 6, 5), find(a, 6, 99));
  string s[3];
  s[0] = "pear";
  s[1] = "apple";
  s[2] = "fig";
  sort(s, 3);
  for (int i = 0; i < 3; i++) printf("[%s]", s[i]);
  printf("\n");
  printf("sf=%d %d\n", find(s, 3, "fig"), find(s, 3, "zzz"));
  reverse(s, 3);
  for (int i = 0; i < 3; i++) printf("[%s]", s[i]);
  printf("\n");
  double d[3];
  d[0] = 2.5;
  d[1] = -1.5;
  d[2] = 0.5;
  sort(d, 3);
  for (int i = 0; i < 3; i++) printf("[%.1f]", d[i]);
  printf("\n");
  printf("zero=%d\n", sort(a, 0));
  return 0;
}

// EXPECT
// 3 7 10
// 0 5
// 123456 r=0
// 654321
// 456321
// find=1 -1
// [apple][fig][pear]
// sf=1 -1
// [pear][fig][apple]
// [-1.5][0.5][2.5]
// zero=0
// ENDEXPECT
