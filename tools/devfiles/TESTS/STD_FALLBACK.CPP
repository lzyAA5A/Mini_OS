// minver:1.0 mem:256KB
// 测试回退编译器（关掉 B:\BIN\CC.PY 后使用固件内置 C++ 编译器）
// 注意：回退编译器忽略 #include，只有编译器内建（printf/数学/sort/reverse/find 等）可用。
#include <cstdio>
#include <cmath>
#include <algorithm>

int main() {
  int a[4] = {3, 1, 2, 4};
  sort(a, 4);
  printf("%d %d %d %d\n", a[0], a[1], a[2], a[3]);
  printf("sqrt %.2f\n", sqrt(9));
  int n = printf("len=%d\n", 5);
  printf("ret=%d\n", n);
  printf("pow %.0f\n", pow(2, 8));
  int b[5] = {1, 2, 3, 4, 5};
  reverse(b, 5);
  printf("rev %d %d\n", b[0], b[4]);
  printf("find %d %d\n", find(b, 5, 3), find(b, 5, 9));
  printf("atan2 %.4f\n", atan2(1, 1));
  int ch = getchar();
  printf("ch=%d\n", ch);
  string ln = readline();
  printf("line=[%s]\n", ln);
  return 0;
}
