// Mini_OS MiniC++ string 头文件（B:\LIB\STRING.H）
// 用法：#include <string>      （C 风格 #include <string.h> 也包含本文件）
//
// MiniC++ 的 string 是内建类型（不可变字节串；支持 + 拼接，== != < > <= >= 比较）。
// 编译器内建（无需头文件）：slen(s) schar(s,i) chr(c) ssub(s,st,n) sfind(s,sub) sprintf(fmt,...)
// C 风格函数（strlen/strcmp/strcat/strchr/strstr/strrev ...）来自 <cstring>。
//
// 本文件提供的封装：
//   to_string(x)            整数 → 字符串
//   to_string_f(x, prec)    double → 字符串（小数位数 prec，夹取 0..6）
//   str_upper(s)  str_lower(s)  str_trim(s)  str_ltrim(s)  str_rtrim(s)
//   str_repeat(s, n)        s 重复 n 次
//   str_replace(s, a, b)    把 s 里所有 a 替换成 b
//   starts_with(s, p)  ends_with(s, p)  str_contains(s, sub)
//   str_pad_left(s, w, ch)  str_pad_right(s, w, ch)   左侧/右侧补齐到宽度 w
//   str_count(s, sub)       出现次数
//   str_truncate(s, n)      取前 n 个字符
//   str_capitalize(s)       首字母大写 + 其余小写
//   str_swapcase(s)         大小写互换
//   str_insert(s, pos, ins) 在 pos 处插入 ins
//   str_remove(s, sub)      删除所有 sub
#include <cstring>

string to_string(int x) {
  return sprintf("%d", x);
}

string to_string_f(double x, int prec) {
  if (prec < 0) prec = 0;
  if (prec > 6) prec = 6;
  string f = "%." + to_string(prec) + "f";
  return sprintf(f, x);
}

string str_upper(string s) {
  string r = "";
  int i = 0;
  int n = slen(s);
  while (i < n) {
    int c = schar(s, i);
    if (c >= 97 && c <= 122) c = c - 32;
    r = r + chr(c);
    i = i + 1;
  }
  return r;
}

string str_lower(string s) {
  string r = "";
  int i = 0;
  int n = slen(s);
  while (i < n) {
    int c = schar(s, i);
    if (c >= 65 && c <= 90) c = c + 32;
    r = r + chr(c);
    i = i + 1;
  }
  return r;
}

int str_isws(int c) {
  if (c == 32) return 1;
  if (c >= 9 && c <= 13) return 1;
  return 0;
}

string str_ltrim(string s) {
  int i = 0;
  int n = slen(s);
  while (i < n && str_isws(schar(s, i)) != 0) i = i + 1;
  if (i >= n) return "";
  return ssub(s, i, n - i);
}

string str_rtrim(string s) {
  int n = slen(s);
  while (n > 0 && str_isws(schar(s, n - 1)) != 0) n = n - 1;
  if (n <= 0) return "";
  return ssub(s, 0, n);
}

string str_trim(string s) {
  return str_rtrim(str_ltrim(s));
}

string str_repeat(string s, int n) {
  string r = "";
  int i = 0;
  while (i < n) {
    r = r + s;
    i = i + 1;
  }
  return r;
}

string str_replace(string s, string from, string to) {
  int fl = slen(from);
  if (fl <= 0) return s;
  string r = "";
  int i = 0;
  int n = slen(s);
  while (i < n) {
    int k = sfind(ssub(s, i, n - i), from);
    if (k < 0) {
      r = r + ssub(s, i, n - i);
      break;
    }
    r = r + ssub(s, i, k) + to;
    i = i + k + fl;
  }
  return r;
}

bool starts_with(string s, string p) {
  int n = slen(p);
  if (n > slen(s)) return false;
  return ssub(s, 0, n) == p;
}

bool ends_with(string s, string p) {
  int n = slen(p);
  int m = slen(s);
  if (n > m) return false;
  return ssub(s, m - n, n) == p;
}

bool str_contains(string s, string sub) {
  return sfind(s, sub) >= 0;
}

string str_pad_left(string s, int width, string pad) {
  if (slen(pad) <= 0) return s;
  string ch = ssub(pad, 0, 1);
  string r = s;
  while (slen(r) < width) r = ch + r;
  return r;
}

string str_pad_right(string s, int width, string pad) {
  if (slen(pad) <= 0) return s;
  string ch = ssub(pad, 0, 1);
  string r = s;
  while (slen(r) < width) r = r + ch;
  return r;
}

int str_count(string s, string sub) {
  int fl = slen(sub);
  if (fl <= 0) return 0;
  int n = slen(s);
  int i = 0;
  int c = 0;
  while (i + fl <= n) {
    if (sfind(ssub(s, i, fl), sub) == 0) {
      c = c + 1;
      i = i + fl;
    } else {
      i = i + 1;
    }
  }
  return c;
}

string str_truncate(string s, int n) {
  if (n <= 0) return "";
  if (n >= slen(s)) return s;
  return ssub(s, 0, n);
}

string str_capitalize(string s) {
  int n = slen(s);
  if (n == 0) return "";
  int c = schar(s, 0);
  if (c >= 97 && c <= 122) c = c - 32;
  return chr(c) + str_lower(ssub(s, 1, n - 1));
}

string str_swapcase(string s) {
  string r = "";
  int i = 0;
  int n = slen(s);
  while (i < n) {
    int c = schar(s, i);
    if (c >= 97 && c <= 122) c = c - 32;
    else if (c >= 65 && c <= 90) c = c + 32;
    r = r + chr(c);
    i = i + 1;
  }
  return r;
}

string str_insert(string s, int pos, string ins) {
  int n = slen(s);
  if (pos < 0) pos = 0;
  if (pos > n) pos = n;
  return ssub(s, 0, pos) + ins + ssub(s, pos, n - pos);
}

string str_remove(string s, string sub) {
  return str_replace(s, sub, "");
}
