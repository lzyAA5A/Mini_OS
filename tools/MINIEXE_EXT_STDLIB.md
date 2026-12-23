# MINIEXE 标准库扩展（iostream / cstdio / cmath / algorithm）

目标：让 MiniC++ 程序能真正使用 `#include <iostream>` `<cstdio>` `<cmath>` `<algorithm>`
里的常用接口。做法：
- 四个头文件是 SD 卡 `B:\LIB\` 上的普通 MiniC++ 源码文件（`tools/devfiles/LIB/` 为源，部署到 `B:\LIB\`）。
- 语言/VM 扩展少量内建函数（新 opcode），因为子集语言没有 varargs、没有指针/引用、没有字符串索引/转换。
- 编译器有两份实现，必须行为一致：
  - `tools/cc_mini.py`（Python/MiniPython 版，设备上以 `B:\BIN\CC.PY` 运行，支持 #include）
  - `F:\1231\Mini_OS\src\compiler.cpp`（C++ 版，SD 缺 CC.PY 时的回退编译器；忽略 # 行，不支持 include）
- 参考执行器：`tools/vm_sim.py`（PC 端 MINIEXE1 参考 VM，行为须与 `compiler.cpp` 的 `vm_proc_entry` 一致）。

## 1. 新 opcode（追加在 OP_HALT = 38 之后，旧 1..38 不变）

| 编号 | 名字 | 操作数 | 栈效果 |
|---|---|---|---|
| 39 | OP_PRINTF | u8 argc | 弹出 argc 个值：args[0]=格式串(string)，args[1..]=值；按格式输出到终端（不自动换行）；压入 int = 输出字节数 |
| 40 | OP_MATH1 | u8 fn | 弹 1 个值（vmNum→double）；压入 double 结果 |
| 41 | OP_MATH2 | u8 fn | 弹 b 再弹 a（double）；压入 double 结果 |
| 42 | OP_GETCHAR | 无 | 等一个按键；char→int(ch)，Enter→10，退格→8（带终端回显）；压入 int |
| 43 | OP_READLINE | 无 | 读一整行（带终端回显与退格编辑，与现有 nextInputToken 的行读取循环同款）；压入 string（不含换行） |
| 44 | OP_ASORT | u8 kind, u16 base | 弹 n(int)；就地升序排序数组 [base, base+n)（kind: 0=当前帧 locals，1=globals）；压入 int 0 |
| 45 | OP_AREV | u8 kind, u16 base | 弹 n(int)；就地反转；压入 int 0 |
| 46 | OP_AFIND | u8 kind, u16 base | 栈上先 n 后 key（key 在栈顶）；弹 key 再弹 n；找第一个 vmEq 元素；压入 int 下标或 -1 |
| 47 | OP_SLEN | 无 | 弹 string → 压 int 长度；非 string 报 `slen: expected string` |
| 48 | OP_SCHAR | 无 | 弹 idx(int)、弹 s(string) → 压 int 字符码（越界 -1；`schar: index must be int`） |
| 49 | OP_SCHR | 无 | 弹数值 → 压 1 字节 string（1..255；0/越界 → 空串） |
| 50 | OP_SSUB | 无 | 弹 len、弹 start、弹 s → 压子串（夹取范围；len>24 计费；`ssub: start/len must be int`） |
| 51 | OP_SFIND | 无 | 弹 sub、弹 s → 压 int 下标或 -1 |
| 52 | OP_SPRINTF | u8 argc | 同 OP_PRINTF 的格式引擎，但结果压 string（不输出）；>24 计费；错误 `sprintf: bad arg count` / `missing sprintf arguments` |
| 53 | OP_TIME | u8 fn | fn0：压 int 开机毫秒（`esp_timer_get_time()/1000`）；fn1：弹数值 ms（>0 时 `vTaskDelay`），压 int 0（语句表达式会被 POP） |
| 54 | OP_RAND | u8 fn | fn0：`s_vm_rand = s_vm_rand*1103515245u + 12345u`，压 `(s_vm_rand>>16)&0x7FFF`（默认种子 1，与 vm_sim 同算法）；fn1：弹 seed 写入状态，压 int 0 |
| 55 | OP_ARRRED | u8 fn(0 sum,1 count,2 min,3 max), u8 kind, u16 base | fn0/2/3 弹 n；fn1 弹 key 再弹 n；范围检查 `<name>: range out of bounds`；sum 全 int→int 否则 double；count 用 vmEq；min/max 用 vmCmp（`arrmax: mixed types`），n≤0 → `<name>: empty array`；结果压栈 |

操作数编码：u8 单字节；u16 小端（同 readU16）。

OP_MATH1 的 fn 编号：
0 sqrt, 1 fabs, 2 floor, 3 ceil, 4 round, 5 trunc, 6 sin, 7 cos, 8 tan,
9 asin, 10 acos, 11 atan, 12 exp, 13 log, 14 log10, 15 sinh, 16 cosh, 17 tanh, 18 log2, 19 cbrt

OP_MATH2 的 fn 编号：
0 pow(a,b), 1 fmod(a,b), 2 atan2(a,b)  （a 是第一个实参，即 C 的 atan2(y,x) 的 y）

VM 错误消息（C++ 与 vm_sim 尽量一致）：
- "printf: format not a string"（args[0] 不是 string）
- "printf: not enough arguments"
- "printf: bad format specifier"
- "printf: %s expects string"
- "sort: range out of bounds" / "reverse: range out of bounds" / "find: range out of bounds"
- "sort: mixed types"（元素既有数值又有字符串）
- 长度/负 n 也要报 range out of bounds；n=0 合法。

排序/查找比较规则：
- 两个都是 string → 字典序；
- 两个都是数值（int/double 可混）→ 按 double 比较；
- 其它（混合）→ 报 "sort: mixed types"（find 不比较大小；find 用 vmEq，找不到类型不匹配就是 false）。

## 2. printf 格式支持

格式串是字节串（latin-1）。逐字节扫描：
- 普通字节原样输出。
- `%%` → 输出 '%'。
- `%` 后依次：可选 flags（`- + 0 #` 空格 任意个）、可选 width（数字，最多 3 位）、可选 `.` + 数字（精度，最多 3 位）、可选长度修饰符（`l h z j t L` 任意个，忽略）、转换字符：
  - `d` `i` → 整数（int，按 long long 打印）；`%d` 遇到 double 先截断为 long long
  - `u` → 无符号（unsigned long long）
  - `x` `X` → 十六进制
  - `c` → 单个字符（取整数值的低 8 位）
  - `s` → 字符串（必须是 VVal::S / ('s', str)；支持精度截断 `%.3s`、宽度与 `-`）
  - `f` `F` `e` `E` `g` `G` → double（int 也接受，转 double）
  - 其它字符 → 报 "printf: bad format specifier"
- 参数不够 → "printf: not enough arguments"（多余参数忽略）
- 返回输出总字节数（int）

实现提示（C++）：为每个转换拼一个小的 snprintf 子格式 `%<flags><width>.<prec><len><conv>` 并调用 snprintf，
缓冲 >= 1200 字节；`s` 用 `std::string::c_str()`；逐个 term_putc 输出并在结尾 term_flush。
（不要把用户字符串当格式串直接 snprintf。）

## 3. 编译器内建函数（CALL 识别，用户自定义同名函数优先）

在 EK_CALL / CExpr::CALL 代码生成里，若函数名不在用户函数表里，则查内建表：

- `printf(a0, ...)` : 1..8 个实参（0 个或 >8 → 编译错误 "printf needs 1..8 arguments"），依次求值所有实参，em(OP_PRINTF) + u8 argc
- 一元数学：`sqrt fabs floor ceil round trunc sin cos tan asin acos atan exp log log10`
  → 必须 1 个实参（否则 "<name> needs 1 argument"），求值后 OP_MATH1 + fn
- 二元数学：`pow fmod atan2`
  → 必须 2 个实参（否则 "<name> needs 2 arguments"），依次求值后 OP_MATH2 + fn
- `getchar()` : 0 个实参（否则 "getchar takes no arguments"）→ OP_GETCHAR
- `readline()` : 0 个实参（否则 "readline takes no arguments"）→ OP_READLINE
- `sort(arr, n)` : 2 个实参，第一个实参必须是当前作用域里已声明数组的**名字**（EK_IDENT 且 lookup 到 isArray）：
  - 未声明 → "undeclared array: <name>"；不是数组 → "not an array: <name>"；参数个数不对 → "sort needs 2 arguments"
  - genExpr(n) → OP_ASORT + u8 kind + u16 base（kind = isGlobal?1:0）
- `reverse(arr, n)` : 同 sort，→ OP_AREV；参数个数不对 → "reverse needs 2 arguments"
- `find(arr, n, key)` : 3 个实参，第一个是数组名；genExpr(n); genExpr(key); → OP_AFIND + kind + base；
  参数个数不对 → "find needs 3 arguments"
- **新增（扩展二，opcode 47..55）**：
  - `sprintf(a0, ...)`：1..8 实参 → OP_SPRINTF argc（`sprintf needs 1..8 arguments`）
  - 一元数学新增 `sinh cosh tanh log2 cbrt` → OP_MATH1 fn 15..19
  - `slen(s)` 1 参（`slen needs 1 argument`）、`chr(c)` 1 参、`schar(s,i)`/`sfind(s,sub)` 2 参（`<name> needs 2 arguments`）、`ssub(s,st,n)` 3 参
  - `millis()` 0 参（`millis takes no arguments`）→ OP_TIME 0；`delay(ms)` 1 参（`delay needs 1 argument`）→ genExpr + OP_TIME 1
  - `rand()` 0 参（`rand takes no arguments`）→ OP_RAND 0；`srand(seed)` 1 参 → genExpr + OP_RAND 1
  - `arrsum(a,n)`/`arrmin(a,n)`/`arrmax(a,n)` 2 参、`arrcount(a,n,key)` 3 参 → OP_ARRRED fn 0..3 + u8 kind + u16 base；第一个实参必须是数组名（同 sort 的错误文案）
  - `exit(code)`：genExpr + OP_HALT（栈顶作退出码）
  - `assert(cond)`：genExpr; JNZ pass; PUSH_STR "Assertion failed (line N)\n"; OP_PRINT; PUSH_I64 1; OP_HALT; pass: PUSH_I64 0（N 为编译期 token 行号）
- 栈平衡：表达式语句（`Stmt::EXPR`）后总跟 `OP_POP`，所以无返回值的内建（`delay`/`srand`）也要压一个 0；`assert` 通过路径压 0；`exit` 路径 HALT 不返回。
- 注意：数组实参不参与求值。`sort` 等只能用于"直接写着数组名"的调用（如 `sort(a, 5)`），
  不能把数组传给用户函数（语言本来就不支持数组参数）。
- 若用户自己定义了同名函数（函数表里有），走普通 CALL 路径。

## 4. #include 解析（只改 cc_mini.py；compiler.cpp 仍忽略 # 行）

`do_include(nm, cl, dirp, depth)` 新规则：
1. 候选文件列表（按顺序，存在即用）：
   - 若 cl == `"`：`dirp + nm`；然后 `dirp + nm + ".H"`（nm 没有 '.' 时）
   - **若 nm 以 `.h`/`.H` 结尾：先试 `B:\LIB\c<nm>` 与 `A:\LIB\c<nm>`（C 前缀头：CSTRING.H / CCTYPE.H / CSTDIO.H / CMATH.H / CTIME.H / CLIMITS.H / CASSERT.H / CSTDINT.H）**——这样 `<string.h>` 拿到 C 函数（CSTRING.H，11 函数），`<string>` 拿到 C++ 封装（STRING.H，含 `#include <cstring>`，23 函数）
   - `B:\LIB\` + nm；若 nm 没有 '.'，再试 `B:\LIB\` + nm + `.H`
   - `A:\LIB\` + nm；若 nm 没有 '.'，再试 `A:\LIB\` + nm + `.H`
2. 找到文件后做 **include-once**：用一个全局列表 `INC_SEEN`（MiniPython 列表，存小写化后的候选路径字符串）记录；已包含过就直接 return（不要再次 preprocess）。
   把 key 加入 `INC_SEEN` 后再 `preprocess(read_text(path), dir_of(path), depth + 1)`。
3. 全部候选都找不到时：若 `is_builtin_hdr(nm)` 为真 → 直接 return（兼容旧程序，例如没有 LIB 文件时的 `<vector>`）；否则报错
   `Compile error: include file not found: <nm>`（与现在一致）。
4. 嵌套深度上限保持 depth >= 8 报 "Compile error: include nesting too deep: <nm>"。

注意：`<iostream>`、`<cstdio>`、`<cmath>`、`<algorithm>`、`<cstring>`、`<string>`、`<cctype>`、`<cstdlib>`、`<ctime>`、`<climits>`、`<cassert>`、`<cstdint>` 以及 `.h` 变体都在 `BUILTIN_HDRS` 里（文件缺失时忽略）；只要 `B:\LIB\` 里有对应 `.H` 文件就会真被包含。`<vector>`、`<std.h>` 等仍忽略（没有文件）。

## 5. 头文件内容（由主 agent 写，位于 tools/devfiles/LIB/；子 agent 只要让测试通过）

- `IOSTREAM.H`：`print(x)` `println(x)` `newline()` `read_int()` `read_str()`（纯 MiniC++ 源码）；
  注释说明 `cout <<` / `cin >>` / `endl` 内建，`string s = readline();` 是编译器内建。
- `CSTDIO.H`：`puts(s)` `putchar(c)`（纯源码）；注释说明 `printf` / `getchar` 内建。
- `CMATH.H`：`abs(x)` `hypot(a,b)` `deg2rad/rad2deg`（纯源码）；注释列出一元/二元数学内建。
- `ALGORITHM.H`：`min(a,b)` `max(a,b)` `clamp(x,lo,hi)`（纯源码）；注释说明 `sort/reverse/find` 内建。
- `MINILIB.H`：`#include <cmath>` + `#include <algorithm>`，然后只保留 gcd/pow_i/isqrt/sum_to/is_prime/cmp_int
  （abs/min/max 移到 cmath/algorithm，避免重复定义）。

## 6. vm_sim.py 对齐

- 常量范围扩到 46，OPNAMES 增加 8 个名字，disasm 支持新 opcode 的操作数长度：
  PRINTF = 2 字节（op+u8）；MATH1/MATH2 = 2 字节（op+u8）；GETCHAR/READLINE = 1 字节；
  ASORT/AREV/AFIND = 4 字节（op+u8 kind+u16 base）。
- --cover 的 MISSING 从 range(1, 39) 改成 range(1, 47)。
- printf 用 Python 的 % 运算符实现拼子格式；错误消息同 §1/§2。
- getchar/readline 在 sim 里从 `stdin_lines` 取字符流（每行补一个 '\n'），不回显、不处理退格（sim 没有终端）。
- sort/reverse/find 比较规则同 §1（用现成的 vm_eq；新写 vcmp）。

## 7. cc_test.py

- `ALL_OPS` 追加 8 个名字；覆盖率检查 range(1, 39) → range(1, 47)；**扩展二**：`ALL_OPS` 再追加 9 个（SLEN SCHAR SCHR SSUB SFIND SPRINTF TIME RAND ARRRED），`NOPCODES=55`，覆盖率 range(1, 56)。
- 新增 cctests（扩展一：t30..t34 / e30..e32；**扩展二**：t35_cstring.cpp、t36_string.cpp、t37_cctype.cpp、t38_cstdlib.cpp、t39_ctime.cpp、t40_assert.cpp（EXIT 1 + 输出行）、t41_arrred.cpp、t42_math3.cpp、t43_sprintf.cpp、t44_exit.cpp（EXIT 7）、e33_arrsum_arg.cpp、e34_arrred_args.cpp、e35_sprintf_args.cpp）。
  - `t30_cmath.cpp`：`#include <cmath>` 的 sqrt/fabs/floor/ceil/round/trunc/fmod/pow/atan2/exp/log/log10 及一两个 sin/cos/tan
    （用 printf/整数换算对期望值做近似断言，或直接比较 `1000*sqrt(2)` 四舍五入后的整数）
  - `t31_cstdio.cpp`：printf 各种格式（%d %s %f %.2f %5d %-5s %x %X %c %% 宽度/精度/返回值）
  - `t32_algorithm.cpp`：`#include <algorithm>`，min/max/clamp/sort（升序，数值与字符串数组）/reverse/find（命中与 -1）
  - `t33_iostream.cpp`：print/println/newline/read_int/read_str/readline（STDIN 输入；readline 不能被 cin>> 的 token 缓冲干扰）
  - `t34_math_stdlib.cpp`：`#include <minilib.h>` 同时用到 cmath/algorithm 的 abs/min/max 与 gcd 等（验证 include 去重 & 兼容）
  - 错误用例：`e30_printf_args.cpp`（printf() 0 参数→COMPILE_ERROR）、`e31_sort_arg.cpp`（sort(5, 3) → COMPILE_ERROR）、
    `e32_pow_args.cpp`（pow(1) → COMPILE_ERROR）
- 保证 `python cc_test.py`、`--pyb`、`--compare` 全绿，opcode coverage 46/46（由新测试执行到 39..46）。
- 运行方式（Windows）：`C:\Users\asus\AppData\Local\Programs\Python\Python310\python.exe tools\cc_test.py`（cwd=tools 或加路径参数都行）。

## 8. 子 agent 交付物

1. `tools/cc_mini.py` 更新 + `python tools/pycomp.py tools/cc_mini.py` 重新生成 `tools/cc_mini.pyb`
   并更新 `tools/devfiles/BIN/CC.PY`、`tools/devfiles/BIN/CC.PYB`（若目录里有）。
   注意 cc_mini 保持 MiniPython 子集 + 内存预算（`# minver:1.0 mem:1024KB`），跑 `pyb_measure.py` / `cc_heap.py` 确认不爆。
2. `tools/vm_sim.py` 更新。
3. `tools/cc_test.py` 更新 + 新 cctests。
4. 报告：测试命令与通过数（source / --pyb / --compare / coverage）。

## 9. 主 agent 并行做

- `src/compiler.cpp`：Op enum、VM 实现（§1/§2/§6 的 C++ 语义）、C++ 回退编译器的 CALL 内建（§3）。
- `tools/devfiles/LIB/*.H` 头文件（§5）。
- 设备构建、上传（`B:\LIB\*.H`、`B:\BIN\CC.PY`）、真实设备测试。

## 10. 扩展二（第二批头文件，opcode 47..55）

新增头文件（`tools/devfiles/LIB/` → `B:\LIB\`）：

| 文件 | C++ 头名 | 内容要点 |
|---|---|---|
| `CSTRING.H` | `<cstring>` / `<string.h>` | C 风格：strlen strcmp strncmp strcat strchr strrchr strstr strrev strsub strdup（全部用内建 slen/schar/chr/ssub/sfind 实现） |
| `STRING.H` | `<string>`（也匹配 `<string.h>` 若 C 前缀找不到） | `#include <cstring>` + to_string/to_string_f/str_upper/str_lower/str_trim/str_ltrim/str_rtrim/str_repeat/str_replace/starts_with/ends_with/str_contains |
| `CCTYPE.H` | `<cctype>` / `<ctype.h>` | isdigit isalpha isalnum isspace isupper islower ispunct isxdigit toupper tolower（int 字符码） |
| `CSTDLIB.H` | `<cstdlib>` / `<stdlib.h>` | atoi atof rand_range rand_int（内建 rand/srand/exit） |
| `CTIME.H` | `<ctime>` / `<time.h>` | seconds sleep_ms seconds_since（内建 millis/delay） |
| `CLIMITS.H` | `<climits>` / `<limits.h>` / `<cstdint>` | 常量 CHAR_BIT/SCHAR_*/UCHAR_MAX/SHRT_*/USHRT_MAX/INT_*/UINT_MAX/LONG_*/ULONG_MAX/LLONG_*/INT8_MAX..INT64_MAX |
| `CASSERT.H` | `<cassert>` | 仅注释（assert 是编译器内建） |
| `CSTDINT.H` | `<cstdint>` | 仅注释（无 typedef，int 即 64 位） |

- 新增内建见 §3 的"扩展二"小节；`printf` 格式引擎改为 `vmDoPrintf(argv, std::string *out)`（`out==nullptr` → 终端，否则拼字符串 → `OP_SPRINTF`）。
- **未用函数剔除**（`cc_mini.py`）：`EK_CALL` 的 `FUQQ.append(fid)` + driver 以 `main` 为根的工作队列，`p_funcbody` 只跑可达函数；其余函数发 stub（`PUSH_I64 0; RET`，`slots=0`，`FINT[fid*6+4]` 指向 stub）。函数表合并为 `FINT`（每函数 6 int：line/param0/bodyP/bodyL/enter/slots）。
- **编译期内存**：`pyb_sim --heap`（`VALUE=80`）估算峰值 `STD_STR2`≈173KB、`STD_LIB2`≈159KB、`STD_CHDR`（C 前缀解析后 30 函数）≈164KB；设备编译期可用堆 ≈175KB，>约 40 个头文件函数可能 `out of memory (heap)`。优化方向：减少头文件数量 / 不 include 不必要的头 / 把函数写成源文件内函数；进一步可做的还有把 `EX_*`/`VNAME` 池改成更紧的数字打包。
- 测试：`cc_test.py` 74 项（t01..t44, e01..e35）+ `--pyb` + `--compare` 全过，55/55 opcode；设备 `STD_STR2/STD_LIB2/STD_CHDR/STD_ASSERT` 全过（`serial_std2b.log`）。
