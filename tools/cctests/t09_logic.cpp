#include <iostream>

int calls = 0;

int bump() {
  calls = calls + 1;
  return 1;
}

int main() {
  if (0 && bump()) cout << "no" << endl;
  cout << "c1=" << calls << endl;
  if (1 || bump()) cout << "yes" << endl;
  cout << "c2=" << calls << endl;
  if (1 && bump()) cout << "yes2" << endl;
  cout << "c3=" << calls << endl;
  int r = (2 > 1) && (3 > 2);
  cout << "r=" << r << endl;
  int q = 0 || 0;
  cout << "q=" << q << endl;
  int z = 5 && 7;
  cout << "z=" << z << endl;
  int o = 0 || 9;
  cout << "o=" << o << endl;
  int w = (1 && 0) || (0 || 1);
  cout << "w=" << w << endl;
  int x = 0;
  if (x || 0) cout << "bad" << endl;
  else cout << "else-ok" << endl;
  int y = 1;
  if (y && 1) cout << "and-ok" << endl;
  else cout << "bad2" << endl;
  return 0;
}

// EXPECT
// c1=0
// yes
// c2=0
// yes2
// c3=1
// r=1
// q=0
// z=1
// o=1
// w=1
// else-ok
// and-ok
// ENDEXPECT
