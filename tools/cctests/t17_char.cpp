#include <iostream>
#include <string>

int main() {
  char c = 'A';
  cout << c << endl;
  char nl = '\n';
  cout << nl << endl;
  char tb = '\t';
  cout << tb << endl;
  cout << 'b' - 'a' << endl;
  cout << 'z' << endl;
  cout << '0' << endl;
  string esc = "line1\nline2";
  cout << esc << endl;
  string tabbed = "a\tb";
  cout << "[" << tabbed << "]" << endl;
  string nul = "a\0b";
  if (nul == "a\0b") cout << "nul-ok" << endl;
  string q = "he said \"hi\" \\ done";
  cout << q << endl;
  char zero = '\0';
  cout << zero << endl;
  if (zero == 0) cout << "zero-ok" << endl;
  return 0;
}

// EXPECT
// 65
// 10
// 9
// 1
// 122
// 48
// line1
// line2
// [a	b]
// nul-ok
// he said "hi" \ done
// 0
// zero-ok
// ENDEXPECT
