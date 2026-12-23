// minver:1.0 mem:64KB
// Mini_OS 指令集覆盖测试：覆盖 MiniEXE VM 的 38 条操作码
// (PUSH_I64/PUSH_DBL/PUSH_STR, LD/ST LOCAL/GLOBAL, 数组读/写/KEEP,
//  ADD/SUB/MUL/DIV/MOD/NEG/NOT, EQ/NE/LT/GT/LE/GE, JMP/JZ/JNZ,
//  CALL/RET, DUP/POP, PRINT/PRINTNL, READ_INT/READ_STR, HALT)
#include <iostream>
using namespace std;

int g0 = 5;
int ga[4] = {10, 20, 30, 40};
string gs = "GSTR";

int add3(int a, int b, int c) {
  return a + b + c;
}

int fib(int n) {
  if (n < 2) return n;
  return fib(n - 1) + fib(n - 2);
}

int main() {
  int a = 7;
  int b = 3;
  double d1 = 1.5;
  double d2 = d1 + 2.25;
  string s = "abc";
  cout << "ADD " << (a + b) << endl;
  cout << "SUB " << (a - b) << endl;
  cout << "MUL " << (a * b) << endl;
  cout << "DIV " << (a / b) << endl;
  cout << "DDIV " << ((a * 1.0) / b) << endl;
  cout << "MOD " << (a % b) << endl;
  cout << "NEG " << (-a) << endl;
  cout << "NOT " << (!0) << (!1) << endl;
  cout << "CMP " << (a == 7) << (a != 7) << (b < a) << (a > b) << (b <= 3) << (a >= 7) << endl;
  cout << "STR " << (s == "abc") << (s != "x") << (s < "abd") << (s > "abb") << endl;
  string s2 = s + "def";
  cout << "CAT " << s2 << endl;
  double d3 = d1 + d2;
  cout << "DBL " << d3 << endl;

  int sum = 0;
  for (int i = 1; i <= 10; i++) {
    if (i % 2 == 0) continue;
    sum += i;
  }
  cout << "FOR " << sum << endl;

  int k = 0;
  while (k < 5) k++;
  cout << "WHILE " << k << endl;

  int br = 0;
  for (int i = 0; i < 10; i++) {
    if (i == 3) break;
    br++;
  }
  cout << "BREAK " << br << endl;

  int t = (a > b) ? 1 : 2;
  cout << "TERN " << t << endl;

  int logic = 0;
  if (a > 0 && b > 0) logic = logic + 1;
  if (a < 0 || b > 0) logic = logic + 10;
  cout << "LOGIC " << logic << endl;

  g0 = g0 + 1;
  cout << "GLOB " << g0 << endl;
  gs = gs + "!";
  cout << "GSTR " << gs << endl;
  ga[2] = 33;
  cout << "GARR " << ga[2] << endl;
  cout << "GARR0 " << ga[0] << ga[3] << endl;

  int la[3] = {1, 2, 3};
  la[1] = la[0] + 10;
  cout << "LARR " << la[1] << endl;
  int keep = (la[2] = 77);
  cout << "KEEPL " << keep << " " << la[2] << endl;
  int keepg = (ga[1] = 22);
  cout << "KEEPG " << keepg << " " << ga[1] << endl;

  cout << "CALL " << add3(1, 2, 3) << endl;
  cout << "FIB " << fib(10) << endl;

  int z = (a = 9) + 1;
  cout << "DUP " << z << " " << a << endl;
  a + b;

  int x = 0;
  string in = "";
  cout << "IN: ";
  cin >> x;
  cin >> in;
  cout << "GOT " << x << " " << in << endl;
  return 0;
}
