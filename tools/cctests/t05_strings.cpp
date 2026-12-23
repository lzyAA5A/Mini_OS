#include <iostream>
#include <string>

string gtag = "tag";

int main() {
  string a = "hello";
  string b = "world";
  string c = a + " " + b;
  cout << c << endl;
  if (a == "hello") cout << "eq" << endl;
  if (a != b) cout << "ne" << endl;
  if (a < b) cout << "lt" << endl;
  if (b > a) cout << "gt" << endl;
  if (a <= "hello") cout << "le" << endl;
  if (a >= "hello") cout << "ge" << endl;
  string e = "";
  cout << "[" << e << "]" << endl;
  string noinit;
  cout << "[" << noinit << "]" << endl;
  string f = "abc";
  f = f + "def";
  cout << f << endl;
  int n = 0;
  while (n < 3) {
    f += "!";
    n++;
  }
  cout << f << endl;
  cout << "a=" << a << " b=" << b << endl;
  cout << gtag + ":" + a << endl;
  gtag = "new";
  cout << gtag << endl;
  return 0;
}

// EXPECT
// hello world
// eq
// ne
// lt
// gt
// le
// ge
// []
// []
// abcdef
// abcdef!!!
// a=hello b=world
// tag:hello
// new
// ENDEXPECT
