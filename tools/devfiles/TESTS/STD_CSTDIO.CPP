// minver:1.0 mem:256KB
#include <cstdio>
#include <iostream>

int main() {
  int n = printf("plain\n");
  printf("n=%d\n", n);
  printf("%d %i %u %x %X\n", -42, 42, 42, 255, 255);
  printf("[%5d][%-5d][%05d][%+d]\n", 42, 42, 42, 42);
  printf("[%s][%8s][%-8s][%.3s]\n", "abc", "abc", "abc", "abcdef");
  printf("[%c%c]\n", 'A', 66);
  printf("[%.2f][%8.3f][%g][%e]\n", 3.14159, 2.5, 0.5, 1234.5);
  printf("[%#x][%%]\n", 255);
  puts("puts line");
  int pc = putchar('Z');
  putchar('\n');
  printf("putchar=%d\n", pc);
  return 0;
}
