// minver:1.0 mem:1024KB
// 6 个头 + 大量函数一起编（旧版内存模型里 40+ 函数会 OOM，现在应能编过）
#include <iostream>
#include <cstdio>
#include <cmath>
#include <algorithm>
#include <cstring>
#include <string>

int main() {
  println("many-headers test");
  printf("%d %s %.2f\n", 42, "ok", 3.5);
  printf("math %.4f %.4f %.4f %.1f %.1f %.1f\n", sqrt(2.0), sin(0.5), cos(0.5),
         pow(2.0, 10.0), floor(2.7), fabs(-3.5));
  printf("m2 %.4f %.4f\n", atan2(1.0, 1.0), log(2.718281828));
  int a[6];
  a[0] = 5; a[1] = 3; a[2] = 9; a[3] = 1; a[4] = 7; a[5] = 2;
  sort(a, 6);
  printf("sort %d %d %d %d %d %d\n", a[0], a[1], a[2], a[3], a[4], a[5]);
  reverse(a, 6);
  printf("rev %d %d find %d %d\n", a[0], a[5], find(a, 6, 7), find(a, 6, 99));
  printf("min %d max %d min3 %d max3 %d clamp %d\n", min(4, 2), max(4, 2),
         min3(5, 2, 8), max3(5, 2, 8), clamp(9, 0, 5));
  string s = "hello";
  printf("slen %d cat %s cmp %d\n", strlen(s), strcat(s, "!"), strcmp("a", "b"));
  printf("chr %s %d rev %s sub %s\n", chr(65), schar("AB", 1), strrev("abc"), ssub("Hello", 1, 4));
  printf("up %s low %s trim [%s]\n", str_upper("aBc"), str_lower("AbC"), str_trim("  hi  "));
  printf("rep %s repl %s\n", str_repeat("ab", 3), str_replace("a-b-c", "-", "+"));
  printf("sw %d %d ew %d %d cont %d %d\n", starts_with("hello", "he"), starts_with("hello", "x"),
         ends_with("hello", "lo"), ends_with("hello", "x"), str_contains("hello", "ll"), str_contains("hello", "z"));
  printf("ts %s %s tsf %s\n", to_string(42), to_string(-7), to_string_f(3.14159, 2));
  sprintf("sprintf [%d|%x|%.1f]", 7, 255, 2.5);
  println("done");
  return 0;
}
