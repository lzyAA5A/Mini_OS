#include <iostream>

int main() {
  for (int i = 0; i < 3; i = i + 1) {
    int x = i * 2;
    cout << "x=" << x << endl;
  }
  int k = 0;
  for (k = 0; k < 3; k += 1) {
    cout << "k=" << k << endl;
  }
  for (int i = 0; i < 3; i++) {
    for (int j = 0; j < 2; j = j + 1) {
      int t = i * 10 + j;
      if (t % 2 == 0) {
        cout << t << " ";
      }
    }
  }
  cout << endl;
  int n = 0;
  for (; n < 4; n = n + 2) {
    cout << "n=" << n << endl;
  }
  for (int i = 0; i < 2; i = i + 1 + 1) {
    cout << "step2 " << i << endl;
  }
  for (int i = 0; i < 2; i++) {
    if (i == 0) continue;
    cout << "cont " << i << endl;
  }
  return 0;
}

// EXPECT
// x=0
// x=2
// x=4
// k=0
// k=1
// k=2
// 0 10 20 
// n=0
// n=2
// step2 0
// cont 1
// ENDEXPECT
