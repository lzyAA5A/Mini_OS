// EXPECT
// d 1 0 0
// a 1 1 0
// an 1 0 1
// sp 1 1 0
// case 1 1 0 0
// punc 1 0 0
// x 1 1 0
// up 65 66 48
// low 97 98 57
// ENDEXPECT
#include <cctype>
#include <cstdio>
int main() {
  printf("d %d %d %d\n", isdigit('5'), isdigit('a'), isdigit(' '));
  printf("a %d %d %d\n", isalpha('Z'), isalpha('m'), isalpha('_'));
  printf("an %d %d %d\n", isalnum('9'), isalnum('-'), isalnum('q'));
  printf("sp %d %d %d\n", isspace(' '), isspace(10), isspace('x'));
  printf("case %d %d %d %d\n", isupper('A'), islower('z'), isupper('a'), islower('A'));
  printf("punc %d %d %d\n", ispunct('!'), ispunct('a'), ispunct('0'));
  printf("x %d %d %d\n", isxdigit('f'), isxdigit('F'), isxdigit('g'));
  printf("up %d %d %d\n", toupper('a'), toupper('B'), toupper('0'));
  printf("low %d %d %d\n", tolower('A'), tolower('b'), tolower('9'));
  return 0;
}
