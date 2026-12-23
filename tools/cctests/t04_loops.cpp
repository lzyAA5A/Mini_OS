#include <iostream>

int main() {
  int s = 0;
  for (int i = 0; i < 10; i++) {
    if (i == 5) continue;
    if (i == 8) break;
    s += i;
  }
  cout << "s=" << s << endl;
  int k = 0;
  int w = 0;
  while (k < 100) {
    k++;
    if (k % 3 != 0) continue;
    w += k;
    if (k >= 12) break;
  }
  cout << "k=" << k << " w=" << w << endl;
  int total = 0;
  for (int i = 0; i < 4; i++) {
    for (int j = 0; j < 4; j++) {
      if (j == 2) continue;
      if (i == 3) break;
      total++;
    }
  }
  cout << "total=" << total << endl;
  int n = 0;
  while (1) {
    n++;
    if (n == 7) break;
  }
  cout << "n=" << n << endl;
  int e = 0;
  for (;;) {
    e += 2;
    if (e >= 10) break;
  }
  cout << "e=" << e << endl;
  return 0;
}

// EXPECT
// s=23
// k=12 w=30
// total=9
// n=7
// e=10
// ENDEXPECT
