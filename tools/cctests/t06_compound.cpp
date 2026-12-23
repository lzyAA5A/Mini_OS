#include <iostream>

int gx = 100;

int main() {
  int x = 10;
  x += 5;
  cout << x << endl;
  x -= 3;
  cout << x << endl;
  x *= 2;
  cout << x << endl;
  x /= 4;
  cout << x << endl;
  x %= 4;
  cout << x << endl;
  int y = 7;
  y += x * 3;
  cout << y << endl;
  double d = 10.0;
  d /= 4.0;
  cout << d << endl;
  int z = 2;
  z += 3 + 4;
  cout << z << endl;
  int v = (x += 1);
  cout << v << " " << x << endl;
  gx += 5;
  cout << gx << endl;
  gx *= 2;
  cout << gx << endl;
  string s = "ab";
  s += "cd";
  cout << s << endl;
  return 0;
}

// EXPECT
// 15
// 12
// 24
// 6
// 2
// 13
// 2.5
// 9
// 3 3
// 105
// 210
// abcd
// ENDEXPECT
