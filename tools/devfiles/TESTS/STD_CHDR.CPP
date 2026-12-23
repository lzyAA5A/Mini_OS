// STD_CHDR.CPP —— C 风格头文件名字（<string.h> <ctype.h> <stdlib.h> <time.h> <limits.h>）
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
#include <time.h>
#include <limits.h>
#include <stdio.h>
int main() {
  printf("cstr %d %s\n", strlen("abcd"), strcat("x", "y"));
  printf("cctype %d %d\n", isdigit('5'), toupper('z'));
  printf("cstd %d\n", atoi("-42"));
  printf("ctime %d\n", millis() >= 0);
  printf("clim %d\n", INT_MAX);
  return 0;
}
