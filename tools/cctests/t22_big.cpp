#include <iostream>
#include <string>

int arr[8] = {5, 3, 9, 1, 7, 2, 8, 4};
int primes[100];

int gcd(int a, int b) {
  if (b == 0) return a;
  return gcd(b, a % b);
}

int ipow(int b, int e) {
  int r = 1;
  for (int i = 0; i < e; i++) r *= b;
  return r;
}

void sortAll() {
  for (int i = 0; i < 8; i++) {
    for (int j = 0; j < 7 - i; j++) {
      if (arr[j] > arr[j + 1]) {
        int t = arr[j];
        arr[j] = arr[j + 1];
        arr[j + 1] = t;
      }
    }
  }
}

int main() {
  sortAll();
  for (int i = 0; i < 8; i++) cout << arr[i] << " ";
  cout << endl;
  for (int i = 0; i < 100; i++) primes[i] = 1;
  primes[0] = 0;
  primes[1] = 0;
  for (int p = 2; p * p < 100; p++) {
    if (primes[p]) {
      for (int k = p * p; k < 100; k += p) primes[k] = 0;
    }
  }
  int cnt = 0;
  int last = 0;
  for (int i = 0; i < 100; i++) {
    if (primes[i]) {
      cnt++;
      last = i;
    }
  }
  cout << "primes=" << cnt << " last=" << last << endl;
  cout << gcd(48, 18) << endl;
  cout << ipow(2, 10) << endl;
  string out = "";
  for (int i = 0; i < 5; i++) {
    out += "ab";
  }
  cout << out << endl;
  int sum = 0;
  for (int i = 0; i < 8; i++) {
    if (arr[i] % 2 == 0) sum += arr[i];
    else sum -= arr[i];
  }
  cout << sum << endl;
  return 0;
}

// EXPECT
// 1 2 3 4 5 7 8 9 
// primes=25 last=97
// 6
// 1024
// ababababab
// -11
// ENDEXPECT
