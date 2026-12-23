# Mini_OS 项目介绍

> 一台跑在 **M5Stack Cardputer** 上的自研迷你操作系统：一切皆文件、声明式软内存、DOS 风格命令行、内置编辑器 / 批处理 / MicroPython 风格解释器 / C++11 子集编译器。

相关文档：

- 开发文档（架构、模块 API、字节码、扩展与排错）：[DEVDOC.md](DEVDOC.md)
- 使用手册 / 完整功能清单 / 实测记录：[README.md](README.md)

---

## 1. 这是什么

**Mini_OS** 是为 M5Stack Cardputer（ESP32-S3FN8，8MB Flash，无 PSRAM，240×135 屏，TCA8418 键盘）编写的一套**从 shell 到文件系统、进程内存、内置语言工具链全部自研**的迷你系统，基于 Arduino-ESP32 框架（内含 ESP-IDF）运行。

它不追求成为完整的嵌入式 Linux，而是用很小的代码量把一套**自洽、可上机、可演示**的“小机器”体验做完整：

- 开机直接进命令行提示符 **`A:\>`**，命令风格接近 DOS；
- 磁盘是文件系统，屏幕、键盘/串口、内存等硬件能力也抽象成**文件**（`A:\dev\*`）；
- 每个可执行文件在开头**自己申明**最低系统版本与内存需求，运行期内存超限会被**杀掉并弹报错**；
- 自带文本编辑器 `TE.EXE`，能编辑/保存文件；
- 能直接运行批处理（`.BAT`）、MiniPython 脚本（`.PY`），也能在设备上**编译并运行 C++ 子集程序**（`.CPP` → `.EXE`）。

## 2. 设计理念

| 理念 | 在 Mini_OS 里如何落地 |
|---|---|
| **一切皆文件** | `A:` 为内部 FAT 文件系统（FFat），`B:` 为 microSD 卡（FAT，开机探测/挂载：无卡则 `B: no SD card` 继续启动；卡在非 FAT 则提示 `Format SD card ...? (Y/N)`，答 Y 格式化 FAT32、答 N 跳过，两者都回到 `A:\>` 终端）；`A:\dev\console`（终端输入输出）、`A:\dev\screen`（文本网格原始单元）、`A:\dev\fb`（RGB565 帧缓冲）、`A:\dev\mem`（内存/进程文本）均为普通文件，可读写/可重定向。 |
| **权限最小化** | 可执行文件按扩展名识别（只认 `.EXE` `.PY` `.BAT`），未知扩展名直接报错；每个进程只能通过文件 API 访问系统资源，不能直接操作其它进程内存；内存申请必须落在自己的申明额度内。 |
| **32 位 + 多任务** | 目标芯片为 32 位双核（ESP32-S3，带向量指令）；shell、编辑器、解释器、编译器、虚拟机各自运行在独立的 FreeRTOS 任务（即“进程”）中，进程表可用 `PS` 查看。 |
| **声明式内存** | 可执行文件开头写 `minver:1.0 mem:60KB`。启动前校验版本与可用内存；运行期按估算/实际分配记账，越界立即终止进程 + 弹窗。 |
| **小巧但可玩** | 所有业务代码在 `src/` 下约 12 个模块、不到 1MB 的固件；无外部文件系统依赖，首次开机自动格式化并生成示例文件。 |
| **可复现构建** | 工程可离线构建（本地工具链/框架 tarball），带一键构建脚本与串口自动化验收脚本。 |

## 3. 目标设备与运行环境

| 项 | 值 |
|---|---|
| 设备 | M5Stack Cardputer（原版非 Adv） |
| 主控 | ESP32-S3 (QFN56) rev v0.2，Wi-Fi + BT5(LE)，双核 + LP 核，240MHz |
| Flash | 8MB 内嵌 Flash（GD25Q64，DIO/QIO，`board_build.flash_mode=qio`） |
| PSRAM | **无**（因此 `setupinfo` 里 `PSRAM` 只能为 0） |
| 内存 | 512KB SRAM；`setupinfo` 软内存池默认/上限 400KB；虚拟内存 = 软池 + 交换文件（大小由 `setupinfo` 的 `SD_SWAP`/`FLASH_SWAP` 决定，默认 `B:\SWAP.SYS` 1024KB；无 SD 或 `SD_SWAP=0` 时 `A:\SWAP.SYS` 256KB；两者都为 0 则关闭 swap） |
| 屏幕 | ST7789V2，240×135（横屏，`rotation=0`） |
| 键盘 | TCA8418 矩阵键盘（经 M5Unified/M5Cardputer 驱动） |
| 其它外设 | RX8130 RTC、喇叭/麦克风、Grove、microSD（SPI: SCK=40/MISO=39/MOSI=14/CS=12，25MHz；系统层挂载为 `B:`，FAT，非 FAT 时开机提示是否格式化，另有 `FORMAT B:` 整卡 FAT32 命令；`RECV` 串口上传） |
| 串口 | COM4（芯片内置 USB-Serial/JTAG），115200；固件同时作为调试终端镜像输出并接受输入 |
| 框架 | Arduino-ESP32（内含 ESP-IDF） + 复用 `F:\1231\cardputer\lib` 中的 M5Unified / M5GFX / M5Cardputer |
| 分区 | nvs 0x9000/0x5000，otadata 0xE000/0x2000，app0 0x10000/0x300000，ffat 0x310000/0x4F0000 |

## 4. 能力一览

| 能力 | 说明 |
|---|---|
| 文件系统 | `A:` = 内部 FAT（FFat），`B:` = microSD（SD，FAT/FAT32）；支持长文件名、大小写不敏感、`\` 与 `/` 混用、相对路径与 `..`；`DRIVES`/`DIR` 显示容量（含卡原生容量 `B: card raw`），非 FAT 卡开机提示格式化（Y/N），`FORMAT B:` 整卡格式化 FAT32，`RECV 文件 字节数` 串口上传 |
| 配置 | `A:\setupinfo.txt` 普通文本 + `A:\setupinfo.bak` 备份；`SETIPINFO` 在线修改（`screen_resolution memsize core_number name display_mode wifi_on bt_on speaker SD_SWAP FLASH_SWAP`）；缺失/损坏自动回退或重建 |
| 显示模式 | `text`：30×17 字符网格（每格字符+RGB565 颜色，135 行按 17 行拉伸铺满）；`graph`：240×135 每像素 RGB565；运行时可切换、可改分辨率（≤240×135） |
| 命令行 | `DIR CD CLS DRIVES FORMAT RECV BENCH ECHO TYPE COPY DEL REN MD RD DELTREE VER CLOCK MEM PS KILL START PAGE WIFI SETIPINFO SETUPINFO HELP TE CCEDIT PYEDIT REPL CC PY RUN` + 盘符切换 `A:`/`B:` + 隐藏调试 `SCRDUMP`；`>` / `>>` 重定向；`VER` 只打版本 + 构建日期，`CLOCK` 给开机以来相对时间（uptime）；路径大小写不敏感且提示符显示磁盘真实大小写（`cd docs` → `A:\DOCS>`） |
| 终端页面 | 10 张屏幕页面：`Opt+1..9` → 页 1..9、`Opt+0` → 页 10（串口用 `ESC`+数字 等效），命令 `PAGE [n]` 查询/切换；每页保存自己整屏 30×17 文本网格快照（`TextCell` 3060B）+ 光标，惰性分配（10 页 ≈30KB 堆）；新页顶部带 `A:\>` 提示符；**程序运行中也能按 `Opt+数字`**（文本程序 `SNAKE`/`TE`/`REPL` 与图形程序 DOOM/MAZE/EARTH/CCEDIT/PYEDIT）：shell 空闲 = 真正切页（内容互不干扰），程序在跑 = 叠加层显示并冻结推屏（`[PAGE] N (overlay)`，页网格归程序、不被覆盖），任意非 `Opt+数字` 键关闭叠加层并吞掉该键（`[PAGE] overlay closed`，程序画面由最新网格/帧推回）；只切显示、输入仍是同一个 shell（README「终端页面」、DEVDOC §24） |
| WiFi | `WIFI [ON|OFF|SCAN|CONNECT ssid pass|DISCONNECT|TCP host port|HTTP host path]`：STA 模式惰性初始化（首次使用才 `WiFi.mode(WIFI_STA)`）；`WIFI SCAN` 列网络（RSSI/信道/加密，按信号降序）；`WIFI CONNECT` 拿 IP；`WIFI TCP` 做 DNS+TCP 连通与耗时；`WIFI HTTP` 明文 HTTP/1.0 GET（状态行 + 正文预览）；实测连上 `MyWifi` 得 `ip=192.168.1.82`，`TCP 1.1.1.1:53 OK 227ms`、`HTTP example.com` 200 OK。代价：链入 WiFi/lwIP 使开机堆 232→195KB、Flash +619KB、静态 RAM +25KB；`-DMINIOS_WIFI=0` 可不链（无 `WIFI` 命令，堆回到 232KB）；副作用是多头大编译用例在 WiFi 版固件上 OOM（README「WiFi」、DEVDOC §25） |
| 进程/内存 | 最多 8 个进程槽；`minver+mem` 声明（mem 4~1024KB，物理软池之外部分进交换区）；软内存计费（物理池 + 交换区）；OOM 立即杀进程 + 屏幕底部红色弹窗（2.8s） + 串口日志；虚拟内存 = 软内存池 + 交换文件（`SWAP`/`HEAP` 显示在 `MEM`）；**交换区大小/位置可在 `setupinfo` 配（`SD_SWAP`/`FLASH_SWAP`，KB，0=关，`SETIPINFO` 即时重建）** |
| 多任务（后台进程） | `START 文件 [参数]` 后台启动（立刻回提示符；shell 在 core 1、子进程在 core 0 真并行）；`PS`/`TASKS` 列出 RUN/END，`KILL pid` 终止；结束/被杀后在下一条命令开头回收并打印 `[BG] <名> pid=N finished rc=N`（OOM 为 `[BG] ... KILLED (OOM): <原因>`）；终端输出加递归互斥锁（行级原子，多任务并发打印不互相破坏）；`proc_spawn` 真实堆门禁（`free ≥ stack+40KB`，不够报 `cannot spawn process (heap too low: ...)` 而不是 abort）；实测 4 个并发 PY 任务、8 槽可被 VM 轻任务占满（README「多任务」、DEVDOC §23） |
| 编辑器 | `TE.EXE` 文本模式编辑器：4KB 缓冲、自动折行、行号/列号状态栏、Ctrl+S 保存、ESC 退出并询问保存 |
| 图形 C++ IDE | `CCEDIT [文件.cpp]`：240×135 帧缓冲画 30×14 代码视图 + 标题栏 + 状态栏；**语法高亮**（关键字青 / 变量浅蓝 / 函数黄 / 数字橙 / 字符串绿 / 注释灰 / `#` 预处理品红）；**彩虹括号**（`()[]{}` 按嵌套深度 6 色循环 + 光标所在括号与配对括号底色高亮，配对扫描跳过字符串/注释）；**自动缩进**（Enter 继承缩进、`(`/`[`/`{` 后 +2、`{|}` 展开三行、行首 `}` 自动回退）；**自动补全括号**（`(`/`[`/`{` 补配对并把光标放中间、`"`/`'` 成对、右括号跳越、空对 Backspace 成对删）；**Ctrl+B 编译 / Ctrl+R 编译并运行**，输出经 `term_set_sink` 捕进 IDE 的 OUTPUT 面板（30 列换行、可滚动、实时显示程序输出）；`CCEDIT test` 串口自检；文件解析同 TE（新建为空文件，默认 `A:\MAIN.CPP`） |
| 图形 MiniPython IDE + 终端 | `PYEDIT [文件.py]`：与 CCEDIT 同构的 30×14 图形编辑器；Python 语法高亮（关键字青 / 内建函数品红 / 用户函数黄 / 变量浅蓝 / 数字橙 / 字符串绿（含三引号）/ 注释灰）+ 彩虹括号 + 光标/配对括号高亮；**4 空格自动缩进**（行尾 `:` 加一级，下一行是 `else/elif/except/finally` 时智能回退）+ 括号/引号自动配对/跳越/成对删除；**Ctrl+S 保存、Ctrl+R（Ctrl+B 同义）保存并运行**（输出进 OUTPUT 面板）；**Ctrl+T 进 MiniPython 终端**（本面板里跑 `REPL`：`>>>` 提示、表达式直接显示结果、`:`/`\` 续行、↑/↓ 历史、`import` 模块可用、变量/函数跨行持久、Ctrl+C 取消行、Ctrl+D 或 `exit()` 退出）；`PYEDIT test` 串口自检。shell 里也可直接 `REPL` 获得文本模式交互终端 |
| 批处理 | `.BAT`：`rem/::`、`:label`、`goto`、`set`、`if exist/defined/"a"=="b"`、`@echo off/on`、`pause`、`exit`、`%VAR%`、`%1..%9`，其余命令交给 shell |
| MiniPython | `.PY`：缩进语法；int/float/str/bool/None/list；算术/比较/逻辑/`in`；if/while/for/def（参数可带默认值）/return/break/continue；`import`/`from ... import`（单层模块名，搜索 脚本目录 → `A:\MPYLIB\` → `B:\MPYLIB\`）；`print len range int float str abs min max input delay sleep read_text write_text append_text file_exists chr join pack_u32 pack_i64 pack_double error`；标准库支撑内建 `sqrt exp log log10 sin cos tan asin acos atan atan2 pow fmod copysign floor ceil fabs trunc isfinite isinf isnan ord ticks_ms ticks_us ticks_add ticks_diff sleep_ms sleep_us time urandom listdir remove rename mkdir chdir getcwd heap_free`；`list.append/pop/insert/extend/remove/reverse/sort/index/count/clear`、`str.upper/lower/strip/lstrip/rstrip/split/join/find/replace/startswith/endswith/isdigit`；全局 `ARGV`；支持 MINIPYB1 预编译字节码（`B:\BIN\CC.PY`、`A:\EARTH.PY`）在设备字节码 VM 中执行（字节码路径不支持 import）；交互终端 `REPL`（`repl_proc_entry`：`>>>` 表达式求值/续行/历史/错误不退出） |
| 模块库（`A:\MPYLIB\`） | **20 个**可直接 import 的移植模块：`math time os os_path random heapq bisect string operator errno stat keyword gc` + `binascii base64 struct statistics fnmatch glob micropython`（MiniPython 子集写成，源码 `tools/mpylib/`；`time` 另有 gmtime/localtime/mktime/strftime，`math` 另有 factorial/comb/perm/gcd/lcm/prod/fsum，`struct` 是紧凑子集 pack(fmt,values)/unpack/calcsize 无浮点格式）；完整 micropython-lib 源码树（436 文件 ≈1.36MB）曾放 `A:\MPYLIB\full\`，已从设备删除省空间（PC 端 `tools/mpylib/full/` 保留） |
| 示例应用 | `A:\SNAKE.PY` 贪吃蛇（`SNAKE` 回车运行；30×17 文本网格：`#` 边框、`@` 蛇头、`o` 蛇身、`*` 食物、顶栏 `SNAKE SCORE n`；`W/A/S/D` 或方向键、`Q`/`ESC` 退出、`GAME OVER` 后 `SPACE` 重开；`RUN A:\SNAKE.PY test` 自检模式）；`A:\EARTH.PY` 图形模式旋转地球（`EARTH` 回车运行，MINIPYB1 字节码 4,733B：240×135 图形帧缓冲、72×36 世界地图纹理球体 + lambert 光照 + 星空背景、左上角实时 `FPS n`；`Q`/`ESC` 退出；`EARTH test` 跑 80 帧并打印 `tex_ms / render_us / flush_us / frame_us / fps` + 30×17 帧缓冲 ASCII 画；实测直算 14fps → 逐像素缓存 39fps → 字节码 **42 fps**）；`A:\MAZE.PY` **3D 迷宫屏保**（类 Windows "3D Maze"，`MAZE` 回车运行；MINIPYB1 字节码 4,912B：240×135 图形帧缓冲、21×21 格递归回溯迷宫、砖墙纹理 DDA 射线投射透视走廊 + 天花板/地板渐变 + 距离柔和遮光（纹理 mip 32/16/8 混合、低对比砖无逐像素噪声、侧向墙 ×0.88）、相机 0.75 格/秒慢速自动漫游（直行优先/随机转弯/死角回转）+ 视角平滑跟随（2.6 rad/s）、地平线固定（不做上下浮动，避免整行底色切换 = 闪）、左上角实时 `n fps`；任意键退出；`MAZE test` 跑 60 帧打印 `build_us / frames / px / render_us / flush_us / frame_us / fps` + 30×17 ASCII 走廊画；实测 **41–42 fps**（`render_us 7.7–8.7`）；不触碰 WiFi/蓝牙，射频保持 `STOPPED active=0`）；源码 `tools/apps/snake.py`、`tools/apps/earth.py`、`tools/apps/maze.py`（`tools/gen_worldmap.py` + `tools/gen_earth.py` 生成地球纹理；`earth.py`/`maze.py` 用 `tools/pycomp.py` 编译部署）；PC 参考实现 `tools/maze_pc_test.py`（镜像 DDA/纹理/遮光并断言迷宫连通性与相机不穿墙）；解释器内建 `getkey()`、`scr_*`、`gfx_*`（`gfx_mode/clear/pixel/get/rect/line/text/flush/tex/sphere/maze_map/maze`）；**`B:\GAMES\DOOM.PY` 类 DOOM 的 2.5D 射击（放在 SD 卡上，MINIPYB1 字码 11,984B：32×32 关卡 + 6 恶魔 + 4 道具、砖墙射线投射 + z 缓冲公告板精灵、hitscan 开火/视线 AI/音效、`WASD` 移动 `Q/E` 转身 `空格` 开火 `ESC` 退出、`DOOM test` 基准+自瞄击杀验证；实测 **33 fps**）**；`SPEAKER:0..10`（0=关）控制扬声器音量，脚本内建 `beep(freq,ms)`/`volume()` |
| MiniC++ | `.CPP` → `.EXE`（MiniEXE 字节码）：int/long/short/char/bool/unsigned/float/double/auto/void/string/`const char*`；全局/局部变量与数组（含 `string s[4]`）；函数与递归；if/else、while、for、return、break/continue；`cout << ... << endl`、`cin >> ...`；算术/比较/逻辑/三元/赋值/复合赋值/自增自减；`#include`（C 风格 `.h` 先找 C 前缀头 `cxxx.H`，再 `B:\LIB\`/`A:\LIB\`/同目录真实头文件并 include-once，找不到且是内置头才忽略）；编译器本体是 SD 上的独立可执行文件 `B:\BIN\CC.PY`（37,902B MiniPython 字节码，含未用函数剔除 + 编译期内存瘦身），固件内置原生编译器仅作后备；标准库 `B:\LIB\`（**15 个头**）：`IOSTREAM.H`、`CSTDIO.H`（`printf`/`sprintf` 格式 + `readline` 内建 + `getchar` + `puts/putchar`）、`CMATH.H`（`sqrt fabs floor ceil round trunc sin cos tan asin acos atan exp log log10 log2 cbrt sinh cosh tanh pow fmod atan2` + `abs/hypot/hypot3/deg2rad/rad2deg/fmin/fmax/clampf/clamp01/smoothstep/round_to`）、`ALGORITHM.H`（`min/max/clamp/min3/max3` + 内建 `sort/reverse/find/arrsum/arrmin/arrmax/arrcount`）、`MINILIB.H`、**`CSTRING.H`**（strlen/strcmp/strncmp/strcat/strchr/strrchr/strstr/strrev/strsub/strdup）、**`STRING.H`**（to_string/to_string_f/str_upper/str_lower/str_trim/str_ltrim/str_rtrim/str_repeat/str_replace/starts_with/ends_with/str_contains/**str_pad_left/str_pad_right/str_count/str_truncate/str_capitalize/str_swapcase/str_insert/str_remove**）、**`CCTYPE.H`**（isdigit/isalpha/isalnum/isspace/isupper/islower/ispunct/isxdigit/toupper/tolower）、**`CSTDLIB.H`**（rand/srand/exit 内建 + atoi/atof/rand_range/rand_int/**randf/rand_uniform/parse_hex/div_floor/mod_floor**）、**`CTIME.H`**（millis/delay 内建 + seconds/sleep_ms/seconds_since/**uptime_s/uptime_ms/uptime_str/ms_to_s/since_ms**）、**`CLIMITS.H`**（INT_MAX/INT_MIN/LLONG_MAX... 常量）、**`CASSERT.H`**（assert 内建：失败打印 `Assertion failed (line N)` + 退出码 1）、`CSTDINT.H`、**`CFLOAT.H`**（`flt_max/flt_min/flt_eps/flt_dig/dbl_max/dbl_min/dbl_eps/dbl_dig()`、`is_nan/is_inf/is_finite/nearly_equal/lerp/sign_of`——无宏、浮点字面量不支持 `e` 指数所以常量是函数）、**`NUMERIC.H`**（`lcm/absdiff/is_even/is_odd/between/mid3/ipow/digit_sum/digit_count/reverse_int/is_palindrome_int/tri/fib`）；字符串内建 `slen/schar/chr/ssub/sfind` |
| 虚拟机 | 栈式字节码 VM（**55 条指令** = 基础 38 + 标准库扩展 8 + 扩展二 9：字符串 `SLEN/SCHAR/SCHR/SSUB/SFIND`、`SPRINTF`、`TIME`、`RAND`、`ARRRED`）：值类型 int64/double/string；局部/全局/数组槽位；调用帧；`READ_INT/READ_STR` 从终端读 token、`getchar/readline` 读键盘；`printf/sprintf` 格式、`math1/math2` 数学（含 sinh/cosh/tanh/log2/cbrt）、`sort/reverse/find/arrsum/arrcount/arrmin/arrmax` 数组算法、`millis/delay`、`rand/srand` |
| 工具链 | 离线 PlatformIO 构建；`pre_esptool.py` 适配；`tools/serial_run.py` 串口自动化测试；`tools/serial_put.py` 串口上传；`tools/gen_font.py` 字体生成；`tools/cc_mini.py` + `pycomp.py` + `pyb_sim.py`（MiniC++ 编译器与 MINIPYB1 字节码工具链）；`tools/cc_test.py` **74 项** + `vm_sim.py`（PC 参考 VM，55 opcode）+ `MINIEXE_EXT_STDLIB.md` |
| 性能测试 | `BENCH [ALL\|CPU\|ALU\|MEM\|FP\|CACHE\|FLASH]`（`src/bench.cpp` + 205KB `bench_table.h`）：Xtensa `ccount` 计时、IRAM 内联汇编内核、关中断临界区、min-of-5；空 `asm volatile` 护栏防 GCC -O2 折叠（循环/常量除/64bit 乘加，逐条 objdump 核对）；实测：**IPC 1.00**、add 1 cyc/op、mul 2.13、div 4–8（硬件 `quou`）、int64 add 4.85 / mul 6.25、FP32 add/mul 4.00、fdiv 51.8、sinf 2787、D$ 命中 3.63 cyc/step、32KB 容量拐点、32B 行、**flash miss 286.7 cyc ≈1.2µs**、可缓存 flash 读 29.6 MB/s、libc memcpy 32KB 383 MB/s（见 `serial_bench2.log`） |

## 5. 上手体验示例

### 5.1 命令行

```
Mini_OS v1.0.0
Display 240x135 text  Mem 400KB
Machine MINI-OS  Cores 2
MACW B0:81:84:96:E6:A0
Type HELP. Everything is a file.
B: SD card 30539MB total, 30536MB free
B: card raw 30543MB (volume 30539MB)
Swap: B:\SWAP.SYS 1024KB (soft pool + swap)
[HEAP] boot free=191KB
MINIOS-BOOT-OK
A:\>VER
Mini_OS version 1.0.0
Build date: Dec 23 2026 23:41:31
A:\>CLOCK
Uptime: 00:00:21  (21 s)
millis: 21235 ms
A:\>DIR

 Directory of A:\
NAME              SIZE TYPE
dev              <DIR> DIR 
DOCS             <DIR> DIR 
hello.bat          113 FILE
hello.cpp          250 FILE
hello.py           187 FILE
readme.txt         588 FILE
setupinfo.bak      169 FILE
setupinfo.txt      169 FILE
6 file(s), 2 dir(s), 1476 bytes
Free: 4944KB / 4980KB
A:\>SETIPINFO name=CARD-01
name=CARD-01 OK
saved to A:\setupinfo.txt
A:\>ECHO hello > note.txt
A:\>TYPE note.txt
hello
A:\>DRIVES
Drives:
A: 4980KB total, 4944KB free
B: 503MB total, 481MB free
A:\>B:
B:\>DIR
...
B:\>A:
A:\>
```

### 5.2 编辑文件（TE.EXE）

```
A:\>TE 1234                # 新建 1234.TXT 并打开（若已存在则打开）
A:\>TE.EXE 1234.TXT        # 打开已有文件（大小写不敏感）
```

编辑器中：字符/Enter 输入，方向键移动，Backspace/Del 删除，**Ctrl+S 保存**，**ESC 或 Ctrl+Q 退出**（有改动会问 `Save changes? Y/N/ESC`）。

### 5.3 批处理

`A:\hello.bat`（首次开机自动生成）：

```bat
rem minver:1.0 mem:8KB
@echo off
echo Hello from Mini_OS batch!
echo CPU cores: %CORES%
echo Machine: %NAME%
dir
```

运行：

```
A:\>RUN hello.bat
Hello from Mini_OS batch!
CPU cores: 2
Machine: CARD-01
...
```

### 5.4 MiniPython

`A:\hello.py`（首次开机自动生成）：

```python
# minver:1.0 mem:24KB
def sum10():
    s = 0
    for i in range(1, 11):
        s += i
    return s

for i in range(1, 6):
    print("Hello MiniPython:", i)
print("Sum 1..10 =", sum10())
```

运行：

```
A:\>RUN hello.py
Hello MiniPython: 1
...
Hello MiniPython: 5
Sum 1..10 = 55
```

### 5.5 在设备上编译并运行 C++

`A:\hello.cpp`（首次开机自动生成）：

```cpp
// minver:1.0 mem:48KB
#include <iostream>
using namespace std;
int main() {
    cout << "Hello from MiniC++!" << endl;
    int s = 0;
    for (int i = 1; i <= 10; i++) {
        s += i;
    }
    cout << "Sum 1..10 = " << s << endl;
    return 0;
}
```

```
A:\>CC hello.cpp
Compiled hello.cpp -> hello.EXE (220 bytes)
A:\>hello
Hello from MiniC++!
Sum 1..10 = 55
```

### 5.6 内存申明与 OOM 杀进程

给脚本写一个很小的内存申明（如 `# minver:1.0 mem:4KB`），在循环中不断拼接字符串：

```
A:\>RUN oom.py
[OOM] OUT OF MEMORY: PY.EXE killed (need 263 > limit 4KB)
[POPUP] OUT OF MEMORY: PY.EXE killed (need 263 > limit 4KB)
```

屏幕底部会弹出红色报错横幅 2.8 秒，进程被终止，shell 恢复提示符。

### 5.7 一切皆文件

```
A:\>TYPE A:\dev\mem          # 读：软内存池与进程表文本
MEM: used 0KB / total 320KB / free 320KB (soft pool)
PID  NAME             MEM(used/limit)  STATE
1    SHELL.EXE           0/96  KB      RUN (builtin)

A:\>ECHO hi > A:\dev\console # 写：直接输出到终端
hi
```

`A:\dev\` 下还有 `screen`（文本网格原始单元，每格 6 字节 `{ch,fg,bg}` RGB565）与 `fb`（240×135×2 字节 RGB565 帧缓冲），可读写。

## 6. 架构总览

```
┌─────────────────────────────────────────────────────────────┐
│ 应用/进程层（均为 FreeRTOS 任务，PROC_MAX=8）                │
│  SHELL(pid1)  TE.EXE  BAT.EXE  PY.EXE  CC.PY→VM  VM.EXE    │
├─────────────────────────────────────────────────────────────┤
│ shell / te / interp_bat / interp_py(+MINIPYB1 VM) / compiler(VM) │
│  CC 优先运行 SD 上的 MiniPython 字节码编译器 B:\BIN\CC.PY     │
├─────────────────────────────────────────────────────────────┤
│ 系统服务层                                                  │
│  proc：进程表 + 软内存计费（物理池+交换区）+ OOM + 声明解析   │
│  vmem：交换文件 B:\SWAP.SYS / A:\SWAP.SYS + 交换区配额统计    │
│  setupinfo：配置加载/校验/备份/在线修改                     │
│  term：终端输出/滚动/颜色/串口镜像                          │
│  screen：文本网格 + RGB565 帧缓冲 + 拉伸渲染 + 弹窗          │
├─────────────────────────────────────────────────────────────┤
│ 文件层 vfs                                                  │
│  A: → FFat (FAT)   B: → SD (FAT/FAT32)  + 虚拟设备 A:\dev\* │
│  sdcard：SPI 探测/挂载/格式化询问/FORMAT 整卡 FAT32/容量     │
├─────────────────────────────────────────────────────────────┤
│ 输入层 kbd：M5Cardputer 物理键盘 + 串口调试输入 → 事件队列   │
│   RECV 上传时暂停串口消费（g_kbd_serial_pause）              │
├─────────────────────────────────────────────────────────────┤
│ 平台层：Arduino-ESP32 / FreeRTOS / FFat / SD / M5Unified/M5GFX│
└─────────────────────────────────────────────────────────────┘
```

启动时 `M5Cardputer.begin()` 提前初始化显示/键盘/电源/RTC 等外设（WiFi 射频惰性：只有 `setupinfo` 的 `WIFI_ON:1` 或 `WIFI` 命令才启动），随后挂载 FFat、加载 `setupinfo`、启动键盘任务与 shell 进程、挂载 SD 卡（`B:`，非 FAT 时提示是否格式化）、准备交换文件（`vmem_begin()` 按 `setupinfo` 的 `SD_SWAP`/`FLASH_SWAP` 建，默认 `Swap: B:\SWAP.SYS 1024KB (soft pool + swap)`；两者都 0 则 `Swap: off (SD_SWAP=0, FLASH_SWAP=0)`），进入 `A:\>`（`term_begin()` 后立即 `pages_begin()` 建 10 张终端页面）。

## 7. 构建、烧录与验证

```powershell
# 本机（已配置好工作区 PlatformIO 核心目录与 esptool 替代）
F:\1231\Mini_OS\build.ps1                 # 构建
F:\1231\Mini_OS\build.ps1 upload          # 烧录到 COM4

# 清空并重装（让 FFat 重新格式化并生成默认文件）
F:\1231\bin\esptool.exe --port COM4 erase_flash
F:\1231\Mini_OS\build.ps1 upload

# 串口自动化测试（按 plan 文件发命令并记录）
python F:\1231\Mini_OS\tools\serial_run.py COM4 115200 F:\1231\Mini_OS\tools\plan_fresh.txt F:\1231\Mini_OS\serial_fresh.log
```

构建产物：`F:\1231\Mini_OS\.pio\build\minios\firmware.bin`；资源占用约 **RAM 45.2%（148,124 / 327,680 字节）、Flash 51.8%（1,630,875 / 3,145,728 字节）**，固件文件 **1,740,016 字节**（含 WiFi/lwIP、205KB `bench_table.h` 基准表、`CCEDIT` / `PYEDIT` 图形 IDE、`REPL` 终端、`PAGE` 终端页面（页内容隔离 + 叠加层）、3D 迷宫与 2.5D 渲染 `gfx_maze`/`spr_tex`/`gfx_billboard`/`gfx_los`（精灵最小绘制距离 `SPR_MIN_TY 0.45`）、扬声器 `sound`、MINIPYB1 方法表 20 个、`RECV` 落盘字节校验）；开机堆 193KB（`MINIOS_WIFI=1`）；`-DMINIOS_WIFI=0` 构建约 RAM 36.3%、Flash 31.1%。

## 8. 已验证的功能（串口镜像实测）

- **多任务与 swap**（`START`/`KILL`/`PS`/`MEM`）：两个后台 PY 进程共享 400KB 软池，第二个溢出 `SWAP: used 188KB / 1024KB (out 193KB)`，`KILL` 后 `MEM used 0KB / free 400KB`、`SWAP used 0KB (out 193KB, in 188KB)`；两个 380KB 进程占满 RAM+swap（`SWAP used 345KB out 353KB`）后第三个 `START` 被 `not enough memory: needs 800KB, free 679KB (RAM 0 + swap 679)` 拒；后台 OOM 只杀该进程（`[OOM] OUT OF MEMORY: PY.EXE killed (need 1000 > limit 200KB)` → `[BG] PY.EXE pid=2 KILLED (OOM): ...`）；VM 占位 `t_spin.exe` ×7 占满进程表（第 8 个 `cannot spawn process (process table full (8/8))`），`KILL` 后槽位复用；并发 PY 任务上限 4 个（第 4 个起 `cannot spawn process (heap too low: free 77KB largest 31KB, need 64KB for 24576B stack)`——此前第 5 个会 `abort()` 重启，已改为可拒绝）；前台 `RUN` 与后台 `START` 并存正常；改动 `proc_current`/`term` 锁后全量回归通过（`serial_mt1..8.log`、`serial_regress4.log`）。
- 核心命令：`VER DIR TYPE SETUPINFO MEM PS ECHO > >> COPY REN DEL MD CD RD DELTREE SETIPINFO RUN HELP`。
- 解释器：`hello.bat`、`hello.py`（函数/递归/range/print）。
- 编辑器：`TE 1234` 新建并保存（14 字节）；`TE.EXE 1234.TXT` 重开；`TE 5678` 放弃保存为 0 字节。
- 编译器/VM：`hello.cpp` → `hello.EXE` → 运行；`t2.cpp`（递归 `fact`、数组、循环、`cout`/`cin`，输入 7 输出 14）。
- 错误路径：坏源码 `Compile error`；`minver:2.0` 拒绝运行；未知扩展名拒绝执行；OOM 弹窗。
- 显示与配置：`SCRDUMP`（30×17 网格 + 帧缓冲 `nonblack=2177/32400`）、`display_mode=graph/text`、`screen_resolution=120*67` 与恢复、`WIFI_ON/BT_ON` 保存提示、`ECHO hi > A:\dev\console`。
- 清空 Flash 重装后：FFat 自动格式化并生成 `setupinfo.txt/.bak`、`readme.txt`、`hello.bat`、`hello.py`、`hello.cpp`，以及 `A:\DOCS` 文件夹（`MANUAL.TXT`、`DEV.TXT`，ASCII 精简文档）；根目录 `DIR` 显示 `dev <DIR> DIR` 与 `DOCS <DIR> DIR`（`dev` 为虚拟设备目录，`CD dev` 后可见 `console/fb/mem/screen`）。
- SD 卡（`B:`）：插入 503MB FAT 卡，开机输出 `B: SD card 503MB total, 481MB free`；`DRIVES` 同时显示 `A:`（KB）与 `B:`（MB）；`DIR B:\` 列出卡上原有文件并显示 `Free: 481MB / 503MB`；`B:` 切换后提示符变 `B:\>`，自建目录/写入/读取/复制/删除/切回 `A:` 均正常（测后已清理）；`CD B:\DOS`、`TYPE B:\README.TXT` 正常。格式化询问路径（非 FAT 卡）逻辑已实现，需非 FAT 卡实测。
- SD 卡整卡格式化：`FORMAT B:` → `Y` → `Format OK: B: FAT32 ...MB total`，`DRIVES` 显示容量，写入/建目录/读回正常（`serial_fmt2.log`、`serial_fmt3.log`）。换新 64GB 卡（出厂 exFAT）：插紧后开机提示 `Format SD card ...? (Y/N)`，答 N → `B: SD not formatted, drive B: unavailable` 后回 `A:\>`（`serial_sd_newcard_probe3.log`）；答 Y → FAT32 卷 59630MB / raw 59638MB，`B: SD card 59630MB total, 59628MB free`（`serial_sd_newcard_final.log`），`B:\` 上传 `BIN/LIB/TESTS` 30 文件后 `CC hello.cpp` → `hello.EXE` 310B 运行正常（`serial_newcard_verify.log`）。无卡启动也实测：`B: no SD card` → swap 退回 `A:\SWAP.SYS` 256KB → 正常进 `A:\>`（`serial_sd_nocard.log`、`serial_sd_nodetect.log`）。
- 串口上传：`tools/serial_put.py` 经 `RECV` 上传 `B:\RECV.TXT`（2110B）、`B:\BIN\CC.PY`（37,902B 字节码）、`B:\LIB\*.H`（现 15 个标准库头，27,131 字节）、`B:\TESTS\STD_*.CPP` 成功。
- 虚拟内存：`Swap: B:\SWAP.SYS 1024KB`；`MEM` 显示 `SWAP: used 0KB / 1024KB (out 0KB, in 0KB)` 与 `HEAP: free 237KB, min-free 231KB`；`mem:600KB` 的 `B:\TESTS\BIG.PY` 跑通（out 137KB, in 125KB），`mem:4KB` 仍被进程上限杀掉（`serial_vmem.log`）。
- **交换区大小可配置（`serial_swap2.log`、`serial_swap3.log`、`serial_swap_boot.log`）**：`SETIPINFO SD_SWAP=512` → `[VMEM] create B:\SWAP.SYS 512KB` / `Swap: B:\SWAP.SYS 512KB (soft pool + swap)` / `SD_SWAP=512 OK (swap 512KB on B:\SWAP.SYS)`，`MEM`→`512KB`、`DIR B:\SWAP.SYS`→`524288 bytes`；`FLASH_SWAP=500` + `SD_SWAP=0` → `[VMEM] create A:\SWAP.SYS 500KB` / `MEM`→`on A:\SWAP.SYS`；两者 0 → `Swap: off (SD_SWAP=0, FLASH_SWAP=0)` / `MEM`→`SWAP: off (no swap file)`；恢复 `SD_SWAP=1024 FLASH_SWAP=256` 回到 `B:\SWAP.SYS 1024KB`；`SD_SWAP=abc` → `swap size must be a number in KB (0 = off)` + `nothing saved to A:\setupinfo.txt`；`FLASH_SWAP=9999` → `swap size range 0..2048KB, clamped`；`SETIPINFO SD_SWAP=1536` 后复位，启动日志 `Swap: B:\SWAP.SYS 1536KB`（配置持久）。
- **新 C++ 标准库扩展三（`serial_num.log`、`serial_num5.log`、`serial_lib45.log`、`serial_lib_many.log`）**：单头小用例 `NUM1..NUM5`（`<numeric>`/`<cfloat>`/`<ctime>+<cmath>`/`<cstdlib>`/`<string>`）与多头 `STD_LIB3`（iostream+numeric+cfloat，3662B）、`STD_LIB4`（cstdlib+ctime+cmath，3395B）、`STD_LIB5`（string+cstdio+`read_line()`，2720B）全部在设备编译+运行正确（`lcm 12 42 0 / mid3 5 5 / tri 55 fib 55 1`、`dig 6 15 / lerp 12.50 / inf 1`、`hypot3 3.00 / round_to 3.14`、`hex 31 255 -16 / div -4 1 3 1`、`padl [007] padr [ab...] / ins [hello] [hi!]`）；新 `CC.PY`（`bb_add` 24/96 字符分块，拼装缓冲 50KB→14KB）让 `STD_STR2`（136KB 估算）也能编过，`STD_LIB2`/`STD_MANY`（≈141–142KB）在 WiFi 固件仍 OOM；`B:\LIB` 现 15 头 27,131B。
- 指令集/标准库/编译器：`B:\BIN\CC.PY`（37,902B MINIPYB1 字节码，SD 上的独立可执行文件）编译并运行 `B:\TESTS\STD_TEST.CPP`（`#include <minilib.h>` → `abs 7 5 / min 3 max 9 / gcd 12 / pow 1024 / isqrt 9 10 / sum 55 / prime 1 0 1 / cmp -1 0 1`）与 `B:\TESTS\ISA.CPP`（28 行，含 `DIV 2.33333 / CMP 101111 / FIB 55 / DUP 10 9 / IN: GOT 7 hello`）；`CC hello.cpp` → `hello.EXE` 348B 运行输出 `Hello from MiniC++! / Sum 1..10 = 55`；坏源码 → `ERROR: Compile error: syntax error near ';' (source line 1) (line 0)`；编译后 `HEAP min-free 98~135KB`（见 `serial_compiler.log`、`serial_c8.log`、`serial_std_regress.log`、`serial_std_err.log`）。**编译器内存瘦身（新 `CC.PY` 37,902B / 10,324 指令 / 340 字符串 / 138 全局槽 / 129 函数）**：词元环压缩 + 词表改逗号串 + 函数记录 6→2 整型 + 表达式池 5→4 + `g_expr` 局部 23→13，估算编译期堆峰值从 174.6KB 降到 **137.6KB**（新极限用例 `STD_MANY.CPP`：6 头 iostream/cstdio/cmath/algorithm/cstring/string + ~40 函数）；设备实测编译 `STD_TEST`/`STD_STR2`/`STD_LIB2`/`STD_MANY` 全部成功且 EXE 与 PC 字节完全一致（1564/3956/4447/3962 字节），运行输出逐行一致，编译后 `HEAP free 231KB, min-free 55KB`；越界用例 `STD_ALL.CPP`（13 头全 include，估算 167KB）按预期 `out of memory (heap) free=172084 largest=94196`（最大连续块 ~94KB 是硬约束）；见 `serial_bigcc.log`、`serial_bigcc2.log`、`serial_bigcc3.log`。**新编译器**（未用函数剔除 + 8 个新头文件 + 9 条新 opcode）：`STD_STR2`（3956B，cstring/string/cctype 全对，`sprintf [2+3=5] [00ff|1.3]`）、`STD_CHDR`（1798B，C 风格头名）、`STD_LIB2`（4447B，`rand 16838 5758`/`arr sum 15 ...`/`assert ok`）、`STD_ASSERT`（255B，`Assertion failed (line 37)` + `exit code 1`）；回归 `ISA`（2132B）、`STD_TEST`（1564B）、`STD_ALGO`（1673B）全过（`serial_std2b.log`、`serial_regress2.log`）。
- 标准库四头文件（`B:\LIB\IOSTREAM.H/CSTDIO.H/CMATH.H/ALGORITHM.H`）：`STD_CMATH`（1019B）输出 `sqrt 1.4142 / pow 1024.0 / round 3.0 trunc 2.0 / atan2 0.7854 / exp 2.7183 log 2.0000 log10 3.0000 / abs 7 2.5 hypot 5.00`；`STD_CSTDIO`（757B）输出 `[   42][42   ][00042][+42]`、`[3.14][   2.500][0.5][1.234500e+03]`、`[0xff][%]`、`puts line`、`Z`；`STD_ALGO`（1711B）输出 `1 2 4 7 9 10 / 10 9 7 4 2 1 / find 7 -> 2 / find 99 -> -1 / apple banana orange pear / first pear last apple / min 3 max 9 clamp 10 0 / smin abc / local 2 4 7 9`；`STD_IOSTREAM`（411B）交互输出 `ab / 42 / 7 / hello / full line here / x=7 w=hello line=[full line here] / 8`；`STD_GETCHAR`（205B）输入 `ab⏎` → `codes 97 98 10`；`sort(5,3)` → `ERROR: Compile error: sort: first argument must be an array name`、`printf()` → `printf needs 1..8 arguments`（见 `serial_std_*.log`）。
- 回退编译器路径（临时改名 `B:\BIN\CC.PY`）：`STD_FALLBACK.CPP` → 710B EXE，`1 2 3 4 / sqrt 3.00 / len=5 / ret=6 / pow 256 / rev 5 1 / find 2 -1 / atan2 0.7854 / ch=97 / line=[b]`（见 `serial_std_fallback5.log`）。PC 侧 `cc_test.py` **74 项**全过（源/字节码/`--compare` 三模式一致）、覆盖率 **55/55**。
- **图形 MiniPython IDE `PYEDIT` + `REPL` 终端**：`PYEDIT test` 自检（`serial_pyide_test.log`）打印配色类（`print` 内建 7、`def` 关键字 1、`add` 函数 3、`(`=8、`(`=9、配对标记 49、光标 `c8`）、`if x > 0:`+Enter 自动缩进 4、括号/引号配对跳越、屏幕与 OUTPUT 面板模型；`PYEDIT A:\PYIDET1.PY` 键入代码 → 自动缩进（`: `→4 空格）+ 退格去缩进 → Ctrl+S → Ctrl+R → `v 42`，`TYPE` 校验缩进、`RUN` 复现（`serial_ide1.log`）；`PYEDIT A:\PYIDET2.PY` → Ctrl+T 终端（`a = 6` / `a * 7` → `42` / `print("in term")` → `in term` / Ctrl+D）→ ESC ESC 退出（`serial_ide3.log`）；shell `REPL`：`x = 5 + 3`→`x`→`8`、`print("hi", x*2)`→`hi 16`、`def f(a, b=10):` 续行→`f(1)`→`11`、`[1, 2, 3]`、`import math`→`math.sqrt(16)`→`4`、`1/0`→`ERROR: division by zero (line 1)`（`serial_repl.log`）。
- **性能测试 `BENCH`**（`serial_bench2.log` 全节 + `serial_bench_sec.log` 逐节）：`CPU` 芯片/ccount 240.00MHz/8MB QIO 80MHz/I$16KB+D$32KB(8路,32B行)/堆；`ALU` IPC 1.00（单发射上限）、add 1.00、mul32 2.13、div32 4.00（大被除数 8.00，硬件 `quou`）、add64 4.85、mul64 6.25；`MEM` SRAM 读 213/384、写 240/480、拷 192/320 MB/s（含循环/net），libc memcpy 32KB 383 MB/s；`FP` fadd/fmul 4.00、fdiv 51.76、sqrtf 78.36、sinf/cosf 2787.5、dadd 53.39、dmul 98.96；`CACHE` 4KB 追逐 3.63 cyc/step（flash 与 SRAM 相同：S3 的 L1 只缓存外部存储）、4/8/16/32KB 命中 6.25 而 64KB 286.68、stride 4/8/16/32 → 32.4/72.6/118.7/286.5 ⇒ 行 32B；`FLASH` miss 286.68 cyc ≈1.2µs（penalty 280.4）、经 D$ 顺序 29.6 MB/s、flash→DRAM memcpy 25.6 MB/s、`esp_flash_read` 4B 50.2µs/次、64KB 12.6 MB/s；`BENCH XYZ` 打印 usage；跑完 `MEM` 堆 free 235KB。**首版内核被 GCC -O2 优化的教训**（`serial_bench1.log`）：`a=a*k`×8 折成 `a*=k^8`（mul32 只剩 1 条 `mull`）、`a=a+k`×n 折成闭式 `a+8kn`（add64 循环整个消失）、常量除数变魔法乘；改为每步空 `asm volatile("" : "+r"(a))` + `volatile` 操作数后用 `_d.bat`（objdump）逐条核对指令数（k_mul32 11 条/迭代、k_div32 4 条含 2 `quou`、k_add64 36、k_mul64 26）。
- 说明：设备 `A:\` 只保存运行时文件；`src/`、`tools/`、中文 `*.md` 文档在 PC 的 `F:\1231\Mini_OS`，固件本体在 `app0` 分区，所以不会出现在设备的 `DIR` 中（设备无 USB 大容量存储模式）。
- **图形 C++ IDE `CCEDIT`**：`CCEDIT test` 自检（`serial_ide_test.log`）打印词法配色类（`int`→1 关键字、`foo`→3 函数、`cout`→2 变量、`"hi"`→5 字符串、`3.5`→4 数字、`// c`→6 注释、`#include <x>`→7 预处理）、彩虹括号深度配色（`(`=1 深度、`[`=2、配对 `]`=2、`)`=1，外层 `{}`=0；深度 0..7 → 6 色 `#fa8a #fe67 #5fec #465f #fb3f #bc7f` 循环）、配对下标（`[`@56→58、`{`@11→62）、编辑序列（`f(`→`f()` pos=2、`)` 跳越 pos=4、空对 Backspace、`int main() {`+Enter→`{\n  \n}`、续行缩进、行首 `}` 回退）、屏幕模型（光标停在 `(` 时该格 pal=`c9`、配对 `)` 格 `49`）、OUTPUT 面板 30 列换行；实际键入 `int main() {`⏎`cout << "hi!" << endl;`⏎ → Ctrl+S → Ctrl+R → 串口/面板出现 `Compiled IDET4.CPP -> IDET4.EXE (88 bytes)` + `hi!` → 退出后 `TYPE` 显示 2 空格缩进与自动 `}`、`IDET4` 运行输出 `hi!`（`serial_ide_build3.log`）；`x = f(` 自动补 `)`、Ctrl+B 把 `ERROR: Compile error: expected declaration ...` 收进面板（`serial_ide_edit.log`）；ESC 保存提示 Y/N/ESC（`serial_ide_prompt.log`）。
- 贪吃蛇（`A:\SNAKE.PY`，4,490B）：`RUN A:\SNAKE.PY test` → `demo score 0 len 3 head 15 9` / `demo food 1 13 moves 11`，`SCRDUMP` 显示 30×17 边框 + `@` 蛇头(15,9) + `o` 蛇身 + `*` 食物(1,13)；`RUN A:\SNAKE.PY` 后串口注入 `s`/`d`/`q` 正常退出并清屏回提示符；`z_wall.py` 验证吃食（`eat 1 4 254`）与撞墙（`wall down steps 7 r -1` / `wall right steps 15 r -1`）。为此把 PY 进程栈 10KB→24KB，并把脚本/模块的 token 表改为 parse 完立即释放（见 `serial_snake3.log`、`serial_zwall.log`）。
- **图形模式旋转地球（`A:\EARTH.PY`，MINIPYB1 字节码 4,733B，源码 `tools/apps/earth.py` 7,064B）**：`EARTH test` → 80 帧，`earth tex_ms 709`、`px 9845`、`render_us 7931 / flush_us 15666 / frame_us 23597`、`earth fps 42`（字节码；源码解释版 39 fps；未缓存首版 `render_us 53969 / frame_us 69639 / fps 14`），30×17 ASCII 采样显示地球陆块（`.` 海洋 / `#` 陆地 / `*` 冰盖）；交互 `earth`（小写）+ `q` → 5s/203 帧/`frame_us 23269`、42 fps、退出回文本清屏（见 `serial_earth5.log`、`serial_earth6.log`、`serial_earth7.log`）。刷新（`pushImage` 240×135×64.8KB）15.7ms/帧是帧率上限（≈64fps）。之前 `earth test` 报 `out of memory (heap)` 进不去：源码 AST ≈133KB + 纹理 + 38KB 缓存把堆用紧，改用字节码（`pycomp.py` 的 BUILTINS 已补新内建）并给缓存加最大连续块检查后稳定。
- **3D 迷宫屏保（`A:\MAZE.PY`，MINIPYB1 字节码 4,912B，源码 `tools/apps/maze.py`）**：初版 `MAZE test`（固定种子 60 帧）→ `build_us 184643`、`px 21038`、`render_us 6076 / flush_us 15121 / frame_us 21197`、**`fps 47`**、30×17 ASCII 采样画出走廊透视；交互 3s 142 帧 45 fps（`serial_maze3.log`）。用户反馈「太快了，颜色都在闪烁」后修正：相机 1.7→0.75 格/秒、转速 6→2.6 rad/s、纹理改成低对比 + 每块砖固定色差（去掉逐像素噪声）、内置纹理加 32/16/8 三级 mip + 级间混合（混合带收窄）、侧向遮光 0.72→0.88、亮度下限 0.18→0.40、**`pitch=0` 去掉地平线浮动**（浮动会让一整行底色来回切）；修正后 `render_us 7,719–8,701`、`frame_us 23,752–24,138`、**41–42 fps**、交互 12s 482 帧（`serial_maze7.log`、`serial_maze8.log`）；`WIFI` 运行前后仍 `STOPPED active=0`、`VER` `WiFi: 0 BT: 0`（不开 WiFi/蓝牙，启动堆 193KB 不变）；`tools/maze_pc_test.py` 断言完美迷宫 100 房间/199 通路格、相机不穿墙，`tools/mz_probe.py` 打印末帧相机 + 各列 `perp`（曾用它证明"整屏 `#`"是相机停在墙前 0.728 而非渲染错），`tools/mpytests/mz_fixed.py`（`A:\MPYT\mz_fixed.py`）固定地图固定相机自检 `mx ray px 20894` + 走廊画；踩坑与修复：CELLS=12（625 格 `wall` 列表）在设备上 `append` 扩容要大连续块 → `ERROR: out of memory (heap) free=169444 largest=118772`（`heap_free()` 探针 `serial_mazedbg.log`），降到 CELLS=10（441 元素）稳定。
- **模块库与 `import`**：`A:\MPYLIB\` **20 个**移植模块（`math time os os_path random heapq bisect string operator errno stat keyword gc` + `binascii base64 struct statistics fnmatch glob micropython`；`serial_mpy3.log`：`binascii` 4869/Hi、`base64` TWFu/Man、`struct` `05000000 [5]`/`fffe [-2]`/`fbffffffffffffff [-5]`、`statistics` `mean 5 median 4.5`、`fnmatch`、`glob` `[A:\DOCS\DEV.TXT, A:\DOCS\MANUAL.TXT]`、`time.gmtime(0)`→`[1970, 1, 1, 0, 0, 0, 3, 1]`、`math.factorial(12)=479001600`、`micropython.mem_info` 全部通过；PC 预检 `tools/mptest_pc.py` 171 项全过）；实测 `import math`（`sqrt(16)=4、floor(2.7)=2、pi=3.14159、cos(0)=1`）、`import math as m`、`from math import sqrt, pi as P`、`from math import *`、默认参数 `def f(a,b=10)`、`time.sleep_ms(50)` 间隔 ≥45ms、`os.getcwd/listdir/exists/mkdir/chdir/rename/remove`、`random`（seed 可复现、choice×20 有效、shuffle 和不变）、`heapq`（heapify/heappush/heappop/nlargest/nsmallest）、`bisect`（left/right/insort → `[1,3,4,5,7]`）、`os_path`（`join→A:\DIR\x.txt`、`splitext→[readme, .txt]`、`dirname/basename`）、`string/operator/errno/stat/keyword`、脚本同目录 `import mylib`（`val 7 twice(21)=42`）；错误路径 `ImportError: module 'nosuchmod' not found (search: script dir, A:\MPYLIB\, B:\MPYLIB\)`、`AttributeError: module 'math' has no attribute 'nosuch'`、`ImportError: cannot import name 'nosuch' from 'math'`、`ImportError: dotted module name 'os.path' is not supported`、`TypeError: wrong number of arguments`（见 `serial_mpylib_final.log`）。完整 micropython-lib 源码树（`python-stdlib/`+`micropython/`+`python-ecosys/`+LICENSE/README，436 文件 ≈1.36MB）曾上传到 `A:\MPYLIB\full\` 作参考/移植蓝本（`SUMMARY ok=436 fail=0`），**后为给内部闪存省空间已从设备删除**（PC 端 `tools/mpylib/full/` 保留）；`RECV` 已改为 256B/块 + 逐块 ACK + 落盘字节数复核。

- **终端页面（`serial_pages.log`、`serial_pg4/5/6.log`）**：`PAGE` → `Page 1/10`；`PAGE 2` 新页顶部是 `A:\>` 提示符；`PAGE 1` 还原整屏；串口 `ESC 3`/`ESC 0` → `[PAGE] 3`/`[PAGE] 10`；`PAGE 11`/`PAGE 0` 报 `page out of range`；**页内容隔离**：`SNAKE` 交互中 `ESC 2` → `[PAGE] 2 (overlay)` → `x` → `[PAGE] overlay closed`（键被吞）→ `q` 退出 → `PAGE 2` 仍是页 2 自己的内容（`A:\>Page 2/10` / `A:\>SCRDUMP`），没有被蛇棋盘覆盖；`SNAKE test` 结果不变。**图形程序里的叠加层（`serial_pg2.log`、`serial_pg6.log`）**：`A:\MAZE.PY` 交互中 `ESC 3` → `[PAGE] 3 (overlay)`、`x`/`z` → `[PAGE] overlay closed`、再 `ESC` 退迷宫（`frames 291 / fps 60`）；`B:\GAMES\DOOM` 交互中 `ESC 1` → `[PAGE] 1 (overlay)` → 再 `ESC 1` 换页 → `z` 关闭 → `ESC` → `DOOM2 exit sector 1 score 0 hp 100`。
- **`VER` 精简 / `CLOCK` / cd 大小写（`serial_pg2.log`、`serial_pg4.log`）**：`VER` 只输出 `Mini_OS version 1.0.0` + `Build date: Dec 24 2026 00:03:30`；`CLOCK` → `Uptime: 00:00:36  (36 s)` + `millis: 36010 ms`（`millis()`，不读 RTC）；`cd docs` → 提示符 `A:\DOCS>`、`CD b:\games` → `B:\GAMES>`、`cd testdir` → `A:\TestDir>`。
- **`VER` / `CLOCK` / 路径大小写（`serial_pg2.log`、`serial_pg3.log`）**：`VER` → 只有 `Mini_OS version 1.0.0` + `Build date: Dec 23 2026 23:41:31`；`CLOCK` → `Uptime: 00:00:21  (21 s)` + `millis: 21235 ms`；`cd docs` → 提示符 `A:\DOCS>`、`CD b:\games` → `B:\GAMES>`、`MD A:\TestDir`+`cd testdir` → `A:\TestDir>`、`cd docs\..` → `A:\>`。
- **内存保护压测（`serial_memprot.log`）**：`SETIPINFO memsize=500` → `clamped`、`total 400KB`；`=0` → `invalid memsize` + `nothing saved`；`=4` → `min 32KB, clamped`；后台占 294KB 时 `=4` → `total` 被压到 294KB；`PY t_oomhi.py` 超自身申明被杀 + 弹窗、shell 存活；3 个 300KB 后台进程 → `used 400/400KB` + `SWAP 188KB → 482KB (out 494KB)`；第 4 个 `START` 被 `not enough memory: needs 800KB, free 542KB (RAM 0 + swap 542)` 拒；逐个 `KILL` 后 `MEM/SWAP` 归零（`out 494KB, in 482KB`）。
- **WiFi（`serial_wifi1.log`、`serial_wifi2.log`）**：`WIFI SCAN` 13 个网络（`MyWifi rssi -26 ch11 WPA3` 最强）；`WIFI CONNECT` 成功 `ip=192.168.1.82 gw=192.168.1.1 rssi=-26`；`WIFI TCP 1.1.1.1 53` → `OK 227ms`、`WIFI TCP www.baidu.com 80` → `dns=183.240.99.224 OK 45ms`；`WIFI HTTP example.com /` → `HTTP/1.1 200 OK`（888 bytes）、`www.baidu.com /` → `HTTP/1.0 200 OK`（4096 bytes）；堆：开机 195KB → `WIFI ON` 130KB → `WIFI OFF` 171KB；`-DMINIOS_WIFI=0` 构建复测 `boot free=232KB`（`serial_wifi0_boot.log`）。副作用：WiFi 版固件下 `STD_STR2`/`STD_LIB2`/`STD_MANY` 编译 OOM（`serial_cc_wifi.log`、`serial_regress5.log`），其余回归（hello.py/SNAKE/hello.cpp/BENCH/CCEDIT/PYEDIT/PAGE/START+KILL/memsize）全过。
- **2.5D 游戏 `DOOM` v2（`B:\GAMES\DOOM.PY`，25,338B 字节码 / 3 关卡 / 剧情 / 存档 / 远程敌人，源码 `tools/apps/doom.py` + `tools/gen_doom_maps.py` 生成关卡）**：`RUN B:\GAMES\DOOM.PY test` → `doom target 0 alive 5 score 100 hit 1`（自动挪到敌人旁连开 3 枪击杀）、`doom levels 3 lv_ok 3 map 32x32 sector 1 ranged 1`（三张地图都能加载、出生点可站、敌人/道具表非空）、`maze_us 4953 / bill_us 177 / flush_us 14942 / rend_us 25704 / logic_us 3893 / frame_us 30308`、**`fps 33`**、`hp 75 ammo 34 fired 2 live_shots 0 save_ok 1`（远程邪教徒真的发 2 颗等离子弹并打掉 25 血、存档往返校验通过）；交互 `RUN B:\GAMES\DOOM.PY` → `DOOM2 title`（ENTER 新游戏 / C 继续 / ESC 退出）→ 每关简报（`DOOM2 sector 1 COOLING TUNNELS`）→ 玩 → `ESC` 自动存档（`DOOM2 exit sector 1 score 0 hp 100`），`DIR B:\GAMES` 出现 `DOOM.SAV 171`、`TYPE` 内容为纯文本状态；再进游戏按 `C` → `DOOM2 loaded save lv 1 hp 100`；三关（COOLING TUNNELS / DATA VAULT / CORE CHAMBER）+ 结局页 `HELLGATE SEALED`（通关删档）；近战恶魔（追+咬 7）与远程邪教徒（保持 3..6 格、每 1.7s 发等离子弹、命中 9）；玩家不能穿过敌人（`ent_free`）。**标题/简报版面**（用户反馈"开始的那一段介绍超长了，屏幕看不下"后重排）：8×8 点阵硬约束 = 每行 ≤28 字符、`y0+(n-1)*10+8 ≤ 135`；标题页由 12 行（贴死底边）压到 8 行并从 `y=34` 画，三个简报页各 6–7 行从 `y=28` 画，顺带修了 HUD `y=128→126`、右上 fps `x=196→188` 两处越界；`DOOM test` 新增版面自检 `doom title_oob 0 lines 8 maxlen 27`（设备逐像素扫底/右留边，`serial_title1.log`），PC 侧 `tools/doom_pc_check.py` 结尾校验所有 `gfx_text` 坐标/长度（越界打印 `SCREEN VIOLATIONS`、退出码 1）。踩坑修复见下条。
- **本轮三个现场 bug（都写了工具/回归）**：① `A:\MAZE.PY`/`A:\EARTH.PY` 报 `ERROR: truncated bytecode code (line 0)`——上传被截断（4856/4912、4096/4733），`RECV` 现在 `vfs_size()` 复核落盘字节数、`serial_put.py` 要求 `RECV ok <n>` 的 n == 本地长度；重传后两者 `test` 恢复（`serial_chk3.log`、`serial_doom2_reg.log`），`MAZE test` 采样改成回起点取景（不再整屏 `#`）。② 颜色不对：`doom.py` 的 `rgb()` 把绿色写成 5 位（`g//8` 应为 `g//4`）→ HUD/枪身/fps/精灵发青发紫。③"每走一步墙都在变色"：其实是贴脸精灵被放大糊满屏（`unit=H/ty`，`ty→0` 时 32 行贴图拉成整屏色带）——固件加 `SPR_MIN_TY 0.45`（只钳视觉尺寸，遮挡/光照用真实 `ty`）+ 脚本不让玩家穿敌人。另外 MINIPYB1 的 `METHOD` 表从 4 个扩到 20 个（存档解析要 `split`），`pyb_sim` 补了设备端数学内建，新增 `tools/doom_pc_check.py` 在烧录前跑 `doom.pyb`。
- **扬声器 `SPEAKER`（`serial_doom_spk.log`、`serial_doom_play3.log`）**：`setupinfo` 新键 `SPEAKER:0..10`（0=关，默认 5）；`SETIPINFO speaker=8` → `speaker=8 OK`、`VER` 显示 `Speaker: 8/10`；`=0` 静音（`beep` 直接返回、游戏照常跑）；`=12`/`=-3` 钳制并提示 `speaker range 0..10, clamped`；`=abc` 报 `speaker must be a number 0..10` + `nothing saved`；`TYPE A:\setupinfo.txt` 末行 `SPEAKER:5` 落盘确认；`beep(freq,ms)` / `volume()` 内建给脚本用。

日志见 `serial_core.log`、`serial_scripts.log`、`serial_cc.log`、`serial_t2.log`、`serial_final.log`、`serial_fresh.log`、`serial_docs.log`、`serial_dir.log`、`serial_dev.log`、`serial_sd_boot.log`、`serial_sd_dir.log`、`serial_sd_rw.log`、`serial_fmt2.log`、`serial_fmt3.log`、`serial_vmem.log`、`serial_csmall.log`、`serial_compiler.log`、`serial_c8.log`、`serial_final2.log`、`serial_oom.log`、`serial_std_cmath.log`、`serial_std_cstdio.log`、`serial_std_algo.log`、`serial_std_iostream.log`、`serial_std_getchar.log`、`serial_std_err.log`、`serial_std_regress.log`、`serial_std_fallback5.log`、`serial_a_check2.log`、`serial_mpylib_final.log`、`serial_import.log`、`serial_import2.log`、`serial_heap.log`、`serial_heap2.log`、`serial_step.log`、`serial_tmisc2.log`、`serial_bench1.log`、`serial_bench2.log`、`serial_bench_sec.log`、`serial_bench_regress.log`、`serial_ide_test.log`、`serial_ide_edit.log`、`serial_ide_edit2.log`、`serial_ide_build3.log`、`serial_ide_prompt.log`、`serial_ide_clean.log`、`serial_std2b.log`、`serial_regress2.log`、`serial_pyide_test.log`、`serial_ide1.log`、`serial_ide3.log`、`serial_repl.log`、`serial_pybprobe.log`、`serial_pages.log`、`serial_memprot.log`、`serial_wifi1.log`、`serial_wifi2.log`、`serial_wifi0_boot.log`、`serial_regress5.log`、`serial_cc_wifi.log`、`serial_final4.log`、`serial_maze2.log`、`serial_maze3.log`、`serial_maze4.log`、`serial_mazedbg.log`、`serial_doom1.log`~`serial_doom11.log`、`serial_doom_play.log`、`serial_doom_play2.log`、`serial_doom_play3.log`、`serial_doom_spk.log`、`serial_doom_run.log`、`serial_doom_prof.log`、`serial_doom_prof2.log`、`serial_doom_dbg.log`、`serial_doom_reg.log`、`serial_doom_reg2.log`、`serial_chk1.log`、`serial_chk2.log`、`serial_chk3.log`、`serial_doom2_test.log`、`serial_doom2_test2.log`、`serial_doom2_play.log`、`serial_doom2_cont.log`、`serial_doom2_reg.log`、`serial_swap2.log`、`serial_swap3.log`、`serial_swap_boot.log`、`serial_num.log`、`serial_num5.log`、`serial_lib3.log`、`serial_lib45.log`、`serial_lib_many.log`、`serial_mpy3.log`、`serial_mpy3a.log`、`serial_regress8.log`、`serial_ping.log`。

## 9. 当前限制与路线图

**限制（v1.0.0）**

- 无中文点阵（先做 ASCII 5×7；用户确认先不做中文）。
- MiniPython 字节码 VM 每条指令 ≈1.8µs、每次内建调用 50–90µs：实时图形/游戏要把热点下沉成固件内建（`DOOM` 的碰撞/视线/精灵就是）；`DOOM v2` 边界：3 张 32×32 关卡（每关 6–8 敌人 + 3–4 道具）、槽位固定 8/6/8、剧情只有 ASCII 英文、存档不含敌人坐标（读档时敌人回初始位置）、单武器 hitscan、无门/钥匙/高度变化/天花板贴图、敌人只有近战追咬与远程放弹两种 AI（无寻路/无死亡精灵）、精灵无 mip 且放大是最近邻（`SPR_MIN_TY 0.45` 钳住贴脸尺寸）、字节码脚本不支持 `import`、运行峰值 `HEAP min-free` ≈7KB；字节码脚本按 160KB 进程上限计（`MINIPYB1` 无 `mem:` 头）。扬声器只有单音通道（`Speaker.tone`，无混音/WAV/背景音乐），`SPEAKER` 只在 `setupinfo`/`SETIPINFO`。
- WiFi 已接入（STA，惰性）：代价是开机堆 232→195KB、静态 RAM +25KB、Flash +619KB，射频开启再吃 ~58KB，且让多头大编译用例（`STD_STR2`/`STD_LIB2`/`STD_MANY`）OOM → 需要大编译时用 `-DMINIOS_WIFI=0` 重编；凭据不落盘、无 HTTPS/AP 模式。BT 仍未接入（`BT_ON` 仅保存）。终端页面每页占 3060B 堆，程序运行中切页只能看（叠加层，输入不了命令）。
- MiniPython 为 MicroPython 风格子集；MiniC++ 为 C++11 子集（无类/模板/异常/指针语义/位运算等）。
- MiniPython `import`：只支持单层模块名（无包/点号模块名、无 `__init__.py`、无 `sys.path`）；模块须为 `.PY` 源码（不支持字节码模块）；无函数值（`mod.func` 不能传参）；模块 AST 常驻堆（每模块 ≈15–45KB），脚本可用堆 ≈214KB，同时 import 的模块多了会报 `ERROR: out of memory (heap) ...`（实测 3 个模块+脚本正常，8 个同进程 OOM）；`A:\MPYLIB\full\` 的原始 micropython-lib 文件多数依赖类/异常/字典/元组/生成器或 MicroPython 内置 C 模块，不能直接运行，仅作参考。
- 源码解释器（`.PY` 源码，非 MINIPYB1 字节码）的内存与栈：PY 任务栈 24KB（10KB 会踩栈金丝雀），长表达式链/深层嵌套仍可能溢出；脚本与已 import 模块的 AST 常驻堆，token 表用完即释放；游戏类交互脚本用 `getkey()`/`scr_*` 内建（`write_text("A:\dev\screen", 3060B)` 每帧永久计费 ~3060B，几十帧即 OOM）。
- 图形模式（`gfx_*`）：240×135 RGB565 无硬件加速/无 DMA 双缓冲（`pushImage` 整帧 ≈15.7ms → 帧率上限 ≈64fps）；`gfx_sphere` 缓存占 ≈3×包围盒字节（R=56 → 38KB，堆紧或最大连续块不足时自动退回逐像素直算）；旋转按纹理列量化（72 列 → 5°/列）；`gfx_text` 8×8 单色点阵无中文；图形模式里 `print` 会画花帧缓冲（统计改在 `gfx_mode(0)` 后打印）；脚本主循环需 `sleep_ms(1)` 让出 CPU，否则 5s 任务看门狗重启；大脚本（如 `earth.py` 源码 7KB → AST ≈133KB）请用 `pycomp.py` 编译为 MINIPYB1 字节码（`A:\EARTH.PY` 已是 4,733B 字节码）否则可能 `out of memory (heap)`；3D 迷宫 `gfx_maze` 只有竖直墙（无门/楼梯），墙高与走廊宽固定 1 单位、纹理近邻采样无 mipmap（远处有摩尔纹），`gfx_maze_map` ≤200×200 格；`A:\MAZE.PY` 现为 4,950B 字节码，脚本里 `int` 列表每元素是 80B `Value`，625 元素的列表扩容要 82KB 连续块会 OOM，故 CELLS=10（441 元素）。
- 无 MMU（ESP32-S3 硬件限制），进程隔离为软隔离（声明 + 计费）而非硬件页表保护。
- 单 app 分区、无 OTA；`otadata` 分区存在但未做切换。
- 子进程默认同步等待；`START` 提供后台执行（进程表 8 槽、真实堆门禁、最多 4 个并发 PY 任务；**无管道/无作业控制/无 `&` 语法糖/无 `jobs|fg|bg`**）；后台任务在被杀/结束后于下一条 shell 命令开头回收并打印 `[BG] ...`，后台 OOM 只打串口不弹窗；工作目录 `cd` 与软内存池/swap 都是全局共享（无每进程配额）；终端输出为行级原子（`term_lock`），多任务并发打印行与行会交错；`KILL` 面向任意 pid（含自己）。
- 屏幕 30×17 字符，长输出自动折行；串口/键盘输入行上限 120 字符；TE 缓冲 4KB。
- 仅文本终端，无硬件滚动；无屏幕翻转设置。
- SD 卡只支持 FAT（不支持 exFAT，exFAT 卡会在开机询问格式化）；无卡检测脚（空卡座靠 MISO 上拉 + CMD0/CMD8 探测，CMD0 最多重试 20 次×50ms；卡插着却报 `B: no SD card` 先检查是否插到底）；运行中拔卡不自动降级；格式化询问只在开机/首次访问 `B:` 时出现（20 秒无按键按“否”），另有 `FORMAT B:` 整卡 FAT32。
- 标准库是「MiniC++ 源码头文件 + 编译器内建」的子集版：有 iostream/cstdio/cmath/algorithm/cstring/string/cctype/cstdlib/ctime/climits/cassert/cfloat/numeric 的常用部分（`printf`/`sprintf` 格式受限、无 `scanf`/文件流/容器类/`s[i]` 下标，用 `schar`/`ssub`；`<cfloat>` 无常量只有 `dbl_max()` 等函数、浮点字面量无 `e` 指数；`<numeric>` 只有标量工具），`sort/reverse/find/arrsum/arrmin/arrmax/arrcount` 只接受当前作用域的数组名（不支持数组参数）；回退编译器（无 `CC.PY` 时）忽略 `#include`，只认内建函数而不会加载头文件源码。**设备编译内存有限**（WiFi 版固件 boot 堆 190KB）：估算峰值 ≤136KB 的头文件组合能编过（单头 `NUM1..5` 89–110KB、`STD_STR2` 136KB），`STD_LIB2`/`STD_MANY`（≈141–142KB，6 头 + ~40 函数）会 `ERROR: out of memory (heap)`；请少 include、拆 `.cpp`、或 `-DMINIOS_WIFI=0` 重编。**MiniPython 模块**也吃堆（源码 AST ≈20B/字节）：单模块 ≤3.5KB 较稳，`struct.py` 初版 5.1KB 在 REPL 里 import 会 `abort()`。
- `A:` 的 FAT 无日志：写盘同时硬复位可能损坏根目录（`DIR A:\` 只见 `dev`，文件仍可按名读取）；`erase_flash` 重烧可重建 `A:`（不影响 SD 卡）。
- 虚拟内存为“软内存池 + 交换文件”的软池级扩展（物理软池 400KB + 交换区 `SD_SWAP`/`FLASH_SWAP` KB，默认 1024KB/256KB，可在 `setupinfo` 配或 `SETIPINFO` 即时改），不是 MMU 页表级换页；交换文件只做溢出容量的后备/记账（`out/in` 为累计换出/换入统计）；`SD_SWAP`/`FLASH_SWAP` 都设 0 即关闭交换区（`SWAP: off`）；切走后的旧交换文件不会自动删（要手动 `DEL`）。
- 编译器以 MINIPYB1 预编译字节码形式放在 SD（`B:\BIN\CC.PY`，MiniPython 字节码 VM 执行）；设备上的 MiniPython 源码解释器放不下 64KB 编译器脚本的 token+AST（512KB SRAM 堆 ~237KB）。固件仍保留原生 MiniC++ 编译器作后备（忽略 `#include`，只有内建函数）。
- RTC、喇叭、麦克风等外设已初始化但尚未暴露为系统文件/命令。
- 性能测试 `BENCH` 给的是**特定内核**的数字（依赖链延迟 + 固定循环体，min-of-5 关中断）：不是 SPEC 式吞吐；单次 `esp_flash_read` 50µs 是轮询 SPI 事务开销；`sinf/cosf` 慢是因为 libm 走 double 软浮点；改内核后必须用 `tools/dump_bench.bat` 重新数指令，否则 GCC -O2 会把循环折叠掉（见 §20.1 与首版 `serial_bench1.log`）。
- 图形 IDE `CCEDIT`：30×14 视图（小屏，长行水平滚动）；无撤销/重做、选区/剪贴板、鼠标；Tab 只插空格；着色是 C++ 关键字/变量/函数/数字/字符串/注释/预处理/括号（不做类型检查）；文件 ≤8KB；编译/运行阻塞（≈10–30s，期间不能编辑）；被运行程序独占键盘；退出回文本模式。
- 图形 IDE `PYEDIT` + `REPL`：PYEDIT 与 CCEDIT 同限制（30×14、无撤销/选区/文件 ≤8KB、MiniPython 子集语法着色）；**Ctrl+T 的终端是全新解释器**（不共享编辑器文件里的变量，退出即丢）；REPL 只有「行尾 `:`/`\` 续行」、无自动多行块识别/无 `_` 上一条结果/Tab 补全；Ctrl+C 只取消当前输入行，不能打断正在执行的长脚本；IDE 里运行图形/键盘独占脚本（EARTH/SNAKE）会占屏，退出后 IDE 重画恢复。

**路线图（可按此继续扩展）**

1. ✅ WiFi 已接入（`WIFI` 命令族）；**BT 待接入**；WiFi 还缺 HTTPS/AP/配网与凭据持久化；`-DMINIOS_WIFI=0` 可换回 36KB 堆（代价：无 `WIFI` 命令）。
2. 中文/自定义字模与可配置字号（`charsize` 重新引入时需同步更新文本网格换算）。
3. 更完整的 MiniPython / MiniC++（类、结构体、指针/引用语义、数组参数、`vector` 等容器类、`scanf`、文件流）；已补 `cstring/string/cctype/cstdlib/ctime/climits/cassert`（见能力表）。
4. 后台作业、进程间管道与更多重定向（`<` 输入重定向）。
5. 将外设（RTC、音频、GPIO）抽象为 `A:\dev\*` 文件，并给 SD 加运行中重探测/查看卡类型。
6. 图形模式下的窗口/终端与帧缓冲 API 文件化更丰富。
7. OTA/双 app 分区与固件版本自描述。

## 10. 目录与文档索引

| 文件 | 说明 |
|---|---|
| `F:\1231\Mini_OS\README.md` | 使用手册：命令、setupinfo 字段、TE、批处理、MiniPython、MiniC++ 子集、实测记录 |
| `F:\1231\Mini_OS\PROJECT_INTRO.md` | 本文件：项目介绍 |
| `F:\1231\Mini_OS\DEVDOC.md` | 开发文档：构建链、架构、模块 API、数据格式、字节码、测试、扩展指南、排错 |
| `F:\1231\Mini_OS\src\` | 固件源码 |
| `F:\1231\Mini_OS\tools\` | 字体生成、串口自动化测试剧本与脚本 |
| `F:\1231\Mini_OS\.pio\build\minios\firmware.bin` | 构建产物 |
