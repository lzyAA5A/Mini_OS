// Mini_OS MiniC++ algorithm 头文件（B:\LIB\ALGORITHM.H）
// 用法：#include <algorithm>
//
// 通用工具（运行时按值比较，int/double/string 都可用）：
//   min(a, b)            较小者
//   max(a, b)            较大者
//   clamp(x, lo, hi)     夹在 [lo, hi] 之间
//   min3(a, b, c)        三个里的最小
//   max3(a, b, c)        三个里的最大
//
// 编译器内建的数组算法（第一个实参必须是当前作用域里的数组名，n 是元素个数）：
//   sort(arr, n)         原地升序排序（数值数组或字符串数组），返回 0
//   reverse(arr, n)      原地反转，返回 0
//   find(arr, n, key)    返回第一个等于 key 的元素下标，找不到返回 -1
//   arrsum(arr, n)       元素之和（全 int → int；含 double → double）
//   arrmin(arr, n)       最小元素（n 必须 >= 1；混合类型报错）
//   arrmax(arr, n)       最大元素（n 必须 >= 1；混合类型报错）
//   arrcount(arr, n, key) 等于 key 的元素个数
// 例：
//   int a[5] = {4, 1, 3, 5, 2};
//   sort(a, 5);            // a = {1,2,3,4,5}
//   printf("%d %d\n", arrsum(a, 5), arrmax(a, 5));   // 15 5

int min(int a, int b) {
  if (a < b) return a;
  return b;
}

int max(int a, int b) {
  if (a > b) return a;
  return b;
}

int clamp(int x, int lo, int hi) {
  if (x < lo) return lo;
  if (x > hi) return hi;
  return x;
}

int min3(int a, int b, int c) {
  if (a < b) {
    if (a < c) return a;
    return c;
  }
  if (b < c) return b;
  return c;
}

int max3(int a, int b, int c) {
  if (a > b) {
    if (a > c) return a;
    return c;
  }
  if (b > c) return b;
  return c;
}
