#include <iostream>
#include <string>

int gval = compute();
int garr[3] = {alpha(), 2, beta()};
string gstr = label();
int gsum = gval + garr[0];

int compute() { return 42; }

int alpha() { return 7; }

int beta() { return 9; }

string label() { return "L"; }

int main() {
  cout << gval << endl;
  cout << garr[0] << garr[1] << garr[2] << endl;
  cout << gstr << endl;
  cout << gsum << endl;
  return 0;
}

// EXPECT
// 42
// 729
// L
// 49
// ENDEXPECT
