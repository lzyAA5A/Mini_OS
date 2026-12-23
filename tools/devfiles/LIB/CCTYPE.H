// Mini_OS MiniC++ cctype ????B:\LIB\CCTYPE.H?
// ???#include <cctype>       ?C ???#include <ctype.h>?
//
// ???????????? MiniC++ ?????? int ?????
//   isdigit(c) isalpha(c) isalnum(c) isspace(c) isupper(c) islower(c)
//   ispunct(c) isxdigit(c) toupper(c) tolower(c)
// MiniC++ ? char ?????'A' == 65????????????????
// schar(s, i)????? -1??????????? <string> ? str_upper/str_lower?

bool isdigit(int c) {
  return c >= 48 && c <= 57;
}

bool isalpha(int c) {
  if (c >= 65 && c <= 90) return true;
  if (c >= 97 && c <= 122) return true;
  return false;
}

bool isalnum(int c) {
  if (c >= 48 && c <= 57) return true;
  if (c >= 65 && c <= 90) return true;
  if (c >= 97 && c <= 122) return true;
  return false;
}

bool isspace(int c) {
  if (c == 32) return true;
  if (c >= 9 && c <= 13) return true;
  return false;
}

bool isupper(int c) {
  return c >= 65 && c <= 90;
}

bool islower(int c) {
  return c >= 97 && c <= 122;
}

bool ispunct(int c) {
  if (c >= 33 && c <= 47) return true;
  if (c >= 58 && c <= 64) return true;
  if (c >= 91 && c <= 96) return true;
  if (c >= 123 && c <= 126) return true;
  return false;
}

bool isxdigit(int c) {
  if (c >= 48 && c <= 57) return true;
  if (c >= 65 && c <= 70) return true;
  if (c >= 97 && c <= 102) return true;
  return false;
}

int toupper(int c) {
  if (c >= 97 && c <= 122) return c - 32;
  return c;
}

int tolower(int c) {
  if (c >= 65 && c <= 90) return c + 32;
  return c;
}
