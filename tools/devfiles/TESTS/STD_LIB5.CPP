# minver:1.0 mem:1024KB
// Mini_OS stdlib 扩展三：<string> 新增函数 + <iostream>/<cstdio>
#include <iostream>
#include <cstdio>
#include <string>

int main() {
  cout << "padl [" << str_pad_left("7", 3, "0") << "]" << endl;
  cout << "padr [" << str_pad_right("ab", 5, ".") << "]" << endl;
  cout << "count " << str_count("banana", "an") << " " << str_count("aaaa", "aa") << endl;
  cout << "trunc [" << str_truncate("hello", 3) << "] [" << str_truncate("hi", 9) << "]" << endl;
  cout << "cap [" << str_capitalize("hELLO") << "] [" << str_capitalize("") << "]" << endl;
  cout << "swap [" << str_swapcase("aBcD xY") << "]" << endl;
  cout << "ins [" << str_insert("helo", 2, "l") << "] [" << str_insert("hi", 99, "!") << "]" << endl;
  cout << "rem [" << str_remove("a-b-c", "-") << "]" << endl;
  printf("printf_ok %s\n", str_pad_left("9", 2, "0"));
  string ln = read_line();
  cout << "line [" << ln << "]" << endl;
  return 0;
}
