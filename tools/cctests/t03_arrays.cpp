#include <iostream>

int garr[5] = {10, 20, 30, 40, 50};
int gsum = 0;
int gz[3];

int main() {
  int a[4] = {1, 2, 3, 4};
  int b[3];
  b[0] = 7;
  b[1] = 8;
  b[2] = 9;
  int t = 0;
  for (int i = 0; i < 4; i++) {
    t += a[i];
  }
  cout << "local=" << t << endl;
  cout << "b=" << b[0] + b[1] + b[2] << endl;
  for (int i = 0; i < 5; i++) {
    gsum += garr[i];
  }
  cout << "global=" << gsum << endl;
  cout << "gz=" << gz[0] + gz[1] + gz[2] << endl;
  garr[2] = 33;
  cout << "g2=" << garr[2] << endl;
  cout << "keepL=" << (a[1] = 20) << endl;
  cout << "a1=" << a[1] << endl;
  cout << "keepG=" << (garr[3] = 44) << endl;
  cout << "g3=" << garr[3] << endl;
  int i2 = 2;
  a[i2] = a[0] + a[3];
  cout << "a2=" << a[2] << endl;
  return 0;
}

// EXPECT
// local=10
// b=24
// global=150
// gz=0
// g2=33
// keepL=20
// a1=20
// keepG=44
// g3=44
// a2=5
// ENDEXPECT
