#include <iostream>

int pick(int a, int b, int c) {
  if (a > b) return a + c;
  return b + c;
}

int main() {
  int a = 1;
  int b = 2;
  int c = 3;
  int d = 4;
  int r = ((a + b) * (c + d)) - ((a * b) + (c * d));
  cout << r << endl;
  int s = a + b + c + d + a + b + c + d + a + b + c + d;
  cout << s << endl;
  cout << ((((1 + 2)))) << endl;
  cout << pick(pick(1, 2, 3), pick(4, 5, 6), 7) << endl;
  int arr[3] = {9, 8, 7};
  int idx[3] = {0, 1, 2};
  cout << arr[idx[1]] << endl;
  int t = 0;
  for (int i = 0; i < 3; i++) {
    for (int j = 0; j < 3; j++) {
      t += arr[i] * idx[j] + (i == j ? 1 : 0);
    }
  }
  cout << t << endl;
  int big = 1;
  big = big + 1 + 2 + 3 + 4 + 5 + 6 + 7 + 8 + 9 + 10;
  cout << big << endl;
  cout << (a + b) * (c + d) + (a - b) * (c - d) << endl;
  return 0;
}

// EXPECT
// 7
// 30
// 3
// 18
// 8
// 75
// 56
// 22
// ENDEXPECT
