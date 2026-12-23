#include <iostream>

int g = 1;
int part[5] = {7, 8};

int main() {
  int x = 1;
  {
    int x = 2;
    cout << "inner=" << x << endl;
  }
  cout << "outer=" << x << endl;
  if (x == 1) cout << "one" << endl;
  else if (x == 2) cout << "two" << endl;
  else cout << "other" << endl;
  int s = 3;
  if (s > 5) cout << "gt" << endl;
  else if (s > 2) cout << "mid" << endl;
  else cout << "lo" << endl;
  int n = 0;
  while (n < 3) n++;
  cout << "n=" << n << endl;
  for (int i = 0; i < 3; i++) cout << i;
  cout << endl;
  cout << "part=" << part[0] + part[1] + part[2] + part[3] + part[4] << endl;
  int q = 0;
  if (q == 0) { q = 5; } else { q = 6; }
  cout << q << endl;
  {
    int y = 10;
    cout << "y=" << y << endl;
    {
      int y = 20;
      cout << "y2=" << y << endl;
    }
    cout << "y3=" << y << endl;
  }
  {
    int z = 1;
    {
      z = 2;
      cout << "z=" << z << endl;
    }
    cout << "z2=" << z << endl;
  }
  for (int i = 0, j = 10; i < 2; i++) {
    cout << "ij=" << i << "," << j << endl;
  }
  return 0;
}

// EXPECT
// inner=2
// outer=1
// one
// mid
// n=3
// 012
// part=15
// 5
// y=10
// y2=20
// y3=10
// z=2
// z2=2
// ij=0,10
// ij=1,10
// ENDEXPECT
