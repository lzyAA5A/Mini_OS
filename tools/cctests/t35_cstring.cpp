// EXPECT
// len 14
// cmp -1 0 1
// ncmp 0
// cat foobar
// chr 5 -1
// rchr 3
// str  7 -1
// rev dcba
// sub Mini
// dup xy
// builtins 14 72 A Hello 7
// oob -1 []
// ENDEXPECT
#include <cstring>
#include <cstdio>
int main() {
  string s = "Hello, Mini_OS";
  printf("len %d\n", strlen(s));
  printf("cmp %d %d %d\n", strcmp("abc", "abd"), strcmp("abc", "abc"), strcmp("b", "a"));
  printf("ncmp %d\n", strncmp("abcdef", "abcxyz", 3));
  printf("cat %s\n", strcat("foo", "bar"));
  printf("chr %d %d\n", strchr(s, 44), strchr(s, 90));
  printf("rchr %d\n", strrchr("abca", 97));
  printf("str  %d %d\n", strstr(s, "Mini"), strstr(s, "zz"));
  printf("rev %s\n", strrev("abcd"));
  printf("sub %s\n", strsub(s, 7, 4));
  printf("dup %s\n", strdup("xy"));
  printf("builtins %d %d %s %s %d\n", slen(s), schar(s, 0), chr(65), ssub(s, 0, 5),
         sfind(s, "Mini"));
  printf("oob %d [%s]\n", schar(s, 99), chr(0));
  return 0;
}
