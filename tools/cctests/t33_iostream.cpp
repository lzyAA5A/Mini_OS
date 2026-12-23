// t33_iostream: print/println/newline/read_int/read_str + builtin readline/getchar
// Input model (mirrors compiler.cpp): READ_INT/READ_STR read a whole line and
// take its whitespace tokens (nextInputToken), while readline()/getchar() read
// the keyboard directly -- so leftover tokens stay in the token buffer and are
// picked up by the next read_str(), never by readline().
#include <iostream>
#include <cstdio>

int main() {
  print("hi");
  newline();
  println("line");
  int n = read_int();
  println(n);
  string w = read_str();
  println(w);
  string line = readline();
  println(line);
  int m = read_int();
  println(m);
  string tail = readline();
  println(tail);
  int c1 = getchar();
  int c2 = getchar();
  int c3 = getchar();
  printf("%d %d %d\n", c1, c2, c3);
  string tok = read_str();
  println(tok);
  return 0;
}

// STDIN
// 7
// apple
// rest of line
// 99 second
// XY
// ZQ
// ENDSTDIN

// EXPECT
// hi
// line
// 7
// apple
// rest of line
// 99
// XY
// 90 81 10
// second
// ENDEXPECT
