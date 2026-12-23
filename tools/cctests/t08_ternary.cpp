#include <iostream>

int main() {
  int a = 5;
  int b = 9;
  int m = a > b ? a : b;
  cout << m << endl;
  cout << (a < b ? "yes" : "no") << endl;
  int c = a < b ? (b > 5 ? 1 : 2) : 3;
  cout << c << endl;
  int d = a < b ? (b > 100 ? 1 : 2) : 3;
  cout << d << endl;
  cout << (0 ? 1 : 2) << endl;
  int t = 1;
  int u = t ? t + 1 : t - 1;
  cout << u << endl;
  int n = 0;
  for (int i = 0; i < 6; i++) {
    n += i % 2 == 0 ? 10 : 1;
  }
  cout << n << endl;
  return 0;
}

// EXPECT
// 9
// yes
// 1
// 2
// 2
// 2
// 33
// ENDEXPECT
