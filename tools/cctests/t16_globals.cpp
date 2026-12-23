#include <iostream>
#include <string>

int gcount = 0;
string gname = "init";
char* gcs = "chars";
string gempty;
int gz[2];
double gd = 1.5;
int g1 = 10, g2 = 20;
int garr[2] = {5, 6};

void bump() {
  gcount = gcount + 1;
  gname = gname + "!";
}

void setgz(int a, int b) {
  gz[0] = a;
  gz[1] = b;
}

int main() {
  bump();
  bump();
  cout << gcount << endl;
  cout << gname << endl;
  cout << gcs << endl;
  cout << "[" << gempty << "]" << endl;
  cout << gz[0] + gz[1] << endl;
  setgz(5, 6);
  cout << gz[0] + gz[1] << endl;
  cout << gd << endl;
  cout << g1 + g2 << endl;
  string local = gname;
  cout << local << endl;
  cout << garr[0] * garr[1] << endl;
  int g1b = g1;
  g1 = 99;
  cout << g1b << " " << g1 << endl;
  return 0;
}

// EXPECT
// 2
// init!!
// chars
// []
// 0
// 11
// 1.5
// 30
// init!!
// 30
// 10 99
// ENDEXPECT
