# minver:1.0 mem:1024KB
// <numeric> ????????? printf ???????????
#include <numeric>

int main() {
  printf("lcm %d %d %d\n", lcm(4, 6), lcm(21, 6), lcm(0, 5));
  printf("absdiff %d %d\n", absdiff(3, 10), absdiff(10, 3));
  printf("evenodd %d %d\n", is_even(4), is_odd(5));
  printf("between %d %d\n", between(5, 1, 10), between(11, 1, 10));
  printf("mid3 %d %d\n", mid3(3, 9, 5), mid3(9, 1, 5));
  printf("ipow %d %d\n", ipow(2, 10), ipow(3, 4));
  printf("digits %d %d %d\n", digit_sum(12345), digit_count(12345), digit_count(0));
  printf("rev %d %d\n", reverse_int(1200), reverse_int(-45));
  printf("pal %d %d\n", is_palindrome_int(12321), is_palindrome_int(1234));
  printf("tri %d fib %d %d\n", tri(10), fib(10), fib(1));
  return 0;
}
