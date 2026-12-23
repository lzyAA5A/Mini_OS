#include <iostream>

int main() {
  double x = 3.5;
  double y = 1.25;
  cout << x + y << endl;
  cout << x - y << endl;
  cout << x * y << endl;
  cout << x / y << endl;
  int i = 3;
  cout << i + x << endl;
  cout << x + i << endl;
  cout << i * 2.0 << endl;
  cout << 5 % 3 << endl;
  cout << 7 % 2 << endl;
  cout << 9 % 3 << endl;
  double z = 1.5;
  z += 2;
  cout << z << endl;
  if (x > 3) cout << "gt3" << endl;
  if (3 < x) cout << "lt" << endl;
  if (x == 3.5) cout << "eq" << endl;
  if (x != 2.5) cout << "ne" << endl;
  int n = 0;
  double acc = 1.0;
  while (n < 4) {
    acc = acc * 2.0;
    n++;
  }
  cout << acc << endl;
  double half = 10 / 4;
  cout << half << endl;
  int whole = 10 / 5;
  cout << whole << endl;
  int rem = 10 + 3;
  cout << rem << endl;
  return 0;
}

// EXPECT
// 4.75
// 2.25
// 4.375
// 2.8
// 6.5
// 6.5
// 6
// 2
// 1
// 0
// 3.5
// gt3
// lt
// eq
// ne
// 16
// 2.5
// 2
// 13
// ENDEXPECT
