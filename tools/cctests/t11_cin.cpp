#include <iostream>
#include <string>

int gx = 0;

int main() {
  int a;
  int b;
  cin >> a >> b;
  cout << "sum=" << a + b << endl;
  string nm;
  string wd;
  cin >> nm >> wd;
  cout << nm << "/" << wd << endl;
  int arr[3];
  cin >> arr[1];
  cout << "arr1=" << arr[1] << endl;
  double d;
  cin >> d;
  cout << "d=" << d << endl;
  cin >> gx;
  cout << "gx=" << gx << endl;
  string last;
  cin >> last;
  cout << "last=" << last << endl;
  return 0;
}

// STDIN
// 12 30 bob smith 99 42 77 tail
// ENDSTDIN

// EXPECT
// sum=42
// bob/smith
// arr1=99
// d=42
// gx=77
// last=tail
// ENDEXPECT
