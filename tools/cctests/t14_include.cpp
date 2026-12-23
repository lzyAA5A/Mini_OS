#include <iostream>
#include <string>
#include <ctestlib.h>
#include "t14_inc.h"
#include <std.h>
#define SOME_THING 1
using namespace std;

// a line comment before main
/* a block comment
   that spans several lines */

int main() {
  cout << lib_add(1, 2) << endl;
  cout << inc_mul(3, 4) << endl;
  /* inline block comment */ cout << "ok" << endl;
  cout << lib_tag() << endl;
  return 0; // trailing comment
}

// EXPECT
// 103
// 12
// ok
// from-lib
// ENDEXPECT
