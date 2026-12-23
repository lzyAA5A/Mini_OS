// Mini_OS MiniC++ cstdio 头文件（B:\LIB\CSTDIO.H）
// 用法：#include <cstdio>      （C 风格：#include <stdio.h>）
//
// 编译器内建：
//   printf(fmt, ...)   格式：%d %i %u %x %X %c %s %f %F %e %E %g %G %%
//                      可带标志 - + 0 #、宽度、.精度（如 %5d %-8s %.2f %04x）
//                      返回输出的字符数；%s 需要字符串，%d/%x/%c 需要整数，%f/%g/%e 需要数值
//   sprintf(fmt, ...)  同 printf 的格式，但不输出——返回拼好的字符串（1..8 个实参）
//   getchar()          读一个按键字符，返回 int：普通字符=ASCII，回车=10，退格=8（带回显）
//   readline()         读一整行（不带换行符；见 <iostream> 的 read_line() 包装）
//
// 本文件提供：
//   puts(s)            输出字符串并换行（返回 0）
//   putchar(c)         输出一个字符（返回该字符）
// 说明：MiniC++ 没有文件指针，fopen/fprintf 不提供。

int puts(string s) {
  cout << s << endl;
  return 0;
}

int putchar(int c) {
  printf("%c", c);
  return c;
}
