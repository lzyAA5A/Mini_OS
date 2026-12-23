// EXPECT
// [7-hi-3.14] 9
// [00ff|   42|ab  |%]
// [AB]
// num [123]
// ENDEXPECT
#include <cstdio>
#include <string>
int main() {
  string s = sprintf("%d-%s-%.2f", 7, "hi", 3.14159);
  printf("[%s] %d\n", s, slen(s));
  printf("[%s]\n", sprintf("%04x|%5d|%-4s|%%", 255, 42, "ab"));
  printf("[%s]\n", sprintf("%c%c", 65, 66));
  printf("num [%s]\n", to_string(123));
  return 0;
}
