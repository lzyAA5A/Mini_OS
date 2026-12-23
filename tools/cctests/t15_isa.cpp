#include <iostream>
#include <string>

int ga[3] = {7, 8, 9};
int gx = 5;
int gs = 0;

int add3(int a, int b, int c) {
  return a + b + c;
}

int main() {
  int a[3] = {1, 2, 3};
  int i = 0;
  double d = 1.5;
  string s = "isa";
  cin >> i >> s;
  cout << i << " " << s << endl;
  cout << add3(1, 2, 3) << endl;
  cout << a[0] + a[1] + a[2] << endl;
  a[1] = 20;
  cout << (a[2] = 30) << " " << a[2] << endl;
  cout << ga[0] << endl;
  ga[1] = 80;
  cout << (ga[2] = 90) << " " << ga[2] << endl;
  gs = gx + 1;
  cout << gs << " " << gx << endl;
  cout << 10 - 3 << " " << 6 * 7 << " " << 8 / 2 << " " << 9 % 4 << endl;
  cout << d + 1.0 << endl;
  cout << -gx << " " << !gx << endl;
  if (gx == 5) cout << "eq" << endl;
  if (gx != 6) cout << "ne" << endl;
  if (gx < 6) cout << "lt" << endl;
  if (gx > 4) cout << "gt" << endl;
  if (gx <= 5) cout << "le" << endl;
  if (gx >= 5) cout << "ge" << endl;
  if (gx > 100 || gx < 100) cout << "or" << endl;
  if (gx == 5 && d > 1.0) cout << "and" << endl;
  int k = 0;
  while (k < 3) {
    k++;
  }
  cout << k << endl;
  k = 0;
  k += 2;
  cout << k << endl;
  return 0;
}

// STDIN
// 42 word
// ENDSTDIN

// EXPECT
// 42 word
// 6
// 6
// 30 30
// 7
// 90 90
// 6 5
// 7 42 4 1
// 2.5
// -5 0
// eq
// ne
// lt
// gt
// le
// ge
// or
// and
// 3
// 2
// ENDEXPECT
