// minver:1.0 mem:256KB
#include <iostream>
#include <cstdio>
#include <algorithm>

int ga[5] = {3, 1, 5, 2, 4};

void sort_local() {
  int b[4] = {9, 2, 7, 4};
  sort(b, 4);
  printf("local ");
  for (int i = 0; i < 4; i++) printf("%d ", b[i]);
  printf("\n");
}

int main() {
  int a[6] = {10, 4, 7, 1, 9, 2};
  sort(a, 6);
  for (int i = 0; i < 6; i++) printf("%d ", a[i]);
  printf("\n");
  reverse(a, 6);
  for (int i = 0; i < 6; i++) printf("%d ", a[i]);
  printf("\n");
  printf("find 7 -> %d\n", find(a, 6, 7));
  printf("find 99 -> %d\n", find(a, 6, 99));
  sort(ga, 5);
  for (int i = 0; i < 5; i++) printf("%d ", ga[i]);
  printf("\n");
  string s[4] = {"pear", "apple", "orange", "banana"};
  sort(s, 4);
  for (int i = 0; i < 4; i++) printf("%s ", s[i]);
  printf("\n");
  reverse(s, 4);
  printf("first %s last %s\n", s[0], s[3]);
  printf("min %d max %d clamp %d %d\n", min(3, 9), max(3, 9), clamp(12, 0, 10), clamp(-5, 0, 10));
  string sm = min("abc", "abd");
  printf("smin %s\n", sm);
  sort_local();
  return 0;
}
