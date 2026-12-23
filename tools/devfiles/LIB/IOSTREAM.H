// Mini_OS MiniC++ iostream 头文件（B:\LIB\IOSTREAM.H）
// 用法：#include <iostream>
//
// 语言内建（不需要头文件也支持）：
//   cout / std::cout << 值 ...       输出；std::endl 换行
//   cin  / std::cin  >> 变量 ...     读输入（int 读整数，string 读一个词）
//
// 本文件提供常用封装（参数类型只是写法，实际按运行时值处理，int/double/string 都能传）：
//   print(x)      输出 x，不换行
//   println(x)    输出 x 并换行
//   newline()     只换行
//   read_int()    读一个整数
//   read_str()    读一个词（字符串）
// 整行读取是编译器内建：string s = readline();  （带回显与退格，不含换行符）

void print(int x) {
  cout << x;
}

void println(int x) {
  cout << x << endl;
}

void newline() {
  cout << endl;
}

int read_int() {
  int x;
  cin >> x;
  return x;
}

string read_str() {
  string s;
  cin >> s;
  return s;
}

// 整行读取（读到回车；带回显与退格，返回值不含换行符）
string read_line() {
  return readline();
}
