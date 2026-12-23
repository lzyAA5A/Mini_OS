#include <iostream>

int fact(int n) {
  if (n <= 1) return 1;
  return n * fact(n - 1);
}

int fib(int n) {
  if (n < 2) return n;
  return fib(n - 1) + fib(n - 2);
}

int sumto(int n) {
  int s = 0;
  for (int i = 1; i <= n; i++) s += i;
  return s;
}

int main() {
  for (int i = 1; i <= 8; i++) {
    cout << fact(i) << " ";
  }
  cout << endl;
  cout << fib(14) << endl;
  cout << sumto(10) << " " << sumto(100) << endl;
  return 0;
}

// EXPECT
// 1 2 6 24 120 720 5040 40320 
// 377
// 55 5050
// ENDEXPECT
