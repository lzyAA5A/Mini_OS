# Mini_OS（M5Stack Cardputer / ESP32-S3）

> 文档导航：项目介绍 → [PROJECT_INTRO.md](PROJECT_INTRO.md)；开发文档（架构/模块 API/字节码/测试/扩展） → [DEVDOC.md](DEVDOC.md)；本文件是使用手册与功能/实测记录。

Mini_OS 是给 **M5Stack Cardputer（原版非 Adv：ESP32-S3FN8、8MB Flash、无 PSRAM、240×135 ST7789V2 屏、TCA8418 键盘）** 做的自研小操作系统。设计口径来自用户确认：

- **一切皆文件**：`A:` = 内部 FFat（Flash 数据分区，纯 FAT）；`B:` = microSD 卡（SPI，FAT 挂载）；虚拟设备 `A:\dev\console`（输入/输出）、`A:\dev\screen`（文本网格原始单元）、`A:\dev\fb`（RGB565 帧缓冲）、`A:\dev\mem`（内存/进程信息）都是可读写的文件。
- **权限最小化 / 软内存隔离**：每个可执行文件必须在开头申明 `minver`（最低系统版本）+ `mem`（内存需求）；进程内内存申请全部记账，超过自身申明或系统总量（`memsize`，默认/上限 400KB）立即**杀进程并弹报错**。
- **32 位 + 多任务**：ESP32-S3 32 位双核；每个可执行脚本/编辑器/编译器/虚拟机都在独立 FreeRTOS 任务（即进程）里跑，进程表可 `PS` 查看。任务只能是进程；非进程部分对文件系统只能读不能写（解释器/编辑器/VM 只通过文件 API 读写）。
- **DOS 风格命令行**，提示符 `A:\>`（切换到 SD 卡后为 `B:\>`），命令大小写不敏感，`\` 与 `/` 都能用。
- **SD 卡（`B:` 盘）**：开机自动探测并挂载；容量在 `DIR` 页脚、挂载提示与 `DRIVES` 中显示；若卡在但文件系统不是 FAT/不可读，开机提示 `Format SD card (all data will be erased)? (Y/N)`，确认后格式化为 FAT 再挂载（不确认则 `B:` 不可用）。
- **两种显示模式**：`text`（30×17 字符网格，每格 = 字符 + 颜色，135 不能被 8 整除的部分按单元格拉伸铺满）与 `graph`（240×135 每像素 RGB565 颜色）。文本/图形由 `setupinfo` 的 `display_mode` 决定，可运行时切换。
- **外设提前初始化**：开机即通过 M5Unified/M5Cardputer 初始化显示、键盘、电源、RTC、喇叭等。**WiFi 已接入但惰性**：射频只在用到 `WIFI` 命令（或 `setupinfo` 的 `WIFI_ON:1`）时才启动，`WIFI SCAN/CONNECT/TCP/HTTP` 实测可用；BT 仍未接入（`BT_ON` 仅保存）。构建开关 `-DMINIOS_WIFI=0` 可不链 WiFi/lwIP，换回 ~36KB 堆（无 `WIFI` 命令）。
- **10 张终端页面**：`Opt+1..9` / `Opt+0` 切页（`PAGE [n]` 命令等价），每页有独立的 30×17 文本网格快照（惰性分配 3060B），新页顶部带 `A:\>` 提示符。**程序运行中也能切**（含 `SNAKE` 这种文本程序与 DOOM/MAZE/EARTH/CCEDIT/PYEDIT 等图形程序）：页面内容互不干扰——程序在跑时切页只把目标页当叠加层显示并冻结推屏（网格仍归程序），任意非 `Opt+数字` 键关闭叠加层回到程序画面。
- **setupinfo 是普通文本文件**：位于 `A:\setupinfo.txt`，同时保留备份 `A:\setupinfo.bak`；缺失/损坏时自动回退备份或重建默认值；可用 `SETIPINFO key=value` 在系统内修改并即时生效。
- **TE.EXE 内置文本编辑器**（运行在文本模式）。
- **解释型可执行**：`.BAT` 批处理、`.PY` MiniPython（MicroPython 风格子集，支持 `import`；可 import 的移植模块在内部闪存 `A:\MPYLIB\`，20 个模块 ≈29.6KB；原 `A:\MPYLIB\full\` 的完整库参考源码树（436 文件 ≈1.36MB）已删除以省空间，需要时在 PC 端 `tools/mpylib/full/` 仍有副本）。
- **二进制型可执行**：`.EXE`（MiniEXE 字节码），由内置 **MiniC++（C++11 子集）编译器 `CC`** 从 `.CPP` 编译得到；标准库在 SD 卡 `B:\LIB\`（`IOSTREAM.H`/`CSTDIO.H`/`CMATH.H`/`ALGORITHM.H`/`MINILIB.H`），常用部分（`cout/cin/endl`、`printf/getchar/puts/putchar`、`sqrt/pow/sin/.../abs`、`min/max/sort/reverse/find`、`print/println/read_int/read_str/readline`）都可用。
- **图形模式示例应用**：`A:\EARTH.PY`（旋转地球，42 fps）、`A:\MAZE.PY`（类 Windows "3D Maze" 屏保：砖墙纹理透视迷宫自动漫游，慢速滑行 0.75 格/秒，41–42 fps，纹理 mip 化不闪）、`CCEDIT`/`PYEDIT` 图形 IDE；都由解释器内建 `gfx_*`（`gfx_mode/clear/pixel/get/rect/line/text/flush/tex/sphere/maze_map/maze`）驱动，图形程序不触碰 WiFi/蓝牙。
- **可执行文件按扩展名识别**，只认 `.EXE` `.PY` `.BAT`；其它扩展名直接报错。

## 硬件与构建环境

| 项 | 值 |
|---|---|
| 板子 | M5Stack Cardputer（ESP32-S3 rev v0.2，QFN56，8MB 内嵌 Flash GD25Q64，无 PSRAM，40MHz 晶振，512KB SRAM） |
| 烧录口 | COM4（USB-Serial/JTAG，VID 303A PID 1001） |
| 框架 | Arduino-ESP32（内置 ESP-IDF 5.x）+ M5Unified/M5GFX/M5Cardputer（复用 `F:\1231\cardputer\lib`） |
| 分区 | nvs 0x9000/0x5000，otadata 0xE000/0x2000，app0 0x10000/0x300000，ffat 0x310000/0x4F0000 |
| SD 卡引脚 | SPI：SCK=40，MISO=39，MOSI=14，CS=12（25MHz，挂载点 `/sd` → `B:`；无卡检测脚，空卡座由 MISO 上拉 + CMD0/CMD8 探测） |
| 固件 | `F:\1231\Mini_OS\.pio\build\minios\firmware.bin`（**1,740,016 字节**；RAM 45.2% 148,124/327,680 / Flash 51.8% 1,630,875/3,145,728，含 205KB `bench_table.h` 基准表、`CCEDIT` / `PYEDIT` 图形 IDE、`REPL`、后台任务 `START`、终端页面 `PAGE`（含叠加层）、WiFi 栈、3D 迷宫与 2.5D 渲染 `gfx_maze`/`spr_tex`/`gfx_billboard`/`gfx_los`（精灵最小绘制距离 `SPR_MIN_TY 0.45`）、扬声器 `sound`、MINIPYB1 方法表 20 个、`RECV` 落盘字节校验。`-DMINIOS_WIFI=0` 时 RAM ≈36.3% / Flash ≈31.1%） |

### 构建 / 烧录

本机（沙箱环境）构建要点：PlatformIO 核心目录需要在工作区内可写（`C:\Users\asus\.platformio` 只读），且冻结版 `esptool.exe` 无法解压 DLL；已用 `pre_esptool.py` 把 `elf2image` 与上传切到 `F:\1231\bin\esptool.exe`（pioenv 的 pip 版 esptool 5.6），核心目录用工作区 junction `F:\1231\.piohome`。

```powershell
# 一键构建（本机）
.\build.ps1            # pio run
.\build.ps1 upload     # pio run -t upload
```

等价手工命令：

```powershell
$env:PLATFORMIO_CORE_DIR='F:\1231\.piohome'
$env:TEMP='F:\1231\.tmpbuild'; $env:TMP='F:\1231\.tmpbuild'
F:\1231\.pio-venv\Scripts\platformio.exe run -d F:\1231\Mini_OS
F:\1231\.pio-venv\Scripts\platformio.exe run -d F:\1231\Mini_OS -t upload
```

> 普通开发机（PlatformIO 6.x 全局安装、可写 `~/.platformio`）直接 `pio run` / `pio run -t upload` 即可；`platformio.ini` 里的离线包路径按本机写死，换机时改成自己的即可（或删掉 `platform_packages` 让 PlatformIO 联网装）。`pre_esptool.py` 的 `ESPTOOL` 路径同理。

清空设备文件系统（让开机重新格式化并生成默认文件）：
```powershell
F:\1231\bin\esptool.exe --port COM4 erase_flash
# 然后重新 pio run -t upload
```
> **设备 `A:\` 与 PC 工程目录的区别**：Cardputer 的 `A:\` 只是 Flash 里的 FFat 数据分区（运行时文件），固件本体编译在 `app0` 分区里，PC 上的 `F:\1231\Mini_OS\src`、`tools`、`*.md` 不会出现在设备的 `DIR` 中（设备也没有 USB 大容量存储模式）。首次开机/清空重装后，设备 `A:\` 会自动生成默认文件与 `A:\DOCS` 文件夹（ASCII 版 `MANUAL.TXT`、`DEV.TXT`）；完整中文文档和源码请在 PC 上查看，项目介绍见 `PROJECT_INTRO.md`、开发文档见 `DEVDOC.md`。要在设备上建目录用 `MD 名字`，`DIR` 的类型列会显示 `<DIR>`。

## 启动流程

`setup()`：`M5Cardputer.begin()`（显示/键盘/电源/RTC 等外设提前初始化，WiFi/BT 不启动）→ 挂载 FFat（失败则格式化）→ 加载/创建 `A:\setupinfo.txt`（及 `.bak`）→ 按配置初始化软内存池与屏幕 → 启动键盘任务（Task，扫描物理键盘 + 串口调试输入）→ 注册 shell 进程（pid 1）→ 创建默认文件（`readme.txt`、`hello.bat`、`hello.py`、`hello.cpp`、`DOCS\MANUAL.TXT`、`DOCS\DEV.TXT`，仅在缺失时，并 `MD DOCS`）→ 打印启动横幅 → 探测并挂载 SD 卡（`B:`）：无卡则打印 `B: no SD card` 并继续；卡在但不是 FAT 则提示 `Format SD card (all data will be erased)? (Y/N)`，`Y` 格式化 FAT32 后挂载、`N` 退出询问，两种选择之后都继续启动 → 准备虚拟内存交换文件（大小与位置由 `setupinfo` 决定：`SD_SWAP>0` 且有 SD 时用 `B:\SWAP.SYS`（默认 1024KB），否则 `FLASH_SWAP>0` 时用 `A:\SWAP.SYS`（默认 256KB），两者都为 0 时打印 `Swap: off (SD_SWAP=0, FLASH_SWAP=0)` 不启用交换区）→ 若 `setupinfo` 的 `WIFI_ON:1` 则启动 WiFi 射频（默认 0 不启动）→ 进入 `A:\>` 命令行。（`term_begin()` 之后立刻 `pages_begin()` 建 10 张终端页面，`kbd_begin()` 在它后面，这样最早按的 `Opt+数字` 也能生效。）

串口（COM4，115200）同步镜像所有终端输出，并接受输入，可用来自动化测试（`tools/serial_run.py`）。

## setupinfo.txt

示例（首次开机自动生成，`A:\setupinfo.txt`，另有 `A:\setupinfo.bak`）：

```
screen_resolution:240*135
memsize:400
systemver:1.0
core_number:2
MACW:B0:81:84:96:E6:A0
MACB:B0:81:84:96:E6:A1
WIFI_ON:0
BT_ON:0
name:MINI-OS
display_mode:text
PSRAM:0
SPEAKER:5
SD_SWAP:1024
FLASH_SWAP:256
```

字段说明：

- `screen_resolution:W*H`：逻辑分辨率；超过物理屏 240×135 会被钳制并提示。文本网格 `cols=round(W/8)`、`rows=round(H/8)`，余数由单元格拉伸铺满（135/8=16.875→17 行）。
- `memsize:KB`：软内存池总量，默认/上限 400KB（`SYS_MEM_MAX_KB=400`）；低于 32 按 32；`SETIPINFO memsize=500` 会被钳到 400 并提示 `memsize max 400KB, clamped`。**系统总内存严格按 setupinfo**：`pm_begin(g_setup.memsize)` 启动时按文件值设置总量，`MEM` 的 `total` 永远等于 setupinfo 的 memsize、且硬上限 400KB，任何时刻都不会超过（进程申明超过物理软池的部分由交换区承载，见「虚拟内存」）。
- `systemver`：系统版本（固件决定，只读）；用于校验可执行文件 `minver`。
- `core_number`：1 或 2（保存/显示；多任务本身由 FreeRTOS 调度）。
- `MACW` / `MACB`：WiFi/BT MAC（从 eFuse 读取，只读）。
- `WIFI_ON` / `BT_ON`：0/1；`WIFI_ON:1` 会在下次开机自动开射频（`[WIFI] autostart (WIFI_ON=1)`），平时保持 0 省堆；`BT_ON` 仍只是保存值。
- `name`：机器名（1~31 字符）。
- `display_mode`：`text` 或 `graph`。
- `PSRAM`：本板无 PSRAM，只能为 0（写非 0 会报错/强制 0）。
- `SPEAKER:0..10`：扬声器音量，**0 = 关（完全静音，`sound_beep()` 直接返回），10 = 最大**（映射 M5Unified `Speaker.setVolume(level*25)`，10 → 255）。默认 5。`SETIPINFO speaker=8` 立即生效并试听一声 880Hz/60ms（0 档不响）；越界钳制并提示 `speaker range 0..10, clamped`（`-3 → 0`、`12 → 10`），非数字报 `speaker must be a number 0..10`。`VER` 会显示 `Speaker: 5/10`。脚本内建 `beep(freq, ms)` 按这个音量发声，`volume()` 读当前档位（见「声音：`beep` 与 `SPEAKER`」）。
- `SD_SWAP:KB` / `FLASH_SWAP:KB`：**交换文件（swap）的大小，单位 KB，0 = 不用**。默认 `SD_SWAP:1024`、`FLASH_SWAP:256`（与旧内置值一致）。选择规则：`SD_SWAP>0` 且 `B:`（SD 卡）已挂载 → `B:\SWAP.SYS` 用 `SD_SWAP` KB；否则 `FLASH_SWAP>0` → `A:\SWAP.SYS` 用 `FLASH_SWAP` KB；两者都 0 → 关闭交换区（`MEM` 显示 `SWAP: off (no swap file)`，进程申明只能在软内存池 `memsize` 内）。范围钳制：`SD_SWAP` 0..16384KB、`FLASH_SWAP` 0..2048KB（超限钳制并提示 `swap size range 0..16384KB, clamped`），非数字报 `swap size must be a number in KB (0 = off)`。`SETIPINFO SD_SWAP=512` 保存后**立即生效**：重建交换文件（文件大小与配置不符时先按新大小重写，见串口 `[VMEM] create B:\SWAP.SYS 512KB`）并打印 `Swap: B:\SWAP.SYS 512KB (soft pool + swap)`；有进程正在用交换区时只提示 `swap in use; new size applies at next boot`，下次开机再生效。启动日志示例：`Swap: B:\SWAP.SYS 1024KB (soft pool + swap)`；文件建不出来（空间不足/卡片错误）时打印红色 `Swap: unavailable (B:\SWAP.SYS 1024KB)` 并退回无交换区。
- 字符尺寸不做成配置项；字体固定 8×8 单元格（5×7 点阵，ASCII 32..126，先不做中文）。

`SETIPINFO key=value ...` 可一次改多项并写盘+备份；`display_mode`/`screen_resolution`/`memsize`/`name`/`speaker`/`SD_SWAP`/`FLASH_SWAP` 即时生效（交换区大小即时重建文件）。`SETUPINFO` 或 `TYPE setupinfo.txt` 查看。

## 文件系统与设备文件

- **盘符**：`A:` = 内部 FFat（FAT，带 LFN，支持长文件名），`B:` = microSD 卡（FAT）。路径大小写不敏感，`\`/`/` 均可，支持相对路径与 `..`。不带盘符的相对路径基于当前盘当前目录；写 `A:` 或 `B:`（单独两个字符）可切换当前盘（切到根目录），`CD B:\DOS` 这类带盘符的路径也会切到 `B:`。
- **SD 卡（`B:`）**：开机 `sdcard_begin()` 探测卡片（SCK=40/MISO=39/MOSI=14/CS=12，25MHz）。探测先发 160 个时钟（≥74 时钟规范）再多次尝试 CMD0（最多 20 次 × 50ms ≈ 1 秒，热插卡/新卡上电需要时间），确认 v2 卡用 CMD8（R7 应为 `00 00 01 AA`）。挂载成功时打印 `B: SD card XXXMB total, YYYYMB free`；`DIR B:\` 页脚显示 `Free: XMB / YMB`；`DRIVES` 同时列出 `A:`（KB）与 `B:`（MB）容量。三种开机结果：
  - **有卡且是 FAT**：`B: SD card 59630MB total, 59628MB free`（换新 64GB 卡后；卷容量与卡原生容量不同时多一行 `B: card raw 59638MB (volume 59630MB)`）→ 继续启动进入 `A:\>`；
  - **没有插卡**：`B: no SD card` → 交换文件按 `FLASH_SWAP`（默认 256KB）退回 `A:\SWAP.SYS`，**照常进入系统到 `A:\>`**（`DRIVES` 显示 `B: no SD card`，访问 `B:` 会报 `drive B: not ready`）；
  - **卡在但不是 FAT / 未格式化**：`B: SD card found but filesystem is not FAT/readable.` + `Format SD card (all data will be erased)? (Y/N)`（20 秒超时按“否”处理）→ 按 `Y`：`Formatting SD card (FAT32), please wait...` 用 `f_mkfs(FM_FAT32)` 整卡重建并挂载，打印 `B: SD card ... total, ... free` 后继续启动；按 `N`/ESC/Enter：`B: SD not formatted, drive B: unavailable`，**然后同样回到 `A:\>` 终端**（之后访问 `B:` 会再问一次）。选择结果会打印成 `...? (Y/N) Y` / `N`，串口发送 `y\r`/`n\r` 时残留的回车会被吞掉，不会变成一条空命令。
- **格式化 SD 卡**：`FORMAT B:` 会确认 `Format B: SD card? ALL DATA ON CARD WILL BE ERASED (Y/N)`，输入 `Y` 后用 FatFs `f_mkfs(FM_FAT32)` 整卡重建 FAT32 卷并重新挂载，输出 `Format OK: B: FAT32 XMB total`；若卷容量小于卡报告的原生容量，会同时显示 `B: card raw YMB`（例如旧卡只划了 503MB 分区、卡原生 30543MB → 格式化为整卡 30539MB）。`FORMAT` 只支持 `B:`。
- **串口上传**：`RECV <文件> <字节数>` 打印 `RECV <path> <n> bytes READY` 后暂停键盘任务的串口消费，接收 n 个原始字节并写入文件，完成后打印 `RECV ok ...`；PC 端用 `tools/serial_put.py COM4 115200 B:\path localfile` 上传文件（用于把 SD 编译器/库/测试文件写入设备）。
- 虚拟设备只在 `A:` 盘（`B:` 下的 `dev` 是普通目录）：`A:\` 根目录的 `DIR` 会列出 `dev` 文件夹，`DIR A:\dev` 或 `CD dev` 后 `DIR` 可见：

| 设备文件 | 含义 | 读 | 写 |
|---|---|---|---|
| `A:\dev\console` | 终端控制台 | 读键/串口事件（阻塞最多 5s/次） | 写入即输出到终端 |
| `A:\dev\screen` | 文本网格原始单元数组：每格 6 字节 `{u16 ch, u16 fg, u16 bg}`（RGB565） | 原始字节 | 写后立即刷新屏幕 |
| `A:\dev\fb` | 帧缓冲：`W*H*2` 字节 RGB565（小端） | 原始字节 | 写后立即推送屏幕 |
| `A:\dev\mem` | 内存池与进程表文本快照 | 文本 | 只读 |

例：`TYPE A:\dev\mem`、`ECHO hi > A:\dev\console`、`DIR B:\`、`B:`、`DRIVES`。跨盘 `COPY A:\x B:\y` 可用；`REN` 不能跨盘（会报 `cannot rename across drives`）。

## 可执行文件申明与进程/内存

可执行文件（`.PY`/`.BAT`/`.EXE`）开头 512 字节内（一般就是第一行注释）写申明：

```
minver:1.0 mem:60KB
```

- `minver`：最低 Mini_OS 版本；大于当前 `1.0` 时拒绝运行（`requires Mini_OS >= 2.00 (system is 1.00)`）。
- `mem`：进程内存申明（KB），默认 60KB，范围钳制 4~1024KB；也可写纯数字。**物理软池**（`setupinfo` 的 `memsize`，默认/上限 400KB）之外的申明部分由交换区（虚拟内存）承载。
- 典型写法：`.PY` 用 `# minver:1.0 mem:24KB`，`.BAT` 用 `rem minver:1.0 mem:8KB`，`.CPP` 用 `// minver:1.0 mem:48KB`（编译时写入 `.EXE` 头部）。
- 启动前检查：`minver` 不满足或系统可用内存不足 → 报错不启动。
- 运行期软分配：解释器/编辑器/编译器/VM 的源码、字符串、列表、AST、字节码、栈帧等都计入进程申明与系统内存（物理软池 + 交换区）；**超出进程申明或"物理池+交换区"总量立即终止该进程**，屏幕底部弹出红色报错横幅 2.8 秒（同时串口打印 `[OOM] ...` / `[POPUP] ...`），shell 恢复提示符。
  - 实测：`mem:4KB` 的 `.PY` 循环拼接字符串，被 `OUT OF MEMORY: PY.EXE killed (need 263 > limit 4KB)` 终止并弹窗（进程申明上限内仍会被杀）。
  - **虚拟内存（软内存池 + 交换文件）**：交换文件位置/大小由 `setupinfo` 的 `SD_SWAP`/`FLASH_SWAP` 决定（默认 `B:\SWAP.SYS` 1024KB；无 SD 或 `SD_SWAP=0` 时 `A:\SWAP.SYS` `FLASH_SWAP` KB，默认 256KB；两者都 0 则关闭交换区），启动时打印 `Swap: B:\SWAP.SYS 1024KB (soft pool + swap)`。进程申明超过物理池空闲的部分（例如 `memsize` 400KB 时申明 `mem:600KB`）自动记入交换区；`MEM` 输出多一行 `SWAP: used XKB / YKB on B:\SWAP.SYS (out NKB, in MKB)`（out/in 为累计换出/换入量）。实测：`mem:600KB` 的 `.PY` 拼接 3KB 字符串正常跑完（`out 137KB, in 125KB`），退出后 `SWAP used 0KB`；`mem:4KB` 仍按进程上限被杀。这是软池级的虚拟内存（不是 MMU 页表级的物理换页），交换文件是溢出容量的后备存储。

进程表（`PS`/`MEM`）：`PID / NAME / 已用/申明 KB / RUN|END / (builtin)`。`KILL pid` 可发终止请求。`TE`/`PY`/`BAT`/`CC`/`VM` 都是独立进程（FreeRTOS 任务，优先级 2，绑 core 0），shell 为 pid 1（loopTask，core 1）；键盘扫描是内核任务（优先级 3，core 0）。进程表 `PROC_MAX=8`（含 shell 自己，所以最多 7 个后台）。

### 多任务：后台进程 `START`

```
START 文件 [参数]     # 后台启动，立刻回提示符
PS / TASKS            # 列出所有进程（RUN / END）
KILL PID              # 终止（子进程在语句/循环检查点自行退出，≤300ms）
```

- `START` 与前台执行共用同一套解析/申明/内存检查，只是不等待；启动后打印 `Started <名> pid=N mem=MKB (background)`。
- shell（core 1）与被 `START` 的任务（core 0）**真并行**：后台任务边跑边打印时 shell 仍能输入命令；也可以 `START` 后再 `RUN` 前台任务，两个进程同时在跑。
- 后台任务结束（或被杀）后，在**下一条命令**执行前被回收：打印 `[BG] PY.EXE pid=N finished rc=0`（被杀 `rc=-2`；OOM 时 `[BG] ... KILLED (OOM): <原因>`），释放它的软内存/交换区占用与槽位。
- 终端输出加了递归互斥锁（`term_lock/term_unlock`，`term_putc/term_puts/printf/flush` 内部自动加），`print` 整行拼接后一次 `term_puts`，所以多任务并发打印不会把字符插进别人行中间（行级原子，行与行之间仍会交错）。
- 内存/任务上限：软内存池（`memsize` 400KB）+ 交换区（`SWAP.SYS`，大小见 `setupinfo` 的 `SD_SWAP`/`FLASH_SWAP`，默认 1024KB）按进程计费共享；**真实堆**也要够（新任务栈 24KB(PY)/12KB(VM)/8KB(BAT) + 解释器堆 ≈40KB）——`proc_spawn` 会检查 `free ≥ stack+40KB` 且 `largest ≥ stack+16KB`，不够就拒绝并给出 `cannot spawn process (heap too low: free 77KB largest 31KB, need 64KB for 24576B stack)`，**不会**再 abort 重启（实测 5 个并发 PY 任务曾触发 `abort()` 重启，现已拦住；实际可同时跑 **4 个** `t_memhold.py` 级别的 PY 进程，VM/BAT 轻任务能占满 8 个槽）。
- 已知边界：`START` 只支持文件（`.EXE`/`.PY`/`.BAT`），不带图形/交互式内置命令（TE/CCEDIT/PYEDIT/REPL 只能前台）；工作目录（`cd`）与终端光标是全局共享的，后台任务 `chdir` 会影响 shell；后台任务的 `KILL` 检查点在解释器/VM/BAT 的语句与循环处，原生 `BENCH` 这类无检查的同步命令只能用 `Ctrl+C`/复位打断。

### 多任务与 swap 实测（`serial_mt1..8.log`）

- 基本：`START A:\MPYT\t_memhold.py 50 mt1` → `Started t_memhold.py pid=2 mem=800KB (background)`；再 `START ... 20 mt2` → pid=3；`START hello.py` → pid=4 跑完被回收 `[BG] PY.EXE pid=4 finished rc=0`；`MEM` 显示 `used 71KB / total 400KB`（pid2 50KB + pid3 21KB 计费）；`KILL 2` → `killed pid 2` + `[BG] PY.EXE pid=2 finished rc=-2`；`KILL 3` 后 `MEM used 0KB / free 400KB`（`serial_mt1.log`）。
- 前台+后台并存：`START ... 120 bgA` 后 `RUN hello.py` 正常跑，`PS` 见 shell + `PY.EXE 119/800KB RUN`，`MEM used 119KB`，前台退出后只剩后台那 119KB（`serial_mt6.log`）。
- **swap 溢出**：`START ... 300 memA` → `MEM: used 294KB / 400KB / free 106KB`、`SWAP used 0`；再 `START ... 300 memB` → `MEM: used 400KB / free 0KB`、`SWAP: used 188KB / 1024KB on B:\SWAP.SYS (out 193KB, in 0KB)`（pid3 的 294KB 里 188KB 记进交换区）；`KILL 2` 后 `MEM used 107KB`（只剩 pid3 实物）而 `SWAP used 188KB` 仍被 pid3 占着；`KILL 3` 后 `MEM used 0KB / free 400KB`、`SWAP used 0KB / 1024KB (out 193KB, in 188KB)`（`serial_mt2.log`）。
- **RAM+swap 全满拒绝**：两个 `380KB` 进程后 `MEM: used 400KB / free 0KB`、`SWAP: used 345KB (out 353KB)`；再 `START ... 950 bigC`（申明 `mem:800KB`）→ `not enough memory: needs 800KB, free 679KB (RAM 0 + swap 679)`，不影响已有进程；`KILL 2/3` 后归零 `out 353KB, in 345KB`（`serial_mt3.log`）。
- **后台 OOM 隔离**：`START A:\MPYT\t_oomhi.py`（`mem:200KB` 却占 400KB）→ 串口 `[OOM] OUT OF MEMORY: PY.EXE killed (need 1000 > limit 200KB)`，下一条命令回收时打印 `[BG] PY.EXE pid=2 KILLED (OOM): ...`，`PS` 只剩 shell，`MEM used 0KB`；前台 OOM 仍走弹窗（`[POPUP] ...`）；`serial_mt4.log`、`serial_mt8.log`。
- **进程表满 / 槽回收**：用 115B 的 VM 占位程序 `A:\MPYT\t_spin.exe`（`while(1) delay(100)`）`START` 7 次 → pids 3..9，第 8 次 `cannot spawn process (process table full (8/8))`；`KILL 3` 后立刻又能 `START`（pid=10，槽位复用），`MEM` 显示 8 个 VM 各 2/60KB（`serial_mt7.log`）。
- 回归（改动 `proc_current`/`term` 锁后全部重跑）：`VER / DIR A: / DRIVES / MEM / hello.py / hello.bat / SNAKE test / CC hello.cpp + hello / t_pow.py / CCEDIT test / PYEDIT test / BENCH CPU / DELTREE / DIR B:` 全部正常（`serial_regress4.log`）。

### 内存保护实测（`serial_memprot.log`）

保护层逐条压测（软池 `memsize` = 400KB，硬上限 400KB）：

| 保护点 | 触发 | 实测结果 |
|---|---|---|
| setupinfo 上限钳制 | `SETIPINFO memsize=500` | `memsize=500 OK (memsize max 400KB, clamped)`，`MEM total 400KB` |
| 最小值钳制 | `SETIPINFO memsize=4` | `memsize=4 OK (memsize min 32KB, clamped)`，`MEM total 32KB` |
| 非法值 | `SETIPINFO memsize=0` | `memsize: invalid memsize` + `nothing saved to A:\setupinfo.txt` |
| 总量不得低于已用 | 后台占 294KB 时 `SETIPINFO memsize=4` | `MEM: used 294KB / total 294KB / free 0KB`（`pm_set_total_kb` 下限取已用）；改回 400 后 `free 106KB` |
| 进程超自身申明 | `PY A:\MPYT\t_oomhi.py`（`mem:200KB` 占 400KB） | `[OOM] OUT OF MEMORY: PY.EXE killed (need 1000 > limit 200KB)` + `[POPUP] ...`；shell 存活，`MEM used 0KB` |
| 物理池溢出到交换区 | `START A:\MPYT\t_memhold.py 300 A..C` | 3 个后台进程：`used 294KB` → `400KB/400KB free 0KB` + `SWAP used 188KB` → `SWAP used 482KB / 1024KB (out 494KB)`，三者都活着 |
| 启动前总量检查 | `START ... 300 D`（申明 800KB，`free 542KB`） | `not enough memory: needs 800KB, free 542KB (RAM 0 + swap 542)`，不影响已有进程 |
| 回收归零 | 逐个 `KILL 3/4/5` | `used 400KB → 107KB → 0KB`；`SWAP used 482 → 294 → 0KB (out 494KB, in 482KB)`；`PS` 只剩 shell |
| 真实堆门禁 | 后台任务数超标（见多任务） | `cannot spawn process (heap too low: free … largest …, need … for 24576B stack)` |

- 结论：**总量**（`memsize`，硬上限 400KB）永远不超过、**单进程**（申明 `mem:`）超了必杀、**池满**时启动被拒、**杀后**软池与交换区记账都归零。
- 附带发现：`RAM + swap full` 那条 OOM 文案（`... (RAM %dKB + swap full)`）在脚本里很难触发——因为启动前的 `decl.mem_kb > pm_virt_free_kb()` 门禁已经拦住了，只有并发场景才可能走到。
- 顺手修的文案：`SETIPINFO` 里有失败项时不再误报 `saved to A:\setupinfo.txt`（改打 `nothing saved to A:\setupinfo.txt`）；`memsize` 小于 32 现在会明确提示 `memsize min 32KB, clamped`。

## 终端页面（`PAGE` / `Opt+1..9` / `Opt+0`）

- 10 张页面：`Opt+1`..`Opt+9` → 第 1..9 页，`Opt+0` → 第 10 页。串口没有 Opt 键，用 `ESC` + `1..9`/`0` 等效（自动化测试用）；命令行 `PAGE`（查询）或 `PAGE n`（切换）。
- 每页有**自己的整屏文本网格快照**（`MAX_CELLS` 个 `TextCell`，3060 字节）+ 光标位置；缓冲在用到该页时才惰性分配（`heap_caps_malloc(3060, MALLOC_CAP_8BIT)`），10 页全用满 ≈30KB 堆。实测 `HEAP free`: 232KB → 223KB → 220KB（每页 ~3KB）。
- 没用过的页（新页）：清屏 + 顶部一行 `A:\>` 风格的当前目录提示符（青色，即 `vfs_cwd()` + `>`），光标停在提示符后；回来过的页：整屏还原（内容 + 光标）。
- **页内容隔离**：shell 空闲时切页 = 真正换页（把当前网格存回自己那页，把目标页整屏搬进 `g_screen._cells`）；**有前台程序在跑**（`SNAKE.PY` / `TE` / `CCEDIT` / `PYEDIT` / `REPL` / 图形游戏等，`shell.cpp` 的 `FgAppScope` → `pages_app_enter/exit` 计数，或 `g_screen.mode() != DM_TEXT`）时，网格归程序所有，切页只当**叠加层**显示目标页，**不改也不搬运任何页的网格**，程序继续在自己的网格里跑（蛇不会把别的页画花）。
- **叠加层**：目标页内容用 `g_screen.renderCellsFrom(页快照)` + `pushNow()` 画到屏幕上，同时 `g_screen.setFrozen(true)`（`Screen::flush()` 直接 return，`pushImage` 不发生），串口打 `[PAGE] N (overlay)`。冻结期间程序照常往帧缓冲/网格里画，叠加层不会被覆盖。
- 叠加层期间除 `Opt+数字` 以外的任意按键（含 ESC / 回车 / 空格 / 串口任意字节）只用来**关闭叠加层**并吞掉该键（不会传给程序）：`pages_overlay_close()` → `setFrozen(false)` + `g_screen.commit()`（文本程序把最新网格重画、图形程序推最新一帧），串口打 `[PAGE] overlay closed`。叠加层里再按一次 `Opt+数字` 直接换成另一页；按程序自己那一页的 `Opt+数字` 等于关掉叠加层。程序结束回到 shell 后叠加层自动失效（`pages_overlay_active()` 检查 `appOwnsGrid()`）。
- 实测（`serial_pg2.log`）：`A:\MAZE.PY` 交互运行时串口 `ESC 3` → `[PAGE] 3 (overlay)` → `x` → `[PAGE] overlay closed` → `ESC` → 迷宫正常退出并打印统计（`maze frames 292`、`fps 57`）；`B:\GAMES\DOOM` 交互运行时 `ESC 1` → `[PAGE] 1 (overlay)` → 再 `ESC 1` → `[PAGE] 1 (overlay)`（换页）→ `z` → `[PAGE] overlay closed` → `ESC` → `DOOM2 exit sector 1 score 0 hp 100`，存档/统计一切正常。
- 实测（`serial_pg4.log`/`serial_pg5.log`/`serial_pg6.log`）：`PAGE 2` 新页顶部就是 `A:\>` 提示符（`SCRDUMP` 第 0 行 `A:\>Page 2/10`）；`SNAKE` 交互运行时 `ESC 2` → `[PAGE] 2 (overlay)` → `x` → `[PAGE] overlay closed`（键被吞、蛇没动）→ `q` 退出 → `PAGE 2` 看到的是**页 2 自己的内容**（`A:\>` 提示符 + 当时那页的命令回显），没有被蛇的棋盘盖掉；`SNAKE test` 仍 `demo score 0 len 3 head 15 9`；`MAZE` 交互 `ESC 3` → 叠加层 → `z` 关闭 → `ESC` 退出（291 帧、`fps 60`）；`EARTH test` 40fps、`hello.py`、`CC hello.cpp`→310B、`hello`、`MEM`（`HEAP free 187KB min-free 74KB`）全过。
- 局限：改 `screen_resolution` 后旧快照按 30×17 整块搬移可能错位；没有页面标题的滚动历史（只有当前整屏）；快照不含终端颜色状态；shell 空闲时切页会重置共享的 term 光标到该页记录的位置（同一个 shell，10 张屏共用输入）；叠加层不含图形帧缓冲（程序画面在关闭叠加层时由最新一帧/网格推回，若程序已退出则退回文本页）。

## WiFi（`WIFI` 命令，STA 模式）

```
WIFI                       # 状态：state / active / ip / mac / ssid / gw / mask / rssi
WIFI ON | OFF              # 开/关射频
WIFI SCAN                  # 阻塞扫描，按 RSSI 降序列出：序号 rssi 信道 加密 SSID
WIFI CONNECT ssid [pass]   # 连接（最多等 15s；硬失败约 2.5s 提前返回）
WIFI DISCONNECT
WIFI TCP host port         # DNS 解析 + TCP 连接，打印解析到的 IP、OK/FAIL、耗时 ms
WIFI HTTP host [/path]     # 明文 HTTP/1.0 GET（80 端口）：状态行 + 200 字节正文预览 + 读到的字节数
```

- 实现：`src/wifinet.*`（Arduino `WiFi` 封装 → esp_wifi + lwIP），**惰性初始化**——第一次用到 `WIFI` 或 `setupinfo` 的 `WIFI_ON:1` 才 `WiFi.mode(WIFI_STA)`（`setSleep(false)` 低延迟）。`WIFI HTTP` 自己用 `WiFiClient` 拼请求读响应（不引 HTTPClient/mbedTLS，省 Flash），只支持明文 HTTP。
- **内存代价（实测）**：链入 WiFi 栈后开机堆 232KB → **195KB**（静态 .bss 多 ~25KB：lwIP/esp_wifi 的表，如 `g_cnxMgr` 4.1KB、`s_wifi_nvs` 1.5KB、`gWpaSm` 1.2KB、`dns_table` 1.2KB…）；`WIFI ON` 再吃 ~58KB（剩 130KB）；`WIFI OFF` 只还回一部分（剩 171KB，库内部结构常驻）。`platformio.ini` 的 `-DMINIOS_WIFI=0` 不链 WiFi/lwIP：RAM 144,172→118,896、Flash 1,598,463→979,327、开机堆回到 232KB，`WIFI` 命令改打 `WiFi not built in this firmware (build flag MINIOS_WIFI=0)`。
- **副作用（重要）**：堆从 232KB 降到 195KB 后，编译期更容易 OOM——WiFi 版固件实测能编 `hello.cpp`、`B:\TESTS\ISA.CPP`、`STD_TEST`、`STD_CMATH/STD_CSTDIO/STD_ALGO/STD_IOSTREAM`，但多头的 `STD_STR2`/`STD_LIB2`/`STD_MANY` 报 `ERROR: out of memory (heap) free=133928 largest=51188`；用 `-DMINIOS_WIFI=0` 重编（232KB 堆）即可编过。而且 `WIFI ON` 用过之后堆只剩 130KB、`OFF` 后 171KB 且更碎，那之后连 `STD_LIB2` 也编不动——要跑大编译先复位一次。
- 实测（`serial_wifi1.log`、`serial_wifi2.log`，COM4）：`WIFI SCAN` → 13 个网络（最强 `MyWifi rssi -26 ch11 WPA3`、`mu`、`DIRECT-34-HP M233 LaserJet` 等）；`WIFI CONNECT MyWifi <密码>` → `[WIFI] init heap=195KB` / `[WIFI] ready mac=… heap=136KB` / `WiFi connected: ip=192.168.1.82 gw=192.168.1.1 rssi=-26`；`WIFI` → `CONNECTED ip=192.168.1.82 mac=B0:81:84:96:E6:A0` + `ssid=MyWifi gw=192.168.1.1 mask=255.255.255.0 rssi=-27`；`WIFI TCP 1.1.1.1 53` → `dns=1.1.1.1 OK 227ms`；`WIFI TCP www.baidu.com 80` → `dns=183.240.99.224 OK 45ms`；`WIFI HTTP example.com /` → `HTTP/1.1 200 OK` + 正文预览（`888 bytes read`）；`WIFI HTTP www.baidu.com /` → `HTTP/1.0 200 OK`（`4096 bytes read`）。全程 `MEM` 软池 `used 0KB`——WiFi 只吃真实堆，不进软内存池。
- 注意：`WIFI CONNECT` 的密码会明文出现在串口日志与计划文件里（`serial_wifi2.log`、`tools/plan_wifi2.txt` 已把密码替换成 `********`）；密码不落盘、不写 `setupinfo`，重启后需重连。开机不自连（除非 `SETIPINFO wifi_on=1` 后下次开机 autostart，且仍需 `WIFI CONNECT` 提供 SSID/密码，`setupinfo` 不存凭据）。

## 命令速查（`HELP`）

内置（无扩展名）：
`DIR [路径]`、`CD [路径]`、`CLS`、`DRIVES`（列出 A:/B: 容量）、`FORMAT B:`（格式化 SD 卡为 FAT32，需 Y 确认）、`RECV 文件 字节数`（串口原始上传）、`BENCH [CPU|ALU|MEM|FP|CACHE|FLASH]`（设备性能测试，见「性能测试」）、`ECHO 文本`、`TYPE 文件`、`COPY 源 目标`、`DEL 文件`、`REN 旧 新`、`MD 目录`、`RD 目录`、`DELTREE 目录`（递归删除整棵目录树，删除文件数/目录数会打印；拒删根目录与虚拟 `A:\dev`）、`VER`（只打系统版本 + 编译日期：`Mini_OS version 1.0.0` / `Build date: Dec 23 2026 23:41:31`）、`CLOCK`（开机以来相对时间：`Uptime: %ud %02u:%02u:%02u  (%u s)` + `millis: %u ms`，不读 RTC）、`MEM`（软池 + 交换区 + 进程表）、`PS`/`TASKS`、`KILL PID`、`SETIPINFO k=v ...`、`SETUPINFO`、`HELP`、`TE [文件]`（=TE.EXE）、`CCEDIT [文件.cpp]`（图形 C++ IDE，见下）、`PYEDIT [文件.py]`（图形 MiniPython IDE：高亮/彩虹括号/自动缩进/补全/运行/进终端，见下）、`REPL`（交互式 MiniPython 终端）、`START 文件 [参数]`（后台任务，见「多任务：后台进程 START」）、`PAGE [n]`（终端页面切换，10 页，见「终端页面」）、`WIFI [ON|OFF|SCAN|CONNECT ssid pass|DISCONNECT|TCP host port|HTTP host path]`（见「WiFi」）、`CC 文件.cpp`（运行 SD 上的编译器 `B:\BIN\CC.PY`）、`PY 文件.py`、`RUN 文件`（隐藏调试：`SCRDUMP` 输出文本网格与帧缓冲统计）。盘符切换：`A:` / `B:`。

- 重定向：`>` 截断写、`>>` 追加（除 ECHO 外由通用 token 解析处理，ECHO 特殊处理以保留引号/缩进）。
- `ECHO`：按原始文本输出（保留引号和行首空格）；引号外的 `>`/`>>` 才是重定向；整段被双引号包住时输出时去掉最外层引号。例：
  - `ECHO hello world` → 打印 `hello world`
  - `ECHO hello > a.txt` → 写入 `hello`
  - `ECHO "  cin >> x;" >> t2.cpp` → 追加 `  cin >> x;`
- 可执行查找：无扩展名命令先查内置；再依次找 `NAME.EXE`、`NAME.BAT`、`NAME.PY`；带扩展名只按 `.EXE`/`.PY`/`.BAT` 分派，其它扩展名报错 `not executable: unknown extension .XXX (only .EXE .PY .BAT)`。带扩展名的 `.TXT`/`.CPP` 等不会被执行。
- 游戏/示例文件（在文件系统里，不在内置表里）：`A:\SNAKE.PY`（贪吃蛇）、`A:\EARTH.PY`（旋转地球）、`A:\MAZE.PY`（3D 迷宫屏保）、**`B:\GAMES\DOOM.PY`（2.5D 射击，SD 卡）**——`RUN 路径` 或切到所在盘/目录后直接输文件名；`DOOM` 的 `test` 参数跑无输入基准模式。

## TE.EXE 文本编辑器

- 启动：`TE 1234` 或 `TE.EXE 1234.TXT`（大小写不敏感）。文件名先按原样、无扩展名时再试 `+".TXT"` 查找已存在文件；都对不上就默认新建（无扩展名时新建 `1234.TXT`）再打开。
- 始终运行在文本模式（退出时恢复进入前的显示模式并清屏）。
- 界面：第 0 行反色标题（`TE  文件名 *`），第 1~15 行文本区（每行 29 列自动折行），第 16 行状态栏 `Lnn Cnn ^S Save ESC Exit *`。
- 按键：字符/Enter 插入，Backspace/Delete 删除，Tab 插 2 空格，方向键移动（↑↓ 按视觉行），**Ctrl+S 保存**，**ESC 或 Ctrl+Q 退出**（有修改时提示 `Save changes? Y/N/ESC`）。
- 缓冲区 4KB（超出显示 `TRUNCATED at 4KB`）；保存为纯文本（加载时把 CRLF 归一成 LF）。

## 图形 IDE：`CCEDIT`（MiniC++ 编译器图形界面）

`CCEDIT [文件.cpp]`（`CCEDIT.EXE`，固件内置进程）是 Mini_OS 的图形化 C++ 编辑器 + 编译器前端：直接画 240×135 帧缓冲（图形模式，8×8 字格 = 30 列 × 16 行），一边写代码一边编译/运行。

- 界面：第 0 行标题栏（深蓝，`文件名[*] 行:列`）；第 1~14 行代码区（黑底，30 列 × 14 行，光标所在行/列自动滚动）；第 15 行状态栏（深灰，快捷键提示 / 提示信息）。
- **语法高亮**（每键重跑词法着色，全文件 ≤8KB）：关键字/类型（青）、变量/标识符（浅蓝）、**函数名**（黄，标识符后跟 `(`）、数字（橙）、字符串/字符（绿）、注释（灰）、`#...` 预处理行/头文件（品红）、标点（浅灰）。
- **彩虹括号（自动换色区分括号）**：`( ) [ ] { }` 按**嵌套深度**取 6 色循环（红/琥珀/绿/天蓝/品红/紫，深度 0..5 再取模）。光标落在括号上（或紧邻括号）时，该括号与**配对括号**都做底色高亮；配对扫描自动跳过字符串/字符/注释里的括号。
- **自动缩进**：Enter 继承当前行缩进；行尾是 `(`/`[`/`{` 再加一级（2 空格）；`{` 紧跟 `}` 时展开成三行并把光标放在中间带缩进的那行；行首只有缩进时输入 `}` 会先自动回退一级再插入。
- **自动补全大小中括号**：输入 `(` / `[` / `{` 自动补上配对的 `)` / `]` / `}` 并把光标放中间（`"` / `'` 也成对）；光标前就是配对右括号时再按右括号**跳越**过去不重复插入；在空括号对中间按 Backspace **成对删除**；行首退格会把下一行并到上一行并吞掉缩进。
- **编辑**：字符插入、Enter、Backspace、Delete、Tab（补到 2 列对齐）、←→↑↓、Ctrl+A 行首、Ctrl+E 行尾、**Ctrl+S 保存**、**Ctrl+Q / ESC 退出**（有修改时状态栏出现 `Save changes? Y/N/ESC`）。行超宽时按光标水平滚动（右侧内容滚出屏幕）；文件名解析和 TE 一样（先原样、无扩展名再试 `+".CPP"`，都不存在则新建空文件，默认 `A:\MAIN.CPP`）；文件 ≤8KB（超出截断）。
- **编译 / 运行（结果画在 IDE 里）**：**Ctrl+B = 保存并编译**，**Ctrl+R = 保存 + 编译 + 运行**。编译器本体就是 SD 卡上的 `B:\BIN\CC.PY`（借 `shell_exec_line("CC 文件")` 起进程），输出经终端捕获钩子（`term_set_sink`）收进 **OUTPUT 面板**：标题栏橙色 `OUTPUT  Esc=back  ^R=run`，正文 30 列换行、▲▼滚动、实时刷新；编译成功后 Ctrl+R 会接着运行同名 `.EXE`，程序输出也实时进面板（程序的 `cin` 仍从键盘读）。`Esc`/`Enter` 回到编辑器。编译失败的 `ERROR: Compile error: ...` 原样显示在面板里。编译期约 10–30 秒（阻塞在面板，屏幕显示 `Compiling 文件 ...`）。
- 自检：`CCEDIT test`（不经图形界面）把词法配色类/括号配对/自动补全/缩进/去缩进的编辑结果、屏幕模型（字符 + 颜色类 + 光标/配对标记）与 OUTPUT 面板内容打到串口，便于自动化验收（`serial_ide_test.log`）。
- 实测（COM4）：`CCEDIT test`（配色类、`[`/`{` 配对、`f(` → `f()` pos=2、`)` 跳越 pos=4、空对 Backspace、`int main() {` + Enter → `{\n  \n}`、续行缩进、行首 `}` 回退）；串口键入 `int main() {`+Enter+`cout << "hi!" << endl;`+Enter → Ctrl+S → Ctrl+R → 面板/串口出现 `Compiled IDET4.CPP -> IDET4.EXE (88 bytes)` + `hi!`，退出后 `TYPE` 文件内容缩进正确、`IDET4` 直接运行输出 `hi!`（见 `serial_ide_build3.log`）；`x = f(` 自动补 `)`、Ctrl+B 把 `ERROR: Compile error: expected declaration ...` 收进面板（`serial_ide_edit.log`）；ESC 提示保存 + Y 保存 / N 放弃 / ESC 取消（`serial_ide_prompt.log`）。
- 已知限制：30×14 视图（小屏）；无撤销/重做、无选区/剪切/复制/粘贴、无鼠标/触摸、无 Tab 展开（Tab 插空格）、无括号自动跳过中间内容的智能退格以外的重构；每行超 30 列靠水平滚动；不支持 `.PY`/`.BAT` 语法；`CCEDIT` 运行在图形模式，期间 `SCRDUMP` 的文本网格是旧的（IDE 用帧缓冲，不看字符网格）。

## 图形 IDE：`PYEDIT`（MiniPython 图形界面）+ `REPL` 终端

`PYEDIT [文件.py]`（`PYEDIT.EXE`，固件内置进程；`src/pyedit.cpp`）是与 `CCEDIT` 同一个模子的 **MiniPython 图形 IDE**：240×135 帧缓冲、30 列 × 16 行（标题 + 14 行代码 + 状态栏），写 `.PY` 一边运行一边进终端。

- **Python 语法高亮**（每键重跑词法着色，全文件 ≤8KB）：关键字（青：`def return if elif else while for in not and or import from as True False None break continue pass global lambda class try except finally raise del is with yield assert ...`）、**内建函数**（品红：`print len range int float str abs min max input chr ord sqrt ... getkey scr_* gfx_*` 等 80+ 个）、**用户函数名**（黄：标识符后跟 `(`）、变量/标识符（浅蓝）、数字（橙）、字符串（绿：`'...'`/`"..."`/三引号跨行；`#` 在字符串里不算注释）、注释（灰：`#` 到行尾）。
- **彩虹括号（自动换色区分括号）**：`( ) [ ] { }` 按嵌套深度取 6 色循环；光标落在/紧邻括号时该括号与配对括号底色高亮（配对扫描自动跳过字符串/注释里的括号）。
- **自动缩进**：Enter 继承当前行缩进，行尾是 `:` 再加一级（**4 空格**，Python 惯例）；**智能回退**：按 Enter 时若下一行已以 `else`/`elif`/`except`/`finally` 开头会自动回退一级；行首退格把下一行并上来并吞掉缩进。
- **自动补全大小中括号**：`(`/`[`/`{` 自动补配对并把光标放中间，`"`/`'` 也成对；光标前就是配对右括号/引号时按它**跳越**；空对中间按 Backspace **成对删除**；Tab 补到 4 列对齐。
- **运行（结果画在 IDE 里）**：**Ctrl+S 保存**；**Ctrl+R = 保存并运行**（`shell_exec_line("RUN 文件")`，输出经终端捕获钩子收进 OUTPUT 面板，30 列折行、▲▼滚动；**Ctrl+B 同 Ctrl+R**）；`Esc`/`Enter` 回编辑器；`Ctrl+E` 跳到底部跟随；`Ctrl+Q`/`ESC` 退出（有修改时 `Save changes? Y/N/ESC`）。文件名解析同 CCEDIT（无扩展名补 `.PY`，不存在则新建空文件，默认 `A:\MAIN.PY`；文件 ≤8KB）。
- **进 MicroPython 终端**：编辑器里按 **Ctrl+T**（输出面板里也认）→ 在本面板里启动 `REPL`：`>>> ` 提示、一行一条语句（纯表达式直接打印结果）、以 `:`/`\` 结尾的行进入 `... ` 续行（空行或 `exit()` 结束）、`import` 模块可用、变量/函数跨行持久；`Ctrl+C` 取消当前行、`↑/↓` 历史、**Ctrl+D**（或输入 `exit()`/`quit()`）退出终端回面板；再 `Esc` 回编辑器。
- **`REPL` 命令（shell 直接可用）**：提示符下输入 `REPL` → `MiniPython REPL (Ctrl+D or exit() quits)`，行为同上（文本模式，终端回显 + 历史 + 续行 + 错误不退出）；实测 `x = 5 + 3` → `x` → `8`、`print("hi", x * 2)` → `hi 16`、`def f(a, b=10):` + 续行 → `f(1)` → `11`、`[1, 2, 3]` → `[1, 2, 3]`、`import math` → `math.sqrt(16)` → `4`、`1/0` → `ERROR: division by zero (line 1)`（见 `serial_repl.log`）；`REPL` 进程申明 128KB、PY 栈 24KB。
- 自检：`PYEDIT test` 把配色类/括号配对/自动补全/缩进（含 `if x > 0:` → 缩进 4）/屏幕模型（含光标与配对标记 `c8`/`49`、内建类 `07`、函数类 `03`）/OUTPUT 面板模型打到串口（见 `serial_pyide_test.log`）。
- 实测（COM4）：`PYEDIT A:\PYIDET1.PY` 串口键入 `x = 41` / `def show():`（Enter 自动缩进 4）/ `print("v", x + 1)` / 4 次退格 + `show()` → Ctrl+S → Ctrl+R → 面板/串口出现 `v 42`，退出后 `TYPE` 内容缩进正确（4 空格）、`RUN` 复现 `v 42`（`serial_ide1.log`）；`PYEDIT A:\PYIDET2.PY` → Ctrl+T → `a = 6` / `a * 7` → `42` / `print("in term")` → `in term` → Ctrl+D → Esc Esc 退出（`serial_ide3.log`）。
- 已知限制：同 CCEDIT（小屏 30×14、无撤销/选区/剪贴板、文件上限 8KB）；只支持 MiniPython 子集语法（无类/字典/元组/异常等）；运行图形/键盘独占脚本（如 `EARTH`/`SNAKE`）时会占用屏幕与键盘——退出后 IDE 立即重画恢复，但交互类程序建议在 shell 里跑；IDE 内运行当前文件时 `REPL` 终端是全新解释器（不共享文件里的变量）。

## 批处理 `.BAT`

- 逐行解释：`rem`/`::` 注释、`:label` 标签、`@echo off`/`echo on`（默认回显命令）、`SET VAR=值`、`IF [NOT] EXIST 文件 命令`、`IF [NOT] DEFINED 变量 命令`、`IF "a"=="b" 命令`、`GOTO label`、`GOTO :EOF`、`PAUSE`、`EXIT [code]`、`CLS`；其余行交给 shell 执行（支持 `%VAR%` 与 `%1..%9` 参数展开）。
- 预定义变量：`%CD%`、`%NAME%`、`%CORES%`、`%MEMSIZE%`、`%SYSTEMVER%`、`%MACW%`、`%MACB%`。
- 脚本本身大小先计入进程申明内存。

## MiniPython（`.PY`，MicroPython 风格子集）

- 语法：缩进块；注释 `#`；整数/浮点/字符串/布尔/None/列表；变量；`+ - * / // % **`（幂，右结合、比一元负号结合更紧：`-2**2 == -4`、`2**3**2 == 512`、`2**-1 == 0.5`、`4**0.5 == 2`）、比较（支持链式 `0 < x < 10` → 短路 and）、`and/or/not`、`in`；增强赋值 `+= -= *= /= %= //= **=`；`if/elif/else`、`while`、`for x in range(...)/list/str`、`def/return`（参数可带默认值，如 `def f(a, b=10):`）、`break/continue/pass`；列表字面量与索引读写；`list.append/pop/insert/extend/remove/reverse/sort/index/count/clear`；`str.upper/lower/strip/lstrip/rstrip/split/join/find/replace/startswith/endswith/isdigit`；`import`/`from ... import`（见下）。仍不支持类/字典/元组/切片/f-string/异常/yield/跨行字面量。
- 内建：`print(...)`、`len`、`range`、`int`、`float`（字符串可解析，如 `float("inf")`）、`str`、`abs`、`min`、`max`、`input([prompt])`、`delay(ms)`、`sleep(seconds)`、`read_text(path)`、`write_text(path,text)`、`append_text(path,text)`、`file_exists(path)`；以及（编译器移植新增）`chr(n)`（把 0..255 转成 1 字节字符串）、`join(list)`（拼接字符串列表）、`pack_u32(n)` / `pack_i64(n)` / `pack_double(x)`（小端二进制打包，8 字节以内字符串）、`error(msg)`（抛出运行时错误并打印 `ERROR: msg (line N)`）。
- 标准库支撑内建（供 `A:\MPYLIB` 模块包装；这些名字是全局内建，**调用时优先于同名脚本函数**）：数学 `sqrt exp log log10 sin cos tan asin acos atan atan2 pow fmod copysign floor ceil fabs trunc isfinite isinf isnan`；时间 `ticks_ms ticks_us ticks_add ticks_diff sleep_ms sleep_us time`（`time()` = 开机秒数，esp_timer 64 位）；随机 `urandom(n)`（`esp_fill_random` 真随机字节串）；文件系统 `listdir(path) remove(path) rename(old,new) mkdir(path) chdir(path) getcwd()`（返回 1/0 或路径字符串）；`ord(c)`；调试 `heap_free()`（返回当前空闲堆字节数）/ `heap_total()`（堆总量字节数）；交互 `getkey()`（非阻塞键值：字符=ASCII、回车 13、退格 8、Tab 9、ESC 27、方向键 301↑/302↓/303←/304→、F1..F12=310..321）、`scr_cols()`/`scr_rows()`、`scr_clear()`、`scr_put(col,row,ch,fg,bg)`、`scr_text(col,row,text,fg,bg)`、`scr_flush()`（直接写文本网格；每帧无字符串分配，不受软内存按字节计费限制）；图形 `gfx_w()`/`gfx_h()`、`gfx_mode(m)`（0 文本 / 1 图形）、`gfx_clear(c)`、`gfx_pixel(x,y,c)`、`gfx_get(x,y)`、`gfx_rect(x,y,w,h,c)`、`gfx_line(x0,y0,x1,y1,c)`、`gfx_text(x,y,text,fg,bg)`（8px/字点阵）、`gfx_tex(w,h,data)`（RGB565 纹理）、`gfx_sphere(cx,cy,r,rot)`（带光照的纹理球，逐像素缓存）、`gfx_flush()`。
- 参数：预定义全局列表 `ARGV`：`ARGV[0]` = 脚本自身路径，`ARGV[1..]` = 命令行参数（空格分隔）；如 `PY B:\BIN\CC.PY hello.cpp` 里 `ARGV[1]=="hello.cpp"`。
- 内存：源码、长字符串（>24B）、列表（创建 32+8n）、函数调用帧（调用时计 128B、返回时归还，只有活动调用深度计费）等按估算计入申明内存；超限即杀进程弹报错。`list.append` 不再额外计费（便于在脚本里构建编译器这类大结构）。
- **MINIPYB1 字节码**：源码解释器会把整份脚本编成 token 表 + AST（64KB 的编译器脚本要 ~2MB，超出 512KB SRAM 的 ~237KB 堆），所以大脚本可先用 PC 端 `tools/pycomp.py` 预编译为字节码；`py_proc_entry` 读入后按前 8 字节 `MINIPYB1` 走 `run_pyb()` 字节码 VM（指令共 28 条，格式见 `tools/MINIPYB1_SPEC.md` 与 DEVDOC §12.6）。`B:\BIN\CC.PY` 就是这样运行的；普通小 `.PY` 脚本仍走源码解释器（行为一致，`tools/pyb_selftest.py` 有 11 项语义对照）。

### 模块与导入（`import` / `from`）

- 语法：`import math`、`import math as m`、`import heapq, bisect`、`from math import sqrt, pi as P`、`from math import *`；只能**单层模块名**（`import os.path` 会报 `ImportError: dotted module name 'os.path' is not supported`）。
- 查找顺序：**脚本所在目录** → `A:\MPYLIB\`（内部闪存 4.9MB FFat）→ `B:\MPYLIB\`（SD 卡，可选）；文件名为 `<模块名>.py`，大小写不敏感。模块按名字缓存（同一脚本内第二次 `import` 不再读文件）；模块函数能访问自己模块的全局变量、能互相调用，`模块.属性` 读取模块全局变量，`模块.函数(...)` 调用模块函数。
- **`A:\MPYLIB\` 里是可直接 import 的移植模块**（MiniPython 子集可跑）：`math`（π/e/tau/inf/nan、sqrt/exp/log/sin/.../atan2/pow/degrees/radians/isclose 等）、`time`（time/ticks_ms/ticks_us/sleep/sleep_ms/sleep_us/ticks_add/ticks_diff）、`os`（listdir/remove/unlink/rename/mkdir/getcwd/chdir/exists）、`os_path`（join/split/dirname/basename/splitext/isabs/exists/abspath/normpath；多返回值用 2 元素 list 代替 tuple）、`random`（seed/random/randint/randrange/choice/uniform/shuffle/getrandbits；LCG 无位运算）、`heapq`（heappush/heappop/heapify/heapreplace/nsmallest/nlargest）、`bisect`（bisect_left/bisect_right/insort_left/insort_right/insort）、`string`（whitespace/digits/ascii_*/hexdigits/octdigits/punctuation/printable）、`operator`（add/sub/mul/truediv/floordiv/mod/neg/pos/not_/truth/eq/ne/lt/le/gt/ge/abs_/concat/contains/indexOf）、`errno`、`stat`、`keyword`（keywords + iskeyword）、`gc`（`collect/enable/disable/isenabled` 无操作；`mem_free()/mem_alloc()` 单位 KB，基于 `heap_free()/heap_total()`；Mini_OS 没有 Python GC 控制）、`binascii`（`hexlify/unhexlify/b2a_hex/a2b_hex`）、`base64`（`b64encode/b64decode/urlsafe_b64encode/urlsafe_b64decode`）、`struct`（`pack(fmt,values)/unpack(fmt,data)/calcsize(fmt)`——MiniPython 没有 `*args`/bytes，所以值用列表传；fmt 支持 `<`/`>` 与 `b B h H i I q Q x`，**不支持浮点格式 `f`/`d`**，`Q` 按有符号 64 位，不支持重复计数如 `4i`）、`statistics`（`sum/sorted_asc/mean/median/mode/pvariance/variance/pstdev/stdev`）、`fnmatch`（`fnmatch`（大小写不敏感）/`fnmatchcase`/`filter`；支持 `* ? [abc] [a-z] [!x]`）、`glob`（`glob(pattern)`，只对最后一段做通配，依赖 `os.listdir` + `fnmatch`）、`micropython`（`const/mem_info/qstr_info/opt_level/alloc_emergency_exception_buf/kbd_intr/schedule` 占位）；`time` 另有 `gmtime/localtime/mktime/strftime`（**没有 RTC/网络对时**，所以把"开机秒数"当作 1970-01-01 UTC 起算来换算，返回 8 元素列表 `[年,月,日,时,分,秒,星期(0=周一),第几天]` 而不是 tuple；`strftime` 支持 `%Y %y %m %d %H %M %S %j %w %%`，`%w` 按 C 惯例 0=周日）；`math` 另有 `factorial/comb/perm/gcd/lcm/prod/fsum`。
- 说明：早先 `A:\MPYLIB\full\` 放过完整 MicroPython 库源码树（micropython-lib 的 `python-stdlib/`、`micropython/`、`python-ecosys/` + LICENSE/README，436 文件 ≈1.36MB）作为参考/移植蓝本；为了给内部闪存腾空间，**已从设备删除**（PC 端 `tools/mpylib/full/` 仍有原文；`A:` 空闲从 1184KB 增到 ~4.86MB/4.98MB）。它本来也不参与 `import` 查找（路径搜索只看 `A:\MPYLIB\*.py`）。
- 限制：模块源会被解释成 AST 常驻堆里（`math` ≈十几 KB、`heapq` ≈43KB、`bisect` ≈17KB、`os_path` ≈38KB）；一次脚本里同时 import 太多大模块会把 ~214KB 堆用光，报 `ERROR: out of memory (heap) free=... largest=...`（不是软池 OOM；软池 400KB 与此无关）。实测 3 个模块 + 脚本正常（堆最低 ~71KB）；8 个模块同进程会 OOM。大脚本请用 `.PY` 源码解释器只导入需要的模块，或拆成多个脚本。

## 游戏示例：贪吃蛇（`A:\SNAKE.PY`）

- 设备提示符下直接输入 `SNAKE` 回车（或 `RUN A:\SNAKE.PY`、`PY A:\SNAKE.PY`）。源码 `tools/apps/snake.py`（4,490 字节）。
- 画面：文本网格 30×17（240×135 屏）：`#` 青色边框、`@` 蛇头、`o` 蛇身（绿）、`*` 食物（红）、顶栏 `SNAKE SCORE n`；依赖 `import random`（`A:\MPYLIB\random.py`）。
- 操作：`W/A/S/D` 或方向键移动（不能 180° 掉头），`Q` 或 `ESC` 退出；撞墙/撞到自己显示 `GAME OVER` / `SCORE n` / `SPACE again  Q quit`，`SPACE` 重开。
- 节奏：`SPEED` 常量 260ms/步，输入 5ms 轮询（`getkey()` 非阻塞）；退出时清屏并在 `A:\dev\console` 输出换行，提示符干净回来。
- 实现要点：每帧用 `scr_clear()` + `scr_put/scr_text` 重画 510 格 + `scr_flush()`（零字符串分配）；若改用“一切皆文件”的 `write_text("A:\dev\screen", 3060B)` 每帧会永久计费 3060B（软内存 60KB 默认上限下约 20 帧就 OOM），所以给交互脚本加了 `scr_*`/`getkey` 内建（`A:\dev\screen`/`console` 仍可正常使用）。
- 自检：`RUN A:\SNAKE.PY test` 固定种子走 11 步（右 4、下 3、左 2、上 2）→ 打印 `demo score 0 len 3 head 15 9`、`demo food 1 13 moves 11` 并保留画面；随后 `SCRDUMP` 可见边框/蛇/食物网格（见 `serial_snake3.log`）；串口注入 `s`/`d`/`q` 实测交互正常退出。吃食物（分数+1、长度+1）、撞墙返回失败等逻辑由 `z_wall.py` 验证（`eat 1 4 254` / `wall down steps 7 r -1 len 3` / `wall right steps 15 r -1 len 3`，见 `serial_zwall.log`）。

## 图形模式示例：旋转地球（`A:\EARTH.PY`）

- 提示符下输入 `EARTH` 回车（或 `RUN A:\EARTH.PY` / `PY A:\EARTH.PY`；命令大小写不敏感）。**`A:\EARTH.PY` 是 MINIPYB1 预编译字节码（4,733 字节，741 条指令 / 67 字符串 / 4 全局 / 5 函数）**，由源码 `tools/apps/earth.py`（7,064 字节，`tools/gen_worldmap.py` + `tools/gen_earth.py` 生成 72×36 ASCII 世界地图纹理）经 `python tools/pycomp.py tools/apps/earth.py` 编译得到（`tools/apps/earth.pyb`），用 `tools/serial_put.py COM4 115200 A:\EARTH.PY tools/apps/earth.pyb` 上传。字节码必须用 `.PY` 扩展名（`py_proc_entry` 按前 8 字节 `MINIPYB1` 走字节码 VM）。
  > 为什么用字节码：源码 `earth.py` 7KB 的 AST 实测占 ~133KB 堆（启动后只剩 71KB），再加 5KB 纹理 + 38KB 球面缓存，多跑几次后堆碎片化会在解析/缓存阶段报 `ERROR: out of memory (heap)` 进不去；字节码方案内存只有 ~10KB，稳定进入且更快（**42 fps**，源码解释 39 fps）。`pycomp.py` 的 BUILTINS 表已同步加入 `gfx_* / getkey / scr_* / ticks_* / sleep_* / 数学 / os` 等新内建名（未列入会被当成用户函数而编译失败）。
- 按键 `Q`/`ESC` 退出；`EARTH test` 自动跑 80 帧、把 30×17 采样成 ASCII 画并打印性能统计。
- 画面：图形模式（`gfx_mode(1)`，帧缓冲 240×135 RGB565，`A:\EARTH.PY` 结束会自动切回文本模式清屏）；球体 `gfx_sphere(120, 67, 56, ang)`（半径 56、屏幕中心、约 9,845 像素/帧）从 72×36 等距柱状纹理按 `(lon+rot, lat)` 近邻采样，lambert 光照（光来自左上前方，环境 0.22 + 0.9·N·L，图像上亮下暗）；26 颗随机星点先画在背景；左上角 `FPS n` 每 0.5s 更新，左下 `EARTH Q:quit`。
- 帧率/性能（COM4 实测，`serial_earth4.log` / `serial_earth_inter2.log` / `serial_earth5.log` / `serial_earth6.log` / `serial_earth_regress.log`）：
  - 纹理构建（72×36 ASCII 地图→RGB565 纹理并 `gfx_tex` 上传，2592 像素在 MiniPython 里逐像素拼串）：**≈0.71–0.77 s**（一次性）；`sleep_ms(1)` 每行让出，避免 5s 任务看门狗。
  - **未缓存逐像素直算**（第一版，源码解释）：`render_us 53969`（=清屏+星+球，约 5.5 µs/像素，含 `asinf/atan2f` 与光照）、`flush_us 15670`、`frame_us 69639` → **14 fps**。
  - **逐像素缓存后**（`gfx_sphere` 首次调用建表：每像素存 `ty*tw+tx0` 与 8 位亮度，旋转=经度平移 k 列）：源码解释时 `render_us 9862`（≈1.0 µs/像素，5.5× 提速）、`flush_us 15675`、`frame_us 25537` → **39 fps**；换成字节码后 `render_us 7931–8209`、`flush_us 15593–15666`、`frame_us 23597–23803` → **42 fps**（交互 5s 跑 203 帧，`frame_us 23269`）。
  - 耗时分布：清屏+星≈3ms、球面≈5–7ms、文字+刷新≈15.6ms（240×135×2B=64.8KB `pushImage` 是瓶颈，纯刷新理论上限 ≈64 fps）。
  - 测试模式采样出的 30×17 ASCII 画（`.` 海洋、`#` 陆地、`*` 冰盖/亮部；`FPS 0` 与底栏文字也在采样里）可见绕轴旋转的地球陆块。
  - 排查记录：`earth test` 曾报 `ERROR: out of memory (heap) free=203180 largest=98292` 进不去——源码脚本 AST 太大（解析后仅剩 71KB 堆）+ 纹理 + 38KB 球面缓存，多轮运行后堆碎片化触发；已改用字节码，并给 `gfx_sphere` 缓存加“最大连续块”检查（`heap_caps_get_largest_free_block ≥ 2*np+8KB`，否则退回直算）。
- 固件为它新增 `gfx_*` 内建（`src/interp_py.cpp`）：帧缓冲直写（`gfx_pixel/get/rect/line/text/clear/flush`）、`gfx_tex(w,h,data)` 纹理、`gfx_sphere(cx,cy,r,rot)` 球体渲染（内部缓存：球面坐标与光照只依赖 `(cx,cy,r,纹理)`，旋转只做经度平移；缓存占用 ≈3×包围盒字节，R=56 时 12,769×3≈38KB，堆不足时自动退回逐像素直算；换纹理/换半径/进程结束释放缓存）。实测期间 `HEAP min-free 7KB`（缓存+脚本 AST 把 214KB 用得很紧），内存再紧会退回慢路径而不是崩溃。
- 自检：`EARTH test`（80 帧，输出 `earth tex_ms` / `earth frames 80 px 9845` / `earth render_us` / `flush_us` / `frame_us` / `earth fps` + 画面采样）；交互模式按 `q` 退出后同样打印统计（`EARTH` 后发 `q`：69 帧，`frame_us 69651 → fps 14`）。

## 图形模式示例：3D 迷宫屏保（`A:\MAZE.PY`，类 Windows "3D Maze"）

- 提示符下输入 `MAZE` 回车（或 `RUN A:\MAZE.PY` / `PY A:\MAZE.PY`；命令大小写不敏感）。**`A:\MAZE.PY` 是 MINIPYB1 预编译字节码（4,912 字节，1,428 条指令 / 47 字符串 / 4 全局 / 8 函数）**，源码 `tools/apps/maze.py`，用 `python tools/pycomp.py tools/apps/maze.py` 编译（产物 `tools/apps/maze.pyb`）再 `python tools/serial_put.py COM4 115200 A:\MAZE.PY tools/apps/maze.pyb` 上传。
- 画面：图形模式 240×135；砖墙纹理 + 逐列 DDA 射线投射的透视图（每列 1 条射线，网格 1 单位 = 1 走廊宽，66° FOV），天花板/地板竖直渐变（地平线固定，不做上下浮动），墙按距离柔和衰减 + 侧向（Y 向墙 ×0.88）遮光做出纵深；`A:\MAZE.PY` 结束自动切回文本模式清屏。
- 行为（屏保式自动漫游）：10×10 格迷宫用递归回溯生成（完美迷宫：100 房间、199 个通路格），相机从格中心沿相邻格中心连线滑动（**0.75 格/秒**），进入新格 3/4 概率直行、否则随机转弯，死角 180° 回转；视角以 2.6 rad/s 平滑追上行进方向，所以转弯是"边滑边转"；左上角 `3D MAZE` + 每 0.5s 更新的 `n fps`，左下 `any key to exit`；**任意键退出**。
- 渲染是固件内建（`src/interp_py.cpp`）：`gfx_maze_map(map, w, h)`（`'1'`/`'#'` = 墙，其余 = 通路；`w,h ≤ 200`，墙高 1 单位、走廊宽 1 单位）与 `gfx_maze(cx, cy, ang, pitch)`（按列画墙，返回写入的墙像素数）。`gfx_maze` 优先用 `gfx_tex(w,h,data)` 设置的纹理，没设则用内置 32×32 砖墙（16×16 砖、错缝 8、砖缝 2px，**低对比 + 无逐像素噪声**）。
- **闪色/太快修正**（用户反馈"太快了，颜色都在闪烁"后改的，见 `serial_maze6/7/8.log`）：① 相机 1.7 → 0.75 格/秒、转速 6 → 2.6 rad/s；② 纹理由"高对比砖 + 逐像素噪声"改成"低对比砖 + 每块砖固定色差"（噪声随相机移动会逐帧跳变 = 闪）；③ **mip 化**：内置纹理加 16×16 / 8×8 两级（2×2、4×4 平均），按距离 `lod=(perp-1)*1.25` 级间线性混合（中间带双采样、靠边直接单采样），远处不再欠采样闪烁；④ 侧向遮光 0.72 → 0.88，亮度下限 0.18 → 0.40、衰减 1.55-0.42p → 1.25-0.26p，远处墙面不再压到近黑（高对比硬边在移动时最闪）；⑤ **去掉 ±1.6px 上下浮动**（`pitch=0`）——地平线一动，天花板/地板那一整行会在两种颜色间来回切，看着就是整屏在闪。
- 实测（COM4）：`MAZE test`（60 帧）→ `maze map 21 cells 10 build_us 193292`（字节码生成迷宫 0.19s）、`render_us 8701`、`flush_us 15080`、`frame_us 23782`、**`fps 42`**；交互 `RUN A:\MAZE.PY` 12s 跑 482 帧（`render_us 8194 / flush_us 15943 / frame_us 24138 / fps 41`）、`HEAP free 192KB, min-free 105KB`（无泄漏）。mip 混合比单级采样贵 ~2.5ms：改前 `render_us 6076 / fps 47`，单级 mip 版 `render_us 10396 / fps 39`。`flush_us`（64.8KB `pushImage`）仍占 66% 帧时间，是本机帧率上限（≈64 fps）。
- `MAZE test` 用固定种子（20240917）并把 30×17 采样成 ASCII 画（`.`=天花板、`#`=墙、`,`=地面/暗部）；PC 参考实现 `tools/maze_pc_test.py` 用 stub 跑同一份 `maze.py`，逐像素镜像 C++ 的 DDA/砖墙纹理/遮光，同时断言：完美迷宫（房间连通、199 通路格）、相机 60 帧全程在通路上不穿墙。**注意**：ASCII 画采的是最后一帧，相机正好贴墙时整屏都是 `#`（属正常，`tools/mz_probe.py` 可打印相机坐标 + 各列 `perp` 复核）；要验证渲染几何本身用定点脚本 `A:\MPYT\mz_fixed.py`（固定地图固定相机，`serial_maze8.log`：`mx ray px 20894` + 走廊透视画）。
- 内存要点：`wall` 列表 21×21=441 个 `Value`（80B/个），`append` 增长需要 ~41KB 连续块；**最初 CELLS=12（25×25=625 个，需 ~82KB 连续块）在设备上报 `ERROR: out of memory (heap) free=169444 largest=118772`**（`serial_mazedbg.log` 用 `heap_free()` 探针定位到第二个列表时失败），降到 CELLS=10 稳定；visited 表已省掉（用房间格自身 0/1 标记已访问）。
- **不开 WiFi / 蓝牙**：脚本不调用任何 `WIFI` 命令，射频保持关闭——运行前后 `WIFI` 都是 `STOPPED active=0`，启动堆仍 193KB（WiFi 栈只是链进固件，不启动就不吃堆；想彻底去掉可 `-DMINIOS_WIFI=0` 重编，开机堆 232KB）。

## 图形游戏：类 DOOM 的 2.5D 射击 v2（`B:\GAMES\DOOM.PY`，**放在 SD 卡上**）

- 启动：`RUN B:\GAMES\DOOM.PY`，或者 `B:` → `CD GAMES` → `DOOM`（`DOOM test` 跑基准模式，不需要按键）。**脚本本体在 SD 卡上**（`B:\GAMES\DOOM.PY`，MINIPYB1 字节码 **25,338 字节 / 6,550 指令 / 222 字符串 / 94 全局 / 33 函数**，源码 `tools/apps/doom.py`，`python tools/pycomp.py tools/apps/doom.py` 重建；关卡数据由 `tools/gen_doom_maps.py` 生成并写回 `doom.py` 的标记区），Flash 里只放通用渲染内建（射线投射 + 精灵公告板），关卡/剧情/存档/敌人 AI/武器全部是脚本，改关卡不用重烧固件。字节码脚本**不再受 60KB 默认进程上限约束**（`src/shell.cpp` 对 `MINIPYB1` 文件统一按 160KB 计：24KB 字节码 + 字符串常量 + 全局/列表池 ≈75KB）。
- 操作：标题页 `ENTER` 开新游戏 / `C` 继续存档 / `ESC` 回终端；游戏里 `W`/`S` 前后、`A`/`D` 平移、`Q`/`E` 或 `←`/`→` 转身、`空格`/`Enter` 开火、`F` 手动存档、`R` 读档重试、`ESC` 退出（**退出自动存档**）。长按连续移动靠 `keydown(code)` 轮询（`getkey()` 只有按下事件）。**顺带修了一个老 bug**：卡带键盘的大空格键只置 `keysState().space`、不进 `ks.word`，物理键盘原本打不出空格（shell 命令带空格、游戏空格开火都收不到）——`src/kbd.cpp` 现在补发 `KC_CHAR ' '`。
- **三关卡（`tools/gen_doom_maps.py` 生成，32×32，BFS 校验全连通）**：
  | 关卡 | 名字 | 结构 | 敌人 | 道具 |
  |---|---|---|---|---|
  | 1 | COOLING TUNNELS | 10 个房间 + 走廊 | 6（4 近战 + 2 远程） | 4（3 血 + 1 弹） |
  | 2 | DATA VAULT | 15×15 单元迷宫 + 2 房间 | 8（4 近战 + 4 远程） | 3（2 血 + 1 弹） |
  | 3 | CORE CHAMBER | 大厅 + 9 组柱阵 + 中央核心 | 8（3 近战 + 5 远程） | 4（2 血 + 2 弹） |
- **剧情**：标题页（HELLGATE PROTOCOL 背景 + 操作说明）→ 每关开场简报（该关任务 + 按键提示）→ 清关 `SECTOR n CLEAR` → 第 3 关清完 `HELLGATE SEALED` 结局页（并删档）。全部用 `gfx_text` 画（8×8 点阵，每行 ≤28 字符）。
- **标题/简报版面**（用户反馈"开始的那一段介绍超长了，屏幕看不下"后重排）：标题页由 12 行（`y=10..120`，最后一行贴到屏幕底边）压到 **8 行**，`draw_page(TITLE, 34, C_WHITE)`（末行 `y=104..111`，上下都留出空边）；三张关卡简报各 6–7 行、`draw_page(BRIEFn, 28, C_WHITE)`，关名移到 `gfx_text(8, 122, LEVEL_NAMES[LV], ...)`。同时修了两处**原有**溢出：HUD 文本 `gfx_text(2, 128→126, HUDTXT)`（8px 字模在 y=128 时压到 y=136，超屏 1px）、右上 fps 文本 `gfx_text(196→188, 2, FPSTXT)`（`"33 fps"` 6 字 48px，196+48=244 > 240 被右边裁掉）。**版面预算**（8×8 字模、行距 10px）：每行 ≤28 字符（`8+28*8=232 ≤ 240`）、`y0 + (n-1)*10 + 8 ≤ 135`。`DOOM test` 现在自带版面自检：先画标题页，再逐像素扫 `y=114..134` 与 `x=236..239`，打印 `doom title_oob 0 lines 8 maxlen 27`（`serial_title1.log`）；PC 侧 `tools/doom_pc_check.py` 结尾会校验每一次 `gfx_text` 的坐标/长度，越界打印 `SCREEN VIOLATIONS (...)` 并返回 1，通过打印 `screen ok: all gfx_text inside 240x135 and <=28 chars`（`play` 模式覆盖标题页 + 简报页）。
- **存档**：`B:\GAMES\DOOM.SAV`（纯文本，171 字节：`DOOMSAVE2` 头 + `L` 关卡 + `P` 坐标/朝向 + `S` HP/AM/SC/秒数 + 每敌人 `E i alive hp` + 每道具 `I i alive`）。标题页 `C` 读取续玩（读过就打印 `DOOM2 loaded save lv N hp N`）；`ESC` 退出、清关换关时自动存，`F` 手动存。存档解析用 `str.split` + `float()/int()`——为此把 **MINIPYB1 的 METHOD 指令表从 4 个扩到 20 个**（`src/interp_py.cpp::Interp::pybMethod` + `tools/pycomp.py::METHODS` + `tools/pyb_sim.py::do_method` 三处同步：`append/upper/lower/strip/split/find/replace/startswith/endswith/isdigit/join/pop/insert/clear/reverse/sort/extend/count/remove/index`）。
- **远程敌人（cultist，类型 1）**：有视线时保持 3..6 格距离，冷却 1.7s 发一颗**等离子弹**（`spr_tex(4,12,12)` 火球贴图，4.2 格/秒直线飞，撞墙消失，命中 0.55 格内造成 9 点伤害并闪红条）；玩家可以靠移动/换位躲开。近战恶魔（类型 0）仍是追到 1.15 格咬 7 点。**另外**：玩家现在**不能穿过敌人**（`ent_free` 距离 <0.65 格即挡），避免贴到脸上。
- 渲染：`gfx_maze_map` + `gfx_maze`（mip 砖墙射线投射 + 逐列 z 缓冲 + 相机快照）+ `spr_tex`（5 张：恶魔/血包/弹药/邪教徒/火球）+ `gfx_billboard`（z 遮挡 + 距离遮光）。精灵**尺寸钳制 `SPR_MIN_TY 0.45`**（`src/interp_py.cpp`）：`ty`（前向距离）小于 0.45 时视觉尺寸按 0.45 算（遮挡/光照仍用真实 `ty`）——否则贴脸时 `unit=H/ty` 会把 32 行贴图拉成几十倍屏高，**几行纹理被拉成整屏色带，走一步换一批颜色**（这就是用户看到的"墙每走一步在变色"，其实是精灵贴图被放大糊满屏）。HUD 一行 `HP100 AM40 L1 H6 S100`（字符串按需重建）、准星、枪身、枪口闪光、受伤红条、右上 `n fps`、存档后 `SAVED` 提示。
- **颜色 bug 修复**：`doom.py` 的 `rgb(r,g,b)` 原来写成 `(r//8)*2048 + (g//8)*32 + (b//8)`——**绿色只占 5 位**（RGB565 应该是 `g//4` 进 6 位），于是 HUD 绿字变青、枪身灰变紫、右上 fps 变洋红、邪教徒/恶魔的灰色部位发紫。改成 `(r//8)*2048 + (g//4)*32 + (b//8)` 后全部正常。
- 性能（COM4，`serial_doom2_test2.log`）：`doom maze_us 4,953`、`bill_us 177`、`flush_us 14,942`（`pushImage` 整帧 64.8KB 固定成本）、`rend_us 25,704`、`logic_us 3,893`（8 槽敌人 + 8 槽弹道 + 道具 + 玩家碰撞）、`frame_us 30,308`、**fps 33**（空走廊 ~40fps）。
- **解释器很贵，要按"每次内建调用 ~50–90µs、每条 VM 指令 ~1.8µs"设计**（`tools/mpytests/doom_prof.py`）。所以实时逻辑都下沉成 C 内建（`gfx_cell`/`gfx_los`/`gfx_walk`/`gfx_billboard`），脚本只做状态机 + 排序 + 视锥剔除；HUD 串缓存、精灵着色外提到 `s_spr_shade`（**堆惰性分配**，放静态 .bss 会吃掉 8KB 开机堆，`SNAKE test` 会 `abort()`）。
- 实测（COM4）：`DOOM test` → `doom target 0 alive 5 score 100 hit 1` / `doom levels 3 lv_ok 3 map 32x32 sector 1 ranged 1` / `doom hp 75 ammo 34 fired 2 live_shots 0 save_ok 1`（自动走到敌人旁连开 3 枪击杀；远程敌人真的开了 2 发并打掉 25 血；存档往返校验通过）；交互 `RUN B:\GAMES\DOOM.PY` → `DOOM2 title` → `ENTER` → `DOOM2 sector 1 COOLING TUNNELS` → 移动/开火 → `ESC` → `DOOM2 exit sector 1 score 0 hp 100`、`DIR B:\GAMES` 出现 `DOOM.SAV 171`、`TYPE B:\GAMES\DOOM.SAV` 内容正常；再进游戏 `C` → `DOOM2 loaded save lv 1 hp 100`（`serial_doom2_test2.log`、`serial_doom2_play.log`、`serial_doom2_cont.log`）。
- 开发期工具：`tools/doom_check.py`（三关卡行宽/落点/BFS 可达校验）、`tools/gen_doom_maps.py`（生成地图并写回 `doom.py`）、`tools/doom_pc_check.py`（PC 端用 `pyb_sim` + gfx 打桩跑 `doom.pyb`，能在烧录前抓运行期错误；`DOOM_KEYS=13,13,27` 可驱动标题/简报/退出流程）。

## 声音：`beep(freq, ms)` 与 `SPEAKER` 音量

- 固件新增 `src/sound.h/.cpp`（`sound_begin()` / `sound_set_volume(v)` 0..10 / `sound_volume()` / `sound_beep(freq, ms)` / `sound_stop()`），底层是 M5Unified 的 `Speaker`（`M5.begin(cfg)` 默认 `internal_spk=true` 已经把它初始化好，`Speaker.tone()` 由 `spk_task` 异步播放，不阻塞脚本）。
- 音量档位 0..10 → `Speaker.setVolume(v*25)`（10 → 255），**0 档 = 关**：`sound_beep()` 直接 return，不产生声音。档位来源是 `setupinfo.txt` 的 `SPEAKER:`（`SETIPINFO speaker=8`，立即生效并试听一声 880Hz/60ms；`=0` 静音）。
- 脚本内建：`beep(freq, ms)`（返回当前档位）、`volume()`（读档位）。`VER` 显示 `Speaker: 5/10`。

## 2.5D 渲染内建（Doom 用，也可自己写游戏）

| 内建 | 语义 |
|---|---|
| `gfx_maze_map(map, w, h)` | 设关卡网格（`'0'`/`' '`/`'.'` = 通路，其余 = 墙；`w,h ≤ 200`）；`gfx_cell`/`gfx_los`/`gfx_walk` 也读它 |
| `gfx_maze(cx, cy, ang, pitch)` | 射线投射画墙（同时写 z 缓冲 + 相机快照），返回墙像素数 |
| `spr_tex(id, w, h, data)` | 定义精灵纹理（id 0..7，`w,h ≤ 64`，RGB565 小端，0x0000 透明） |
| `gfx_billboard(id, wx, wy, h, yoff)` | 画公告板精灵：`h` 世界高度（1.0 = 墙同高），`yoff` 离地高度（0 = 脚贴地）；必须紧跟在 `gfx_maze` 之后（用它的相机与 z 缓冲），返回像素数 |
| `gfx_cell(x, y)` | 1 = 该格是墙（越界也算墙） |
| `gfx_los(x0, y0, x1, y1)` | 网格 DDA 视线，1 = 两点间无墙 |
| `gfx_walk(x, y[, r])` | 半径 `r`（默认 0.24）的圆（四角近似）是否能站（不碰墙），1 = 能走 |
| `keydown(code)` | 该键**当前是否按住**（ASCII 32..126 / 13 / 8 / 9 / 27 / 301..304，与 `getkey()` 编码一致）；用于连续移动 |
| `beep(freq, ms)` / `volume()` | 按 `SPEAKER` 档位发声 / 读档位 |

## 性能测试（`BENCH`）

`BENCH` / `BENCH [CPU|ALU|MEM|FP|CACHE|FLASH]` 在设备上直接测 CPU/存储性能（固件内建，`src/bench.cpp` + `src/bench_table.h`）。

- 方法：`rsr ccount` 读 Xtensa 周期计数器（与 `esp_timer` 对表 = 240.00 MHz）；核心内核用内联汇编放 IRAM，`portENTER_CRITICAL` 关中断，每项跑 5 次取最小值（min-of-5）。
- **防优化（重要）**：GCC -O2 会把重复 `a=a*k` 折成 `a*=k^8`（循环里只剩 1 条 `mull`）、把 `a=a+k` 折成闭式 `a+8kn`（整个循环消失）、把常量除数变成魔法乘移位。因此每步后放空 `asm volatile("" : "+r"(a))` 钉住值、操作数从 `volatile` 全局读，并逐条 `objdump` 核对内核指令数（`_d.bat`）。

实测（COM4，`serial_bench2.log`）：

| 项目 | 数值 |
|---|---|
| 芯片/缓存 | ESP32-S3，2 核 240MHz rev v0.2，8MB flash QIO 80MHz，I$ 16KB + D$ 32KB（8 路，32B 行），无 PSRAM |
| **IPC** | **1.00**（单发射上限；独立 addi 流 1.00 cyc/op = 240 M instr/s）；循环开销 `addi.n+bnez` = 4.00 cyc/iter（取分支 ~2 cyc） |
| int32 | add 1.00 cyc/op；mul 2.13 cyc/op（113 M ops/s）；div 硬件 `quou` 4.00 cyc/op（含 1 addi，小被除数）／大被除数 8.00 cyc/op（延迟随数值 ~3–7 cyc） |
| int64 | add 4.85 cyc/op（49.5 M ops/s，4 条指令）；mul 6.25 cyc/op（38.4 M ops/s，3 mull/muluh+2 add） |
| SRAM 带宽 | 读 213 / 384 MB/s、写 240 / 480 MB/s、拷 192 / 320 MB/s（含循环开销 / net）；libc `memcpy` 32KB = 383 MB/s（0.63 cyc/byte） |
| FP32 | add / mul 4.00 cyc/op（FPU 60 M ops/s）；div 51.8 cyc/op（软件 `__divsf3`）；`sqrtf` 78.4 cyc/op；`sinf`/`cosf` **2787 cyc/call**（libm 走 double 软浮点） |
| double（软件） | add 53.4 / mul 99.0 cyc/op |
| **D$ 命中延迟** | 3.63 cyc/step（4KB flash 表指针追逐 `l32i+add`，load-use ≈2.6 cyc）；DRAM 直访同为 3.63（S3 的 L1 只缓存外部存储，内部 SRAM 直访） |
| D$ 容量 | 4/8/16/32KB 全命中（6.25 cyc/access）；**64KB 每次 miss（286.7）** → 32KB |
| 缓存行 | stride 4/8/16/32B → 32.4 / 72.6 / 118.7 / 286.5 cyc/access → **32B 行** |
| **flash 延迟/带宽** | miss 行填充 **286.7 cyc ≈ 1.2 µs / 32B**（miss penalty 280 cyc）；经 D$ 顺序读 32.4 cyc/4B = 29.6 MB/s；flash→DRAM memcpy 25.6 MB/s（300 cyc/32B）；`esp_flash_read` 原始轮询：4B 单次 50.2 µs、64KB 连续 12.6 MB/s |

读法：S3 单发射（IPC≤1.0），add 1 周期、mul 2 周期、div 3–7 周期（硬件），int64/double 是多条指令或 libgcc 调用；32KB D$ 命中 2.6 周期而 flash miss 280 周期（约 1.2µs ≈110 条指令时间）；FPU 只加速单精度加减乘，div/sqrt/三角函数全走软件（sinf/cosf 经 double，最慢）；图形模式 42fps 的瓶颈是 `pushImage` 15.7ms/帧 + 约 25–30MB/s 的 flash 带宽。

## MiniC++（C++11 子集）与 `.EXE`

**编译器本体现在是 SD 卡上的独立可执行文件**：`B:\BIN\CC.PY`（**37,902 字节 MINIPYB1 预编译字节码**，10,324 指令 / 340 字符串 / 138 全局槽 / 129 函数；源码是 `tools/cc_mini.py`，PC 上 `python tools/pycomp.py tools/cc_mini.py` 生成 `tools/cc_mini.pyb`，再用 `tools/serial_put.py COM4 115200 B:\BIN\CC.PY tools\cc_mini.pyb` 上传；`A:\BIN\CC.PY` 作为备选，找不到时才退回固件内置的 C++ 编译器）。字节码文件必须用 `.PY` 扩展名（shell 只认 `.EXE/.PY/.BAT`；解释器按前 8 字节 `MINIPYB1` 走字节码 VM）。`CC file.cpp` 会用 `ARGV[1]=file.cpp` 运行它，在源文件同目录生成 `file.EXE`；`file` 或 `file.EXE` 由 VM 进程执行。编译错误打印 `ERROR: Compile error: ... (source line N) (line 0)` 并带 `exit code 1`；`.EXE` 魔数 `MINIEXE1`。设备上编译耗时约 10–30 秒（VM 每 8192 条指令让出 1 tick 防看门狗）。**未用函数剔除**：只生成 `main` 及从它（递归）可达的函数体，头文件里没被用到的函数只放一个 `PUSH 0; RET` stub——含多个头文件时 EXE 更小、编译更快。**编译期内存瘦身**（词元环压缩、词表改逗号串、函数记录 6→2 整型、表达式池 5→4、`g_expr` 局部 23→13）：6 头 + ~40 函数的极限用例 `STD_MANY.CPP` 估算堆峰值 **137.6KB**（旧模型 174.6KB 的 `STD_STR2`），编译期实际增量 ≈84KB；**字符串拼装器 `bb_add` 改成"24 字符小块 → 4 块 join 成 ≈96 字符大条目"**（新增全局 `BCTL`）：7.4KB 源码的拼装缓冲从 ~50KB（440 条 × 113B）降到 ~14KB（77 条），估算峰值随之下降（`NUM1..NUM5` 89–110KB、`STD_LIB3` 117KB、`STD_LIB4` 125KB、`STD_LIB5` 119KB、`STD_STR2` 136KB——**这一批现在在 WiFi 固件上都能编译通过**）；`STD_LIB2`（142KB）/`STD_MANY`（141KB）在 WiFi 固件仍会 `out of memory (heap)`，**13 个头全 include 仍超限**——`STD_ALL.CPP`（估算 179KB）报 `out of memory (heap)`，请把单个编译单元控制在 6–8 个头、40 多个函数以内（或 `-DMINIOS_WIFI=0` 重编换回 42KB 堆）。

**标准库**在 SD 卡 `B:\LIB\`（头文件都是 MiniC++ 子集源码，源文件写 `#include <iostream>` 等即可）：

| 头文件 | 提供 |
|---|---|
| `IOSTREAM.H` | 语言内建 `cout <<` / `cin >>` / `endl`；头文件源码：`print(x)`、`println(x)`、`newline()`、`read_int()`、`read_str()`、`read_line()`（`readline()` 内建的包装，整行读取、带回显与退格） |
| `CSTDIO.H` | 编译器内建 `printf(fmt, ...)`（`%d %i %u %x %X %c %s %f %F %e %E %g %G %%`，支持 `- + 0 #` 标志、宽度、`.精度`，返回输出字符数）、`sprintf(fmt, ...)`（同格式但**返回字符串**，不输出）、`getchar()`（读一键：字符=ASCII / 回车 10 / 退格 8，带回显）与 `readline()`（读一整行）；头文件源码：`puts(s)`、`putchar(c)` |
| `CMATH.H` | 编译器内建数学函数（double 语义，整数自动提升）：`sqrt fabs floor ceil round trunc sin cos tan asin acos atan exp log log10 log2 cbrt sinh cosh tanh`、`pow fmod atan2`；头文件源码：`abs(x)`、`hypot(a,b)`、`hypot3(a,b,c)`、`deg2rad/rad2deg`、`fmin/fmax`、`clampf`、`clamp01`、`smoothstep(e0,e1,x)`、`round_to(x,digits)` |
| `ALGORITHM.H` | 头文件源码：`min(a,b)`、`max(a,b)`、`clamp(x,lo,hi)`、`min3(a,b,c)`、`max3(a,b,c)`（int/double/string 通用）；编译器内建数组算法：`sort(arr,n)`、`reverse(arr,n)`、`find(arr,n,key)`、`arrsum(arr,n)`（全 int→int，含 double→double）、`arrmin(arr,n)`、`arrmax(arr,n)`（n≥1，混合类型报错）、`arrcount(arr,n,key)`（第一个实参必须是当前作用域的数组名；数值数组或字符串数组） |
| `MINILIB.H` | `#include <cmath>` + `#include <algorithm>`，再提供 `gcd/pow_i/isqrt/sum_to/is_prime/cmp_int`（旧的 `abs/min/max` 已由 cmath/algorithm 提供，避免重复定义） |
| `CSTRING.H`（`<cstring>` / `<string.h>`） | 编译器内建字符串函数：`slen(s)`、`schar(s,i)`（字符码，越界 -1）、`chr(c)`（字符码→1 字节串）、`ssub(s,st,n)`、`sfind(s,sub)`；头文件源码（C 风格）：`strlen`、`strcmp`、`strncmp`、`strcat`、`strchr`、`strrchr`、`strstr`、`strrev`、`strsub`、`strdup` |
| `STRING.H`（`<string>`） | 先 `#include <cstring>`，再提供封装：`to_string(x)`、`to_string_f(x,prec)`（小数位数 0..6）、`str_upper/str_lower/str_trim/str_ltrim/str_rtrim`、`str_repeat(s,n)`、`str_replace(s,from,to)`、`starts_with/ends_with/str_contains`、`str_pad_left/str_pad_right(s,width,ch)`、`str_count(s,sub)`、`str_truncate(s,n)`、`str_capitalize(s)`、`str_swapcase(s)`、`str_insert(s,pos,ins)`、`str_remove(s,sub)` |
| `CCTYPE.H`（`<cctype>` / `<ctype.h>`） | 纯源码字符分类（参数是 int 字符码）：`isdigit isalpha isalnum isspace isupper islower ispunct isxdigit toupper tolower` |
| `CSTDLIB.H`（`<cstdlib>` / `<stdlib.h>`） | 编译器内建 `rand()`（LCG `state = state*1103515245 + 12345`，取 `(state>>16)&0x7FFF`，默认种子 1）、`srand(seed)`、`exit(code)`；头文件源码：`atoi(s)`、`atof(s)`（支持小数与 `e` 指数）、`rand_range(lo,hi)`、`rand_int(n)`、`randf()`（0..1 double）、`rand_uniform(lo,hi)`、`parse_hex(s)`（0x 前缀/负号）、`div_floor(a,b)`、`mod_floor(a,b)`（向下取整的除/余，处理负数；MiniC++ 的 `int/int` 只有除得尽才返回 int，所以这两条用减法后整除实现） |
| `CTIME.H`（`<ctime>` / `<time.h>`） | 编译器内建 `millis()`（开机毫秒数，esp_timer 64 位微秒/1000）、`delay(ms)`（让出 CPU 暂停）；头文件源码：`seconds()`、`sleep_ms(ms)`、`seconds_since(t0)`、`uptime_s()`（开机秒数）、`uptime_ms()`、`uptime_str()`（`H:MM:SS`）、`ms_to_s(ms)`、`since_ms(t0)` |
| `CFLOAT.H`（`<cfloat>` / `<float.h>`） | 浮点极限与工具（**没有 `#define`，浮点字面量也不支持 `e` 指数**，所以极限值是函数、内部用 10 的幂循环算）：`flt_max/flt_min/flt_eps/flt_dig()/dbl_max/dbl_min/dbl_eps/dbl_dig()`、`is_nan/is_inf/is_finite(x)`、`nearly_equal(a,b,eps)`、`lerp(a,b,t)`、`sign_of(x)` |
| `NUMERIC.H`（`<numeric>` / `<numeric.H>`） | 标量数值工具（无容器类）：`lcm(a,b)`、`absdiff(a,b)`、`is_even/is_odd(x)`、`between(x,lo,hi)`、`mid3(a,b,c)`、`ipow(base,exp)`、`digit_sum/digit_count/reverse_int(n)`、`is_palindrome_int(n)`、`tri(n)`、`fib(n)` |
| `CLIMITS.H`（`<climits>` / `<limits.h>` / `<cstdint>`） | 常量：`CHAR_BIT SCHAR_MAX/MIN UCHAR_MAX SHRT_MAX/MIN USHRT_MAX INT_MAX/MIN UINT_MAX LONG_MAX/MIN ULONG_MAX LLONG_MAX/MIN INT8_MAX INT16_MAX INT32_MAX INT64_MAX`（MiniC++ 的 int 是 64 位）；`CSTDINT.H` 只有注释（无 typedef） |
| `CASSERT.H`（`<cassert>`） | 编译器内建 `assert(cond)`：为假时打印 `Assertion failed (line N)` 并以退出码 1 结束程序 |

编译器预处理器：`#include <NAME>` 时**若名字以 `.h` 结尾先找 C 前缀头**（`B:\LIB\c<name>`：`<string.h>` → `CSTRING.H`、`<ctype.h>` → `CCTYPE.H`、`<stdio.h>` → `CSTDIO.H`、`<math.h>` → `CMATH.H`、`<time.h>` → `CTIME.H`、`<limits.h>` → `CLIMITS.H`、`<assert.h>` → `CASSERT.H`、`<stdint.h>` → `CSTDINT.H`），再试 `B:\LIB\<name>` / `B:\LIB\<name>.H`（`<string>` → `STRING.H`），再试 `A:\LIB\` 同样顺序（文件名大小写不敏感）；`#include "name"` 先源文件同目录；每个文件**只包含一次**（include-once，按解析后路径的小写去重）；文件都不存在且属于内置头名单（`iostream string cstdio cstdlib cmath cstring cctype ctime climits cassert cstdint stdio.h stdlib.h string.h math.h ctype.h time.h limits.h assert.h stdint.h algorithm vector std.h`）时按内置头忽略（兼容旧程序），其它缺失报 `include file not found`；嵌套深度上限 8。错误信息里的 `source line N` 是展开 include 之后的行号。`B:\TESTS\ISA.CPP` 是覆盖 38 条基础 VM 操作码的指令集测试，`STD_CMATH/CSTDIO/ALGO/IOSTREAM/GETCHAR.CPP` 是四个旧头文件的功能测试，`STD_TEST.CPP` 是旧标准库测试，`STD_FALLBACK.CPP` 测回退编译器；`STD_STR2.CPP`（cstring+string+cctype+cstdio）、`STD_LIB2.CPP`（cstdlib+ctime+climits+algorithm+cmath+cassert）、`STD_CHDR.CPP`（C 风格头文件名）、`STD_ASSERT.CPP`（断言失败 + 退出码 1）是新标准库测试；**`NUM1.CPP`（numeric）、`NUM2.CPP`（cfloat）、`NUM3.CPP`（ctime+cmath）、`NUM4.CPP`（cstdlib）、`NUM5.CPP`（string）是单头文件的小用例（只用 printf 内建、省编译内存），`STD_LIB3.CPP`（numeric+cfloat）、`STD_LIB4.CPP`（cstdlib+ctime+cmath）、`STD_LIB5.CPP`（string+cstdio+read_line）是多头组合用例**。

支持：

- 类型/声明：`int long short char bool unsigned signed float double auto size_t void`、`const/static/inline/constexpr` 限定；`string` / `std::string` 与 `char*`/`const char*` 作为字符串值；全局变量、局部变量、全局/局部数组（`int a[5]`、`string s[4]`，可带 `{...}` 初始化；单数组 ≤1024 元素、单函数局部槽 ≤2048、全局槽 ≤4000）；`#include` 行由编译器处理（先找 `B:\LIB\`/`A:\LIB\` 与源文件同目录的真实头文件；找不到且是内置头则忽略）、`using namespace std;` 忽略。
- 函数：带参数/返回值、重载不支持、可递归；`int main()` 为入口（无 main 报错）。
- 语句：`{}`、`if/else`、`while`、`for(init;cond;step)`、`return`、`break`、`continue`、空语句；`cout << a << "x" << endl;`、`cin >> x >> y;`（数字或字符串变量）。
- 表达式：算术 `+ - * / %`、一元 `- + !`、比较、`&& ||` 短路、三元 `?:`、赋值 `=`、`+= -= *= /= %=`（仅变量）、`++ --`（前缀/后缀，仅变量）、函数调用、数组下标、字符串 `+` 拼接与比较、`true/false/nullptr`。
- 值：整数（64 位）、浮点（double，`%g` 输出）、字符串；VM 运行时错误（除零、越界、类型不符）打印 `Runtime error: ...`。
- 标准库内建（编译器识别，用户定义同名函数优先）：`printf` / `sprintf`（格式受限，见上表；不是完整的 C printf——没有 `*` 宽度/精度、没有 `%n`、不支持文件流）、`sqrt fabs floor ceil round trunc sin cos tan asin acos atan exp log log10 log2 cbrt sinh cosh tanh pow fmod atan2`、`getchar`、`readline`、`sort/reverse/find/arrsum/arrmin/arrmax/arrcount`（只接受当前作用域的数组名，不能把数组传给用户函数）、字符串 `slen/schar/chr/ssub/sfind`、时间 `millis/delay`、随机 `rand/srand`、`exit(code)`、`assert(cond)`（失败打印 `Assertion failed (line N)` + 退出码 1）。
- 不支持（会报编译/运行错误）：类/结构体/模板/异常/lambda/命名空间别名、指针与引用语义（`*`/`&` 只用于字符串类型标记）、位运算与移位、多维数组、逗号表达式、`switch`、`scanf`、函数重载/默认参数、可变参数函数（`printf`/`sprintf` 是编译器内建的特殊形式）、字符串下标 `s[i]`（用 `schar(s,i)`/`ssub`）；`fopen/fprintf/fstream` 等文件流没有（文件读写用 MiniPython 或 shell）。函数原型后的分离声明：定义顺序无关，函数名在编译前收集，但原型行会被跳过。

`.EXE` 文件格式：
```
MINIEXE1\n
minver:1.0\n
mem:48KB\n
DATA\n
<u32 字符串数><每个:u32 长度+字节>...
<u32 全局槽位数>
<u32 函数数><每个:u32 入口PC, u32 帧槽位数>...
<u32 代码长度><字节码>
```

## 目录结构

```
F:\1231\Mini_OS\
├─ platformio.ini          PlatformIO 工程（board=m5stack-cardputer, arduino, 8MB）
├─ partitions.csv          分区表（app 3MB + ffat 4.94MB）
├─ pre_esptool.py          把 elf2image/upload 切到可用 esptool（沙箱适配）
├─ build.ps1               本机构建/烧录脚本
├─ README.md
├─ src/
│  ├─ main.cpp             启动流程 + shell 入口
│  ├─ config.h             全局常量 / 分区 / 颜色
│  ├─ font5x7.h            5x7 ASCII 点阵（由 Adafruit glcdfont 提取）
│  ├─ screen.h/.cpp        文本网格 + RGB565 帧缓冲 + 拉伸渲染 + 弹窗
│  ├─ term.h/.cpp          终端输出（含串口镜像、滚动、颜色）
│  ├─ kbd.h/.cpp           物理键盘(TCA8418 经 M5Cardputer) + 串口输入事件队列
│  ├─ vfs.h/.cpp           A:/B: 文件系统、路径解析、虚拟设备、目录列举、盘符信息
│  ├─ sdcard.h/.cpp        SD 卡（B:）探测/挂载/格式化询问/FORMAT 整卡 FAT32/容量
│  ├─ vmem.h/.cpp          虚拟内存：交换文件（B:\SWAP.SYS / A:\SWAP.SYS）+ 交换区记账
│  ├─ setupinfo.h/.cpp     setupinfo 读写/默认/备份/校验/应用
│  ├─ proc.h/.cpp          进程表、软内存计费（物理池 + 交换区）、OOM 杀进程+弹窗、声明解析
│  ├─ shell.h/.cpp         DOS 风格 shell 与全部内置命令（含 FORMAT / RECV）
│  ├─ te.h/.cpp            TE.EXE 文本编辑器
│  ├─ interp_bat.h/.cpp    .BAT 批处理解释器
│  ├─ interp_py.h/.cpp     MiniPython 解释器（源码 AST 解释 + MINIPYB1 字节码 VM）
│  ├─ compiler.h/.cpp      MiniC++ 编译器（原生回退）+ MiniEXE VM（46→55 条 opcode）
│  ├─ bench.h/.cpp + bench_table.h  性能测试指令（BENCH：IPC/ALU/MEM/FP/CACHE/FLASH）
│  ├─ ccedit.h/.cpp        CCEDIT.EXE 图形 C++ IDE（高亮/彩虹括号/缩进/补全/编译运行）
│  ├─ pyedit.h/.cpp        PYEDIT.EXE 图形 MiniPython IDE（+ Ctrl+T 进 REPL 终端）
│  ├─ sound.h/.cpp         扬声器（M5Unified Speaker）：音量档位 0..10、beep(freq,ms)、停止
│  ├─ script.h             进程参数结构
│  └─ 其它占位/辅助
└─ tools/
   ├─ gen_font.py          从 M5GFX/glcdfont.h 生成 font5x7.h
   ├─ serial_run.py        串口自动化脚本（按 plan 文件发命令并记录）
   ├─ serial_put.py        串口上传文件到设备（配合 shell 的 RECV 命令：256B/块 + ACK）
   ├─ serial_put_dir.py    上传一个平铺目录到设备目录（MD + 每文件 RECV）
   ├─ serial_upload_tree.py 递归上传整棵目录树到设备（逐级 MD + 每文件 RECV + SUMMARY）
   ├─ serial_boot.py       复位并抓启动日志（自动应答格式化询问为 n）
   ├─ cc_mini.py           MiniPython 写的 MiniC++ 编译器源码（PC 上跑 / 编译成字节码用）
   ├─ pycomp.py            MINIPYB1 字节码离线编译器（CPython ast → 字节码）
   ├─ pyb_sim.py           MINIPYB1 参考 Python VM（PC 上验证字节码）
   ├─ mini_shim.py         MiniPython 的 PC 运行 shim（内建/ARGV/路径映射）
   ├─ vm_sim.py            MINIEXE1 参考 VM（PC 上验证 .EXE 字节码；含新 opcode 39..46 与 printf/数学/数组算法）
   ├─ cc_test.py / cc_lint.py  编译器 74 项测试（t01..t44、e01..e35，覆盖 55 条 opcode）+ MiniPython 子集静态检查
   ├─ pyb_selftest.py / pyb_measure.py / cc_heap.py  MiniPython 语义对照、性能统计、C++ Value 堆峰值估算
   ├─ MINIPYB1_SPEC.md      字节码格式/操作码/编译规则规范
   ├─ MINIEXE_EXT_STDLIB.md 标准库扩展规范（opcode 39..55、内建函数、printf 格式、include 规则、未用函数剔除）
   ├─ cctests/ cclib/ devfiles/  测试源码、测试库头、要上传到 SD 的文件（BIN/LIB/TESTS，含 devfiles/BIN/CC.PY 部署副本、devfiles/LIB/*.H 标准库头；devfiles/BIN/2.CPP 为修正后的排序示例）
   ├─ mpylib/               A:\MPYLIB 移植模块源码（20 个：math/time/os/os_path/random/heapq/bisect/string/operator/errno/stat/keyword/gc + binascii/base64/struct/statistics/fnmatch/glob/micropython）
   ├─ mpytests/             import/模块测试脚本（t_*/e*/x*/t_step*/z_* 等）
   ├─ apps/                 设备应用脚本（snake.py → A:\SNAKE.PY、earth.py → A:\EARTH.PY、maze.py → A:\MAZE.PY、doom.py → B:\GAMES\DOOM.PY 2.5D 射击）
   ├─ doom_check.py         DOOM 三关卡校验（32×32 行宽 / 实体落点 / BFS 可达性 / 敌人类型）
   ├─ gen_doom_maps.py      生成 3 张 DOOM 关卡 + 出生点/敌人/道具表并写回 apps/doom.py 的标记区
   ├─ doom_pc_check.py      烧录前预检：pyb_sim + gfx/文件/时钟打桩跑 doom.pyb（test/play 两种入口，DOOM_KEYS 驱动按键）
   ├─ mpytests/doom_prof.py 图形内建与解释器单次开销剖析（rect/text/billboard/los/walk/...）
   ├─ gen_worldmap.py       生成 72×36 ASCII 世界地图（worldmap.txt）
   ├─ gen_earth.py          把地图/星点嵌进 apps/earth.py
   ├─ plan_*.txt           验收测试剧本（core/scripts/cc/t2/final/sd/fmt/vmem/compiler/std_*…）
   └─ serial_*.log         实测串口记录
```

## 实测记录（COM4，115200，串口镜像）

- 页面内容隔离（`serial_pg4.log`、`serial_pg5.log`、`serial_pg6.log`）：`SNAKE` 交互中 `ESC 2` → `[PAGE] 2 (overlay)` → `x`（关闭并吞键）→ `q` 退出 → `PAGE 2` 显示的是页 2 自己的内容（`A:\>` + 该页命令回显），未被蛇棋盘覆盖；`PAGE 2` 新页顶部为 `A:\>` 提示符；`MAZE` 图形交互叠加层照常（291 帧 / `fps 60`）；`EARTH test` 40fps、`hello.py`、`CC hello.cpp`→310B、`MEM` 全过。固件 RAM 45.2% 148,124 / Flash 51.8% 1,630,875 / bin 1,740,016B。
- 图形程序里的终端叠加层 + `VER` + `CLOCK` + cwd 大小写（`serial_pg2.log`、`serial_pg3.log`）：`A:\MAZE.PY` 交互运行中串口 `ESC 3` → `[PAGE] 3 (overlay)`，`x` → `[PAGE] overlay closed`（x 被吞），再 `ESC` → 迷宫正常退出并打印 `maze frames 292 px 32400 / render_us 9001 flush_us 8433 / fps 57`；`B:\GAMES\DOOM` 交互运行中 `ESC 1` → `[PAGE] 1 (overlay)` → 再 `ESC 1` → `[PAGE] 1 (overlay)` → `z` → `[PAGE] overlay closed` → `ESC` → `DOOM2 exit sector 1 score 0 hp 100`。`VER` 只输出 `Mini_OS version 1.0.0` / `Build date: Dec 23 2026 23:41:31` 两行；`CLOCK` → `Uptime: 00:00:21  (21 s)` / `millis: 21235 ms`。小写路径也规范化：`cd docs` → 提示符 `A:\DOCS>`，`CD b:\games` → `B:\GAMES>`，`MD A:\TestDir` + `cd testdir` → `A:\TestDir>`，`cd docs\..` → `A:\>`。回归（`serial_regress7.log`）：`hello.py / SNAKE test / EARTH test 41fps / CC hello.cpp 310B / MAZE test 41fps / MEM / DIR B:\TESTS` 全过。
- 多任务与 swap（`START`/`KILL`/`PS`/`MEM`）：两个后台 PY 进程共享 400KB 软池，第二者溢出 `SWAP: used 188KB / 1024KB (out 193KB)`，逐个 `KILL` 后 `MEM used 0KB / free 400KB`、`SWAP used 0KB (out 193KB, in 188KB)`；两个 380KB 进程后 RAM+swap 占满、第三个 `START` 被 `not enough memory: needs 800KB, free 679KB (RAM 0 + swap 679)` 拒绝；后台 `mem:200KB` 进程占 400KB 被 OOM 杀（`[BG] PY.EXE pid=2 KILLED (OOM): ...`）不影响 shell；7 个 VM 占位进程占满进程表（第 8 个 `cannot spawn process (process table full (8/8))`），`KILL` 后槽位复用；并发 5 个 PY 任务会耗尽真实堆导致 `abort()` 重启，现由 `proc_spawn` 的堆检查拦住（`heap too low: free 77KB largest 31KB, need 64KB for 24576B stack`），实测最多 4 个并发 PY 任务（见 `serial_mt1.log`~`serial_mt8.log`、`serial_regress4.log`）。
- 核心：`VER / DIR / TYPE setupinfo.txt / MEM / PS / ECHO 重定向 / COPY / REN / DEL / MD / CD / RD / SETIPINFO name / TYPE A:\dev\mem / RUN hello.bat / HELP` 全部通过（见 `serial_core.log`）。
- 解释器与 TE：`RUN hello.bat` 输出批处理结果；`RUN hello.py` 输出 `Hello MiniPython: 1..5` 与 `Sum 1..10 = 55`；`TE 1234` 新建并保存 `1234.TXT`（14 字节），`TE.EXE 1234.TXT` 重新打开，`TE 5678` 新建后 ESC→N 丢弃为 0 字节（见 `serial_scripts.log`）。
- 编译器/VM/错误路径/OOM：`CC hello.cpp`→`hello.EXE`（348B）运行输出 `Hello from MiniC++!` 与 `Sum 1..10 = 55`；`CC t2.cpp`（递归 fact、数组、for、cout/cin）运行输出 `sum=30 fact5=120`，输入 7 输出 `14`；坏源码报 `Compile error: syntax error near ';' (line 1)`；`f.txt`/`bad.cpp` 作命令报未知扩展名；`mem:4KB` 的 Python 被 OOM 杀并弹报错（见 `serial_cc.log`、`serial_t2.log`）。
- 显示/配置：`SCRDUMP` 显示 30×17 文本网格与 `FB nonblack=2177/32400`（文本渲染进帧缓冲成功）；`display_mode=graph` 与 `text`、`screen_resolution=120*67` 与恢复、`WIFI_ON/BT_ON` 保存提示、`minver:2.0` 拒绝运行、`ECHO hi > A:\dev\console` 全部通过（见 `serial_final.log`）。
- SD 卡（`B:`）：插入 503MB FAT 卡，开机日志 `B: SD card 503MB total, 481MB free`；`DRIVES` 显示 `A: 4980KB total, 4944KB free` / `B: 503MB total, 481MB free`；`DIR B:\` 列出卡上原有文件并显示 `Free: 481MB / 503MB`；`B:` 切换后提示符变 `B:\>`，`MD M_TEST`、`CD M_TEST`、`ECHO hello sd > note.txt`、`TYPE`、`COPY`、`DEL`、`CD ..`、`RD M_TEST` 全部成功并清理；`CD B:\DOS` 可跨盘切目录，`TYPE B:\README.TXT` 读到 `hi-from-sdcard  c:`；`A:` 切回正常（见 `serial_sd_boot.log`、`serial_sd_dir.log`、`serial_sd_rw.log`）。
- SD 卡容量/格式化：卡原生 30543MB 但旧卷只有 503MB（`B: card raw 30543MB (volume 503MB)`）；`FORMAT B:` 输入 `Y` 后整卡重建 FAT32 成功：`Format OK: B: FAT32 30539MB total`，随后 `DRIVES` 显示 `B: 30539MB total, 30539MB free`，`B:` 下写入/建目录/读回正常，`A:` 内容不受影响（见 `serial_fmt2.log`、`serial_fmt3.log`）。
- 串口上传：`tools/serial_put.py COM4 115200 B:\RECV.TXT local` 经 `RECV` 写入 2110 字节回显 `RECV ok`（见 `serial_put.log`）；协议现为 256B/块 + 每块 `K` ACK（FFat 写盘卡顿不再丢字节：18,913B 文件 1.7s 传完，旧 96B/4ms 连发协议在 19KB 文件上丢 415B）。
- 图形模式旋转地球（`A:\EARTH.PY`，现为 **4,733B MINIPYB1 字节码**，源码 `tools/apps/earth.py` 7,064B）：`EARTH test` → 80 帧，`earth tex_ms 709`、`earth px 9845`、`render_us 7931 / flush_us 15666 / frame_us 23597`、`earth fps 42`（字节码；源码解释版 39 fps；未缓存首版 `render_us 53969 / frame_us 69639 / fps 14`），30×17 ASCII 采样画出地球陆块；交互 `earth`（小写）+ `q` → 203 帧、`frame_us 23269`、42 fps、退出清屏回提示符；`RUN A:\EARTH.PY test` 同样通过（见 `serial_earth5.log`、`serial_earth6.log`、`serial_earth7.log`、`serial_earth4.log`、`serial_earth_regress.log`）。曾因源码 AST 过大 + 球面缓存导致 `ERROR: out of memory (heap) free=203180 largest=98292` 进不去（`serial_earth_lower.log`、`serial_earth_dbg.log`），改字节码 + 缓存加最大连续块检查后稳定。回归 `SNAKE test`、`RUN hello.py`、`t_misc` 通过。
- 3D 迷宫屏保（`A:\MAZE.PY`，**4,950B MINIPYB1 字节码**，源码 `tools/apps/maze.py`）：`MAZE test` → `maze map 21 cells 10 build_us 184643`、`frames 60 px 21038`、`render_us 6076 / flush_us 15121 / frame_us 21197`、**`fps 47`**，30×17 ASCII 采样画出走廊透视（`.` 天花板 / `#` 近墙 / `,` 暗部地面）；交互 `RUN A:\MAZE.PY` 3s 跑 142 帧（`frame_us 22029`、45 fps）+ 串口 `q` 退出回提示符；`MAZE test`（固定种子）的采样画与 PC 参考实现 `tools/maze_pc_test.py`（镜像 DDA/砖墙纹理/遮光）一致，且断言完美迷宫 100 房间/199 通路格、相机 60 帧不穿墙；期间定位并修掉 CELLS=12 时 `append` 增长要大连续块导致 `ERROR: out of memory (heap) free=169444 largest=118772`（`heap_free()` 探针 `serial_mazedbg.log`），降到 CELLS=10 稳定；`WIFI` 运行前后都是 `STOPPED active=0`、`WiFi: 0 BT: 0`（不开 WiFi/蓝牙）；见 `serial_maze2.log`、`serial_maze3.log`、`serial_maze4.log`。
- 贪吃蛇（`A:\SNAKE.PY`，4,490B）：`RUN A:\SNAKE.PY test` → `demo score 0 len 3 head 15 9` / `demo food 1 13 moves 11`，`SCRDUMP` 显示 30×17 边框、`@` 蛇头(15,9)、`o` 蛇身、`*` 食物(1,13)（见 `serial_snake3.log`）；`RUN A:\SNAKE.PY` + 串口 `s`/`d`/`q` 退出后屏幕清空、提示符正常；碰撞/吃食逻辑 `z_wall.py` → `eat 1 4 254` / `wall down steps 7 r -1` / `wall right steps 15 r -1`（见 `serial_zwall.log`）。期间修掉两个问题：PY 进程栈 10KB→24KB（`Stack canary watchpoint triggered (PY.EXE)`）、脚本/模块的 token 表 parse 完立即释放（否则蛇脚本 1300 词元 token + AST + random 模块在 214KB 堆里 OOM 并因 `__cxa_allocate_exception` 无堆可用而 abort）。
- 模块库（`A:\MPYLIB\` + `import`）：`t_import`（`math.sqrt(16)=4 / floor(2.7)=2 / pi=3.14159 / cos(0)=1 / import math as m / from math import sqrt, pi as P`）、`t_def`（默认参数 `f(1)=11, f(1,2)=3`）、`t_time`（sleep_ms(50) 间隔 `b-a>=45` 成立、`ticks_add(1,2)=3, ticks_diff(10,4)=6`）、`t_os`（`getcwd=A:\`、`listdir(A:\MPYLIB)`、`mkdir`/`chdir` 正常）、`t_random`（seed 可复现、`choice` 20 次全有效、`shuffle` 和不变）、`t_misc`（`heapq` 堆最小/弹出、`bisect` 2/3、`insort [1,3,4,5,7]`、`os_path.join/splitext/dirname/basename`、`nlargest [9,7] [1,3]`）、`t_misc2`（string/operator/errno/stat/keyword）、`t_localmod`（脚本同目录 `mylib` → `val 7 twice(21)=42`）、`t_gc`（`gc.mem_free/mem_alloc` 正常、`gc.collect` 无操作）；错误路径 `ImportError: module 'nosuchmod' not found`、`AttributeError: module 'math' has no attribute 'nosuch'`、`ImportError: cannot import name 'nosuch' from 'math'`、`ImportError: dotted module name 'os.path' is not supported`、`TypeError: wrong number of arguments`（见 `serial_mpylib_final.log`、`serial_mpylib_final2.log`）。完整 micropython-lib 源码树（436 文件 1,386,039 字节）已用 `tools/serial_upload_tree.py` 上传到 `A:\MPYLIB\full\`（`SUMMARY ok=436 fail=0`；设备 `DIR A:\MPYLIB\full` 见 LICENSE/README.md + `micropython`(22 dirs) / `python-ecosys`(5 dirs) / `python-stdlib`(64 dirs)；`A:` 剩 1224KB / 4980KB；`TYPE` 可读嵌套文件，见 `serial_full_verify.log`）。另清理了早前测试留下的根目录杂项 `A:\1.py`、`A:\setupinfo.exe`。
- 虚拟内存：启动日志 `Swap: B:\SWAP.SYS 1024KB (soft pool + swap)`；`MEM` 显示 `SWAP: used 0KB / 1024KB on B:\SWAP.SYS (out 0KB, in 0KB)` 和 `HEAP: free 237KB, min-free 231KB`；`B:\TESTS\BIG.PY`（`mem:600KB`，超过 320KB 物理池）正常跑完 `len 3010`，随后 `SWAP: ... (out 137KB, in 125KB)`、used 归零；`B:\TESTS\OOM4.PY`（`mem:4KB`）仍被进程上限杀掉并弹窗（见 `serial_vmem.log`）。
- **交换区大小可配置（`serial_swap2.log`、`serial_swap3.log`、`serial_swap_boot.log`）**：`MEM` 初始 `SWAP: used 0KB / 1024KB on B:\SWAP.SYS`；`SETIPINFO SD_SWAP=512` → 串口 `[VMEM] create B:\SWAP.SYS 512KB`、`Swap: B:\SWAP.SYS 512KB (soft pool + swap)`、`SD_SWAP=512 OK (swap 512KB on B:\SWAP.SYS)`，`MEM` → `512KB`、`DIR B:\SWAP.SYS` → `524288 bytes`；`SETIPINFO FLASH_SWAP=500` 后 `SETIPINFO SD_SWAP=0` → `[VMEM] create A:\SWAP.SYS 500KB` / `Swap: A:\SWAP.SYS 500KB`，`MEM` → `on A:\SWAP.SYS`；再 `FLASH_SWAP=0` → `Swap: off (SD_SWAP=0, FLASH_SWAP=0)`、`MEM` → `SWAP: off (no swap file)`；恢复 `SD_SWAP=1024 FLASH_SWAP=256` → 回到 `B:\SWAP.SYS 1024KB`；`SETIPINFO SD_SWAP=abc` → `SD_SWAP: swap size must be a number in KB (0 = off)` + `nothing saved to A:\setupinfo.txt`；`SETIPINFO FLASH_SWAP=9999` → `FLASH_SWAP=9999 OK (swap size range 0..2048KB, clamped; ...)`；`TYPE A:\setupinfo.txt` 末两行 `SD_SWAP:1024`、`FLASH_SWAP:256`。`SETIPINFO SD_SWAP=1536` 后重启（`serial_boot.py`）启动行 `Swap: B:\SWAP.SYS 1536KB` → 配置持久生效；随后改回 1024 并 `DEL A:\SWAP.SYS`（切换期间在闪存上留下的 500KB 文件）。
- **新 C++ 标准库头（`serial_num.log`、`serial_num5.log`、`serial_lib3.log`、`serial_lib45.log`、`serial_lib_many.log`）**：`<numeric>`（`lcm 12 42 0 / absdiff 7 7 / evenodd 1 1 / between 1 0 / mid3 5 5 / ipow 1024 81 / digits 15 5 1 / rev 21 -54 / pal 1 0 / tri 55 fib 55 1`）、`<cfloat>`（`dig 6 15 / nearly 1 0 / lerp 12.50 / sign -1.0 1.0 / finite 1 0 / inf 1 0 / big 1 1 1 / eps 1`）、`<ctime>`+`<cmath>`（`up 1 1 1 / ms2s 1.50 / hypot3 3.00 / clamp01 1.00 0.00 0.25 / smooth 0.50 / round_to 3.14 3.00`）、`<cstdlib>`（`hex 31 255 -16 / div -4 1 3 1 / rand 1 1 / atoi 42 atof 3.50`）、`<string>`（`padl [007] padr [ab...] / count 2 2 / trunc [hel] [hi] / cap [Hello] [] / swap [AbCd Xy] / ins [hello] [hi!] / rem [abc] / up [HI THERE]`）全部在设备上编译并运行正确；多头组合 `STD_LIB3`（numeric+cfloat，3662B）、`STD_LIB4`（cstdlib+ctime+cmath，3395B）、`STD_LIB5`（string+cstdio+`read_line()`，2720B，输入 `hello world` → `line [hello world]`）也通过；同时多头大用例 `STD_STR2.CPP`（4100B）现在能编过（新 `CC.PY` 的 `bb_add` 块拼接省了 ~8KB 峰值），`STD_LIB2`/`STD_MANY` 仍 OOM。
- **新 MicroPython 模块（`serial_mpy3.log`，`tools/mptest_pc.py` 171 项 PC 预检全过）**：`t_lib3a`（`hex 4869 Hi / hex2 1 4869 Hi / b64 TWFu Man / b64b TQ== M TWE= Ma / url YX5i 1 / rt 1`）、`t_lib3s`（struct：`p1 05000000 [5] / p2 fffe [-2] / p3 fbffffffffffffff [-5] / p4 18 [1, -2] [7] / p5 [-32768] [65535]`）、`t_lib3b`（`mean 5 median 4.5 2 / mode 5 / pv 2.66667 sd 2 / fn 1 0 1 / flt [a.py, B.PY]`）、`t_lib3g`（`g1 [A:\DOCS\DEV.TXT, A:\DOCS\MANUAL.TXT] / g2 [A:\MPYLIB\binascii.py] / g3 []`）、`t_lib3t`（`t0 [1970, 1, 1, 0, 0, 0, 3, 1] / fmt 1970-01-01 00:00:00 / t2 [2023, 11, 14, 22, 13, 20, 1, 318] / fmt2 2023-11-14 1700000000 / now 00:00:10 3`）、`t_lib3m`（`fact 120 479001600 / comb 120 1 0 / perm 20 120 / gl 6 6 12 0 / prod 24 0.75 / ang 180 1`）、`t_lib3u`（`const 7 0 / stack: 0 / GC: total: 260800 used: 102384 free: 158416`）。注意 `struct.py` 初版 5.1KB 源码在 REPL 里 `import` 时把堆吃穿触发 `abort()` 重启（源码 AST ≈20B/字节），已改写成 3.4KB 紧凑版；`time.gmtime()` 曾把小数秒带进 `%S`（`00:00:27.2293`），已 `int(secs)` 修正。
- 指令集/标准库/SD 编译器：`B:\BIN\CC.PY`（37,902 字节 MINIPYB1 字节码，由 `tools/cc_mini.py` 经 `tools/pycomp.py` 预编译）在设备上编译并运行 `B:\TESTS\STD_TEST.CPP`（`#include <minilib.h>` → 输出 `abs 7 5 / min 3 max 9 / gcd 12 / pow 1024 / isqrt 9 10 / sum 55 / prime 1 0 1 / cmp -1 0 1`）与 `B:\TESTS\ISA.CPP`（28 行 `ADD 10 / DIV 2.33333 / CMP 101111 / FIB 55 / DUP 10 9 / IN: GOT 7 hello` 等）；`CC hello.cpp` → `hello.EXE` 348B 运行输出 `Hello from MiniC++! / Sum 1..10 = 55`；坏源码 → `ERROR: Compile error: syntax error near ';' (source line 1) (line 0)` + `exit code 1`；编译后 `MEM` 显示 `HEAP: free 236KB, min-free 98..135KB`（见 `serial_compiler.log`、`serial_c6.log`、`serial_c8.log`、`serial_std_err.log`、`serial_std_regress.log`）。
- **编译器内存瘦身后的真机回归（新 `CC.PY` 37,902B）**：`DIR B:\BIN` 确认 `CC.PY 37855`；四个源在设备上编译出的 EXE **与 PC 字节码编译器输出完全一致**：`STD_TEST` 1564B、`STD_STR2` 3956B、`STD_LIB2` 4447B、新极限用例 `STD_MANY.CPP`（6 头 iostream/cstdio/cmath/algorithm/cstring/string + ~40 个函数，1673B 源码）3962B，逐个运行输出与 PC `vm_sim` 完全一致（`many-headers test / math 1.4142 0.4794 0.8776 1024.0 2.0 3.5 / sort 1 2 3 5 7 9 / rev 9 1 find 1 -1 / min 2 max 4 min3 2 max3 8 clamp 5 / ... / done`）；`MEM` 编译后 `HEAP: free 231KB, min-free 55KB`；`SWAP: (out 45883KB, in 35078KB)` 说明大源编译时的软内存计费会溢出到 `B:\SWAP.SYS`（只是记账，不影响正确性）。新加的全 13 头极限用例 `STD_ALL.CPP`（估算峰值 167KB）在设备上如预期报 `ERROR: out of memory (heap) free=172084 largest=94196`（`serial_put_all.log` 未编译成功，源码保留在 `tools/devfiles/TESTS/`）；见 `serial_bigcc.log`、`serial_bigcc2.log`、`serial_bigcc3.log`。
- 标准库四头文件（`B:\LIB\IOSTREAM.H/CSTDIO.H/CMATH.H/ALGORITHM.H`，已上传到 SD）：`CC B:\TESTS\STD_CMATH.CPP` → `sqrt 1.4142 / pow 1024.0 / round 3.0 trunc 2.0 / atan2 0.7854 / exp 2.7183 log 2.0000 log10 3.0000 / abs 7 2.5 hypot 5.00` 全对；`STD_CSTDIO.EXE`（757B）输出 `[   42][42   ][00042][+42]`、`[abc][     abc][abc     ][abc]`、`[3.14][   2.500][0.5][1.234500e+03]`、`[0xff][%]`、`puts line`、`Z`、`putchar=90`；`STD_ALGO.EXE`（1711B）输出 `1 2 4 7 9 10 / 10 9 7 4 2 1 / find 7 -> 2 / find 99 -> -1 / 1 2 3 4 5 / apple banana orange pear / first pear last apple / min 3 max 9 clamp 10 0 / smin abc / local 2 4 7 9`；`STD_IOSTREAM.EXE`（411B）交互输出 `ab / 42 / 7 / hello / full line here / x=7 w=hello line=[full line here] / 8`（`print/println/newline/read_int/read_str/readline`）；`STD_GETCHAR.EXE`（205B）输入 `ab⏎` 输出 `codes 97 98 10`；编译错误 `sort(5,3)` → `ERROR: Compile error: sort: first argument must be an array name (source line N) (line 0)`，`printf()` → `printf needs 1..8 arguments`（见 `serial_std_cmath.log`、`serial_std_cstdio.log`、`serial_std_algo.log`、`serial_std_iostream.log`、`serial_std_getchar.log`、`serial_std_err.log`）。
- 标准库经回退编译器（`src/compiler.cpp`，忽略 `#include`，只用内建）：临时改名 `B:\BIN\CC.PY` 后 `CC B:\TESTS\STD_FALLBACK.CPP` → `STD_FALLBACK.EXE`（710B）输出 `1 2 3 4 / sqrt 3.00 / len=5 / ret=6 / pow 256 / rev 5 1 / find 2 -1 / atan2 0.7854`，`getchar`+`readline` 输入 `ab` 输出 `ch=97 / line=[b]`（见 `serial_std_fallback5.log`）。PC 侧：`cc_test.py` 61 项全过（当时版本；现 **74 项 / 55/55 opcode**）、源/字节码/逐字节对比三种模式一致、46/46 opcode 覆盖（`--compare` 校验两份编译器输出一致）。
- 性能测试 `BENCH`（`serial_bench2.log` 全节 + `serial_bench_sec.log` 逐节）：IPC 1.00、add 1 cyc/op、mul 2.13、div 4–8（硬件 `quou`）、int64 add 4.85 / mul 6.25、FP32 add/mul 4.00、fdiv 51.8、sinf 2787、D$ 命中 3.63 cyc/step、32KB 内命中/64KB miss、32B 行、miss 286.7 cyc ≈1.2µs、flash 顺序读 29.6 MB/s、libc memcpy 383 MB/s；`BENCH XYZ` 打印 usage；跑完 `MEM` 堆正常（free 235KB）。首版内核被 GCC 折叠（`serial_bench1.log`：add64 循环被删、div32 变魔法乘、mul32 折叠），加 `asm volatile` 护栏 + `volatile` 操作数后经 objdump 逐条核对。
- 图形 C++ IDE `CCEDIT`（`serial_ide_test.log`、`serial_ide_edit.log`、`serial_ide_build3.log`、`serial_ide_prompt.log`、`serial_ide_edit2.log`）：`CCEDIT test` 自检打印词法配色类（`int`→关键字、`foo`→函数、`cout`→变量、`"hi"`→字符串、`3.5`→数字、`// c`→注释、`#include <x>`→预处理）、括号深度配色（`(`=深度1、`[`=深度2、匹配 `]`=深度2、`)`=深度1、外层 `{`/`}`=深度0）、配对下标（`[`@56→58、`{`@11→62）、光标/配对标记（pal `c9`/`49`）、OUTPUT 面板 30 列换行；串口键入整段程序 → Ctrl+S → Ctrl+R → 面板出现 `Compiled IDET4.CPP -> IDET4.EXE (88 bytes)` + `hi!` → 退出后 `TYPE` 缩进为 2 空格、`IDET4` 运行输出 `hi!`；`x = f(` 自动补 `)` 且 `)` 跳越、Ctrl+B 把编译错误收进面板；ESC 有改动弹 `Save changes? Y/N/ESC`（ESC 取消 / Y 保存 / N 放弃）。新增 `tools/plan_ide_test.txt`、`plan_ide_edit.txt`、`plan_ide_edit2.txt`、`plan_ide_build.txt`、`plan_ide_prompt.txt`、`plan_ide_clean.txt`。
- 新标准库（`B:\LIB\CSTRING.H STRING.H CCTYPE.H CSTDLIB.H CTIME.H CLIMITS.H CASSERT.H CSTDINT.H` + 更新后的 `CSTDIO.H/CMATH.H/ALGORITHM.H`，全部上传 SD）：`CC B:\TESTS\STD_STR2.CPP` → 3956B，运行 `len 14 cmp 1 1 / cat abcd rev cba sub Mini / chr 5 3 str 7 -1 / slen 14 schar 72 chr A ssub Hello sfind 7 / ts 42 -7 tsf 3.14 2 / up ABC9 low abc9 trim [hi] / rep ababab rep0 [] repl a+b+c / sw 1 0 ew 1 0 cont 1 0 / ctype 1 0 1 1 65 122 / sprintf [2+3=5] [00ff|1.3]` 全对；`STD_CHDR.CPP`（`<string.h> <ctype.h> <stdlib.h> <time.h> <limits.h> <stdio.h>`）→ 1798B → `cstr 4 xy / cctype 1 90 / cstd -42 / ctime 1 / clim 2147483647`；`STD_LIB2.CPP`（`<cstdlib> <ctime> <climits> <algorithm> <cmath> <cassert>`）→ 4447B → `rand 16838 5758 / repro 16838 5758 / atoi -123 7 atof 3.50 125.00 / rr 2 33 / time ok 1 1 / ticks 0 / limits 2147483647 -2147483648 8 1 / arr sum 15 min 1 max 5 cnt3 1 cnt9 0 / garr sum 34 min 7 max 10 / darr sum 4.5 min 0.5 max 2.5 / math 1.1752 1.5431 0.7616 3.0000 -2.0000 / math2 1.50 2.50 4.00 2 9 1 / assert ok`；`STD_ASSERT.CPP` → 255B → `before assert` / `Assertion failed (line 37)` + `exit code 1`（见 `serial_std2a.log`、`serial_std2b.log`）。PC：`cc_test.py` 74 项全过（源 / `--pyb` / `--compare` 逐字节一致），opcode 覆盖 55/55；`cc_mini.py` 通过 `cc_lint.py`。
- 图形 MiniPython IDE `PYEDIT` + `REPL` 终端：`PYEDIT test` 自检（配色类 `print`=内建 7、`def`=关键字 1、`add`=函数 3、括号深度 8/9、光标 `c8`、配对括号 `49`、`if x > 0:`+Enter 缩进 4、括号/引号自动配对与跳越、OUTPUT 面板模型，见 `serial_pyide_test.log`）；`PYEDIT A:\PYIDET1.PY` 串口键入代码（自动缩进 + 退格去缩进）→ Ctrl+S → Ctrl+R → `v 42` 进面板/串口，退出后 `TYPE` 缩进正确、`RUN` 复现（`serial_ide1.log`）；`PYEDIT A:\PYIDET2.PY` → Ctrl+T 终端（`a = 6` / `a * 7` → `42` / `print("in term")` → `in term` / Ctrl+D 退出）→ Esc Esc 回 shell（`serial_ide3.log`）；shell 直接 `REPL`：`x = 5 + 3`→`x`→`8`、`print("hi", x*2)`→`hi 16`、`def f(a, b=10):` 续行→`f(1)`→`11`、`[1, 2, 3]`、`import math`→`math.sqrt(16)`→`4`、`1/0`→`ERROR: division by zero (line 1)`、Ctrl+D 退出（`serial_repl.log`）。回归：`CCEDIT test`、`CC ISA.CPP`（2132B，28 行 + 输入 `7`/`hello` → `GOT 7 hello`）、`STD_TEST`（1564B）、`STD_ALGO`（1673B）全过（`serial_regress2.log`）。
- 解释器内存优化（`Value` 96→80B：`i`/`d`/`rg.r1..r3` 共用 union，另加 `sub` 字段放 `V_ITER` 迭代模式；`pyb_sim` 估算模型 `VALUE=80`）：修了字节码 VM 迭代器把模式存在 `i` 里与 range 字段冲突导致 `for i in range(len(x))` 0 次循环的 bug（`serial_pybprobe.log`：`for 14` / `base X.CPP` 恢复正常）。`cc_mini.py` 内存优化：6 个函数表 list 合成 1 个 `FINT`（6 int/函数）+ 未用函数只放 stub → 编译 `STD_STR2` EXE 4979→3956B、`STD_ALGO` 1711→1673B；`pyb_sim --heap` 峰值：`STD_STR2` 173KB、`STD_LIB2` 159KB、`STD_CHDR` 164KB（6 个头文件超过约 40 个函数时设备堆会 `out of memory (heap)`，见限制）。
- **内存保护压测（`serial_memprot.log`）**：`SETIPINFO memsize=500`→`clamped` 且 `total 400KB`；`=4`→`min 32KB, clamped`；`=0`→`invalid memsize` + `nothing saved`；后台占 294KB 时 `=4` → `total` 被压到 `294KB`（不低于已用）；`t_oomhi.py` 超自身申明被杀 + 弹窗、shell 存活、`used 0KB`；3 个 300KB 后台进程 → `used 400KB/400KB` + `SWAP 188KB → 482KB (out 494KB)`；第 4 个 `START` 被 `not enough memory: needs 800KB, free 542KB (RAM 0 + swap 542)` 拒；逐个 `KILL` 后 `MEM/SWAP` 均归零（`out 494KB, in 482KB`）。详见「内存保护实测」节。
- **终端页面（`serial_pages.log`）**：`PAGE`→`Page 1/10`；`PAGE 2`→`[PAGE] 2` 且新页标题 `--- page 2 ---`；`PAGE 1` 整屏还原 DIR 输出；串口 `ESC 3`→`[PAGE] 3`、`ESC 0`→`[PAGE] 10`；`PAGE 11/0`→`page out of range`；`HEAP free` 232KB→220KB（3 页 ≈9KB）。图形程序里现在是叠加层（早期版本会打 `[PAGE] unavailable (graph mode)`），见「终端页面」节与 `serial_pg2.log`。
- **2.5D 游戏 `DOOM` v2（SD 卡上的 `B:\GAMES\DOOM.PY`，25,338B 字节码 / 3 关卡 / 剧情 / 存档 / 远程敌人，`serial_doom2_test2.log`、`serial_doom2_play.log`、`serial_doom2_cont.log`、`serial_doom2_reg.log`）**：`RUN B:\GAMES\DOOM.PY test` → `doom target 0 alive 5 score 100 hit 1`（把玩家挪到敌人旁连开 3 枪击杀、+100 分）、`doom levels 3 lv_ok 3 map 32x32 sector 1 ranged 1`（三张地图都能加载、出生点可站、敌人/道具表非空）、`maze_us 4,953 bill_us 177 flush_us 14,942 rend_us 25,704 logic_us 3,893 frame_us 30,308 fps 33`、`hp 75 ammo 34 fired 2 live_shots 0 save_ok 1`（远程邪教徒真的发了 2 颗等离子弹并打掉 25 血、存档往返校验通过）；交互 `RUN B:\GAMES\DOOM.PY` → `DOOM2 title` → `\r` → `DOOM2 sector 1 COOLING TUNNELS` → `w/w/d/e/s/f` → `ESC` → `DOOM2 exit sector 1 score 0 hp 100`，`DIR B:\GAMES` 出现 `DOOM.SAV 171`，`TYPE` 内容为 `DOOMSAVE2 / L 0 / P 5.59945 4.59767 0.0772512 / S 100 39 0 11.7387 / E 0..5 ... / I 0..3 ...`；再次启动按 `C` → `DOOM2 loaded save lv 1 hp 100`（坐标/血量/弹药沿用存档）✓。
- **本轮修的三个现场问题**：
  1. **`MAZE.PY` / `EARTH.PY` 报 `ERROR: truncated bytecode code (line 0)`**——设备上的文件被写短了（4856/4912、4096/4733）：一是在 device 侧 `RECV` 收完没有校验实际文件大小，二是主机只 grep `RECV ok` 字符串。修法：`cmdRecv` 关闭文件后 `vfs_size()` 复核，字节数不符直接 `RECV error: wrote N but file size is M`；`serial_put.py` 解析 `RECV ok <n> bytes` 并要求等于本地长度（否则重试）。重新上传 `A:\MAZE.PY`(4,939B)、`A:\EARTH.PY`(4,733B) 后两者的 `test` 模式恢复（`serial_chk3.log`、`serial_doom2_reg.log`）；`maze.py` 的 `test` 采样改成**回到起点朝向来一帧再取 ASCII 画**（原来 60 帧跑完相机常正好贴在墙前，采样出来是整屏 `#`，看不出结构）。
  2. **颜色不对**：`doom.py` 的 `rgb()` 把绿色写成了 5 位（`g//8`）→ HUD 绿字发青、枪身灰发紫、右上 fps 发洋红、邪教徒灰色部位发紫；改成 `g//4` 后正常。
  3. **墙每走一步变色**：其实是**贴脸精灵**——玩家能走进敌人身体（只有墙碰撞），`gfx_billboard` 的 `ty` 趋近 0 时 `unit=H/ty` 把 32 行贴图放大几十倍屏高，几行纹理被拉成整屏色带、走一步换一批颜色（手机拍下来就像"墙在变色"）。修法：固件 `spriteRender` 加**最小绘制距离 `SPR_MIN_TY = 0.45`**（视觉尺寸用钳制后的 `tyS`，z 遮挡与光照仍用真实 `ty`）+ 脚本 `ent_free()` 让玩家不能穿进敌人（<0.65 格互相挡）。
- **MINIPYB1 方法表扩到 20 个**（存档解析需要 `split`）：`append/upper/lower/strip` 后新增 `split/find/replace/startswith/endswith/isdigit/join`（字符串）与 `pop/insert/clear/reverse/sort/extend/count/remove/index`（列表），三处同步：`src/interp_py.cpp::Interp::pybMethod`（源码解释器与字节码 VM 共用语义）、`tools/pycomp.py::METHODS`、`tools/pyb_sim.py::do_method`；另外 `pyb_sim` 补了设备端数学内建（`sqrt/cos/sin/atan2/...`、`float("3.5")`、`int("7")`）使字节码脚本能在 PC 上跑，新增 `tools/doom_pc_check.py` 用打桩 gfx/文件/时钟把 `doom.pyb` 在**烧录前**跑一遍（`DOOM_KEYS=13,13,27` 可驱动标题/简报/退出）。
- **性能剖析（`tools/mpytests/doom_prof.py`，`serial_doom_prof*.log`）**：内建调用 ~50–90µs/次（`gfx_rect` 72 / `gfx_text` 117 / `str(x)+" fps"` 99 / `sqrt` 49 / `keydown` 67 / `gfx_los` 123 / `gfx_walk` 112），解释器简单循环 13.7µs/次（≈1.8µs/VM 指令）→ 游戏热路径必须下沉成 C 内建；下沉后 `frame_us 51,130 → 29,712`（19 → 33 fps）。
- **扬声器 `SPEAKER`（`serial_doom_spk.log`、`serial_doom_play3.log`）**：`SETIPINFO speaker=8` → `speaker=8 OK` + `VER` `Speaker: 8/10`；`=0` → `speaker=0 OK`（静音，游戏里 `beep` 直接返回，`DOOM` 照常运行）；`=12` → `OK (speaker range 0..10, clamped)`、`=-3` → 钳到 0；`=abc` → `speaker: speaker must be a number 0..10` + `nothing saved`；写盘后 `TYPE A:\setupinfo.txt` 末行 `SPEAKER:5` ✓。
- **本轮回归（`serial_doom_reg2.log`）**：`SNAKE test`（曾因精灵着色缓冲占静态 8KB 导致 `abort()` 重启，改为堆惰性分配后恢复）、`EARTH test`（41 fps）、`DOOM test`、`hello.py`、`CC hello.cpp`→310B→`hello`、`CCEDIT test`、`PYEDIT test`、`PAGE`、`DRIVES`、`DIR A:` 全过。
- **WiFi 实测（`serial_wifi1.log`、`serial_wifi2.log`）**：扫描 13 个网络（`MyWifi rssi -26 ch11 WPA3` 最强）；连接成功 `ip=192.168.1.82 gw=192.168.1.1 rssi=-26`、`WIFI` 状态 `CONNECTED mac=B0:81:84:96:E6:A0`；`WIFI TCP 1.1.1.1 53`→`OK 227ms`、`WIFI TCP www.baidu.com 80`→`dns=183.240.99.224 OK 45ms`；`WIFI HTTP example.com /`→`HTTP/1.1 200 OK` + 正文（888 bytes）、`www.baidu.com /`→`HTTP/1.0 200 OK`（4096 bytes）；`WIFI ON` 195→130KB 堆、`WIFI OFF`→171KB；`-DMINIOS_WIFI=0` 重编后 RAM 118,896 / Flash 979,327 / 开机堆 232KB（`serial_wifi0_boot.log`）。详见「WiFi」节。
- **WiFi 版固件回归（`serial_regress5.log`）**：`VER / WIFI / MEM / DIR A: / DRIVES / DIR B: / RUN hello.py / SNAKE test / CC hello.cpp + hello / BENCH CPU / CCEDIT test / PYEDIT test / PAGE 2+1 / START+KILL / SETIPINFO memsize=4 与 400` 全部通过；唯一退化是多头大编译用例 `CC B:\TESTS\STD_MANY.CPP` 报 `out of memory (heap) free=133896 largest=51188`（WiFi 版堆少 37KB，见限制；单头与小用例 `ISA/STD_CMATH/STD_CSTDIO/STD_ALGO/STD_IOSTREAM` 仍能编译，`serial_cc_wifi.log`）。另：`START ... t_spin.EXE` 占位进程与 `KILL` 也复测通过（`serial_final3.log` 同批里 `STD_TEST` 编译+运行正常）。

## 已知限制 / 后续可做

- **MiniPython 字节码 VM 很"贵"**：实测每条 VM 指令 ≈1.8µs、每次内建调用 50–90µs（`tools/mpytests/doom_prof.py`）。所以实时图形/游戏脚本要把逐帧热点（碰撞、视线、精灵、HUD 文本）尽量下沉成固件内建；纯解释器逻辑每帧只适合几百条指令以内。`DOOM` 就是按这个原则写的（`logic_us 2.2ms`，帧时间 70% 是 `gfx_maze` + `gfx_flush`）。
- **`DOOM` v2 的边界**：3 张 32×32 关卡（每关 6–8 敌人 + 3–4 道具，最多 8 敌人/8 弹道/6 道具的固定槽位），剧情只有标题/每关简报/结局三页纯 ASCII 文字（`gfx_text` 只有 8×8 点阵英文字符，没有中文与字体缩放），存档是纯文本（不含敌人坐标，读档时敌人回到初始位置、只保留"死没死/剩多少血"）；武器只有一种 hitscan、无门/钥匙/多层高度/贴图天花板地板；敌人 AI 只有"近战追咬"与"远程保持 3..6 格放等离子弹"两种，无死亡动画/尸体精灵、无寻路（沿直线撞墙就贴墙滑）；精灵无 mip、只有距离遮光；实测 `HEAP min-free` 约 7KB（脚本 + 5 张程序化贴图 + 每帧排序/字符串峰值）；脚本以字节码形式放 SD 卡，**不支持 `import`**（字节码 VM 无模块系统）。想加内容改 `tools/apps/doom.py`（或 `tools/gen_doom_maps.py` 重新生成地图）后 `python tools/pycomp.py tools/apps/doom.py` 上传即可，不用动固件。
- **字节码脚本的内存规则**：`.pyb` 没有 `minver:/mem:` 头（pycomp 剥掉了注释），所以 `shell.cpp` 对 `MINIPYB1` 文件统一按 **160KB** 进程上限计（`doom.pyb` 25KB → 常驻 ≈75KB：镜像 + 223 个字符串常量 + 94 全局 + 18 个列表槽）。字节码 VM 的字符串常量是按值拷贝出 `std::string`，所以**大字符串表很吃内存**（3 张 1024 字符的地图 = 96 个 32 字符行字符串）。
- **精灵的最小绘制距离 `SPR_MIN_TY 0.45`**：精灵在 `ty < 0.45` 时视觉尺寸不再增大（遮挡/光照仍用真实 `ty`），所以贴脸时敌人不会铺满整屏；要真正的"贴脸巨物"效果得把 `SPR_MIN_TY` 调小并把 `s_spr_tex` 尺寸/放大处理改好（现在放大是最近邻，会拉出大色块）。
- **精灵/公告板**：`spr_tex` 每张 ≤64×64、最多 8 个；`gfx_billboard` 必须紧跟 `gfx_maze`（用它的相机 + z 缓冲），精灵不参与 mip、只做横向/纵向最近邻采样；`spr_tex` 的着色缓冲 `s_spr_shade` 用堆惰性分配（放静态 .bss 会少 8KB 开机堆，实测会让源码版脚本 `SNAKE` 崩溃）。
- **扬声器**：只有一个单音通道（`Speaker.tone`，后一声会停掉前一声），没有混音/WAV 播放/背景音乐；音量 0..10 是档位映射（`v*25` 到 0..255），0 档完全静音；`SPEAKER` 只在 `SETIPINFO`/`setupinfo.txt` 里，没有面板 UI。
- **多任务/后台进程（`START`）的边界**（本轮实现 + 实测）：① 进程表 8 槽（shell 占 1，最多 7 个后台）；② **真实堆**是更硬的约束——每个 PY 任务 24KB 栈 + 解释器堆 ≈40KB，`proc_spawn` 用 `free ≥ stack+40KB && largest ≥ stack+16KB` 门禁，实测最多 **4 个并发 PY 任务**（第 5 个被拒，见 `serial_mt6.log`；不加门禁会 `abort()` 重启，见 `serial_mt6_abort` 现象描述），VM/BAT 轻任务可占满 8 槽；③ 后台任务在被 `KILL`/退出后于**下一条 shell 命令**时回收（打印 `[BG] ... finished rc=N`），因此长时间挂在提示符不动时，已结束后台任务的软内存占用会保留到下一命令；④ 后台 OOM 只打印串口 `[OOM]` + `[BG] ... KILLED (OOM)`，不弹红色横幅（前台 OOM 仍弹窗）；⑤ 无管道/无作业控制（不能 `START a | START b`、无 `jobs`/`fg`/`bg` 后台暂挂）；⑥ 终端为行级原子（`term_lock`），两任务同时打印时行与行会交错；⑦ 软内存池与 swap 是**共享池 + 超量才溢出**，没有每进程独立配额；后台任务被杀/退出时立即归还它占的物理页面与 swap 记账（实测 `KILL` 后 `SWAP used 0KB (out 193KB, in 188KB)`）。
- **本轮新增实测（SD 卡启动分支 / 内存严格 400KB / `**` 幂 / `DELTREE`）**：
  - SD 启动三分支（用编译期测试钩子 `-DMINIOS_SD_TEST` + `A:\SDTEST.TXT` 模拟，测完已移除钩子并重烧正式固件）：无卡路径 `B: no SD card` → `Swap: A:\SWAP.SYS 256KB`（自动创建 256KB）→ `MINIOS-BOOT-OK` → `A:\>`（`serial_sd_nocard.log`；另用“真跑 SPI 探卡事务后按无卡处理”的模式复测同样正常进系统，`serial_sd_nodetect.log`）；非 FAT 选 `N`：`B: SD card found but filesystem is not FAT/readable.` / `Format SD card ...? (Y/N) N` / `B: SD not formatted, drive B: unavailable` → `Swap: A:\SWAP.SYS 256KB` → `A:\>`（`serial_sd_nofs_n.log`、`serial_sd_nofs_n3.log`）；非 FAT 选 `Y`：`Formatting SD card (FAT32), please wait...` → `[SD] format FAT32 pdrv=1 -> 0` → `B: SD card 30539MB total, 30539MB free` → `[VMEM] create B:\SWAP.SYS 1024KB` → `A:\>`（`serial_sd_nofs_y.log`）。修复前这两条路径都不通（非 FAT 时误报 `B: no SD card`、且 SD 失败后显示提交卡死），详见「已知限制」里的 SD 条目。
  - 格式化 SD 后重新上传：`tools/serial_upload_tree.py COM4 115200 F:\1231\Mini_OS\tools\devfiles B:\` → `SUMMARY ok=30 fail=0 bytes=62146`（`B:\BIN\CC.PY`、`B:\LIB` 13 个头、`B:\TESTS` 12 个源），`DIR B:\` 见 `BIN/LIB/TESTS/SWAP.SYS`（`serial_clean4.log`）。
  - 内存上限 400KB：新默认 `memsize:400`（`Mem 400KB`、`MEM: ... total 400KB`）；`SETIPINFO memsize=500` → `memsize max 400KB, clamped`，`MEM` 仍 `total 400KB`；`SETIPINFO memsize=300` → `total 300KB`，再 `=400` → `total 400KB`（总内存严格跟随 setupinfo、硬上限 400，见 `serial_pow_dev.log`、`serial_earth_final.log`）。
  - MiniPython 幂运算：REPL `2**10`→1024、`2**3**2`→512、`-2**2`→-4、`2**-1`→0.5、`4**0.5`→2、`10**9`→1000000000、`x=3; x**=2`→9、`y=7; y//=2`→3、`0<5<10`→1、`0<15<10`→0、`1<2<3<4`→1、`3>2>1`→1（`serial_repl_pow.log`）；脚本 `A:\MPYT\t_pow.py`（源码解释）与 `A:\MPYT\t_powb.py`（`pycomp` 字节码）输出完全一致（`1024 512 -4 0.5 2 25 3 1 0 1 9 16 81 1000000000`，`serial_pow_dev.log`）；PC `pyb_sim` 同样结果。
  - `DELTREE`：`MD A:\T2` / `ECHO x > A:\T2\a.txt` / `MD A:\T2\s` / `ECHO y > A:\T2\s\b.txt` → `DELTREE A:\T2` → `Deleted 2 file(s), 2 dir(s): A:\T2`（`serial_regress3.log`）；原先 A: 上 436 文件 1.36MB 的 `MPYLIB\full` 参考树用 `esptool erase_flash` + 重烧固件（FFat 重建）清掉，`A:` 空闲 1184KB → 4860KB/4980KB。
  - 回归（清盘重装后）：`RUN hello.py`（`Hello MiniPython: 1..5`）、`RUN A:\SNAKE.PY test`（`demo score 0 len 3 head 15 9` / `demo food 1 13 moves 11`）、`CC hello.cpp` → `hello.EXE` 310B → 运行 `Hello from MiniC++! / Sum 1..10 = 55`、`EARTH test` → `frame_us 23724 fps 42` + ASCII 地球（`serial_regress3.log`、`serial_earth_final.log`）。
- 中文点阵未做（先 ASCII 5×7；用户确认先不做中文）。
- **WiFi 已接入（STA，惰性）**，代价与副作用见「WiFi」节：链入即吃 ~37KB 开机堆（232→195KB 堆、+25KB 静态 RAM、Flash +619KB），导致多头大编译用例（`STD_STR2`/`STD_LIB2`/`STD_MANY`）在 WiFi 版固件上 OOM；`-DMINIOS_WIFI=0` 可换回完整堆。BT 仍未接入（`BT_ON` 仅保存值）；无 AP 模式 / 无 HTTPS / 无 MQTT / 无自动重连持久化配置（凭据不落盘，重启要重新 `WIFI CONNECT`）。
- **终端页面（`PAGE` / `Opt+数字`）**：shell 空闲时是真切页（每页独立网格快照），**有前台程序在跑**（文本程序 `SNAKE`/`TE`/`REPL`/`PY` 或图形程序 `DOOM`/`MAZE`/`EARTH`/`CCEDIT`/`PYEDIT`，由 shell 的 `FgAppScope` 与 `g_screen.mode()` 判定）时切页是**叠加层**——只显示目标页并冻结推屏，不动任何页的网格，任意非 `Opt+数字` 键关闭叠加层并吞掉该键（程序画面由最新网格/帧推回）；叠加层不含图形帧缓冲快照；切页不影响进程（只切显示）；页面快照按 30×17 整块搬移，改 `screen_resolution` 后可能错位；每页惰性占 3060B 堆（10 页 ≈30KB）；串口用 `ESC`+数字 等效 Opt+数字（注意与 ESC 键本身冲突：真机上按 ESC 后 4ms 内紧跟数字才会被当作切页）。
- SD 卡只支持 FAT（FAT16/FAT32，经 Arduino `SD` 库 `FFat`），不支持 exFAT；无卡检测脚，空卡座靠 MISO 上拉 + CMD0/CMD8 探测；运行中拔卡不会自动降级（访问会 I/O 失败，重启恢复）；格式化询问只在开机/首次访问 `B:` 时出现（20 秒无按键按“否”），另外提供 `FORMAT B:` 命令（Y 确认后整卡 FAT32）；交换文件 `B:\SWAP.SYS` 占用 `SD_SWAP` KB 卡空间（默认 1MB；无 SD 或 `SD_SWAP=0` 时用 `A:\SWAP.SYS` = `FLASH_SWAP` KB，默认 256KB）。
- 开机 SD 卡三个分支（无卡 / 非 FAT 选 N / 非 FAT 选 Y 后格式化）都已实测：无卡与选 N 会正常进 `A:\>`；选 Y 会整卡 `f_mkfs(FAT32)` 后再挂载。真实新卡（64GB、出厂 exFAT）实测：插紧后开机打印 `B: SD card found but filesystem is not FAT/readable.` + `Format SD card (all data will be erased)? (Y/N)`；答 `Y`（在 Cardputer 键盘按的，日志见 `serial_newcard_verify.log`/`serial_sd_newcard_final.log`）→ 格式化 FAT32 → `B: 59630MB total, 59628MB free`，`B:\` 建 `BIN/LIB/TESTS` 上传 30 文件后 `CC hello.cpp` → `hello.EXE` 310B 运行正常；答 `N` 见 `serial_sd_newcard_probe3.log`（`B: SD not formatted, drive B: unavailable` → 回到 `A:\>`）。**卡插着却报 `B: no SD card` 时先查物理接触**：新卡第一次没插到底时探卡 CMD0 一直回 0xFF（`[SD] probe cmd0 try=0 -> 0xFF` 诊断日志 `serial_sd_newcard_probe.log`/`probe2.log`），重新插紧后立刻 `cmd0 -> 0x01`、`cmd8 r8=0x01 r7=00 00 01 AA`。踩过两个软件坑（已修）：① `probeCard()` 里如果每次 `pinMode(MISO, INPUT_PULLUP)` 再探卡，会把已复用的 SPI 引脚重置回普通 GPIO → 第二次探卡读不到响应（恒 0xFF），导致“卡在但非 FAT”被误判成 `B: no SD card` 而从不弹格式化询问（现在总线只 `begin` 一次，用 `s_spi_on` 标志保护）；② SD 失败路径曾调用 `s_spi.end()` 停总线，之后首次 `term_flush()`/显示提交会卡死（开机到 `B: no SD card` 后不再输出）——现在不再停总线，只 `endTransaction()`（CS 抬高即可）。
- `A:` 的 FAT 没有日志：如果在写盘同时硬复位（比如刚开机自动生成 `setupinfo.txt`/示例文件时立刻复位）可能损坏根目录——表现为 `DIR A:\` 只列出 `dev`、`setupinfo.txt` 似乎丢失，但文件仍可按名 `TYPE`/打开、子目录照常列举。恢复：`esptool erase_flash` 后重新上传固件（`A:` 重建并自动生成默认文件，SD 卡 `B:` 不受影响）。
- 虚拟内存是**软池级**扩展（物理软池 400KB + 交换区 `SD_SWAP`/`FLASH_SWAP` KB，默认 1024KB/256KB，溢出部分记入交换区并写入/登记在 `SWAP.SYS` 的记账里）；不是 MMU 页表级的物理换页，交换文件内容不做逐页换入换出（`out/in` 为累计换出/换入统计）。
- MiniPython 源码解释器会把整份脚本 token + AST 放进内存：64KB/2331 行的编译器脚本在 512KB SRAM 设备上会 OOM 崩溃，所以编译器以 **MINIPYB1 预编译字节码**（`tools/pycomp.py` 生成 `B:\BIN\CC.PY`，37,902B / 10,324 指令 / 340 字符串 / 138 全局槽 / 129 函数）在设备的新字节码 VM 中执行；普通 `.PY` 脚本仍走源码解释器（现 token 表 parse 完即释放、PY 任务栈 24KB、`Value` 80 字节；脚本 AST 与 import 的模块 AST 仍常驻堆，heap 不够报 `out of memory (heap)`）。MiniC++ 编译器（`cc_mini.py`）是 MiniPython 子集实现；标准库里 `print/puts/min/max/abs/str_*` 等是头文件里的 MiniC++ 源码（由 SD 编译器展开），`printf/sprintf/数学函数/getchar/readline/sort/reverse/find/arrsum/slen/schar/chr/ssub/sfind/millis/delay/rand/srand/exit/assert` 是编译器+VM 内建——**回退编译器（固件内置）忽略 `#include`，所以只认这些内建，不带头文件源码函数**。
- **设备编译内存**：`CC` 在 MiniPython 字节码 VM 里跑，除编译器自身的表外，被编译程序的头文件函数越多占内存越大（`pyb_sim --heap` 估算，**WiFi 固件 boot 堆 190KB** 时的现状）：`NUM1`（numeric）94KB、`NUM2`（cfloat）90KB、`NUM3`（ctime+cmath）101KB、`NUM4`（cstdlib）110KB、`NUM5`（string）109KB、`STD_LIB3`（numeric+cfloat+iostream）117KB、`STD_LIB5`（string+cstdio）119KB、`STD_LIB4`（cstdlib+ctime+cmath+iostream）125KB、`STD_STR2`（cstring+string+cctype+cstdio）136KB —— **以上在设备上都能编译通过**；`STD_LIB2`（142KB）/`STD_MANY`（141KB，6 头 + ~40 函数）仍报 `ERROR: out of memory (heap) free=129212 largest=45044`，`STD_ALL`（13 头，179KB）报 OOM。已做的优化：函数表合并成一个 `FINT` list、只生成用到的函数体（未用函数 stub）、`bb_add` 拼装缓冲按 24/96 字符分块（省 ~36KB 峰值）。仍不够时请减少头文件、把代码分到多个 `.cpp`、或 `-DMINIOS_WIFI=0` 重编（开机堆 +42KB）。注意 MiniPython **源码模块**的 AST 也吃堆（≈20B/源码字节）：`A:\MPYLIB\struct.py` 初版 5.1KB 在 REPL 里 import 直接 `abort()` 重启，已压到 3.4KB；新模块单文件尽量 ≤3.5KB。
- 固件仍保留原生 MiniC++ 编译器（`src/compiler.cpp` 的 `cc_proc_entry`）作为**无 SD 编译器时的后备**；`CC` 优先运行 `B:\BIN\CC.PY`（其次 `A:\BIN\CC.PY`）。
- MiniPython 为子集（非完整 MicroPython），MiniC++ 为 C++11 子集（无类/模板/异常/指针语义等），见上文章节。
- 图形模式（`gfx_*`）：屏幕 240×135 RGB565，无硬件加速/无 DMA 双缓冲，`pushImage` 整帧刷新约 15.7ms 是帧率上限（≈64fps）；`gfx_sphere` 纹理缓存占 ≈3×包围盒字节（R=56 时 38KB）且脚本/AST 也占堆，实测 `HEAP min-free 7KB`，堆不够会自动退回逐像素直算（慢但能跑）；旋转按纹理列量化（72 列纹理 → 每次平移 5° 经度），要更细腻需更大纹理；`gfx_text` 是 8×8 点阵、单色字，无中文字形。
- 终端是 30×17 字符小屏，长行自动折行；`SETIPINFO`/`CC` 等长输出会折行显示。
- 弹窗是屏幕底部 26px 红色横幅、阻塞 2.8s（期间不处理输入）；报错后 shell 恢复。
- 子进程默认同步等待；`START` 提供后台运行（无管道/无作业控制/无 `&` 语法糖）；`KILL PID` 终止指定进程（含自己）。
- 屏幕翻转（180°）未做设置项；`M5Cardputer.Display.setRotation(0)` 为横屏 240×135。
- 固件基于 Arduino-ESP32（内含 ESP-IDF 5.x）；如要纯 ESP-IDF 工程可把 `src/` 作为 IDF 组件迁移。
- 图形 IDE（`CCEDIT`）：240×135 画 30×14 代码视图（小屏）；无撤销/重做、选区/剪贴板、鼠标；Tab 只插 2 空格；仅 C++ 语法着色；文件上限 8KB；每行超 30 列靠水平滚动；编译期阻塞（10–30 秒，期间不能编辑）；运行中被运行程序独占键盘（`CCEDIT` 任务在等它结束）；退出后屏幕回文本模式（IDE 期间 `SCRDUMP` 的字符网格是上一次文本画面，IDE 用帧缓冲）。
- 3D 迷宫（`gfx_maze_map` / `gfx_maze` + `A:\MAZE.PY`）：只有竖直墙（无上下坡/门/楼梯），墙高固定 1 单位、走廊宽 1 单位（贴近墙时侧墙会铺满竖直视野，属射线投射的正常表现）；纹理可用 `gfx_tex` 换（32×32 内置砖墙，靠 `ty*vstep` 近邻采样，无 mipmap/抗锯齿/透视校正纹理，远处会有摩尔纹）；`gfx_maze_map` 上限 200×200 格；脚本里每张 `int` 列表的 `Value` 占 80B，`append` 增长要一块能放下新容量的连续内存，所以 500+ 元素的列表在启动后只剩 ~170KB 堆时容易 `ERROR: out of memory (heap)`（迷宫现状 441 个元素安全，再大就换字符串/字节码常量）；帧率 45–48 fps 受 `pushImage` 15.1ms 限制。
