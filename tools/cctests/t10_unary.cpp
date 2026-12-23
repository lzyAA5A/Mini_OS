#include <iostream>
#include <string>

int main() {
  int a = 5;
  cout << -a << endl;
  cout << - -a << endl;
  cout << +a << endl;
  cout << !a << endl;
  cout << !0 << endl;
  if (!(a == 6)) cout << "not6" << endl;
  double d = 2.5;
  cout << -d << endl;
  int n = 0;
  cout << !n << endl;
  string s = "x";
  cout << !s << endl;
  string e = "";
  cout << !e << endl;
  cout << -a + 10 << endl;
  cout << (a > 3) << " " << (a < 3) << endl;
  return 0;
}

// EXPECT
// -5
// 5
// 5
// 0
// 1
// not6
// -2.5
// 1
// 0
// 1
// 5
// 1 0
// ENDEXPECT
