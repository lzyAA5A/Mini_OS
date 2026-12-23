#include <iostream>
#include <string>
using namespace std;

int main() {
  int s = 0;
  for (int i = 1; i <= 100; i++) {
    s += i;
  }
  cout << "sum=" << s << endl;
  cout << 7 * 6 << " " << 98 / 7 << " " << 100 % 7 << endl;
  cout << "a" << "b" << "c" << endl;
  int x = 3;
  int y = 4;
  cout << x * y + 1 << " " << (x + y) * 2 << endl;
  int q = 0;
  while (q < 5) {
    cout << "q" << q << " ";
    q++;
  }
  cout << endl;
  cout << "done" << endl;
  return 0;
}

// EXPECT
// sum=5050
// 42 14 2
// abc
// 13 14
// q0 q1 q2 q3 q4 
// done
// ENDEXPECT
