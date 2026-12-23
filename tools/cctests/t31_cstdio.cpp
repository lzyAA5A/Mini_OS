// t31_cstdio: OP_PRINTF format support + puts/putchar from <cstdio>
#include <cstdio>

int main() {
  printf("plain\n");
  printf("%d %d %d\n", 42, -7, 0);
  printf("%i|%u\n", 9, 5);
  printf("%u\n", -1);
  printf("[%5d][%-5d][%05d]\n", 42, 42, 42);
  printf("[%+d][%+d]\n", 5, -5);
  printf("[%x][%X][%#x][%#X][%04x]\n", 255, 255, 255, 255, 10);
  printf("[%c][%c]\n", 65, 97);
  printf("100%%\n");
  string s = "abcdef";
  printf("[%s][%8s][%-8s][%.3s]\n", s, s, s, s);
  printf("[%s]\n", "lit");
  printf("[%.2f][%.1f][%.0f][%f]\n", 3.141592, 2.671, 2.7, 2.0);
  printf("[%e][%E]\n", 12345.6789, 12345.6789);
  printf("[%g][%g]\n", 0.0001, 100000000.0);
  int n1 = printf("abc\n");
  printf("n1=%d\n", n1);
  int n2 = printf("12%s34\n", "x");
  printf("n2=%d\n", n2);
  int n3 = printf("");
  printf("n3=%d\n", n3);
  puts("from puts");
  putchar(65);
  putchar(10);
  return 0;
}

// EXPECT
// plain
// 42 -7 0
// 9|5
// 18446744073709551615
// [   42][42   ][00042]
// [+5][-5]
// [ff][FF][0xff][0XFF][000a]
// [A][a]
// 100%
// [abcdef][  abcdef][abcdef  ][abc]
// [lit]
// [3.14][2.7][3][2.000000]
// [1.234568e+04][1.234568E+04]
// [0.0001][1e+08]
// abc
// n1=4
// 12x34
// n2=6
// n3=0
// from puts
// A
// ENDEXPECT
