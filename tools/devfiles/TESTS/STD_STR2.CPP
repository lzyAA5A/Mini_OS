// STD_STR2.CPP —— <cstring> <string> <cctype> <cstdio> 新标准库验证
#include <cstring>
#include <string>
#include <cctype>
#include <cstdio>
int main() {
  string s = "Hello, Mini_OS";
  printf("len %d cmp %d %d\n", strlen(s), strcmp("a", "b") < 0, strcmp("b", "a") > 0);
  printf("cat %s rev %s sub %s\n", strcat("ab", "cd"), strrev("abc"), strsub(s, 7, 4));
  printf("chr %d %d str %d %d\n", strchr(s, 44), strrchr("abca", 97), strstr(s, "Mini"),
         strstr(s, "zz"));
  printf("slen %d schar %d chr %s ssub %s sfind %d\n", slen(s), schar(s, 0), chr(65),
         ssub(s, 0, 5), sfind(s, "Mini"));
  printf("ts %s %s tsf %s %s\n", to_string(42), to_string(-7), to_string_f(3.14159, 2),
         to_string_f(2.5, 0));
  printf("up %s low %s trim [%s]\n", str_upper("aBc9"), str_lower("aBc9"), str_trim("  hi  "));
  printf("rep %s rep0 [%s] repl %s\n", str_repeat("ab", 3), str_repeat("x", 0),
         str_replace("a-b-c", "-", "+"));
  printf("sw %d %d ew %d %d cont %d %d\n", starts_with("hello", "he"), starts_with("hello", "lo"),
         ends_with("hello", "lo"), ends_with("hi", "hello"), str_contains("hello", "ell"),
         str_contains("hello", "xyz"));
  printf("ctype %d %d %d %d %d %d\n", isdigit('7'), isalpha('7'), isalpha('q'), isspace(' '),
         toupper('a'), tolower('Z'));
  printf("sprintf [%s] [%s]\n", sprintf("%d+%d=%d", 2, 3, 5), sprintf("%04x|%.1f", 255, 1.26));
  return 0;
}
