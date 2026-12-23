// Mini_OS MiniC++ cstring 头文件（B:\LIB\CSTRING.H）
// 用法：#include <cstring>      （C 风格：#include <string.h>）
//
// 编译器内建字符串函数（无需头文件也支持，见 <string>）：
//   slen(s)         字符串长度
//   schar(s, i)     第 i 个字节的字符码（越界返回 -1）
//   chr(c)          字符码 → 1 字节字符串（c 为 0 或越界 → 空串）
//   ssub(s, st, n)  子串：从下标 st 起 n 个字节（自动夹取范围）
//   sfind(s, sub)   子串第一次出现的位置；找不到返回 -1
//
// 本文件提供 C 风格封装：
//   strlen(s)  strcmp(a, b)  strncmp(a, b, n)  strcat(a, b)
//   strchr(s, c)  strrchr(s, c)  strstr(s, sub)
//   strrev(s)  strsub(s, st, n)  strdup(s)

int strlen(string s) {
  return slen(s);
}

int strcmp(string a, string b) {
  if (a < b) return -1;
  if (a > b) return 1;
  return 0;
}

int strncmp(string a, string b, int n) {
  string x = ssub(a, 0, n);
  string y = ssub(b, 0, n);
  if (x < y) return -1;
  if (x > y) return 1;
  return 0;
}

string strcat(string a, string b) {
  return a + b;
}

int strchr(string s, int c) {
  int i = 0;
  int n = slen(s);
  while (i < n) {
    if (schar(s, i) == c) return i;
    i = i + 1;
  }
  return -1;
}

int strrchr(string s, int c) {
  int i = slen(s) - 1;
  while (i >= 0) {
    if (schar(s, i) == c) return i;
    i = i - 1;
  }
  return -1;
}

int strstr(string s, string sub) {
  return sfind(s, sub);
}

string strrev(string s) {
  string r = "";
  int i = slen(s) - 1;
  while (i >= 0) {
    r = r + chr(schar(s, i));
    i = i - 1;
  }
  return r;
}

string strsub(string s, int st, int n) {
  return ssub(s, st, n);
}

string strdup(string s) {
  return s;
}
