# minver:1.0 mem:1024KB
// <string> ??????
#include <string>

int main() {
  printf("padl [%s] padr [%s]\n", str_pad_left("7", 3, "0"), str_pad_right("ab", 5, "."));
  printf("count %d %d\n", str_count("banana", "an"), str_count("aaaa", "aa"));
  printf("trunc [%s] [%s]\n", str_truncate("hello", 3), str_truncate("hi", 9));
  printf("cap [%s] [%s]\n", str_capitalize("hELLO"), str_capitalize(""));
  printf("swap [%s]\n", str_swapcase("aBcD xY"));
  printf("ins [%s] [%s]\n", str_insert("helo", 2, "l"), str_insert("hi", 99, "!"));
  printf("rem [%s]\n", str_remove("a-b-c", "-"));
  printf("up [%s]\n", str_upper("hi there"));
  return 0;
}
