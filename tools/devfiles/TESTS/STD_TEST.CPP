// minver:1.0 mem:64KB
// MiniC++ 标准库（B:\LIB\MINILIB.H）测试
#include <iostream>
#include <minilib.h>
using namespace std;

int main() {
  cout << "abs " << abs(-7) << " " << abs(5) << endl;
  cout << "min " << min(3, 9) << " max " << max(3, 9) << endl;
  cout << "gcd " << gcd(84, 36) << endl;
  cout << "pow " << pow_i(2, 10) << endl;
  cout << "isqrt " << isqrt(99) << " " << isqrt(100) << endl;
  cout << "sum " << sum_to(10) << endl;
  cout << "prime " << is_prime(7) << " " << is_prime(12) << " " << is_prime(2) << endl;
  cout << "cmp " << cmp_int(1, 2) << " " << cmp_int(2, 2) << " " << cmp_int(3, 2) << endl;
  return 0;
}
