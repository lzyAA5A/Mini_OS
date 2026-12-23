#include <iostream>

int g = 0;

int main() {
  int i = 5;
  cout << i++ << " " << i << endl;
  cout << ++i << " " << i << endl;
  cout << i-- << " " << i << endl;
  cout << --i << " " << i << endl;
  int s = 0;
  for (int k = 0; k < 5; k++) s++;
  cout << s << endl;
  int n = 10;
  while (n > 0) n--;
  cout << n << endl;
  int a = 3;
  int r = a++ + ++a;
  cout << r << " " << a << endl;
  g++;
  ++g;
  g--;
  cout << g << endl;
  int arr[2];
  arr[0] = 0;
  int ji = 0;
  ji--;
  ji--;
  cout << ji << endl;
  int b = 0;
  for (int k = 0; k < 4; ++k) b += 2;
  cout << b << endl;
  return 0;
}

// EXPECT
// 5 6
// 7 7
// 7 6
// 5 5
// 5
// 0
// 8 5
// 1
// -2
// 8
// ENDEXPECT
