#include <iostream>

int helper(int a) {
  return a + 1;
}

int main() {
  cout << nosuchfunc(3) << endl;
  return 0;
}

// COMPILE_ERROR unknown function: nosuchfunc
