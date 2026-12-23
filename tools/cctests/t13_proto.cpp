#include <iostream>
#include <string>

int add(int a, int b);
int twice(int x);
string tag(int n);
void banner(string s);
int falloff(int n);

int gcount = 0;

void bump() {
  gcount = gcount + 1;
}

int main() {
  cout << add(3, 4) << endl;
  cout << twice(5) << endl;
  cout << tag(2) << endl;
  cout << tag(9) << endl;
  banner("hi");
  bump();
  bump();
  bump();
  cout << gcount << endl;
  cout << falloff(5) << endl;
  cout << add(twice(2), add(1, 1)) << endl;
  return 0;
}

int add(int a, int b) {
  return a + b;
}

int twice(int x) {
  return x * 2;
}

string tag(int n) {
  if (n == 2) return "<two>";
  return "<other>";
}

void banner(string s) {
  cout << "== " << s << " ==" << endl;
}

int falloff(int n) {
  if (n > 100) return 1;
}

// EXPECT
// 7
// 10
// <two>
// <other>
// == hi ==
// 3
// 0
// 6
// ENDEXPECT
