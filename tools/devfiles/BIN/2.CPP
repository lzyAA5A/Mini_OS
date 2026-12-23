#include <iostream>
using namespace std;

int main() {
  int a[1001] = {0};
  int n = 0;
  cin >> n;
  for (int i = 1; i <= n; i++) {
    cin >> a[i];
  }
  for (int i = 1; i <= n; i++) {
    for (int j = 1; j <= n - i; j++) {
      if (a[j] > a[j + 1]) {
        int s = a[j];
        a[j] = a[j + 1];
        a[j + 1] = s;
      }
    }
  }
  for (int i = 1; i <= n; i++) {
    cout << a[i] << " ";
  }
  cout << endl;
  return 0;
}
