// minver:1.0 mem:1024KB
// 全部 13 个头文件一起 include（内存优化后的极限测试：之前 40+ 函数就 OOM）
#include <iostream>
#include <cstdio>
#include <cmath>
#include <algorithm>
#include <cstring>
#include <string>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <climits>
#include <cassert>
#include <cstdint>
#include <minilib.h>

int main() {
  // iostream / cstdio
  println("all-headers test");
  printf("%d %s %.2f\n", 42, "ok", 3.5);
  // cmath / algorithm
  printf("sqrt %.4f pow %.1f\n", sqrt(2.0), pow(2.0, 10.0));
  printf("min %d max %d\n", min(4, 2), max(4, 2));
  // cstring / string
  string s = "hello";
  printf("str %d\n", strlen(s));
  printf("up %s\n", str_upper(s));
  // cctype / cstdlib
  printf("isdigit %d %d toupper %d\n", isdigit(55), isdigit(65), toupper(97));
  printf("atoi %d\n", atoi("123"));
  // ctime / climits / cstdint / assert / minilib
  printf("limit %d\n", INT_MAX);
  printf("gcd %d 1\n", gcd(12, 8));
  assert(1 == 1);
  println("done");
  return 0;
}
