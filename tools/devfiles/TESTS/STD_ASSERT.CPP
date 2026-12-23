// STD_ASSERT.CPP —— 失败断言：打印 Assertion failed (line N)，退出码 1
#include <cassert>
#include <cstdio>
int main() {
  printf("before assert\n");
  assert(2 + 2 == 5);
  printf("never\n");
  return 0;
}
