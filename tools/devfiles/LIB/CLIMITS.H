// Mini_OS MiniC++ climits / cstdint 常量（B:\LIB\CLIMITS.H）
// 用法：#include <climits>   （C 风格：#include <limits.h>；<cstdint> 也映射到本文件）
//
// MiniC++ 的 int / long / unsigned / size_t 在 VM 里都是 64 位有符号整数
// （VVal::I 存 long long，范围 -2^63 .. 2^63-1）。下面同时给出 32 位与 64 位常量：
//   CHAR_BIT  SCHAR_MAX  SCHAR_MIN  UCHAR_MAX
//   SHRT_MAX  SHRT_MIN   USHRT_MAX
//   INT_MAX   INT_MIN    UINT_MAX
//   LONG_MAX  LONG_MIN   ULONG_MAX  LLONG_MAX  LLONG_MIN
//   INT8_MAX  INT16_MAX  INT32_MAX  INT64_MAX

const int CHAR_BIT = 8;
const int SCHAR_MAX = 127;
const int SCHAR_MIN = -128;
const int UCHAR_MAX = 255;
const int SHRT_MAX = 32767;
const int SHRT_MIN = -32768;
const int USHRT_MAX = 65535;
const int INT_MAX = 2147483647;
const int INT_MIN = -2147483647 - 1;
const int UINT_MAX = 4294967295;
const int LONG_MAX = 9223372036854775807;
const int LONG_MIN = -9223372036854775807 - 1;
const int ULONG_MAX = 9223372036854775807;
const int LLONG_MAX = 9223372036854775807;
const int LLONG_MIN = -9223372036854775807 - 1;
const int INT8_MAX = 127;
const int INT16_MAX = 32767;
const int INT32_MAX = 2147483647;
const int INT64_MAX = 9223372036854775807;
