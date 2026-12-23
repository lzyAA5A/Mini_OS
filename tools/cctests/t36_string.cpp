// EXPECT
// ts 42 -7
// tsf 3.14 2
// up ABC9 low abc9
// trim [hi] [hi  ] [  hi]
// rep ababab
// rep0 []
// replace a+b+c
// replace2 aaaaaa
// sw 1 0 1 0
// contains 1 0
// ENDEXPECT
#include <string>
#include <cstdio>
int main() {
  printf("ts %s %s\n", to_string(42), to_string(-7));
  printf("tsf %s %s\n", to_string_f(3.14159, 2), to_string_f(2.0, 0));
  printf("up %s low %s\n", str_upper("aBc9"), str_lower("aBc9"));
  printf("trim [%s] [%s] [%s]\n", str_trim("  hi  "), str_ltrim("  hi  "), str_rtrim("  hi  "));
  printf("rep %s\n", str_repeat("ab", 3));
  printf("rep0 [%s]\n", str_repeat("ab", 0));
  printf("replace %s\n", str_replace("a-b-c", "-", "+"));
  printf("replace2 %s\n", str_replace("aaa", "a", "aa"));
  printf("sw %d %d %d %d\n", starts_with("hello", "he"), starts_with("hello", "lo"),
         ends_with("hello", "lo"), ends_with("hi", "hello"));
  printf("contains %d %d\n", str_contains("hello", "ell"), str_contains("hello", "xyz"));
  return 0;
}
