// minver:1.0 mem:256KB
#include <iostream>
#include <cstdio>

int main() {
  print("a");
  println("b");
  println(42);
  newline();
  int x = read_int();
  string w = read_str();
  string line = readline();
  printf("x=%d w=%s line=[%s]\n", x, w, line);
  println(x + 1);
  return 0;
}
