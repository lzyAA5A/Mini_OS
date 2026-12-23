# Mini_OS 开发文档

> 面向要继续开发、移植或排查 Mini_OS 的工程师。项目介绍见 [PROJECT_INTRO.md](PROJECT_INTRO.md)，用户手册见 [README.md](README.md)。

## 0. 快速索引

| 主题 | 章节 |
|---|---|
| 构建链与沙箱坑 | §1 |
| 启动流程与任务/进程模型 | §2 |
| 源码模块地图 | §3 |
| 显示与终端（screen/term） | §4 |
| 键盘与串口输入（kbd） | §5 |
| 文件系统与虚拟设备（vfs） | §6 |
| 配置（setupinfo） | §7 |
| 进程与软内存（proc） | §8 |
| Shell 与命令实现（shell） | §9 |
| TE 编辑器（te） | §10 |
| 批处理（interp_bat） | §11 |
| MiniPython（interp_py，含 import/模块库 §12.7） | §12 |
| MiniC++ 编译器与 VM（compiler） | §13 |
| 关键数据格式速查 | §14 |
| 内存/资源预算 | §15 |
| 测试与验收 | §16 |
| 扩展指南 | §17 |
| 排错手册 | §18 |
| 已知限制与坑 | §19 |
| 性能测试（`BENCH`，IPC/缓存/flash 延迟） | §20 |
| 图形 IDE（`CCEDIT`，C++ 语法高亮/彩虹括号/自动缩进） | §21 |
| 图形 IDE（`PYEDIT`，MiniPython IDE）+ `REPL` 终端 | §22 |
| 多任务与 swap（后台进程 `START`、终端锁、堆门禁） | §23 |
| 终端页面（`pages`：10 张屏、`Opt+数字`、`PAGE`） | §24 |
| WiFi（`wifinet`：SCAN/CONNECT/TCP/HTTP、`MINIOS_WIFI` 开关） | §25 |
| 2.5D 渲染与游戏 v2（`spr_tex`/`gfx_billboard`/`gfx_los`/`gfx_walk`、`SPR_MIN_TY`、3 关卡/剧情/存档/远程敌人、`B:\GAMES\DOOM.PY`）+ 扬声器 `SPEAKER` + 字节码方法表/内存/上传校验 | §26 |
| 图形示例应用：旋转地球 `A:\EARTH.PY`、3D 迷宫屏保 `A:\MAZE.PY`（`gfx_sphere` / `gfx_maze`） | §12.8 |

---

## 1. 构建链与烧录

### 1.1 工程配置（`F:\1231\Mini_OS\platformio.ini`）

- env：`[env:minios]`；`platform = espressif32`、`board = m5stack-cardputer`、`framework = arduino`。
- 串口：`monitor_speed = 115200`、`upload_port = COM4`、`upload_speed = 921600`。
- Flash：`board_build.partitions = partitions.csv`、`board_upload.flash_size = 8MB`、`board_upload.maximum_size = 8388608`、`board_build.flash_mode = qio`、`board_build.f_cpu = 240000000L`。
- 编译：`build_unflags = -std=gnu++11`、`build_flags = -std=gnu++17 -O2 -DCORE_DEBUG_LEVEL=0 -DMINIOS_VERSION=\"1.0.0\"`。
- 离线依赖：`platform_packages` 指向 `file://F:/1231/dl/` 下的 4 个 tarball：`toolchain-xtensa-esp-elf.tar.gz`、`framework-arduinoespressif32.tar.gz`、`framework-arduinoespressif32-esp32s3-libs.tar.gz`、`tool-esptool.tar.gz`。
- 库：`lib_extra_dirs = F:/1231/cardputer/lib`（复用该工程 vendored 的 M5Unified / M5GFX / M5Cardputer，避免联网与拷贝 169MB）。
- 脚本：`extra_scripts = post:pre_esptool.py`。

### 1.2 分区表（`F:\1231\Mini_OS\partitions.csv`）

| 名称 | type/subtype | offset | size | 用途 |
|---|---|---|---|---|
| nvs | data/nvs | 0x9000 | 0x5000 | 系统 NVS（未直接使用） |
| otadata | data/ota | 0xE000 | 0x2000 | 启动选择（当前单 app） |
| app0 | app/ota_0 | 0x10000 | 0x300000 | 固件本体（3MB） |
| ffat | data/fat | 0x310000 | 0x4F0000 | `A:` FAT 文件系统（约 4.9MB 可用） |

`app0` 结束 0x310000 与 `ffat` 起始衔接，`ffat` 结束于 0x800000。

### 1.3 本机环境与踩坑（重要）

1. **PlatformIO 版本**：PATH 上的 `pio` 是旧版 4.2.1，与已安装的 `espressif32 9.0.0` 不兼容（报 `Unknown development platform` / `Obsolete PIO Core`）。必须用 **PlatformIO Core 6.2.0**：
   - `F:\1231\.pio-venv\Scripts\platformio.exe`
   - 或 `F:\1231\_tmp\pioenv\Scripts\platformio.exe`
2. **核心目录只读**：`C:\Users\asus\.platformio` 在沙箱中不可写（写 `platforms.lock` 报 `PermissionError`）。解决：
   - 创建 junction：`F:\1231\.piohome\packages` → `C:\Users\asus\.platformio\packages`；`F:\1231\.piohome\platforms` → `C:\Users\asus\.platformio\platforms`；
   - 设置 `PLATFORMIO_CORE_DIR=F:\1231\.piohome`。
3. **PyInstaller 版 esptool 解压失败**：`tool-esptool` 包里的 `esptool.exe` 是 PyInstaller onefile，运行时报
   `[PYI-xxxxx:ERROR] Failed to extract VCRUNTIME140.dll: failed to open target file! fopen: Permission denied`。
   原因：`%TEMP%` 下 `_MEIxxxxx` 目录 ACL 没有继承权限，子文件无法创建；把 `TEMP`/`TMP` 设为 `F:\1231\.tmpbuild` 也不能解决写入权限。解决：
   - 使用 pioenv 中 pip 版 esptool 的启动器：`F:\1231\_tmp\pioenv\Scripts\esptool.exe`（esptool 5.6.0，内部调用 `F:\1231\_tmp\pioenv\Scripts\python.exe` 的 esptool 包）；
   - 复制到 `F:\1231\bin\esptool.exe`；
   - 在 `F:\1231\Mini_OS\pre_esptool.py` 里覆盖 PlatformIO 的 `OBJCOPY`（负责 elf2image）与 `UPLOADER`：
     ```python
     Import("env")
     ESPTOOL = r"F:\1231\bin\esptool.exe"
     env.Replace(OBJCOPY=ESPTOOL)
     env.Replace(UPLOADER=ESPTOOL)
     ```
   - **必须用 `post:` 触发**（`extra_scripts = post:pre_esptool.py`）；用 `pre:` 时覆盖发生在平台初始化之前，不生效。
   - 另：`pip install esptool==4.8.1 --target F:\1231\.pylib` 在本机 tuna 镜像 403 失败，因此改用 pioenv 已有 5.6.0；5.6.0 的 `elf2image`/`write-flash` 与 PlatformIO 生成的参数兼容。
4. **TEMP/TMP**：仍建议设为 `F:\1231\.tmpbuild`，避免其它工具写 C 盘临时目录。

### 1.4 构建与烧录命令

`F:\1231\Mini_OS\build.ps1`（封装上面环境变量与 pio 路径；参数为空构建，`upload` 烧录，`erase` 等交给 pio target）：

```powershell
$env:PLATFORMIO_CORE_DIR='F:\1231\.piohome'
$env:TEMP='F:\1231\.tmpbuild'; $env:TMP='F:\1231\.tmpbuild'
F:\1231\.pio-venv\Scripts\platformio.exe run -d F:\1231\Mini_OS
F:\1231\.pio-venv\Scripts\platformio.exe run -d F:\1231\Mini_OS -t upload
```

最近一次构建记录（`upload.log`，加入 import/模块库/gc/getkey/scr_*/gfx_*/球面缓存（含最大连续块检查）与 PY 栈 24KB 后的最终固件）：`RAM 35.2%（115,472 / 327,680 字节）`、`Flash 25.3%（795,519 / 3,145,728 字节）`；烧录镜像 831,184 字节（`Wrote ... at 0x00010000`）。

清空重装（让 FFat 在下次启动自动格式化并重建默认文件）：

```powershell
F:\1231\bin\esptool.exe --port COM4 --chip esp32s3 erase_flash
# 再执行 pio run -t upload
```

烧录成功后通过串口（COM4，115200）可见启动横幅与 `MINIOS-BOOT-OK`。上传日志在 `upload.log`，擦除日志在 `erase.log`。

> 移植到普通开发机：把 `platformio.ini` 的 `platform_packages` 与 `pre_esptool.py` 的路径改为本机，或删掉 `platform_packages` 让 PlatformIO 联网安装；确保有 `espressif32` 平台与 Arduino-ESP32 包。`lib_extra_dirs` 指向 M5 库所在目录，或把 M5Cardputer/M5Unified/M5GFX 拷入工程 `lib/`。

---

## 2. 启动流程与任务/进程模型

### 2.1 `main.cpp` 启动顺序

```
setup():
  Serial.begin(115200); Serial.setTxTimeoutMs(0);
  M5Cardputer.begin(cfg, true)      // 外设提前初始化：显示/键盘/电源/RTC/喇叭等；WiFi 射频惰性（不发）
  vfs_begin()                        // FFat.begin(false)，失败则 FFat.begin(true) 格式化
  setupinfo_begin()                  // 读 A:\setupinfo.txt → 损坏/缺失回退 .bak 或生成默认并写两份
  setupinfo_apply_mem()              // pm_begin(g_setup.memsize)
  setupinfo_apply_screen()           // g_screen.begin(resW,resH,mode)
  term_begin()
  pages_begin()                      // 终端 10 张页面（§24）；必须在 kbd_begin() 之前
  kbd_begin()                        // 创建事件队列(512) + 键盘扫描任务
  shell_begin()                      // proc_init_self()：当前 loopTask 登记为 pid1 SHELL.EXE (96KB)
  shell_ensure_samples()             // 缺失时生成 readme.txt/hello.* + DOCS\\MANUAL.TXT、DOCS\\DEV.TXT
  清屏 + 打印横幅（Display/Machine/MACW/Type HELP…）
  sdcard_begin()                     // B: SD 卡：探测→挂载；非 FAT 时提示格式化（20s 超时按否）
  vmem_begin()                       // 交换文件 B:\SWAP.SYS(1024KB) / 无 SD 时 A:\SWAP.SYS(256KB)
  #if MINIOS_WIFI: wifi_autostart()  // 仅 setupinfo WIFI_ON=1 时开射频（默认 0）
  Serial "[HEAP] boot free=…KB" + "MINIOS-BOOT-OK"
  shell_run()                        // 阻塞：提示符/读行/执行循环
loop(): delay(1000)
```

`shell` 运行在 Arduino 的 `loopTask` 上（主任务），不另建任务；`loop()` 只是空转。

### 2.2 任务列表

| 任务 | 创建处 | 优先级 | 核心 | 栈 | 说明 |
|---|---|---|---|---|---|
| loopTask（shell） | Arduino 框架 | 1 | 1 | 8192（默认） | 前台命令行；登记为 pid1 进程 |
| kbd | `kbd.cpp::kbd_begin()` | 3 | 0 | 4096 | 每 10ms 轮询 `M5Cardputer.update()` + 串口输入，投递 KeyEvent 到队列 |
| 进程任务 | `proc.cpp::proc_spawn()` | 2 | 0 | 见调用方 | TE 8192；PY 24576；BAT 8192；VM/EXE 12288；CC 16384 |
| WiFi 任务（仅 `WIFI ON`/`WIFI SCAN`/连接时） | esp_wifi/lwIP 内部创建 | 高（库内定） | 由库决定 | 库内定 | 射频一旦 `WiFi.mode(WIFI_STA)` 就有：wifi 驱动任务、lwIP tcpip 任务、事件任务等；占真实堆 ~58KB（§25） |

- 进程任务由 `xTaskCreatePinnedToCore(procTrampoline, name, stack, slot, 2, &slot->task, 0)` 创建；入口结束/被 OOM 终止后 `vTaskDelete(NULL)`，完成信号量 `done` 通知 `proc_wait` 回收（后台进程由 `proc_reap_background()` 回收，见 §23）。
- 显示访问用递归互斥量 `s_disp_mutex`（`screen_lock()/screen_unlock()`）：键盘任务包住 `M5Cardputer.update()`，`Screen::flush/popup` 包住 `pushImage`，避免 SPI 并发。
- 终端输出用递归互斥量 `s_term_mtx`（`term_lock()/term_unlock()`，§4.2、§23.1）：`term_putc/puts/printf/flush/clear/setColor/goto/scroll` 内部加锁，多任务并发打印按行原子。
- 多任务由 FreeRTOS 抢占/时间片实现；shell 默认同步等待前台进程（`proc_wait`），`START` 提供后台执行（§23），`proc_spawn` 有真实堆门禁（§8.3）。

### 2.3 进程槽与 PID

- `PROC_MAX=8`（`config.h`）；`proc_init_self()` 占 slot 0（pid1）；`proc_spawn` 线性找空槽并 `s_next_pid++`。
- `Proc` 结构（`proc.h`）：`pid, name[28], path[80], mem_limit_kb, builtin, used, alive, kill_req, oom, exit_code, charged_bytes, swap_bytes, alloc_head, task, done, entry, arg, oom_msg[96], background, arg_free`。
- `proc_wait(p)`：`xSemaphoreTake(done)` → `vTaskDelay(20ms)` → 保存 `exit_code/oom/oom_msg` → `proc_release_memory` 释放全部 `pm_alloc` 块并归还计费 → 删除 done 信号量 → 清空槽位 → 若 OOM 则 `g_screen.popup(msg, 2800)` → 返回 exit code。
- `proc_kill(pid)`：设 `kill_req`，轮询最多 30×10ms 等进程自退；仍未退则 `vTaskDelete(p->task)` 并 `xSemaphoreGive(done)`；**只有 `p == proc_current()`（当前任务杀自己）才走 `proc_exit_current`**（见 §23.4 的坑）。
- 进程入口签名：`typedef int (*ProcEntry)(Proc* p, void* arg);`。脚本/编译器类进程通过 `ScriptArg*` 传入 `{std::string path; std::string args;}`；前台调用方（shell）在 `proc_wait` 返回前保持栈上对象有效，**后台由 `runFile(...,background)` 用 `new ScriptArg` + `Proc.arg_free` 在回收时释放**（§23.1）。

---

## 3. 源码模块地图

| 文件 | 行数量级 | 责任 |
|---|---|---|
| `src/config.h` | 小 | 版本、屏幕/字模几何、内存常量、进程上限、颜色 |
| `src/main.cpp` | 小 | 启动流程 + 进入 shell |
| `src/screen.h/.cpp` | 中 | 文本网格/帧缓冲/拉伸渲染/图形绘制/弹窗/显示锁 |
| `src/term.h/.cpp` | 小 | 终端字符输出（文本/图形双模式）、滚动、颜色、串口镜像、输出捕获 sink |
| `src/pages.h/.cpp` | 小 | 终端 10 张页面：整屏文本网格快照 + 光标，惰性堆缓冲，`pages_switch/pages_current/pages_begin` |
| `src/wifinet.h/.cpp` | 中 | WiFi STA：`wifi_ensure/shutdown/scan_blocking/connect/disconnect/tcp_test/http_get`，`MINIOS_WIFI` 开关（=0 走桩） |
| `src/kbd.h/.cpp` | 小 | 物理键盘 + 串口输入 → KeyEvent 队列 |
| `src/vfs.h/.cpp` | 大 | 双盘符（A:/B:）路径解析、FFat/SD 文件操作、虚拟设备、盘符容量信息 |
| `src/sdcard.h/.cpp` | 中 | SD 卡（B:）SPI 探测/挂载/格式化询问/容量 |
| `src/setupinfo.h/.cpp` | 中 | setupinfo 读写/默认/备份/校验/应用 |
| `src/proc.h/.cpp` | 中 | 进程表、软内存计费、OOM 终止、声明解析、PS 文本 |
| `src/shell.h/.cpp` | 大 | 命令行解析、重定向、内置命令、进程启动、样例文件 |
| `src/te.h/.cpp` | 大 | TE.EXE 编辑器进程 |
| `src/ccedit.h/.cpp` | 大 | CCEDIT.EXE 图形 C++ IDE（帧缓冲语法高亮/彩虹括号/自动缩进/补全，Ctrl+B/R 调 `shell_exec_line` 编译运行 + term sink 捕获输出） |
| `src/pyedit.h/.cpp` | 大 | PYEDIT.EXE 图形 MiniPython IDE（Python 词法高亮/内建函数色/彩虹括号/4 空格自动缩进 + `else/elif` 智能回退，Ctrl+R 运行、**Ctrl+T 进 REPL 终端**，同 ccedit 的屏幕模型与输出面板） |
| `src/interp_py.cpp` 的 `repl_proc_entry` | 中（在 §12） | 交互式 MiniPython 终端（`REPL` 命令 / PYEDIT Ctrl+T）：`>>>` 行编辑+历史+续行，复用 `Interp` 跨行持久 |
| `src/interp_bat.h/.cpp` | 中 | .BAT 解释器进程 |
| `src/interp_py.h/.cpp` | 很大 | MiniPython 词法/语法/求值 |
| `src/compiler.h/.cpp` | 很大 | MiniC++ 词法/语法/代码生成/序列化/VM |
| `src/script.h` | 小 | `ScriptArg` |
| `src/bench.h/.cpp` | 中 | 性能测试（`BENCH`）：`ccount` 计时、IRAM 内核、CPU/ALU/MEM/FP/CACHE/FLASH 各节 |
| `src/bench_table.h` | 生成（205KB） | 基准 const 表：`kBenchChase4k[1024]`（4KB 随机指针追逐）、`kBenchSeq[16384]`（64KB 顺序/跨步扫描，64KB 对齐）——在 flash 上、经 D$ 访问，用于测缓存/闪存延迟 |
| `tools/gen_bench_table.py` | 小 | 生成 `src/bench_table.h`（`random.Random(1234567)`） |
| `tools/dump_bench.bat` | 小 | `bench.cpp.o` 反汇编 → `_bench.dis` / `_bench.fn`（核对基准内核指令数） |
| `src/font5x7.h` | 生成 | 95 个 ASCII 字模（5 列×7 位，列低位在上） |
| `tools/gen_font.py` | 小 | 从 `F:\1231\cardputer\lib\M5GFX\src\lgfx\Fonts\glcdfont.h` 提取 ASCII 32..126 |
| `tools/serial_run.py` | 小 | 串口自动化剧本执行器 |
| `tools/serial_boot.py` | 小 | 硬复位并抓开机日志（带 `(Y/N)` 自动答 `n`，不会格式化卡） |
| `tools/plan_*.txt` | 小 | 验收剧本（core/scripts/cc/t2/final/fresh/docs/dir/dev/sd_dir/sd_rw） |

---

## 4. 显示与终端（screen / term）

### 4.1 数据模型

```cpp
enum DisplayMode : uint8_t { DM_TEXT = 0, DM_GRAPH = 1 };
struct TextCell { uint16_t ch; uint16_t fg; uint16_t bg; };   // RGB565
class Screen {
  uint16_t _w, _h;         // 逻辑分辨率（≤ PANEL_W=240, PANEL_H=135）
  uint8_t _mode;
  int _cols, _rows;
  TextCell _cells[MAX_CELLS];        // MAX_COLS=30 * MAX_ROWS=17 = 510 个
  uint16_t _fb[PANEL_W * PANEL_H];   // 240*135*2 = 64,800 字节
};
```

- `setResolution(w,h)`：钳制到 `[8,240]×[8,135]`；`cols = (w + FONT_W/2) / FONT_W`（四舍五入），`rows = (h + FONT_H/2) / FONT_H`，再钳制到 `MAX_COLS/MAX_ROWS`。240×135 → 30×17。
- `putCell(col,row,ch,fg,bg)`：文本模式写 `_cells`；图形模式直接 `drawGlyphRect` 画进 `_fb`。
- `renderText()`：清 `_fb` 为 0，再把每个非空 cell 按**拉伸映射**画进 `_fb`：单元像素矩形 `x0=c*_w/_cols, x1=(c+1)*_w/_cols`，`y0=r*_h/_rows, y1=(r+1)*_h/_rows`（所以 135 行被 17 行铺满，不整除部分轻微拉伸/压缩）。字模逻辑画布 6×8（5 列字模 + 1 列空白，8 行）。
- `drawGlyphRect(x0,y0,x1,y1,ch,fg,bg)`：像素级缩放填充；非可打印字符显示为 `?`。
- 图形模式单元：`gfxCellW = _w/_cols`（240/30=8），`gfxCellH = _h/_rows`（135/17=7，向下取整）。因此图形模式字符行高 7，17×7=119，底部 16px 不被终端字符区使用（可利用为状态/留白；需要整屏像素时直接写 `fb`）。
- `setMode(m)`：`TEXT→GRAPH` 先 `renderText()`（画面无缝切走）；`GRAPH→TEXT` 仅切模式，文本模式下次 `commit()` 会从 `_cells` 重绘（旧文本网格可能过时，调用方按需清理）。
- `commit()`：文本模式先 `renderText()`，再 `flush()`；`flush()`：`M5Cardputer.Display.pushImage(0,0,_w,_h,(const uint16_t*)_fb)`（带递归锁）。
- `scrollUpCells(n)` / `scrollUpPixels(dy)`：文本滚动网格 / 图形滚动像素行。
- `popup(msg, ms)`：底部 26px 红色横幅（`rgb565(180,0,0)`），保存/恢复被覆盖的 `_fb` 底部带区（`static uint16_t save[PANEL_W*32]`），文字按列宽折行、最多 2 行，`flush` → `delay(ms)` → 恢复像素 → `flush`；同时 `Serial.print("[POPUP] msg")`。注意：弹窗期间**阻塞当前任务、不处理输入**（shell 等待进程回收时弹出）。
- 颜色：`rgb565(r,g,b)` 内联；常用色在 `config.h`（`COL_WHITE=0xFFFF`、`COL_CYAN=0x07FF`、`COL_RED=0xF800`、`COL_YELLOW=0xFFE0` 等）。

### 4.2 终端（term）

全局状态：`s_col/s_row/s_fg/s_bg`。`term_putc` 处理 `\r`、`\n`、`\b`（退格覆盖空格）、`\t`（到下一个 4 的倍数），其余字符写入 `putCell(col,row,ch,fg,bg)`；写满一行自动换行；越过最后一行 `term_scroll(1)`（文本 `scrollUpCells`，图形 `scrollUpPixels(gfxCellH)`）；**每个字符同时 `Serial.write(c)` 镜像到串口**。`term_puts/printf` 末尾 `term_flush()`。`term_clear()` 清 cells + fb（图形）+ `commit` + 光标归零。日志/串口调试依赖此镜像。

**多任务锁**（`term_lock()/term_unlock()`，递归互斥量 `s_term_mtx`，`term_begin()` 创建）：`term_putc/term_puts/term_printf/term_flush/term_clear/term_setColor/term_goto/term_scroll` 内部自动加锁；`term_putc` 的实现在 `term_putc_locked()`，`term_puts` 整串持锁（所以一行输出不会被别的任务插进字符）。`interp_py` 的 `print` 把一行拼好后调一次 `term_puts`，与 shell/其它任务的输出按行交替而不互相破坏。递归锁允许 `term_puts → term_putc_locked → term_flush` 这类嵌套调用；只有 `term_begin()` 之后才能用（开机顺序在 kbd/进程任务创建之前，见 §2.1）。

**输出捕获钩子**（`term_set_sink(TermSinkFn fn, void *ctx)`，`term.h`）：装了 sink 后 `term_putc` 仍先 `Serial.write(c)` 镜像串口，然后**把字符交给 sink 并 return**（不画屏、不更新 s_col/s_row）；`CCEDIT` 用它在 IDE 里显示编译器/被运行程序的输出（§21.4）。注意 sink 里不要再 `Serial.write`（否则串口字符翻倍，这是 `serial_ide_build.log` 的 bug）。

---

## 5. 键盘与串口输入（kbd）

- 队列：`xQueueCreate(512, sizeof(KeyEvent))`；原因：串口一次发送长命令时 64 长度的队列会溢出丢字符（实测长 C++ 命令错位），必须 ≥512。`KeyEvent { uint8_t code; char ch; uint8_t mods; }`。
- `KeyCode`：`KC_CHAR, KC_ENTER, KC_BS, KC_DEL, KC_TAB, KC_ESC, KC_UP, KC_DOWN, KC_LEFT, KC_RIGHT, KC_F1..KC_F12`；`KeyMod`：`KM_CTRL=1, KM_FN=2, KM_SHIFT=4, KM_OPT=8, KM_ALT=16`。
- 键盘扫描任务（每 10ms）：
  - 在显示锁内调用 `M5Cardputer.update()`，检查 `M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()`，复制 `Keyboard_Class::KeysState ks`（**注意类型名必须是 `Keyboard_Class::KeysState`，不能用 `M5Cardputer.Keyboard.KeysState`**）。
  - 修饰位来自 `ks.ctrl/fn/shift/opt/alt`；特殊键按标志压队：enter、backspace、del、tab、esc、up/down/left/right、f1..f12；然后把 `ks.word` 中每个 `0x20..0x7E` 字符按当前修饰压入 `KC_CHAR`（Ctrl+字母时 M5 库给的是大写字符，使用方自行小写化判断）。
  - **`Opt+1..9` / `Opt+0` 在压队前被拦下**（`(mods & KM_OPT) && c >= '0' && c <= '9'` → `pages_switch(c=='0' ? TERM_PAGES : c-'0')`，字符不入队）：这样前台程序/IDE 正在跑时也能切页（§24）。
  - 锁定期间只做键扫描，避免与渲染并发访问显示；`ks.word` 类型含有 `std::vector`，拷贝后出锁再投递。
- 串口输入（同一队列）：
  - `\r` 或 `\n` → `KC_ENTER`（`\r` 后紧跟的 `\n` 被 `lastCr` 去重）；
  - `0x08` / `0x7F` → `KC_BS`；`\t` → `KC_TAB`；
  - `0x1B`：短暂等待后：`1..9`/`0` → `pages_switch()`（与 `Opt+数字` 等效，自动化测试用）；`[` 再读一个方向字节 `A/B/C/D` → `KC_UP/DOWN/RIGHT/LEFT`；其它 → `KC_ESC`；
  - `0x03` → Ctrl+C（`KC_CHAR 'c' | KM_CTRL`）；`0x13` → Ctrl+S；`0x11` → Ctrl+Q；
  - 其余 `0x01..0x1A` → `KC_CHAR ` + `a + (c-1)` + `KM_CTRL`（通用 Ctrl+字母：`0x02`=Ctrl+B、`0x12`=Ctrl+R、`0x01`=Ctrl+A、`0x05`=Ctrl+E ...；CCEDIT 的编译/运行键靠它才能从串口触发）；
  - 其它 ≥0x20 → `KC_CHAR`（无修饰）。
  - 串口输入是调试/自动化测试入口，不改变物理键盘行为。
- 消费：`kbd_get(&ev, timeout_ms)`（0 为非阻塞）；shell/TE/PY-BAT 的 input() 各自循环轮询。

---

## 6. 文件系统与虚拟设备（vfs）

### 6.1 路径规则

- `vfs_resolve(path)`：去首尾空白；`\`→`/`；拒绝控制字符；识别盘符（支持 `A:`/`B:`，大小写不敏感；其它盘符 → 空串 + `invalid drive: X:`）；访问未挂载的 `B:` 时先调 `sdcard_ensure_mounted()`（会探测卡并在非 FAT 时交互询问格式化；失败 → `drive B: not ready`）；去掉盘符后必须以 `/` 开头或补 `/`；以 `/` 开头为绝对，否则基于当前盘 `s_cwdParts`；逐段处理：跳过空与 `.`，`..` 弹栈（不越根）；段长 >60 或含 `:*?<>|"` 返回空串（非法）。输出规范显示路径 `A:\a\b` / `B:\a\b`，根为 `A:\` / `B:\`。
- 当前盘与当前目录：`s_cwd`（如 `B:\M_TEST`）、`s_cwdParts`；`vfs_chdir` 要求目标存在且为目录，带盘符的路径会切换当前盘（`CD B:\DOS` → 当前盘 B、目录 `B:\DOS`）；`shell` 的 `A:`/`B:` 命令直接 `vfs_chdir("X:\\")`。
- **cwd 大小写规范化**：`vfs_chdir` 用 `fatCanonicalParts(drive, splitDisp(disp), parts)` 逐级重读目录项、按 `ieq()` 匹配后取**磁盘上的真实大小写**再拼 `s_cwd`（`cd docs` → 提示符 `A:\DOCS>`；`CD b:\games` → `B:\GAMES>`）；`A:\dev` 虚拟目录固定显示小写 `dev`；某一级在目录列表里查不到就保留用户输入的大小写。因此提示符永远是磁盘上的规范名字，而查找本身仍大小写不敏感。
- `vfs_cwd()` 返回 `A:\...` 或 `B:\...`；`vfs_cwd_set` 同步重算盘符与部件。
- `vfs_last_error()` 返回最近一次 `vfs_resolve` 失败原因（`invalid drive: C:`、`drive B: not ready`、`path too long`、`invalid path`）；成功解析会清空；shell 用 `pathErr()` 在报错时优先显示它。
- 文件系统对象 `fsFor(drive)`：`A` → `&FFat`，`B` 且已挂载 → `&SD`（`F_Fat` 与 `SDFS` 均派生自 `fs::FS`，`open/exists/remove/rename/mkdir` 通用）。
- FS 实际路径解析 `fatResolve(disp, createLast, out)`（对 A/B 通用）：
  - 从根 `""` 开始，每段先 `fs->open(cand)` 试探；不存在则扫描父目录找大小写不敏感匹配；最后一层且 `createLast=true` 时允许保留给定名字（用于新建）。
  - **关键坑（重要经验）**：`FFat.begin()` 挂载到 `/ffat`、`SD.begin(..., "/sd", ...)` 挂载到 `/sd`，Arduino FS 的 `VFSImpl` 会在每个路径前自动加 mountpoint，因此传给 `FFat.open()`/`SD.open()` 的路径必须是 **FS 相对路径**（如 `/setupinfo.txt`），不能写 `/ffat/...` 或 `/sd/...`——否则实际访问 `/ffat/ffat/...`、`/sd/sd/...`，会表现成“挂载成功但 DIR 找不到、打不开”。最初 `vfs.cpp` 用了 `/ffat` 前缀导致整套文件不可用，已改为根 `""`。
  - 目录列举取 `basename(e.name())`（Arduino File.name() 可能带路径），按小写排序。
- `vfs_rename` 只允许同一盘内重命名，跨盘返回失败并设 `cannot rename across drives`。

### 6.2 VFS API（`src/vfs.h`）

```cpp
bool vfs_begin();
std::string vfs_resolve(const char *path);            // 支持 A:/B:；失败返回空串
const char *vfs_last_error();                         // 上次解析失败原因（空串=无）
const char *vfs_cwd();
void vfs_cwd_set(const std::string &disp);
bool vfs_chdir(const char *path);
bool vfs_drive_ready(char drive);                     // A 恒 true；B 看是否已挂载
bool vfs_drive_present(char drive);                   // B 看探测结果（哪怕未挂载）
bool vfs_drive_info(char drive, uint64_t *total, uint64_t *used);  // A: FFat；B: SD
bool vfs_exists(const char *path);
bool vfs_is_dir(const char *path);
bool vfs_stat(const char *path, size_t *size, bool *isDir);
bool vfs_remove(const char *path);
bool vfs_mkdir(const char *path);
bool vfs_rename(const char *oldp, const char *newp);
std::string vfs_read_all(const char *path, bool *ok = nullptr);  // 上限 96KB
bool vfs_write_all(const char *path, const void *data, size_t len);
bool vfs_append(const char *path, const void *data, size_t len);
size_t vfs_size(const char *path);
MFile *vfs_open(const char *path, const char *mode);  // "r","w","a"（接受含 '+' 的串）
int vfs_read(MFile *f, void *buf, size_t n);
int vfs_write(MFile *f, const void *buf, size_t n);
void vfs_close(MFile *f);
typedef void (*VfsListCb)(const char *name, size_t size, bool isDir, void *ctx);
bool vfs_list(const char *path, VfsListCb cb, void *ctx);
```

- `vfs_drive_info`：A → `FFat.totalBytes()/usedBytes()`；B → `sdcard_total_bytes()/used_bytes()`（未挂载返回 false）。`DRIVES` 与 `DIR` 页脚都通过它取容量；`DIR` 对 A 显示 KB、对 B 显示 MB。
- 虚拟设备只在 `A:` 生效：`parseDev` 先判 `driveOf(disp)=='A'`；`vfs_list` 仅在 A: 根追加 `dev` 项并遮蔽同名 FAT 目录。

- `vfs_read_all`：FAT 目录/不存在返回空；设备 `mem` 返回 `pm_mem_text()`；文本/二进制均按字节读，最多 96KB（`fb` 64,800B、`screen` 3060B 在限内）。
- `vfs_open` 模式：`rd = 含 r 或 +`，`wr = 含 w/a/+`；只读打开 FAT 为 `"r"`，可写为 `"w"`/`"a"`（含 a 用追加）；虚拟设备按可读写性返回对应 `MFile::Kind`。

### 6.3 虚拟设备文件（`A:\dev\*`，case-insensitive）

| 设备 | `MFile::Kind` | 读 | 写 | 大小 (`devSize`) |
|---|---|---|---|---|
| `A:\dev\console` | CONSOLE | `kbd_get(5000ms)` 逐字符，`KC_CHAR→ch`，`ENTER→'\n'`，`BS→0x08`，`ESC→0x1B`，`TAB→'\t'`；超时返回 0 | 逐字符 `term_putc`（`\n` 先补 `\r`）后 `term_flush` | 0 |
| `A:\dev\screen` | SCREEN | 原始 `TextCell` 数组字节（`cols*rows*6`） | 按 `TextCell` 内存布局写入后刷新：文本模式 `commit()`；图形模式对全部 cells 调 `putCell` 后 `flush` | `cols*rows*sizeof(TextCell)` |
| `A:\dev\fb` | FB | 原始帧缓冲字节（`w*h*2`，小端 RGB565） | 写后 `g_screen.flush()` | `fbBytes()` |
| `A:\dev\mem` | MEMTXT | 打开时快照的 `pm_mem_text()` 文本 | 拒绝（返回 nullptr） | `pm_mem_text().size()` |

- `A:\dev` 目录本身通过 `parseDev` 标记为目录；`DIR A:\dev` 显示 4 个设备（文件名 + 真实大小 via `vfs_list` 中 `devSize()`）；`vfs_remove/mkdir/rename` 对设备路径返回失败；`vfs_read_all(A:\dev\console)` 返回空（避免阻塞）。
- **根目录列举**：`vfs_list` 在列出 FAT 根时追加一个虚拟目录项 `dev`（`isDir=true`），并跳过同名 FAT 目录（虚拟 `dev` 遮蔽它），因此 `A:\` 的 `DIR` 会显示 `dev <DIR> DIR` 与 `DOCS <DIR> DIR` 等所有文件/文件夹；`CD dev` 后 `DIR` 显示 4 个设备（`console 0 / fb 64800 / mem 53 / screen 3060`）。
- 设备文件是“一切皆文件”的落点：`ECHO hi > A:\dev\console` 走 `vfs_write_all`→CONSOLE 写；`TYPE A:\dev\mem` 走读。

### 6.4 SD 卡（`B:`，`sdcard` 模块）

- `src/sdcard.h/.cpp`：Cardputer microSD 走 SPI，引脚 `PIN_SD_SCK=40, PIN_SD_MISO=39, PIN_SD_MOSI=14, PIN_SD_CS=12`，`SD_FREQ=25000000`，挂载点 `/sd`（`SD_MOUNT`），`SD_MAX_FILES=5`，格式化询问超时 `SD_PROMPT_TIMEOUT_MS=20000`。使用独立 `static SPIClass s_spi`（默认 HSPI=SPI3），不占用全局 `SPI`，与 M5GFX 显示总线不冲突。
- **无卡检测**（Cardputer 没有卡检测脚）：空座时 MISO 悬空，`probeCard()` 先 `pinMode(PIN_SD_MISO, INPUT_PULLUP)`，`s_spi.begin(40, 39, 14, 12)`，400kHz 下先发 20 字节 `0xFF`（≥74 时钟，热插/新卡上电要求），再发 CMD0（`0x40 00 00 00 00 0x95`）读 R1 期望 `0x01`——**失败最多重试 20 次、每次间隔 50ms（约 1 秒）**；CMD0 成功后发 CMD8（`0x48 00 00 01 0xAA 0x87`）读 R1+R7（各最多 16 字节响应窗口），v2 卡校验 `r7[2]==0x01 && r7[3]==0xAA`（CMD8 回 0x05 的 v1 卡也算在线）。此流程参考本机 CardPuter86 上游 `cardputer_storage.cpp::sd_card_responds()`。**真实 64GB exFAT 新卡实测**（换卡后）：插紧 → `cmd0 try=0 -> 0x01`、`cmd8 r8=0x01 r7=00 00 01 AA present=1` → 挂载失败（exFAT 非 FAT）→ 弹格式化询问；未插到底时 `cmd0` 20 次全 `0xFF` → `B: no SD card`（软件没问题，先查卡片是否推到底）。诊断打印在 `-DMINIOS_SD_TEST` 编译开关下（`[SD] probe cmd0 try=..`、`[SD] probe cmd8 r8=.. r7=..`），正式固件已移除。**关键修复（两条）**：
  1. `pinMode(PIN_SD_MISO, INPUT_PULLUP)` 会重置引脚复用；只能在 `s_spi` 首次 `begin()` 之前调用（用 `static bool s_spi_on` 把 `pinMode`+`s_spi.begin` 包在 `if (!s_spi_on)` 里）。否则第二次探卡（`SD.begin` 失败后确认卡是否还在）时 MISO 已被切回普通 GPIO，读到的恒为 0xFF → `probeCard()` 返回 false → 明明卡在却打印 `B: no SD card`、**永远不出格式化询问**（实测 `probe1=1`、`probe2=0`）。
  2. **不要调用 `s_spi.end()`**：探卡结束只 `endTransaction()`（CS 抬高即可）。SD 失败路径曾经 `s_spi.end()`，之后首次显示提交（`term_printf` 内部的 `term_flush → g_screen.commit → pushImage`）会卡死——开机打印完 `B: no SD card` 后整个系统不再输出（实测挂 25s 无响应）；去掉后无卡/失败路径正常启动。
- **挂载流程** `sdcard_ensure_mounted()`：
  1. 若 `!s_present` 先 `probeCard()`；无卡直接失败（不进入 `SD.begin`）。
  2. `mountNoFormat()` = `SD.begin(PIN_SD_CS, s_spi, SD_FREQ, "/sd", 5, false)` 成功 → 已挂载。
  3. 失败（卡在但非 FAT / 未格式化）→ 再 `probeCard()` 确认卡还在（若已被拔走则 `s_present=false`、返回失败，避免对空卡座误报格式化提示）→ `promptFormat()`：屏幕+串口输出 `B: SD card found but filesystem is not FAT/readable.` 与 `Format SD card (all data will be erased)? (Y/N) `；`kbd_get(100ms)` 轮询 20 秒：`Y` → 打印 `Formatting SD card (FAT32), please wait...` 并调用 `mkfsFat32ThenMount()`；`N`/`ESC`/`Enter` → 不格式化；无按键超时按“否”；回答后会吞掉串口残留的回车（`y\r` 不会变成一条空命令）。失败打印 `B: SD format/mount failed (card error?)`；拒绝/超时打印 `B: SD not formatted, drive B: unavailable`。**无论选 Y 还是 N，返回后启动流程都继续走到 `A:\>`**（`sdcard_begin()` 结束后就是 `vmem_begin()` → `MINIOS-BOOT-OK` → `shell_run()`）。
  4. `s_mounted = ok; s_busy = false`；`s_busy` 防重入。
- **共享格式化实现 `mkfsFat32ThenMount()`**（开机询问 Y 与 `FORMAT B:` 共用）：`delay(30)` → `sdcard_init(PIN_SD_CS, &s_spi, SD_FREQ)` 拿 diskio 号 → `f_mkfs(drv, {fmt=FM_FAT32}, work, FF_MAX_SS)` → `sdcard_uninit(pdrv)` → `SD.begin(..., false)` 重挂。`sdcard_format_fat32()` 只是先 `SD.end()`、`s_mounted=false` 再调它。
- **引导** `sdcard_begin()`（`main.cpp` 在启动横幅之后、`MINIOS-BOOT-OK` 之前）：挂载成功打印 `B: SD card %uMB total, %uMB free`（`SD.totalBytes()` 为 0 时回退 `SD.cardSize()`，卷容量≠原生容量时加印 `B: card raw %uMB (volume %uMB)`）；无卡打印 `B: no SD card`；卡在未挂载（选了 N 或格式化失败）不额外打印（`promptFormat` 已说明）。
- **测试钩子（仅开发期）**：`-DMINIOS_SD_TEST` 编译开关 + `A:\SDTEST.TXT`（内容含 `nocard` / `nofs` / `nodetect`）可模拟“无卡 / 卡在但挂载失败（会弹格式化询问，Y 会真格式化） / 真跑 SPI 探卡事务但按无卡处理”三种硬件状态，用于在不能物理拔卡时验证启动分支；验证完已从 `platformio.ini` 和 `sdcard.cpp` 移除，正式固件不含该钩子。
- **按需挂载**：`vfs_resolve("B:...")` 发现 B 未挂载时调用 `sdcard_ensure_mounted()`；因此开机拒绝格式化后，再次访问 `B:` 会再次询问。运行中拔卡不会自动降级（访问会 I/O 失败，重启恢复）；运行中插卡后首次访问 `B:` 会重新探测。
- **容量**：`sdcard_total_bytes()` = `SD.totalBytes()`（失败回退 `SD.cardSize()`），`sdcard_used_bytes()` = `SD.usedBytes()`，`sdcard_card_bytes()` = `SD.cardSize()`（卡报告的原生容量）；`DRIVES`/`DIR B:` 用 MB 显示，`DIR A:` 维持 KB；当卷容量 ≠ 卡原生容量时启动/`DRIVES`/`FORMAT` 额外显示 `B: card raw XMB`。
- **整卡格式化 `FORMAT B:`**（shell `cmdFormat`）：确认提示 `Format B: SD card? ALL DATA ON CARD WILL BE ERASED (Y/N) `（`shellConfirm()`，`kbd_get(100ms)` 轮询 20s，Y 才继续，N/ESC/Enter/超时取消；会吞掉串口残留回车）；确认后 `sdcard_format_fat32()`：
  1. `SD.end()` 卸载卷（释放 VFS 注册与 diskio 号）；`delay(30)`；
  2. `sdcard_init(PIN_SD_CS, &s_spi, SD_FREQ)` 直接拿 `ARDUINO_SD` 的 diskio 号（**不要**在 `SD.end()` 后调用 `probeCard()`：实测该路径 CMD0/CMD8 不应答）；`f_mkfs(drv, &opt, work, FF_MAX_SS)`，`MKFS_PARM{fmt=FM_FAT32}`，整卡重建 FAT32 卷，串口打印 `[SD] fmt: init pdrv=N` / `[SD] format FAT32 pdrv=N -> 0`；
  3. `sdcard_uninit(pdrv)` 释放磁盘号 → `sdcard_ensure_mounted()` 走正常 `SD.begin()` 挂载；
  4. 若当前目录在 `B:` 上则 `vfs_chdir("B:\\")`；打印 `Format OK: B: FAT32 %uMB total`（+ `B: card raw`）。
  `FORMAT` 只支持 `B:`；实测 30543MB 原生卡（旧卷 503MB）→ `Format OK: B: FAT32 30539MB total`，随后 `DRIVES` 显示 `B: 30539MB total, 30539MB free`。
- **串口上传 `RECV <文件> <字节数>`**（shell `cmdRecv` + `kbd` 的 `volatile bool g_kbd_serial_pause`）：`out` 打印 `RECV <disp> <n> bytes READY` 后置暂停标志（`kbdTask` 的 `while (Serial.available())` 被 `!g_kbd_serial_pause` 门控），随后 shell 任务**分块（≤256B）+ 逐块 ACK**：`Serial.readBytes(buf, need)` → `vfs_write` → 写成功后 `Serial.write((uint8_t)'K'); Serial.flush()`；主机等到 `K` 才发下一块（`r < need` 超时短读按错误结束）；结束 `vfs_close`、丢弃残余字节、清标志；打印 `RECV ok %d bytes -> %s` 或 `RECV error: got %d / %d bytes`。**为什么改 ACK**：FFat 写盘/擦除偶尔卡几十毫秒，旧的「96B/4ms 连发」会冲爆 USB-Serial/JTAG 接收 FIFO（19KB 文件实测丢 415B → `got 18498 / 18913`，多文件上传几乎必定失败）；ACK 协议与卡顿解耦后 18,913B 一次通过。PC 端 `tools/serial_put.py <port> <baud> <remote> <local> [log]`：发 `RECV ...\r` → 等 `READY` → 每块 256B 发送并等 `K`（8s 超时）→ 等 `RECV ok`；`serial_put_dir.py`（平铺目录）与 `serial_upload_tree.py`（递归目录：逐级 `MD` + 文件 RECV，SUMMARY 汇报）都复用 `serial_put.attempt()`。
- **实测**（503MB FAT 卡 → 格式化后 30539MB）：格式化与容量见上；`DIR B:\`、`MD B:\BIN/B:\LIB/B:\TESTS`、`ECHO hello-32g > B:\TEST.TXT`、`TYPE` 回显、`A:` 内容不受影响（见 `serial_fmt2.log`/`serial_fmt3.log`）；`serial_put.py` 上传 56KB `CC.PY` 成功（`serial_put.log`）。

---

## 7. 配置（setupinfo）

`Setup`（`setupinfo.h`）：`resW=240,resH=135,memsize=400,systemver=1.0f,cores=2,macw,macb,wifiOn=0,btOn=0,name[32]="MINI-OS",dispMode=DM_TEXT,psram=0,speaker=5,sdSwap=1024,flashSwap=256`（后两个是交换文件大小 KB，见 `SD_SWAP_MAX_KB=16384` / `FLASH_SWAP_MAX_KB=2048` 宏）。

### 7.1 文件与解析

- 主文件 `A:\setupinfo.txt`，备份 `A:\setupinfo.bak`；普通 FAT 文本文件（用户要求“setupinfo 就只是一个普通文件”）。
- 行格式 `key:value` 或 `key=value`；`#` 开头为注释；空行/未知键忽略；key 与 value 去空白后 key 转小写比较。
- 键与规则：
  - `screen_resolution`：`W*H`（也接受 `WxH`/`WXH`）；加载后 `sanitizeSetup()` 钳制到 `[8,240]×[8,135]` 并累积 `g_setup_warn`。
  - `memsize`：KB；≤0 视为 400；>SYS_MEM_MAX_KB → 400（并在 `g_setup_warn` 里记 `memsize over max 400KB, clamped`）；<32→32。
  - `systemver`：始终采用固件 `MINIOS_SYSTEMVER=1.0f`（只读）。
  - `core_number`：1..2。
  - `MACW`/`MACB`：加载时接受文本；默认值由 `esp_read_mac(mac, ESP_MAC_WIFI_STA)` / `ESP_MAC_BT` 生成（大写 `XX:XX:...`）；`setipinfo` 只读。
  - `WIFI_ON`/`BT_ON`：非 0 → 1；`WIFI_ON:1` 只在**下次开机**由 `wifi_autostart()` 开射频（`[WIFI] autostart (WIFI_ON=1)`），运行期改它不立刻开射频（用 `WIFI ON`）；`BT_ON` 仍只存值。
  - `name`：默认 `MINI-OS`；可设 1..31 字符。
  - `display_mode`：`graph` 或 `1` → `DM_GRAPH`，其余 → `DM_TEXT`。
  - `PSRAM`：非 0 强制 0 并加警告（本板无 PSRAM）。
  - `SD_SWAP`/`FLASH_SWAP`：交换文件大小（KB），负数按 0；`sanitizeSetup()` 钳制 0..16384 / 0..2048 并写 `g_setup_warn`（`SD_SWAP over max 16384KB, clamped; ` / `FLASH_SWAP over max 2048KB, clamped; `）。解析后由 `vmem_begin()` 选择：`vfs_drive_ready('B') && sdSwap>0` → `B:\SWAP.SYS` (sdSwap)；否则 `flashSwap>0` → `A:\SWAP.SYS` (flashSwap)；都 0 → 关闭 swap（打印 `Swap: off (SD_SWAP=0, FLASH_SWAP=0)`）。
  - `SPEAKER`：0..10，见 §7.2 声音。
- 加载流程 `setupinfo_begin()`：读主文件，解析键数 >0 即采用并 sanitize；否则读备份（成功则回写主文件）；否则 `setupinfo_make_default()` → sanitize → 写主+备份，串口打印 `[setupinfo] created default setupinfo.txt`。
- 保存 `setupinfo_set(key,value,&msg)`：仅允许 `screen_resolution/memsize/core_number/name/display_mode/wifi_on/bt_on/psram/speaker/sd_swap/flash_swap`；`psram` 非 0 拒绝；`macw/macb/systemver` 报只读；未知键报错；成功后写主+备份（`vfs_write_all`），并即时应用：
  - `screen_resolution`：`g_screen.setResolution` → 清 cells（图形模式清 fb）→ `term_begin()` → `commit()`；
  - `display_mode`：`setMode` + 清对应缓冲 + `commit`；
  - `memsize`：`pm_set_total_kb(kb)`（不会低于当前已用量，上限 400）；`kb <= 0` → `invalid memsize` 拒绝；`kb > 400` → 钳 400 并 `msg="memsize max 400KB, clamped"`；`kb < 32` → 钳 32 并 `msg="memsize min 32KB, clamped"`（实测 `=4` → `total 32KB`，`=500` → `total 400KB`）；`cmdSetipinfo` 只要有任一项失败就改打 `nothing saved to A:\setupinfo.txt`；
  - `name`：更新 `g_setup.name`。
  - `sd_swap`/`flash_swap`（`SETIPINFO SD_SWAP=512`）：`strtol` 校验数字，负值 → 0 并 `msg="swap size range 0..16384KB, clamped"`，超上限同样钳制并提示；保存成功后若 `vmem_used_kb()==0` 立刻调用 `vmem_begin()` 按新配置重建交换文件（会打印 `Swap: ...` 行），并在 `msg` 里追加 `swap %dKB on %s` 或 `swap off`；若交换区正在被占用则 `msg="swap in use; new size applies at next boot"`（不重建）。
- 所有运行期提示均为 ASCII 英文（点阵只有 ASCII，中文会显示为 `?`）。

---

## 8. 进程与软内存（proc）

### 8.1 可执行声明

`parse_exe_decl(const std::string &head)`：取前 512 字节，小写后查找：
- `minver` 后跟可选空白与 `:`/`=`，再读值（`atof`），默认 `1.0`；
- `mem` 后跟空白与 `:`/`=` 再读数字（`atoi`），默认 `EXE_DEFAULT_MEM_KB=60`；结果钳制 `[4, EXE_MAX_MEM_KB=1024]` KB（物理软池 `memsize` 仍钳制 32..SYS_MEM_MAX_KB=400；超过物理池的部分由虚拟内存交换区承载）。
- 支持形式例：`minver:1.0 mem:60KB`、`minver=1.0; mem=24KB`、`mem:8`。
- 文件首 512 字节内写即可（样本都是第一行注释）。`.CPP` 第一行声明会被 `CC` 写入 `.EXE` 的清单头；`.PY` 写 `# minver:1.0 mem:24KB`；`.BAT` 写 `rem minver:1.0 mem:8KB`。

### 8.2 计费与 OOM

全局：`s_total_kb`（默认 SYS_MEM_MAX_KB=400，boot 时由 setupinfo 的 memsize 覆盖）、`s_used_bytes`（所有进程累计 `charged_bytes`）。每个进程：`mem_limit_kb`（声明）、`charged_bytes`、`alloc_head`（`MemBlock{ptr,size,next}` 链表）。

- `pm_charge(p, bytes)`：
  1. 若 `p->charged_bytes + bytes > p->mem_limit_kb*1024` → `proc_oom_abort(p, "OUT OF MEMORY: %s killed (need %u > limit %dKB)", ...)`；
  2. 物理软池先记账：`phys_free = s_total_kb*1024 - s_used_bytes`，`phys = min(bytes, phys_free)`，`spill = bytes - phys`；`spill > 0` 时 `vmem_alloc_swap(spill)`（空间不足 → `OUT OF MEMORY: %s killed (RAM %dKB + swap full)`），并记 `p->swap_bytes += spill`；
  3. `p->charged_bytes += bytes; s_used_bytes += phys`。
  - `pm_uncharge(p, bytes)`：先从 `p->swap_bytes` 扣（`vmem_free_swap(sp)`），剩余 `ph` 从 `s_used_bytes` 扣，再减 `p->charged_bytes`。
  - `proc_oom_abort`：设 `p->oom=true`、写入 `oom_msg`、串口打印 `[OOM] msg`、`proc_exit_current(p, -99)`（给 `done` 信号量后 `vTaskDelete(NULL)`，**不返回**）。调用方不需要检查失败——函数不会正常返回。
- `pm_alloc(p, bytes)`：`pm_charge` → `malloc` → `MemBlock` 挂到 `p->alloc_head`；失败即 OOM。`pm_free` 摘链、释放、`pm_uncharge`。`proc_release_memory(p)` 在 `proc_wait` 回收时 `pm_uncharge(p, p->charged_bytes)` 释放该进程所有块（含交换区记账），再把 `swap_bytes` 清零。
- **虚拟内存（`vmem` 模块，`src/vmem.h/.cpp`）**：`vmem_begin()`（`main.cpp` 在 `sdcard_begin()` 之后；`SETIPINFO` 改 swap 配置时也会再调用）：读 `g_setup.sdSwap` / `g_setup.flashSwap`（KB，钳到 `SD_SWAP_MAX_KB=16384` / `FLASH_SWAP_MAX_KB=2048`）。选择顺序：`vfs_drive_ready('B') && sdSwap>0` → `B:\SWAP.SYS`（`sdSwap` KB）；否则 `flashSwap>0` → `A:\SWAP.SYS`（`flashSwap` KB）；都为 0 → 打印 `Swap: off (SD_SWAP=0, FLASH_SWAP=0)` 并保持未启用（`MEM` 显示 `SWAP: off (no swap file)`）。建立文件：大小不符/不存在时 `vfs_open(...,"w")` 分 512B 块写零（`ensureSwapFile`），成功打印 `Swap: <path> <KB>KB (soft pool + swap)`，失败（空间不足/卡错误）打印红色 `Swap: unavailable (<path> <KB>KB)` 并保持未启用（不崩、退回纯软池）。`vmem_alloc_swap/free_swap` 做交换区配额（字节）并累计 `out/in` KB 统计；`pm_virt_free_kb() = pm_free_kb() + vmem_free_kb()`。**这是软池级的虚拟内存**：物理池 400KB（`memsize`）+ 交换区（默认 1024KB SD / 256KB flash，可配）= 虚拟总量；溢出部分记入交换区并体现在 `SWAP:` 行/`swap_bytes`，不是 MMU 页表级换页（无逐页换入换出，交换文件为溢出后备存储）。`VMEM_SWAP_KB_SD/FLASH` 两个宏现在只是旧默认值的参考常量，实际值来自 setupinfo。
- 各进程计费点（估算/软分配，不是逐字节精确）：
  - shell 命令本身：shell 进程 96KB 上限，未对其字符串计费（shell 的临时分配通常很小）。
  - TE：`pm_alloc(p, 4096)` 缓冲（退出 `pm_free`）。
  - BAT：`pm_charge(p, src.size()+256)`。
  - PY：`pm_charge(p, src.size()+512)`；之后字符串（>24B）、列表创建（32+8*元素）、字符串/列表拼接（>24B）、函数调用（每次 128B，返回时 `pm_uncharge(p,128)`，只对活动调用深度计费）、input/read_text 长串、join 结果等逐次计费；`list.append` 不计费（便于脚本构建大结构）；进程回收时清空。
  - PY 字节码（`MINIPYB1`）：`run_pyb()` 直接执行预编译字节码（不建 token/AST）；PUSH_STR >24B、MK_LIST（32+8n）、调用 128B（返回归还）等与源码解释器一致；`applyBin`/`callBuiltin` 复用同一套实现。
  - CC：`pm_charge(src.size() + tokens*24 + 1024)`、`pm_charge(code*2 + strings*32 + 512)`、`pm_charge(out.size())`。
  - VM：`pm_charge(data.size()+1024)`；字符串引用/拼接 >24B、输入 token >100B、调用帧局部槽 >64 时按槽计费。
- 启动前检查（shell `runFile`）：`decl.minver > MINIOS_SYSTEMVER+0.001` 拒绝；`decl.mem_kb > pm_virt_free_kb()` 拒绝（`not enough memory: needs XKB, free YKB (RAM a + swap b)`）。内置 `TE`/`CC` 也有固定声明（`TE_MEM_KB=64`、`CC_MEM_KB=192`），先查 `pm_virt_free_kb()`。
- `pm_set_total_kb(kb)`：钳制 32..SYS_MEM_MAX_KB=400，且不低于 `pm_used_kb()`；硬上限 SYS_MEM_MAX_KB=400（任何时刻总内存不得超过它）。
- `pm_mem_text()`：`MEM: used %dKB / total %dKB / free %dKB (soft pool)\n` + 若 `vmem_ready()` 则 `SWAP: used %dKB / %dKB on %s (out %uKB, in %uKB)\n` 否则 `SWAP: off (no swap file)\n` + `HEAP: free %uKB, min-free %uKB\n`（`esp_get_free_heap_size()/esp_get_minimum_free_heap_size()`）。
- `proc_ps_text()`：表头 `PID  NAME             MEM(used/limit)  STATE`；行：`%-4d %-16s %4d/%-4dKB      %s%s`，STATE 为 `RUN`/`END`，builtin 追加 ` (builtin)`。
- `proc_check_kill(p)`：若 `p->kill_req` 则 `proc_exit_current(p,-2)`（不返回）。解释器/VM/循环在每个语句/迭代处调用；批量文件 COPY 也按键。

### 8.3 入口与回收语义

- `proc_spawn(const char *name, const char *path, int mem_kb, ProcEntry entry, void *arg, uint32_t stack, bool builtin=false, bool background=false, void (*arg_free)(void*)=nullptr)` 返回 `Proc*`，失败返回 nullptr，原因存在 `proc_spawn_error()`（`const char *`）：`process table full (8/8)`、`heap too low: free %uKB largest %uKB, need %uKB for %uB stack`（门禁：`free ≥ stack+40KB && largest ≥ stack+16KB`）、`no heap for semaphore, free %uKB`。**这道堆门禁是必需的**：不加时新建第 5 个并发 PY 任务会在解释器里 `bad_alloc` → `__cxa_allocate_exception` 无堆 → `abort()` 重启（见 §23.4）。
- `procTrampoline`：`proc_set_current(p)` → `entry(p,arg)` 包在 `try { } catch (std::bad_alloc&) { oom_msg="OUT OF MEMORY: task aborted (heap exhausted)"; oom=true; rc=-99; } catch (...) {...}` → `exit_code=rc; alive=false; give(done); vTaskDelete(NULL)`（catch 是兜底，真正防 abort 靠上面的堆门禁）。
- `proc_current()` 按 `TaskHandle_t` 查进程表（`s_procs[i].task == xTaskGetCurrentTaskHandle()`），`proc_init_self()` 把 shell（loopTask）的句柄写进 pid1 槽；**不再用单个全局 `s_current`**（§23.4 的坑：共享变量会让 shell 以为自己是后台子进程，`KILL` 时把 shell 删掉）。
- OOM 路径：任务在分配点直接被删除并已给出 `done`；`proc_wait` 中的 `vTaskDelay(20ms)` 等待任务真正销毁后再释放内存，然后弹 `popup(msg,2800)`。
- 弹窗文本以 `OUT OF MEMORY...` 开头（已修掉早期 `PY.EXE killed: OUT OF MEMORY...` 的重复前缀）。
- 后台进程：`Proc.background=true`，`arg` 由调用方在堆上分配并在回收时经 `Proc.arg_free` 释放（shell 用 `delete (ScriptArg*)a`）；`proc_reap_background()`（shell 在 `shell_run` 每轮与 `execTokens` 开头调用）回收 `used && background && !alive` 的槽：`proc_release_memory`（归还软池+swap）→ 删 `done` 信号量 → 清槽 → 调 `arg_free` → 打印 `\n[BG] <name> pid=%d finished rc=%d\n` 或 `\n[BG] <name> pid=%d KILLED (OOM): <msg>\n`。详见 §23。

### 8.4 内存保护层与压测（`serial_memprot.log`）

保护层（自外向内）：① setupinfo 加载/`SETIPINFO` 的钳制（`memsize` 32..400，超限写 `g_setup_warn`）；② `pm_set_total_kb` 的 32..400 钳制 + 不得低于 `pm_used_kb()`；③ 启动前检查 `decl.mem_kb > pm_virt_free_kb()` → `not enough memory: needs XKB, free YKB (RAM a + swap b)`；④ `pm_charge` 的进程上限 `need %u > limit %dKB` → `proc_oom_abort`；⑤ `pm_charge` 的物理池溢出 → `vmem_alloc_swap` 不足 → `(RAM %dKB + swap full)`；⑥ `proc_spawn` 的真实堆门禁（`free ≥ stack+40KB && largest ≥ stack+16KB`）与 `try/catch(bad_alloc)` 兜底；⑦ 进程表 8 槽。实测（`plan_memprot.txt` → `serial_memprot.log`）：

- `SETIPINFO memsize=500` → `memsize=500 OK (memsize max 400KB, clamped)` 且 `MEM total 400KB`；`=0` → `memsize: invalid memsize` + `nothing saved to A:\setupinfo.txt`；`=4` → `memsize=4 OK (memsize min 32KB, clamped)`、`MEM total 32KB`；再 `=400` 回到 400。
- 后台占 294KB 时 `SETIPINFO memsize=4` → `MEM: used 294KB / total 294KB / free 0KB`（下限取已用，不会把已分配的内存"截掉"）；改回 400 后 `free 106KB`。
- `PY A:\MPYT\t_oomhi.py`（申明 200KB 占 400KB）→ `[OOM] OUT OF MEMORY: PY.EXE killed (need 1000 > limit 200KB)` + `[POPUP] ...`；shell 存活、`MEM used 0KB`。
- `START A:\MPYT\t_memhold.py 300 A/B/C`：`used 294KB` → `used 400KB/400KB free 0KB` + `SWAP used 188KB` → `SWAP used 482KB / 1024KB (out 494KB)`，三个进程都在跑（`PS` 3 个 PY.EXE）。
- 第 4 个 `START ... 300 D`（申明 800KB，`free 542KB`）→ 被启动前检查拒绝 `not enough memory: needs 800KB, free 542KB (RAM 0 + swap 542)`，已有进程不受影响。
- 逐个 `KILL 3/4/5`：`used 400KB → 107KB → 0KB`，`SWAP used 482 → 294 → 0KB (out 494KB, in 482KB)`，`PS` 只剩 shell。
- 结论：总量硬上限（`memsize` ≤400KB）任何时刻不破、单进程申明必查、池满时启动被拒、杀后记账归零；`RAM + swap full` 那条 OOM 在脚本里很难触发（启动前检查已拦住，只有并发竞争才可能走到）。

---

## 9. Shell 与命令实现（shell）

### 9.1 输出与重定向

`ShellOut { bool toFile, append; std::string fname, buf; }`：`write` 到屏或缓冲；`error` 在屏上用红色（`COL_RED`）；`flush`：若重定向则 `vfs_write_all`/`vfs_append` 一次写入，失败红字 `write failed: ...`；否则 `term_flush`。

`shell_exec_line(line)` 流程：
1. 去前导空白 → `tryRawEcho(trimmed)` 命中则处理 ECHO 并返回；
2. `tokenize(line)`：空白分隔；双引号内整体成 token（不含引号）；遇到 `>` 或 `>>` 单独成 token 且结束当前 token；
3. 提取重定向：遇到 `>`/`>>` 或紧贴形式（`>file`/`>>file`）→ `out.toFile=true`、`append`、解析文件名（支持 `>` 后的下一 token），余下 token 交给 `execTokens`；
4. `execTokens` 分派；最后 `out.flush()`。

`tryRawEcho`（专门为构造 C++/Python 源文件设计）：
- 行首（忽略前导空白）不区分大小写为 `echo` 且后随空白或行尾；`rest = line.substr(5)`（即 `ECHO` 后**只跳过一个分隔字符**，其余空格全保留，方便写缩进）；
- 扫描 `rest` 找**引号外**的 `>`；`>>` 为追加；`text` = 重定向之前，去掉尾部空白；若 `text` 首尾都是 `"` 则剥掉最外层这一对引号；
- 无重定向 → 原样输出 `text` + 换行（白色）；
- 有重定向 → 解析文件名（去首尾空白），写入 `text + "\n"`（截断/追加），写失败红字。
- 语义注意：行内引号若被整段包住会被去掉；文字内部的引号原样保留；文字内的 `>` 必须被包在整段引号里才不会被当成重定向（例：`ECHO "#include <iostream>" >> t2.cpp`、`ECHO "  cin >> x;" >> t2.cpp`）。`ECHO` 其余命令（如 `ECHO OFF` 在批处理里由批处理处理，不进 shell ECHO）。

### 9.2 命令表

| 命令（大小写不敏感） | 实现函数 | 行为/输出 |
|---|---|---|
| `DIR [path]` | cmdDir | 表头 `Directory of <disp>`、列 `%-13s %8s %-4s`（NAME/SIZE/TYPE）；目录显示 `<DIR>`；页脚 `N file(s), M dir(s), B bytes`、`Free: xKB / yKB`（A: `FFat.totalBytes/usedBytes`）；B: 页脚为 `Free: xMB / yMB`（`SD`，经 `vfs_drive_info`）；解析失败显示 `vfs_last_error()` |
| `CD [p]` / `CHDIR` | cmdCd | 无参打印 cwd；有参 `vfs_chdir`，失败优先显示 `vfs_last_error()`（`invalid drive`/`drive B: not ready`），否则 `cannot cd to ...`；带盘符路径会切当前盘 |
| `CLS` | — | `term_clear()` |
| `DRIVES` | cmdDrives | `Drives:` + `A: %uKB total, %uKB free`；B 已挂载→`B: %uMB total, %uMB free`；卡在未挂载→红字 `B: SD card present, not formatted/ready`；无卡→`B: no SD card` |
| `A:` / `B:`（盘符命令） | execTokens | 切到对应盘根目录（`B:` 未就绪时会触发 `sdcard_ensure_mounted()` 探测/询问）；其它单字母盘符（如 `C:`）→ `invalid drive: C:` |
| `ECHO ...` | tryRawEcho | 见 §9.1 |
| `TYPE f` | cmdType | 目录报错；`vfs_open("r")` 流式 256B 输出（上限 100KB）；若重定向则在末尾补 `\n` |
| `COPY s d` | cmdCopy | d 为目录则自动追加源 basename；512B 流式拷贝；`1 file(s) copied (N bytes)` |
| `DEL f` / `ERASE` | cmdDel | 目录提示用 RD；成功 `Deleted: A:\...`（或 `B:\...`）；解析失败显示 `vfs_last_error()` |
| `REN a b` / `RENAME` | cmdRen | `vfs_rename`（同盘内）；目标已存在、跨盘则失败并显示原因 |
| `MD d` / `MKDIR` | cmdMd | 已存在返回成功（幂等）；失败优先显示 `vfs_last_error()` |
| `RD d` / `RMDIR` | cmdRd | 拒绝任一盘根（`disp` 为 `X:\`）；非空红字 `directory not empty`；成功 `Removed dir: ...` |
| `DELTREE d` | cmdDeltree / deltreeWalk | 递归删除整棵目录树：`vfs_list` 先收集子项（`TreeCtx{names,isdir}`），逐个删文件、递归删子目录，最后删自身；拒删根目录与虚拟 `A:\dev`；成功 `Deleted %d file(s), %d dir(s): <disp>`；失败红字 `delete failed: <full>` / `rmdir failed: <dir>` 并停止（深度上限 16、每项 `proc_check_kill`）。注意 `vfs_remove()` 走 `fs->remove()`（VFS `unlink`），FatFs 下空目录也能删；但若某目录 FAT 项损坏会报 `rmdir failed`（`MPYLIB\FULL\...\aioble` 曾遇到，最后用 `erase_flash` 重建 A: 解决） |
| `VER` | cmdVer | 只打两行：`Mini_OS version 1.0.0` 与 `Build date: <__DATE__> <__TIME__>`（编译时间戳；其余机器信息看启动横幅 / `MEM` / `DRIVES` / `WIFI`） |
| `CLOCK` | cmdClock | 开机以来相对时间（uptime，`millis()`）：`Uptime: %ud %02u:%02u:%02u  (%u s)`（<1 天时省掉天数，改为 `Uptime: %02u:%02u:%02u`）+ `millis: %u ms`；不读 RTC，复位即从 0 开始 |
| `MEM` | — | `pm_mem_text()` + `proc_ps_text()` |
| `PS` / `TASKS` | — | `proc_ps_text()` |
| `KILL pid` | — | `proc_kill(atoi(arg))`，成功/失败提示（后台进程被杀后在下一条命令开头被回收并打印 `[BG] ... rc=-2`） |
| `START f [args]` | cmdStart | 后台运行（`runFile(..., background=true)`）：扩展名省略时按 `.EXE .BAT .PY` 探测；打印 `Started <名> pid=%d mem=%dKB (background)` 并立刻返回；`ScriptArg` 堆分配、`Proc.arg_free` 释放（见 §23） |
| `PAGE [n]` | cmdPage | 无参：`Page <当前>/10  (Opt+1..9, Opt+0 = page 10)`；有参：`pages_switch(n)`（越界 → `page out of range: n (1..10)`；图形模式/堆不足 → `cannot switch to page n (graph mode or out of memory)`）；详见 §24 |
| `WIFI [子命令]` | cmdWifi | `（空）/STATUS`：`WiFi: <状态> active=<0/1> ip=<ip> mac=<mac>` + 连接时的 `ssid/gw/mask/rssi` + 用法；`ON/OFF`：射频开关；`SCAN`：阻塞扫描列 N 个网络（`序号 rssi 信道 加密 SSID`，按 RSSI 降序，空 SSID 显示 `(hidden)`）；`CONNECT ssid [pass]`：≤15s（硬失败 ~2.5s 提前返回）→ `WiFi connected: ip=… gw=… rssi=…` / `WiFi connect failed: <状态>`；`DISCONNECT`；`TCP host port`：`TCP h:p dns=<ip> OK|FAIL <ms>ms`；`HTTP host [/path]`：状态行 + 200 字节正文预览 + `(N bytes read)`；`MINIOS_WIFI=0` 构建下统一打 `WiFi not built in this firmware (build flag MINIOS_WIFI=0)`；详见 §25 |
| `SETIPINFO k=v ...` | cmdSetipinfo | 无参：打印当前 setupinfo + 用法；有参：逐个 `key=value`（也接受 `key:value`）调 `setupinfo_set`；输出 `<key>=<val> OK`（有提示信息则 `OK (msg)`）或红字 `<key>: <msg>`；末尾 `saved to A:\setupinfo.txt`（改 display_mode 时跳过该行，因为保存过程已即时生效）；只要有一项失败就改打 `nothing saved to A:\setupinfo.txt` |
| `SETUPINFO` | — | `setupinfo_text()` |
| `HELP` | cmdHelp | 命令、设备、扩展名、声明格式摘要（≤30 列手工排版，会自动折行） |
| `TE [file]` / `TE.EXE [file]` | runTE | 内置进程：`mem=64KB, stack=8192, builtin=true`，`ScriptArg.path = 原始文件名参数` |
| `CC file.cpp` | runCC | 源必须存在（无扩展名时尝试 `+.CPP`），扩展名必须 `CPP`；`mem=192KB, stack=16384`，`ScriptArg.path = 源显示路径` |
| `PY file.py [args]` | runPy | 补 `.PY`、校验存在与扩展名后走 `runFile` |
| `RUN file [args]` | runRun | 有扩展名直接 `runFile`；无扩展名依次尝试 `.EXE/.BAT/.PY` |
| `SCRDUMP`（隐藏调试） | — | 输出 `SCR WxH grid=CxR mode=text|graph`、每行 30 个字符的网格文本（ch 不可打印显示空格）、`FB nonblack=非黑像素数/总数 sum=像素和`；用于串口验收显示与帧缓冲 |
| `CCEDIT [file.cpp]` | runCcEdit | 图形 C++ IDE 进程：`mem=96KB, stack=16384, builtin=true`，`ScriptArg.path = 文件名参数`；参数 `test` 跑自检（纯串口，无图形）；详见 §21 |
| `PYEDIT [file.py]` / `PYEDIT.EXE` | runPyEdit | 图形 MiniPython IDE 进程：`mem=96KB, stack=16384, builtin=true`；`test` 自检；**Ctrl+T 在本面板里跑 `shell_exec_line("REPL")`**；详见 §22 |
| `REPL` | runRepl | `repl_proc_entry`（`src/interp_py.cpp`）：`mem=128KB, stack=24576, builtin=true`；`>>>` 提示、表达式直接打印、`:`/`\` 续行、Ctrl+C 取消行、Ctrl+D 或 `exit()`/`quit()` 退出；详见 §12.9 |
| `BENCH [ALL|CPU|ALU|MEM|FP|CACHE|FLASH]` | cmdBench → `bench_run`（`src/bench.cpp`） | 设备性能测试：`CPU`（芯片/ccount 校准/flash 头/cache 配置/堆）、`ALU`（IPC/add/mul/div/int64）、`MEM`（SRAM 带宽）、`FP`（FPU/软浮点/libm）、`CACHE`（D$ 命中/容量/行大小）、`FLASH`（行填充 miss/带宽/esp_flash_read 原始读）；无参 = `ALL`；未知节名打印 `usage: BENCH [ALL|CPU|ALU|MEM|FP|CACHE|FLASH]`；结果见 §20 |

`isBuiltin` 名单：`DIR CD CHDIR CLS ECHO TYPE COPY DEL ERASE REN RENAME MD MKDIR RD RMDIR VER CLOCK DRIVES MEM PS TASKS KILL SETIPINFO SETUPINFO HELP TE TE.EXE CCEDIT CCEDIT.EXE PYEDIT PYEDIT.EXE REPL CC PY RUN SCRDUMP FORMAT RECV BENCH PAGE WIFI DELTREE START`。

### 9.3 分派规则（`execTokens`）

0. 若 `a[0]` 是单个字母 + `:`（如 `A:`/`B:`，大小写不敏感）：解析 `X:\` 并 `vfs_chdir`；失败显示 `vfs_last_error()` 或 `cannot switch to drive X:`。
1. `upper(a[0])` 在 `isBuiltin` → 直接执行内置（即便带点号如 `TE.EXE`）。
2. 非内置、basename 无 `.`：
   - 依次尝试 `a[0]+".EXE"`、`.BAT`、`.PY`：命中存在的非目录文件 → `runFile(候选, 其余参数)`；
   - `vfs_resolve(a[0])` 失败 → 显示 `vfs_last_error()`；
   - 若 `a[0]` 本身就是存在的无扩展名文件 → 红字 `not executable: '<base>' has no extension (only .EXE .PY .BAT)`；
   - 否则 `command not found: <cmd>`。
3. 非内置、basename 带 `.`：
   - `vfs_resolve` 失败 → 显示 `vfs_last_error()`（如 `invalid drive: C:`、`drive B: not ready`）；不存在/是目录 → `file not found`；
   - 扩展名不是 `EXE/PY/BAT` → 红字 `not executable: unknown extension .XXX (only .EXE .PY .BAT)`；
   - 否则 `runFile(a[0], joinArgs(a,1))`。

### 9.4 `runFile`（核心执行路径）

```
disp = vfs_resolve(inputPath); 必须存在且非目录
ext = 扩展名大写；不是 EXE/PY/BAT → 报未知扩展名
head = readHead(disp, 512)
decl = parse_exe_decl(head)
if decl.minver > MINIOS_SYSTEMVER + 0.001 → error "requires Mini_OS >= X.XX (system is X.XX)"
if decl.mem_kb > pm_free_kb() → error "not enough memory: needs XKB, free YKB"
ScriptArg arg{disp, restArgs}
EXE: head 必须以 "MINIEXE1" 开头，否则 error "bad .EXE format (missing MINIEXE1 magic): <base>"
     entry=vm_proc_entry, pname="VM.EXE", stack=12288
PY : entry=py_proc_entry, pname="PY.EXE", stack=24576
BAT: entry=bat_proc_entry, pname="BAT.EXE", stack=8192
proc_spawn(pname, disp.c_str(), decl.mem_kb, entry, &arg, stack, builtin=false)
proc_wait → rc：
  -2 → error "process killed: <base>"
  -99（OOM，弹窗已在 proc_wait 中弹出）→ 不额外打印
  其它非 0 → "exit code N"
```

> `ScriptArg` 在 `runFile/runTE/runCC` 的栈上，因 `proc_wait` 同步等待，子进程运行期间一直有效；进程入口必须在返回前读完/复制所需内容。

### 9.5 交互循环

`shell_print_prompt()`：青色 `vfs_cwd()` + `>` + 白色 + flush。`readLine()`：
- `kbd_get(&ev, 50)` 轮询（无事件 `vTaskDelay(1)`）；
- `KC_CHAR`：最多 120 字符，追加并 `term_putc` + `term_flush`（每字符刷新屏幕，较慢；串口批量测试依赖 kbd 队列 512 承受积压）；
- `KC_ENTER`：换行、flush、结束；`KC_BS`：退格（`\b \b`）；`KC_ESC`：清空当前行、换行、重印提示符；
- 返回后去首尾空白，空行跳过，否则 `shell_exec_line(trimmed)`，`term_flush()`。

### 9.6 样例文件（`shell_ensure_samples`）

仅在文件不存在时写入（不覆盖用户文件）；另外总会 `vfs_mkdir("A:\\DOCS")`（已存在返回成功）：
- `A:\readme.txt`（约 700 字节 ASCII 手册：命令/设备/TE/CC/PY/BAT/声明示例、DRIVES/B: 盘，并指向 DOCS）；
- `A:\hello.bat`（`rem minver:1.0 mem:8KB`、`@echo off`、`echo`、`%CORES%`、`%NAME%`、`dir`）；
- `A:\hello.py`（`# minver:1.0 mem:24KB`、`def sum10(): ...`、`for i in range(1,6): print(...)`、`print("Sum 1..10 =", sum10())`）；
- `A:\hello.cpp`（`// minver:1.0 mem:48KB`、`#include <iostream>`、`using namespace std;`、for 累加 1..10、`cout ... << endl`）；
- `A:\DOCS\MANUAL.TXT`（约 1200 字节 ASCII 快速手册；说明 A: 是运行时 FAT 卷、B: 是 SD 卡、固件在 app0，PC 源码/中文文档不会出现在设备 DIR）；
- `A:\DOCS\DEV.TXT`（约 1250 字节 ASCII 开发速查：模块表（含 sdcard）、分区、启动、进程、显示、MiniEXE、子集、TE/批处理、测试脚本）。

> **为什么设备 `DIR A:\` 看不到 `src/`、`tools/`、`README.md` 等 PC 工程内容**：设备的 `A:\` 只是 `ffat` 数据分区（0x310000 起约 4.94MB），源码/文档在 PC 的 `F:\1231\Mini_OS`；固件编译进 `app0`（0x10000 起 3MB），不是文件系统里的文件。设备也没有 USB MSC（只有 USB-Serial/JTAG），PC 不能像 U 盘那样直接看到 `A:\`；要把文件放进去需走设备端命令（如 `MD`/`ECHO`/`TE` 或串口自动化）。设备上创建目录用 `MD 名字`，`DIR` 的类型列显示 `<DIR>`（实测 `MD testdir` → `DIR` 显示 `testdir <DIR> DIR`）。

---

## 10. TE 编辑器（te）

- 入口 `int te_proc_entry(Proc *p, void *argv)`；`arg = ScriptArg*`，`arg->path` 是用户在命令行给的文件名**原样**（未解析）。空则 `UNTITLED.TXT`。
- 文件选择：候选列表 `[raw]`（raw 无点号时追加 `raw+".TXT"`）；对每个候选 `vfs_resolve` + `vfs_exists`：命中目录报 `ERROR: ... is a directory`；命中文件即打开；全未命中则 `chosen = cands.back()`（raw 无扩展名→`raw.TXT`），`vfs_write_all(disp,"",0)` 新建后打开。这实现“文件名必须对上（大小写不敏感），否则默认创建新文件再打开”，且 `TE 1234` 与 `TE.EXE 1234.TXT` 都能命中 `1234.TXT`。
- 载入：`vfs_open(disp,"r")` 流式读到 `char* buf = pm_alloc(p, 4096)`；跳过 `\r`；超过 4095 字节截断并置 `truncated`。缓冲区按进程计费，退出 `pm_free`。
- 编辑器状态：`len, cur, modified, top(滚动首视觉行), vls(视觉行列表)`；`prevMode` 保存进入前显示模式，进入时 `setMode(DM_TEXT)` + `term_begin()`。
- 视觉行：`W = cols - 1`（29），`textRows = rows - 2`（15）；按 `\n` 与 `W` 折行；末尾空行处理见实现（`computeLines`）。
- 光标归属：遍历视觉行，取**最后一个**满足 `start <= cur <= start+len` 的行（折行边界优先归下一行，行尾/换行符前归本行）。
- 重绘：`clearCells(COL_BLACK)`；第 0 行反色标题 `TE  <文件名><[ *]>`（`fg=BLACK,bg=WHITE`）；文本区每行直接写 cells；光标位置再写一次反色字符（空位/行尾处为空格；`\n` 处显示空格反色）；最后一行状态：`L%02d C%02d ^S Save ESC Exit%s`（黄字，截断提示 `TRUNCATED at 4KB` 红字）；`g_screen.commit()`。
- 按键：字符插入、Enter `\n`、Tab 两空格、BS 删除前字符、Del 删除当前字符、←/→ 移光标、↑/↓ 按视觉行移动（目标行超过行长则停在行尾）、Ctrl+S（`KM_CTRL` + `s/S`）保存 `vfs_write_all` 并清 `modified`、Ctrl+Q 与 ESC 相同：无改动直接退出；有改动进入 `Save changes? Y/N/ESC` 状态栏，`y/Y` 保存退出、`n/N` 不保存退出、ESC 返回编辑。插入/删除都 `memmove` 维护扁平缓冲；最大 4095 字节。
- 退出：`pm_free(p, buf)`；恢复 `prevMode`；清 cells 与 fb；`commit()`；`term_begin()`；返回 0。若之前是图形模式，返回后屏幕为黑色（由 shell 重新打印提示符）。
- 已知小重复：ESC 与 Ctrl+Q 的保存提示代码是复制粘贴的；修改提示逻辑时需同步两处（或抽函数）。

---

## 11. 批处理（interp_bat）

`int bat_proc_entry(Proc *p, void *argv)`：读 `A:\...bat`（`vfs_read_all`，失败 `ERROR: cannot read`）→ `pm_charge(p, src.size()+256)` → 按行处理。

- 预处理：`splitLines` 按 `\n` 切并去 `\r`；`trimS`；`labels` 预扫描 `:name`（`::` 开头的不算标签是注释）；预定义变量 `CD, NAME, CORES, MEMSIZE, SYSTEMVER, MACW, MACB`；`args = splitArgs(arg->args)` 供 `%1..%9`（`%0` 为空）。
- 主循环（`pc`）：`proc_check_kill(p)`；`guard>100000` 报 `ERROR: batch too many steps`；读行：
  - 空行忽略；`:label`（非 `::`）忽略；`::` 注释忽略；
  - 行首 `@` → `quiet=true` 并去掉；
  - `REM`/`REM ...` 忽略；`ECHO OFF`（大小写不敏感）关回显、`ECHO ON` 开回显（默认开）；
  - 非 quiet 且 echoOn 且不是 ECHO 行 → 打印展开后的命令行本身（DOS 风格）；
  - `SET VAR=VALUE` → 变量名大写下划线原样（大写化），值做 `%VAR%` 展开；
  - `IF ...`：支持 `IF [NOT] EXIST path cmd`（展开路径后 `vfs_resolve`+`vfs_exists`）、`IF [NOT] DEFINED var cmd`、`IF "a"=="b" cmd`（按第一个 `==` 切，右侧支持引号串或首个 token；两侧都做变量展开、去外层引号、字符串完全比较）；`NOT` 取反；成立时执行 `cmd`：若为 `SET` 就地设置、若为 `GOTO`/`EXIT` 就地处理、否则 `shell_exec_line(expanded)`；不成立跳过；
  - `GOTO label`（目标不存在报 `ERROR: label not found: X`，`:EOF` 退出循环）；
  - `PAUSE` → 打印 `Press any key to continue...` 并阻塞等任意按键；
  - `EXIT [code]` → 结束并返回 code；`CLS` → `term_clear`；
  - 其它：`expandVars(l, vars, args)` 后 `shell_exec_line(expanded)`（因此可调用全部 shell 命令/可执行文件）。
- `expandVars`：`%NAME%` 查变量表（大写）、`%1..%9` 取位置参数、`%0` 空；未知 `%VAR%` 替换为空（DOS 风格）；不处理 `%%`。
- 返回值：`exitCode` 或错误 1；结束 `term_flush()`。

---

## 12. MiniPython（interp_py）

### 12.1 流水线

`py_proc_entry`：读源码（`vfs_read_all`）→ 失败报 `ERROR: cannot read` → `pm_charge(p, src.size()+512)` → `lexPy` → `Parser`（递归下降，产出 `CStmt` 风格 AST，实际命名 `Expr/Stmt`；`deque<Tok>` 与 `Parser` 在内层作用域，`parseProgram()` 后立即释放 token 表）→ 抛出 `PyError{msg,line}` 时红字 `ERROR: %s (line %d)` 并返回 1 → 成功 `Interp.execBlock(prog,&globals)`，`term_flush()`，返回 0。PY 进程任务栈 **24576**（`shell.cpp::runFile`）。

### 12.2 词法

- 按物理行处理；缩进：空格 +1，Tab +4；空行/纯注释行跳过不产生缩进变化；`INDENT/DEDENT` 与缩进栈不匹配 → `inconsistent indentation`。
- 每行末尾发 `T_NL`；文件结束补 `DEDENT` 与 `T_END`。
- 词法单元：`T_NUM`（整数/带小数浮点，无指数）、`T_STR`（单/双引号，转义 `\n \t \r \0 \\ \" \'`，其它 `\x` 原样取 x）、`T_IDENT`（字母/下划线开头 + 字母数字下划线）、`T_OP`（先匹配 3 字符 `**= //=`，再 `== != <= >= // += -= *= /= %= **` 两字符；单字符 `+-*/%<>=()[],:.`）。
- 错误：未闭合字符串、非法字符 → `PyError`。
- 备注：源码中曾用 `BIN` 等枚举名与 Arduino `Print.h` 的 `#define BIN 2` 冲突，已改名为 `E_BIN`/`V_*`/`S_*` 前缀（保留 `tools/fix_py_enums.py` 记录）。

### 12.3 语法（`Parser`）

- 语句：`if/elif/else`、`while`、`for var in expr:`、`def name(params):`（参数可带默认值 `def f(a, b=10):`，默认值表达式在函数定义作用域求值）、`return [expr]`、`break`、`continue`、`pass`、`import a[, b as c ...]`、`from mod import a[, b as c]` / `from mod import *`；简单语句为表达式 / 赋值（`=`，仅 IDENT 或 INDEX 目标）/ 增强赋值（`+= -= *= /= %= //= **=`，仅 IDENT 或 INDEX；`S_AUG.op` 由去掉末尾 `=` 得到：`**=` → `**`、`//=` → `//`）；缩进块 `NEWLINE INDENT stmts DEDENT` 或单行 suite。
- `elif` 实现为 `orelse` 中嵌套一个 `if` 语句（AST）；`parseSuite` 支持单行语句（`if x: y=1`）。
- 表达式优先级（低→高）：赋值（右结合）→ 三元（无，MiniPython 不支持 `? :`）→ `or` → `and` → `not` → 比较（`== != < > <= >= in`，**支持链式**：`parseCmp` 收集所有比较步，1 步直接生成 `E_BIN`，多步编译成 `and` 短路链 `(a<b) and (b<c)`，中间项会被重复求值）→ `+ -` → `* / // %` → 一元 `- +`（`parseUnary`）→ **幂 `**`（`parsePow`，右结合、结合比一元更紧：`-2**2 == -4`、`2**3**2 == 512`、`2**-1 == 0.5`）** → 后缀（`(` 调用、`[` 索引、`.` 方法或属性）→ 原子（数字/字符串/标识符/True/False/None/`(...)`/`[...]`）。
- 函数调用：`name(...)` 或 `mod.func(...)`（`E_METHOD`/`E_CALL` 对 `V_MODULE` 接收者分派到模块函数表），`(mod.f)(...)` 也支持；属性访问 `mod.attr` 读模块全局变量（`E_ATTR`，非模块对象报 `AttributeError`）。方法支持 `list.append/pop/insert/extend/remove/reverse/sort/index/count/clear`、`str.upper/lower/strip/lstrip/rstrip/split/join/find/replace/startswith/endswith/isdigit`。不支持 lambda、类、字典、切片、元组、推导式、点号模块名、跨行字面量。

### 12.4 运行语义

- `Value`：`V_NONE, V_INT(int64), V_DOUBLE, V_STR(std::string), V_LIST(shared_ptr<vector<Value>>), V_RANGE(r1,r2,r3), V_ITER, V_MODULE(模块名存 s)`；字符串/列表按值/共享指针复制，列表赋值是引用共享。
- `Scope`：`vars` 映射 + `parent`；`find` 沿链查找；`set` 若在链上已存在则修改原槽，否则写入**当前**作用域（Python 风格：函数内新变量为局部；对已存在全局变量赋值会改到全局——偏离 Python 的 local/global 规则，属于 MiniPython 简化，写脚本时注意）。
- 真值：`None/false/0/0.0/空串/空列表/空 range` 为假，模块对象为真。
- 运算（`applyBin`）：`+` 支持 str+str（>24B 计费）、list+list（计费）、int+int/int+double/double+double；`- *`（str*int、int*str 重复并计费）；`/` 恒 double；`//` int 时向下取整、double 用 `floor(x/y)`；`%` int 采用 Python 符号规则、double 用 `x - floor(x/y)*y`；**`**` 幂**：两个 int 且指数 ≥0 用平方-乘法求整数幂（`__builtin_mul_overflow` 检测溢出，溢出或负指数/浮点则退回 `pow(double,double)` → `V_DOUBLE`；`2**-1 == 0.5`、`4**0.5 == 2.0`、`10**9 == 1000000000`，非数值 → `unsupported '**' operands`）；比较 `< > <= >=` 支持数字与字符串；`== !=` 对同类型递归比较 list、跨 int/double 数值比较；`in` 支持字符串子串与列表成员；`and/or` **短路但返回 0/1**（不是 Python 的操作数原值）；`not` 返回 0/1。
- 执行：`exec` 每步 `proc_check_kill(p)`；`FOR` 对 list 先**拷贝元素**再迭代（允许循环体 append 不干扰迭代），str 逐字符，range 按步长；循环内 break/continue/return 用 `Flow` 传递；`DEF` 把 `PyFunc{params, body, defaults, globals, funcMap}` 注册到**当前函数表** `curFuncs`（顶层是 `&funcs`，模块加载期间是该模块的 `funcs`；无闭包/无局部函数作用域）；`callUser` 支持默认参数补齐（在函数定义作用域 `fn.globals` 求值，缺参且无默认 → `TypeError: wrong number of arguments`）、深度 ≥64 报 `RecursionError`、每次调用计费 128 字节、局部作用域 parent = `fn.globals`（顶层脚本为 `Interp::globals`，模块函数为模块 `Scope`），调用期间切 `curFuncs = fn.funcMap` 以便函数调用本模块的其它函数。
- 索引：负索引支持；越界报 `IndexError`；字符串索引返回单字符字符串；string 不可变（不能赋值索引）。
- 只有 list 支持索引赋值与 `+=` 索引（`AUG` 对索引目标会重新求值索引表达式两次——若索引有副作用需避免）。

### 12.5 内建函数

| 名称 | 行为 |
|---|---|
| `print(*args)` | 以空格分隔、`term_putc` 逐字符输出、末尾换行并 `term_flush()` |
| `len(x)` | 字符串/列表/range 长度 |
| `range(a[,b[,c]])` | 生成 range 值；步长 0 报错 |
| `int(x)` / `float(x)` | int：INT/DOUBLE 截断/STR `strtoll`；float：STR 走 `strtod`（可 `float("inf")`/`float("nan")`），数值走 `numOf` |
| `str(x)` | `toStr`（>24B 计费） |
| `abs(x)` / `min(...)` / `max(...)` | 数字/字符串比较 |
| `input([prompt])` | 可选打印提示，`readLineEcho()` 读一行（字符回显、退格）；返回字符串（>24B 计费） |
| `delay(ms)` / `sleep(sec)` | `vTaskDelay`；sleep 秒→毫秒 |
| `read_text(path)` | `vfs_resolve` + `vfs_read_all`；失败报 `cannot read ...`；>24B 计费 |
| `write_text(path,text)` / `append_text(path,text)` | `vfs_write_all`/`vfs_append`；返回 1/0（原样字节，可写 `\0` 等二进制） |
| `file_exists(path)` | 返回 1/0 |
| `chr(n)` | 0..255 → 1 字节字符串 |
| `join(list)` | 拼接字符串列表；结果 >24B 计费一次 |
| `pack_u32(n)` / `pack_i64(n)` / `pack_double(x)` | 小端 4/8/8 字节二进制字符串（`pack_double` 用 memcpy 取 IEEE-754 位） |
| `error(msg)` | 抛 `PyError{msg, line}` → 打印 `ERROR: msg (line N)` 并退出 |
| `sqrt exp log log10 sin cos tan asin acos atan`（1 数）| `double` 运算（`<math.h>`）；`sqrt` 等数学内建，供 `math.py` 包装 |
| `pow fmod atan2 copysign`（2 数） | 同上，2 参数版本 |
| `floor ceil fabs trunc`（1 数） | 同上，1 参数；`isfinite isinf isnan`（1 数）→ 1/0 |
| `ord(c)` | 1 字符字符串 → 字节值 0..255 |
| `ticks_ms` / `ticks_us` | `esp_timer_get_time()`：微秒 64 位 / 毫秒（64 位，不绕回） |
| `ticks_add(a,b)` / `ticks_diff(a,b)` | 纯加减（无 32 位绕回语义） |
| `sleep_ms(ms)` / `sleep_us(us)` | `vTaskDelay` / `delayMicroseconds` |
| `time()` | 开机以来秒数（double，esp_timer 微秒 / 1e6） |
| `urandom(n)` | `esp_fill_random` 生成 n 字节随机串（0..4096） |
| `listdir(path)` | `vfs_resolve`（`""`/`"."` 用 `vfs_cwd()`）+ `vfs_list` → 名称列表（32+8n 计费）；失败 `OSError: ...` |
| `remove(path)` / `rename(old,new)` / `mkdir(path)` / `chdir(path)` | `vfs_remove`/`vfs_rename`/`vfs_mkdir`/`vfs_chdir`，返回 1/0 |
| `getcwd()` | `vfs_cwd()` 字符串 |
| `heap_free()` / `heap_total()` | 调试：`esp_get_free_heap_size()` 当前空闲堆字节数 / `heap_caps_get_total_size(MALLOC_CAP_DEFAULT)` 堆总量字节数 |
| `getkey()` | 非阻塞读一个键；无键 0；字符→ASCII，回车 13，退格 8，Tab 9，ESC 27，方向键 301↑/302↓/303←/304→，F1..F12 310..321（`kbd_get(&ev,0)`） |
| `scr_cols()` / `scr_rows()` | 文本网格列/行数（默认 30 / 17） |
| `scr_clear()` | 把文本网格所有单元填 `' '`（fg 0xFFFF / bg 0；不刷新屏幕） |
| `scr_put(col,row,ch,fg,bg)` | 写一格（越界忽略；不刷新；`ch` 为字符码，`fg/bg` 为 RGB565） |
| `scr_text(col,row,text,fg,bg)` | 从 (col,row) 起逐字符写（越界忽略；不刷新） |
| `scr_flush()` | 刷新屏幕（文本模式 `g_screen.commit()`；图形模式把 30×17 单元按 `putCell` 画成字形后 `flush()`） |
| `gfx_w()` / `gfx_h()` | 帧缓冲宽高（240 / 135） |
| `gfx_mode(m)` | 切显示模式：0 文本（`setMode(DM_TEXT)` + `commit()`）、1 图形（`setMode(DM_GRAPH)` + `clearFb(0)`）；返回模式值 |
| `gfx_clear(color)` | 整帧填 RGB565 色（不刷新） |
| `gfx_pixel(x,y,c)` / `gfx_get(x,y)` | 写/读一个像素（越界忽略/返回 0） |
| `gfx_rect(x,y,w,h,c)` / `gfx_line(x0,y0,x1,y1,c)` | 填充矩形 / Bresenham 直线（不刷新） |
| `gfx_text(x,y,text,fg,bg)` | 8px/字点阵文字（`drawGlyphPx`，8×8 每字，底填 bg；不刷新） |
| `gfx_flush()` | `g_screen.flush()`（`M5Cardputer.Display.pushImage(0,0,w,h,fb)`，实测 ≈15.7ms/帧） |
| `gfx_tex(w,h,data)` | 设置 RGB565 纹理（字符串字节 = w*h*2，小端；`w≤512,h≤256`）；同时 `s_gfx_tex_ver++` 使球体缓存失效 |
| `gfx_sphere(cx,cy,r,rot)` | 纹理球渲染（见 §12.8）：近邻采样 + lambert（`lx=-0.42,ly=-0.55,lz=0.72`，`sh=0.22+0.9·ndl`）、轴倾角 0.35rad；`rot` 绕 Y 轴；返回绘制像素数 |
| `gfx_maze_map(map,w,h)` | 设置 3D 迷宫墙体网格（`map` 为 `w*h` 字符，`'1'`/`'#'` = 墙、其余 = 通路；`w,h ≤ 200`）；返回 1 |
| `gfx_maze(cx,cy,ang,pitch)` | 射线投射渲染迷宫（见 §12.8，逐列 DDA + 纹理墙 + 距离/侧向遮光 + 天花板/地板渐变）；`(cx,cy)` 网格坐标、`ang` 弧度、`pitch` 地平线像素偏移；返回写入的墙像素数 |

预定义全局 `ARGV`（`setupArgv()`）：`ARGV[0]=脚本路径`，`ARGV[1..]` 为 `ScriptArg.args` 按空白切分的列表。`for` 迭代器值类型 `Value::V_ITER`（编码在既有字段：`i`=0 list（`list` 副本 + `r1` 下标）/ 1 str（`s`+`r1`）/ 2 range（`r1` 当前, `r2` 终值, `r3` 步长））。

### 12.6 MiniPython 预编译字节码（`MINIPYB1`，`run_pyb`）

- 动机：源码解释器 `lexPy` 把整份脚本编成 `vector<Tok>`（≈56B/词法单元）+ 全量 AST（≈100-150B/节点），64KB/2331 行的编译器脚本要 ~2MB 内存，超出设备 ~237KB 堆 → 在 `operator new` abort。因此**大脚本**（编译器 `B:\BIN\CC.PY`）用 PC 端 `tools/pycomp.py` 预编译为紧凑字节码，由 `interp_py.cpp` 的 `run_pyb()` 直接执行（不建 token/AST，字节码字符串在堆上约占 50-70KB）。
- 文件：`MINIPYB1\n` + `minver:...`/`mem:...` 文本行 + `DATA\n` + 二进制（全小端）：`u32 nStr; {u32 len; bytes}*`；`u32 nGlob`；`u32 nFunc; {u32 entryPC; u32 nParams; u32 nLocals; u32 nameOff; u32 nameLen}*`；`u32 codeLen; code[codeLen]`。`py_proc_entry` 读入后若前 8 字节为 `MINIPYB1` → `run_pyb()`，否则走源码解析。声明扫描（`parse_exe_decl`）照常从文本头读 `minver:/mem:`。
- 指令（`u8` op + 固定宽度操作数）：`1 HALT, 2 PUSH_NONE, 3 PUSH_I8, 4 PUSH_I16, 5 PUSH_I64, 6 PUSH_DBL, 7 PUSH_STR u16, 8 LOAD_LOCAL u16, 9 STORE_LOCAL u16, 10 LOAD_GLOBAL u16, 11 STORE_GLOBAL u16, 12 MK_LIST u16, 13 GET_INDEX, 14 SET_INDEX, 15 BIN u8(0..13: `+ - * / // % == != < > <= >= in **`，13=`**`), 16 UNARY u8(0 neg,1 pos,2 not), 17 JUMP u32, 18 JMP_IF_FALSE u32, 19 JMP_IF_TRUE u32, 20 TO_BOOL, 21 CALL_FUNC u16 fid u8 argc, 22 CALL_BUILTIN u16 nameStrIdx u8 argc, 23 METHOD u8(0 append,1 upper,2 lower,3 strip) u8 argc, 24 RETURN, 25 GET_ITER, 26 ITER_NEXT u32 endTarget, 27 DUP, 28 POP`。
- 编译规则（`tools/pycomp.py`，CPython `ast`）：模块级赋值目标（含顶层 if/for/while 体内的）→ 全局槽（按首次出现）；函数内参数 + 非全局赋值名 → 局部槽；函数名→函数表；`and/or` 短路后结果 0/1；`a=b=e` 用 DUP 存多目标；`for` → GET_ITER / ITER_NEXT / STORE / JUMP；`ITER_NEXT` 耗尽时弹掉迭代器并跳到 endTarget；`RETURN` 弹帧（`depth--; pm_uncharge(128)`）；函数末尾隐式 `PUSH_NONE; RETURN`。完整规范见 `tools/MINIPYB1_SPEC.md`。
- 与源码解释器同步的语法（本轮新增）：`pycomp.py` 的 `BINOPS` 加 `"**": 13`、`AST_BINOPS` 加 `ast.Pow: "**"`（`**=` 走 `c_augassign` 的 `AST_BINOPS` 自动支持）、`c_compare` 由「链式比较报 `chained comparison is not supported`」改为编译成 `and` 短路（逐比较 `BIN` + `JMP_IF_FALSE` 跳 land，land 处 `PUSH_I8 0`）；`tools/pyb_sim.py` 的 `BOPNAMES` 追加 `"**"`、`apply_bin` 补 `**`（int^int≥0 整数幂 / 其余 `**` 浮点）、BIN 越界检查 `bop >= 13` → `>= 14`。设备 `run_pyb` 的 `bops[]` 与检查 `bop >= 14` 同步。
- 运行时错误：`run_pyb` 内 `PyError{msg, 0}`（无行号表，line 固定 0）；语义/报错文本与源码解释器一致（含 IndexError/NameError/TypeError/RecursionError 等）。

### 12.7 模块与 import（`A:\MPYLIB`）

- 语法（Parser）：`import a, b as c` → `Stmt::S_IMPORT`（`impNames`/`impAs`）；`from mod import a, b as c` / `from mod import *` → `Stmt::S_FROM`（`op`=模块名、`impNames`/`impAs`）；模块名用 `parseDottedName()` 解析成 `a.b` 形式字符串，但**只支持单层**，含 `.` 时 `loadModule` 抛 `ImportError: dotted module name 'os.path' is not supported`。
- `loadModule(name, line)`（`Interp` 成员）：查 `mods` 缓存（`std::map<std::string, std::shared_ptr<PyModule>>`）→ 找文件：**脚本目录 `scriptDir`（`py_proc_entry` 由 `arg->path` 截到最后一个 `\`/`/`）→ `A:\MPYLIB\` → `B:\MPYLIB\`**，文件名 `<name>.py`（`vfs_resolve` + `vfs_exists`，大小写不敏感）→ `vfs_read_all` → `pm_charge(p, src.size()+512)` → `lexPy`/`Parser::parseProgram()`（语法错 → `ImportError: syntax error in module '<name>' (<msg>)`）→ 建 `PyModule{name, path, globals=make_shared<Scope>(nullptr), funcs}` 并**先登记进 `mods`**（处理模块间相互 import）→ 切 `curFuncs=&m->funcs`、`defScope=m->globals.get()` 执行模块顶层 → 恢复；失败 `mods.erase(name)` 并把错误包成 `ImportError: failed to load module '<name>' (<path>): <msg>`。找不到：`ImportError: module '<name>' not found (search: script dir, A:\MPYLIB\, B:\MPYLIB\)`。
- 执行语义：`S_IMPORT` 绑定 `模块名`（或 `as` 别名）到 `Value::mkmod(name)`（写入当前作用域 `sc->set`）；`S_FROM` 把模块函数复制进调用方当前函数表 `(*fm)[bind] = fi->second`（`PyFunc` 自带 `globals`/`funcMap` 指针，所以从别处调用仍在自己模块的作用域与函数表里跑），模块全局变量复制到当前作用域；`*` 复制全部函数与全局变量；找不到成员 → `ImportError: cannot import name '<nm>' from '<mod>'`。
- `eval` 分派：`E_METHOD`/`E_CALL` 接收者为 `V_MODULE` → `callModuleFunc(mod, name, args)`（模块 `funcs` 里找 → `callUser`；找不到但名字是全局变量 → `TypeError: '<name>' is not callable`；否则 `AttributeError: module '<mod>' has no attribute '<name>'`）；`E_ATTR`（`mod.attr` 非调用）→ `moduleAttr`：读模块 `globals->find(attr)`；是函数名但没调用 → `AttributeError: '<attr>' is a function; call it (module '<mod>')`；其它 → `AttributeError`。非模块对象的属性访问 → `AttributeError: cannot access attribute '<name>'`。
- **堆内存要点（实测）**：源码解释器每个 AST 节点 ≈130–180B（`std::shared_ptr<Expr>` + `std::string sval` + `vector args`），模块 AST 常驻进程（函数体要反复执行）：`heapq.py`≈43KB、`bisect.py`≈17KB、`os_path.py`≈35KB、`math.py` 十几 KB。启动后脚本可用堆 ≈214KB（`[HEAP] boot free=237KB`）；8 个模块同进程会耗尽 → `ERROR: out of memory (heap) free=... largest=...`（`py_proc_entry` 捕获 `std::bad_alloc`，不再 abort）。3 模块 + 脚本可稳定运行（实测堆最低 ~71KB）。`lexPy` 的词元容器**已从 `std::vector<Tok>` 改为 `std::deque<Tok>`**：vector 翻倍扩容需要「旧+新」连续块（模块解析时 `heap_caps_get_largest_free_block` 只有 ~86KB，`heapq`+`bisect` 之后解析 `os_path` 的 token 扩容直接 `bad_alloc`）；deque 分块增长后 `os_path` 词法成立（568 词元）。`heap_free()` 内建可用于脚本内自测堆余量。
- 移植模块在 `tools/mpylib/`（上传到 `A:\MPYLIB\`，共 20 个）：`math time os os_path random heapq bisect string operator errno stat keyword gc` + **`binascii base64 struct statistics fnmatch glob micropython`**，全部用 MiniPython 子集写成（函数体直接调用同名的解释器内建，如 `def sqrt(x): return sqrt(x)`——`E_CALL` 先查内建，故不递归）；`A:\MPYLIB\full\`（micropython-lib 完整源码树 436 文件 ≈1.36MB）已从设备删除，PC 端 `tools/mpylib/full/` 仍保留，不在 import 搜索路径里。上传工具：`tools/serial_put_dir.py`（平铺目录）与 `tools/serial_upload_tree.py`（递归目录，逐级 `MD` + 每文件 `RECV`，打印 SUMMARY 并在失败时列清单）。测试脚本在 `tools/mpytests/`（`t_import/t_fromstar/t_def/t_time/t_os/t_osrw/t_random/t_math2/t_misc/t_misc2/t_localmod` + `t_lib3a/t_lib3s/t_lib3b/t_lib3g/t_lib3t/t_lib3m/t_lib3u` 新模块 + 错误 `e1..e5` + 堆探针 `t_heap/t_heap2/t_step*/x1..x3`），对应 `tools/plan_*.txt` 与日志 `serial_import*.log`、`serial_mpylib_final.log`、`serial_heap*.log`、`serial_mpy3.log`；PC 预检 `python tools/mptest_pc.py`（把 `mpylib/*.py` 用 CPython 执行并注入设备内建，与标准库交叉校验，171 项全过）。
- **新模块要点（内存受限，源码模块 AST ≈20B/源码字节）**：`binascii.py`（1.2KB，`hexlify/unhexlify/b2a_hex/a2b_hex`，`_HEXD`/`_HEXU` 两个查找串代替位运算）、`base64.py`（1.9KB，`b64encode/b64decode/urlsafe_b64encode/urlsafe_b64decode`）、`struct.py`（**紧凑版 3.4KB**，`pack(fmt,values)/unpack(fmt,data)/calcsize(fmt)`；没有 `*args` 所以值用列表传，fmt `<`/`>` + `b B h H i I q Q x`，`q/Q` 用 `pack_i64` 打包、解包时最高字节按有符号字节乘 2^56（避免 2^63 溢出），`i/h/b` 补码符号扩展；**不支持浮点格式**；初版 5.1KB 版本在 REPL 里 `import struct` 直接把堆吃穿 → `abort()` 重启（`serial_mpy3a.log` 前部），压缩后正常）、`statistics.py`（2.0KB，`sum/sorted_asc/mean/median/mode/pvariance/variance/pstdev/stdev`）、`fnmatch.py`（2.4KB，`fnmatch` 内部 `lower()` 比较→大小写不敏感、`fnmatchcase`、`filter`；`_match()` 递归处理 `* ? [a-z] [!x]`，递归深度受解释器 64 层限制）、`glob.py`（1.0KB，自己数最后一个 `/`/`\` 做前缀切分，`glob(pattern)` 只对最后一段通配，`os.listdir` + `fnmatch.fnmatch`）、`micropython.py`（1.0KB，`const/mem_info/qstr_info/opt_level/...` 占位；`mem_info()` 打印 `stack: 0` / `GC: total: ... used: ... free: ...`，数据来自 `heap_total()/heap_free()`）、`time.py` 新增 `gmtime/localtime/mktime/strftime`（Howard Hinnant 的 civil↔days 算法，`//`、`%` 用 MiniPython 的向下取整语义；`_from_secs()` 先 `int(secs)`——`time()` 内建返回带小数的 double，不取整会把小数秒带进 `%S`（实测 `00:00:27.2293`）；返回 8 元素列表无 tuple；`%w` 按 C 惯例 `(t[6]+1)%7`）、`math.py` 新增 `factorial/comb/perm/gcd/lcm/prod/fsum`。

### 12.8 图形模式与 `gfx_*`（帧缓冲 240×135 RGB565）

- **帧缓冲**：`g_screen.fb()` 为 240×135 `uint16_t` RGB565（`fbBytes()=64800`）；文本模式与图形模式共用 `_cells`（30×17）。`gfx_mode(0/1)` 走 `Screen::setMode()`：进图形模式会先把文本画面 `renderText()` 合成进 fb 再 `clearFb(0)`；回文本模式 `commit()`（`renderText()` + `flush()`）。`setupinfo` 的 `display_mode` 决定开机模式；脚本可随时切。
- **`gfx_sphere(cx,cy,r,rot)` 算法**：对包围盒内像素：`dx=x-cx,dy=y-cy,d2=dx²+dy²`；球外跳过；`nz=sqrtf(R²-d2)/R`，`nx=dx/R,ny=dy/R`；轴倾角 `ct=0.9393727f, st=0.3428978f`：`ny2=ny*ct+nz*st, nz2=nz*ct-ny*st`；`lat=asinf(ny2)`、`lon=atan2f(nx,nz2)+rot`（warp 到 `[0,2π)`）；`tx=(int)(lon/2π*tw)`、`ty=(int)((1-(lat+π/2)/π)*th)`；`c=tex[ty*tw+tx]`；光照 `ndl=nx*lx+ny*ly+nz*lz`（<0 取 0），`sh=0.22+0.9*ndl`，各通道乘 `sh` 截断（r5≤31,g6≤63,b5≤31）后写 `drawPixel`。
- **逐像素缓存（性能关键）**：球面坐标/光照只依赖 `(cx,cy,r,纹理)`，与 `rot` 无关；首次 `gfx_sphere` 建两张表（包围盒像素）：`s_sph_idx`（`ty*tw+tx0`，球外 `0xFFFF`）与 `s_sph_shade`（`sh` 量化 0..255）；之后每帧只算 `k = (long long)(rot/2π*tw) % tw`，逐像素 `tx=(tx0+k)%tw`、查纹理、整数乘 `s8>>8` 写 fb。缓存校验 `(s_sph_ver==s_gfx_tex_ver && cx/cy/r/tw/th 相同 && 尺寸相同)`；`gfx_tex` 改纹理或 `py_proc_entry` 换脚本时释放（`swap` 空 vector）。建表前用 `esp_get_free_heap_size() >= np*3+16384` 检查，不够就不建缓存、退回逐像素直算（不报错、不崩溃）。R=56 时包围盒 113×113=12,769 px → 缓存 ≈38KB（idx 25.5KB + shade 12.7KB）。
- **实测性能（`A:\EARTH.PY`，COM4）**：纹理构建 72×36 ASCII 地图→RGB565→`gfx_tex` 在解释器里逐像素拼串 ≈**709–768ms**（一次性；每行 `sleep_ms(1)` 让出防看门狗）；球体像素 9,845。**直算**：`render_us 53969`（≈5.5µs/px，含 `asinf/atan2f`）、`flush_us 15670`、`frame_us 69639` → **14 fps**。**缓存（源码解释）**：`render_us 9862`（≈1.0µs/px）、`flush_us 15675`、`frame_us 25537` → **39 fps**。**缓存（MINIPYB1 字节码）**：`render_us 7931–8209`、`flush_us 15593–15666`、`frame_us 23597–23803` → **42 fps**（交互 203 帧/5s，`frame_us 23269`）。（清屏+星≈3ms、球面≈5–7ms、文字+`pushImage` 64.8KB≈15.7ms；纯刷新上限≈64fps）。脚本 0.5s 窗口用 `ticks_us()` 计算并更新 `FPS n`（`gfx_text`，65535 白字）。
- **`A:\EARTH.PY` 用字节码**：源码 `earth.py` 7,064B 的 AST ≈133KB（解析后脚本起始 `heap_free` 只剩 71KB），加纹理 5KB 与球面缓存 38KB 后余量很小，多轮运行堆碎片化后会在解析/缓存时 `ERROR: out of memory (heap) free=203180 largest=98292`（`serial_earth_lower.log`）；改为 `tools/apps/earth.py` 经 `python tools/pycomp.py tools/apps/earth.py` 编译成 `tools/apps/earth.pyb`（4,733B，741 指令 / 67 字符串 / 4 全局 / 5 函数），上传为 `A:\EARTH.PY`（`py_proc_entry` 按 `MINIPYB1` 头走 `run_pyb`，内存 ~10KB）。`pycomp.py` 的 `BUILTINS` 已补 `gfx_*/getkey/scr_*/ticks_*/sleep_*/数学/os/heap_*` 名字（否则会被当用户函数编译失败）。缓存检查也从「总空闲 ≥ np*3+16KB」加严为同时要求「最大连续块 ≥ np*2+8KB」（`heap_caps_get_largest_free_block`），否则退回直算不抛 `bad_alloc`。
- **脚本侧约束**：图形模式下 `print`/`term` 输出会 `putCell` 画到 fb（文本字符以 8×7 点阵盖在画面上），所以 `earth.py` 把统计结果留到 `gfx_mode(0)` 后再打印；主循环每帧 `sleep_ms(1)` 让 idle 任务喂看门狗（80 帧循环不加会触发 5s `task_wdt` 重启，实测见 `serial_earth2.log`）；`EARTH test` 结束时用 `gfx_get` 采样 30×17（每 8px 格中心）成 ASCII 画（`.`/`#`/`*`/空格），采样包含 `FPS`/底栏文字所以角落会有 `*`/`#` 噪点。`A:\dev\screen`/`A:\dev\fb` 文件接口仍可用但只适合一次性整帧写（`write_text("A:\dev\fb", 64800B)` 会永久计费 64800B，默认 `mem:60KB` 直接 OOM）。

- **3D 迷宫渲染（`gfx_maze_map` / `gfx_maze`，`src/interp_py.cpp` 的 `mazeRender()`）**：`gfx_maze_map(map,w,h)` 把 `w*h` 字节拷进 `s_maze_map`（`'0'`/空格/`'.'` 视为通路，其余为墙；越界格当墙）。`gfx_maze(cx,cy,ang,pitch)`：
  - 纹理：`gfx_tex` 设过就用它（`tw,th = s_gfx_tex_w/h`，单级），否则用内置砖墙 `s_maze_deftex`（32×32）+ **mip 两级** `s_maze_mip1[16*16]`、`s_maze_mip2[8*8]`（`mazeMakeDefTex()`：16×16 砖、奇数砖行错 8px、`by<2 || bx<2` 为砖缝 94/84/72、砖面 `122+v / 100+v / 80+v` 其中 `v=(bid*5)&15` **每块砖固定**（砖内恒定，不做逐像素噪声——噪声会随相机逐帧跳变）、砖面内 `d=14-by` 的平滑上亮下暗；mip1 = 2×2 平均、mip2 = 2×2 平均 mip1，用 `mazePk()` 打包）。
  - 背景：先按行填竖直渐变（天花板 `10..26 / 14..34 / 28..56`、地板 `46..18 / 38..14 / 30..10`），`horizon = H*0.5 + pitch` 钳到 `[1, H-2]`（脚本传 `pitch=0`：地平线一旦随帧移动，分类 `y<horizon` 会让那一整行在两种颜色间来回切，视觉上就是整屏闪）。
  - 每列 `x`：`camX = 2*x/W - 1`，`rdx = cos(ang) - sin(ang)*0.66*camX`、`rdy = sin(ang) + cos(ang)*0.66*camX`（平面向量 = 方向向量旋转 90°×0.66 → 水平 FOV ≈66°）；DDA（最多 96 步，出界或撞墙即停）得 `perp`（`sdx-ddx` / `sdy-ddy`，下限 0.02）；`lineH = H/perp`（上限 6H）；`ytop = horizon - lineH/2`；**柔和遮光** `sh = clamp(1.25 - perp*0.26, 0.40, 1.0)`，`side==1`（Y 向墙）再 `*0.88`（旧值是 1.55-0.42p / 0.18 / 0.72 —— 远处压到近黑 + 硬边对比在移动时最闪）；`s8=(int)(sh*256)`；`wallX` 取 `cy+perp*rdy`（X 向墙）/ `cx+perp*rdx`（Y 向墙）的小数部分 → `tx`，并按 `(side==0 && rdx>0)`/`(side==1 && rdy<0)` 翻转；
  - **mip 混合**（仅内置纹理）：`lod = clamp((perp-1)*1.25, 0, 2)`，`li=min((int)lod,1)`、`wb=frac(lod)*256`，列 A/B 取 (32,16) 或 (16,8)；**混合带收窄** `wb<40 → 单采样 A`、`wb>216 → 改用 B 并 wb=0`（省掉约 40% 双采样），其余在 `BIN`（内层分两个循环：单采样循环 / 双采样混合循环，`ia=256-wb`）；纵向用归一化 `vn=(ys-ytop)/lineH` 每行 `+1/lineH`，`tyA=(int)(vn*hA)`、`tyB=(int)(vn*hB)`；各通道 `(((c>>11)&31)*s8)>>8` 截断后直接写 `fb[y*W+x]`（不逐像素调 `drawPixel`）。
  - 实测（缓存好时）：`render_us ≈7.7–8.7ms`（约 21,000 个墙像素；mip 单级版 10.4ms，混合带收窄后 8.7ms，改前非 mip 版 6.1ms）、`flush_us ≈15.1–16.0ms`、`frame_us ≈23.8–24.1ms` → **41–42 fps**（`serial_maze7.log`/`serial_maze8.log`）。
  - `py_proc_entry`/`repl_proc_entry` 进入时释放 `s_maze_map`（与 `s_gfx_tex`/球面缓存同处），所以换脚本不会留旧网格。
- **`A:\MAZE.PY`（源码 `tools/apps/maze.py`，4,912B 字节码 / 1,428 指令 / 47 字符串 / 4 全局 / 8 函数）**：`build_maze(cells)` 递归回溯（`cells=10` → 21×21 墙网格：奇数格=房间、偶数格=墙，房间格自身 0/1 兼作 visited 标记，`stack` 预分配 `cells*cells` 个槽 + `sp` 栈顶）→ 用 `join(row)`/`join(rows)` 拼成 `map` 字符串；`pick_dir(maze,gw,cells,ci,cj,in_d)` 查 4 个方向通路（读字符串 `'0'`），优先直行（`rnd(4) != 0`）、否则随机转弯、死角返回来向的反向（`rev_dir()`，因为字节码编译器不支持 `^`）；`dir_angle(d)` → 0/π/π2/−π2。主循环（`run()`）：`dt` 由 `ticks_us()` 实测（钳 1–60ms），视角按 **2.6 rad/s** 把 `ang` 追向 `heading`（差值先归一到 (−π,π]），`u += 0.75*dt` 沿相邻格中心连线滑动（`u>=1` 时 `cur=nxt` 并选下一格）；**`pitch = 0.0`**（去掉了原来的 `sin(phase)*1.6` 上下浮动）；每帧 `gfx_maze(px,py,ang,pitch)` + HUD 文字 + `gfx_flush()` + `sleep_ms(1)`；交互模式 `getkey()` 任意键退出，`test` 模式固定 60 帧、固定种子 20240917、结束时 `sample_art()` 用 `gfx_get` 采 30×17（`.`=天花板/蓝、`#`=墙、`,`=地面/暗部）并打印统计。**注意**：采样画是最后一帧，相机正好停在墙前时整屏都是 `#`（正常——`tools/mz_probe.py` 会打印地图 + 末帧相机坐标 + 各列 `perp` 复核，如 `cam 1.500 3.272 ang 1.571`、`perp min 0.728 max 0.728` → `lineH 185>135` 全屏墙）；要看透视几何本身用定点脚本 `tools/mpytests/mz_fixed.py`（7×7 固定地图、固定相机、`pitch=0`，`A:\MPYT\mz_fixed.py`，输出 `mx ray px 20894` + 走廊透视画）。

内存计费点：源码+512；字符串字面量/结果 >24B 计其长度；列表创建 32+8*n；append 32；函数调用 128；输入行 >24B；read_text >24B；模块加载 `src.size()+512`（软计费，不反映 AST 堆实耗）；不回收（进程回收时统一清零）——这是“软分配”近似。

### 12.9 交互式终端 `REPL`（`repl_proc_entry`，`src/interp_py.cpp`）

- 入口：shell 内置 `REPL`（`runRepl`：`proc_spawn("REPL.EXE","builtin",128,repl_proc_entry,nullptr,24576,true)`）或 `PYEDIT` 的 **Ctrl+T**（IDE 里 `term_set_sink` 捕获后 `shell_exec_line("REPL")`）。
- 读行 `replReadLine(p,std::string&)`：`kbd_get(50ms)` 循环；`KC_CHAR`+`KM_CTRL`：`d`=EOF（行空时返回 2；行非空忽略）、`c`=打印 `^C\n` 返回 0；可打印字符 `0x20..0x7E`（≤240B）写入并 `term_putc` 回显；Enter 回显 `\n` 返回 1；Backspace 回显 `\b \b`；`KC_UP/DOWN` 历史（`s_replHist` ≤32 条，用 `\b \b` 擦行后回显）。`proc_check_kill(p)` 每轮调用。
- 续行：`replLineContinues(s)` = 去掉尾部空白后以 `:` 或 `\` 结尾。首行之后循环读 `... ` 续行，空行结束一块，Ctrl+C 丢弃整块。多行源拼成 `src` 后 `lexPy`+`Parser`（内层作用域释放 token 表）→ `prog`。
- 执行：`prog.size()==1 && prog[0]->kind==Stmt::S_EXPR` 时 `in.eval(expr,&in.globals)`，返回值非 `V_NONE` 则打印 `toStr(v)`（列表显示 `[1, a, 2.5]`）；否则 `in.execBlock(prog,&in.globals)`。`Interp` 在整个会话里存活：变量、`def` 函数（进 `in.funcs`，`curFuncs=&in.funcs`、`defScope=&in.globals`）、`import` 模块（`in.mods`）跨行持久；`in.scriptDir="A:\\"`（import 查找：A:\ → A:\MPYLIB\ → B:\MPYLIB\）。
- 错误：`PyError` → 红字 `ERROR: <msg> (line N)`（行号是本次输入块内的行号）；`std::bad_alloc` → `ERROR: out of memory (heap) free=%u largest=%u`；都不退出 REPL。
- 退出：Ctrl+D（空行）或输入 `exit`/`exit()`/`quit`/`quit()`；返回前 `term_flush()`、返回 0。
- 计费：每行 `pm_charge(p, src.size()+256)`，执行完 `pm_uncharge` 同额（净零，避免长会话累积把 128KB 申明上限耗光）；图形纹理/球面缓存进入时释放（与 `py_proc_entry` 相同）。
- 实测（`serial_repl.log`、`serial_ide3.log`）：`x = 5 + 3`→`x`→`8`、`print("hi", x * 2)`→`hi 16`、`def f(a, b=10):`+`    return a + b`→（空行）→`f(1)`→`11`、`[1, 2, 3]`→`[1, 2, 3]`、`import math`→`math.sqrt(16)`→`4`、`1/0`→`ERROR: division by zero (line 1)`；PYEDIT Ctrl+T 里 `a = 6`→`a * 7`→`42`→`print("in term")`→`in term`→Ctrl+D 回面板。

---

## 13. MiniC++ 编译器与 VM（compiler）

### 13.0 编译器本体：SD 上的独立可执行文件（`B:\BIN\CC.PY`）

- `shell.cpp::runCC` 顺序：`B:\BIN\CC.PY` → `A:\BIN\CC.PY`（存在且是文件则 `runFile(cp, "<源文件> [更多参数]")` 运行它，源码参数原样放进 `ARGV[1]`）→ 都没有才退回固件内置原生编译器 `cc_proc_entry`（`src/compiler.cpp`）。
- `tools/cc_mini.py`（≈2740 行，MiniPython 子集，声明 `# minver:1.0 mem:1024KB`）是编译器本体：`lexCpp`/`CppParser`/`CodeGen`/`stripExtToExe`/`parse_exe_decl` 的 MiniPython 移植，并增加了标准库内建调用与 include-once；`tools/cc_test.py` **74 项 + 55/55 操作码覆盖**且与旧编译器逐字节输出一致（`--compare`）。`tools/vm_sim.py` 是 MINIEXE1 的 PC 参考 VM（55 条 opcode）；`tools/mini_shim.py` 是 MiniPython 的 PC 运行 shim；`tools/cc_lint.py` 静态检查只用 MiniPython 子集；`tools/cctests/`、`tools/cclib/` 为测试语料。
- **设备上以 MINIPYB1 预编译字节码运行**：源码解释器的 `lexPy` 会把整个脚本编成 `vector<Tok>`（≈56B/词元、~15k 词元）+ 全量 AST（~100–150B/节点），64KB 编译器脚本要 ~2MB 内存，超过 ESP32-S3 的 ~237KB 堆 → `operator new` abort。因此 PC 端 `tools/pycomp.py cc_mini.py` 生成 **37,902B** 的 `cc_mini.pyb`（**10,324 条静态指令 / 340 字符串 / 138 全局槽 / 129 函数**；全局槽 0 固定为 `ARGV`），**以文件 `B:\BIN\CC.PY` 上传**（`py_proc_entry` 嗅探前 8 字节 `MINIPYB1` 走 `run_pyb()`，否则走源码解释；扩展名仍是 `.PY`，因为 shell 只认 `.EXE/.PY/.BAT`）。`ARGV` 由 `setupArgv()` 写进 `in.globals`，`run_pyb()` 把它装进 `globals[0]`。
- `tools/serial_put.py`（配合 shell `RECV`）上传文件：`CC.PY` ← `tools/devfiles/BIN/CC.PY`（= `cc_mini.pyb`）；标准库头 `B:\LIB\*.H`（IOSTREAM/CSTDIO/CMATH/ALGORITHM/MINILIB/CSTRING/STRING/CCTYPE/CSTDLIB/CTIME/CLIMITS/CASSERT/CSTDINT/CFLOAT/NUMERIC）← `tools/devfiles/LIB/`；`B:\TESTS\` ← `tools/devfiles/TESTS/`（ISA/STD_*/STD_BAD*/STD_FALLBACK 等）。注意 `serial_put.py` 的 `[log]` 参数**不要传要上传的本地文件本身**（日志是追加写，会把文件尾部写坏）。
- **预处理 `#include`**（`pycomp`/`cc_mini.py` 的 `preprocess`）：行首 `#include <NAME>` / `#include "name"`：先按顺序找**真实文件**（`"..."`：源文件目录及 `+".H"`；`<...>`：**若名字以 `.h` 结尾先试 C 前缀头** `B:\LIB\c<name>`、`A:\LIB\c<name>`，再 `B:\LIB\<name>` / `B:\LIB\<name>.H`、`A:\LIB\...`，即 `<string.h>`→`CSTRING.H` 而 `<string>`→`STRING.H`；大小写不敏感（VFS）），找到就展开并记入 include-once 列表（小写化候选路径，同一文件只展开一次）；都找不到且名字在 `BUILTIN_HDRS`（`iostream string cstdio cstdlib cmath cstring cctype ctime climits cassert cstdint stdio.h stdlib.h string.h math.h ctype.h time.h limits.h assert.h stdint.h algorithm vector std.h`）里 → 忽略（兼容没有库文件的旧环境）；否则报 `Compile error: include file not found: NAME`；嵌套深度上限 8；行号按展开后的文本计。标准库头在 `B:\LIB\`（源：`tools/devfiles/LIB/`）：`IOSTREAM.H`、`CSTDIO.H`、`CMATH.H`、`ALGORITHM.H`、`MINILIB.H`、`CSTRING.H`、`STRING.H`、`CCTYPE.H`、`CSTDLIB.H`、`CTIME.H`、`CLIMITS.H`、`CASSERT.H`、`CSTDINT.H`（内容见 §13.4/§13.5）。
- 成功打印 `Compiled <srcBase> -> <dstBase> (<n> bytes)`（dst = 源文件同目录，最后一个 `.` 换成 `.EXE` / 无点追加 `.EXE`）；失败 `error("Compile error: ... (source line N)")` → 设备显示 `ERROR: Compile error: ... (source line N) (line 0)`（字节码无行号表）。
- **设备内存**：MiniPython 的每个 list 元素/值槽在 C++ 里是 `Value`（**现 80B**：enum+sub+pad 8 + union{i/d/rg.r1..r3} 24 + string32 + shared_ptr16；早期 96B），所以 cc_mini 的全局/局部/EX 节点池/词法环等并行表在设备上很贵。实测踩坑：`lx_token` 最初每支 token 分支以 `continue` 结束（在 `while 1:` 里等于重新进词法循环），一次调用把**整个剩余源文件**塞进"16 词元环"（5 个列表各扩到 512 槽 ≈ 246KB，加上压缩副本 ~200KB）→ 设备 `operator new` 失败 abort；修正为 `return` 后峰值从 ~600KB 降到 ~110KB。另外 `bb_get()` 用后释放、变量表 5→3 列表（打包 flags/size+slot）、表达式池 8→5 列表、`TYPEWORDS` 改字符串、`TK_D` 取消（double 以 `pack_double` 存在 `TK_S`）、代码块 `CCH=64`（`em`/`setb` 拼接 >24B 产生软计费峰值 ~195KB，仍远低于 `mem:1024KB`）。`pyb_sim.py --heap`/`cc_heap.py` 是可复用的堆估算工具（`VALUE=80`）。**第二次优化（新标准库后）**：(a) 6 个函数表 `FLINE/FPARAM0/FBODYP/FBODYL/FENTER/FSLOTS` 合并为一个 `FINT` list（每函数 6 int：line/param0/bodyP/bodyL/enter/slots，访问 `FINT[fid*6+k]`），43 函数时从 6×cap128(≈61KB) 降到 1×cap512(≈41KB)；(b) **未用函数剔除**：driver 只从 `main` 出发按 `FUQQ` 工作队列生成可达函数体，其余函数只发 stub（`PUSH_I64 0; RET`，`slots=0`）→ 含多个头文件时 EXE 明显变小（`STD_STR2` 4979→3956B、`STD_ALGO` 1711→1673B、`ISA` 2166→2132B）且代码/字符串表/EX 池都省。峰值估算：`STD_STR2`（4 头 36 函数）≈173KB、`STD_LIB2`（6 头 20 函数）≈159KB、`STD_CHDR`（6 头 30 函数，C 前缀解析）≈164KB；**合计 >约 40 个函数的头文件组合**（旧规则下 `<string.h>` 还会连带 STRING.H 的 12 个）可能超过编译期约 175KB 可用堆 → 设备报 `ERROR: out of memory (heap) free=... largest=...`（`serial_std2a.log` 实测 6 头 43 函数命中，改规则后 30 函数通过）。
- **watchdog**：`run_pyb` 主循环每 8192 条指令 `vTaskDelay(1)` 一次（`wdtCnt`），否则长时间编译会饿死 idle 任务触发 5s 任务看门狗（实测 25s 等待内的 `ISA.CPP` 编译被 WDT 重启）。完整编译 `STD_TEST.CPP` 约 12s 内、`ISA.CPP` 约 30s 内（含串口等待）；`MEM` 实测 `HEAP min-free 116KB`。
- **第三次瘦身（标准库扩展 3 后，`bb_add` 块拼接，全局 `BCTL`）**：原 `bb_add(ch)` 把 1-4 字符小块攒进 ≤24 字符的 `BCT` 字符串后**每 24 字符就 push 一个列表元素**（`Value` 80B + 长串数据），7.4KB 源码的拼装缓冲要 ~440 条 ≈ 50KB（`pyb_sim --heap` 里 `global#129 BBUF` 一项就 42%）；改成小块攒进 `BCT`（≤24 字符拼接不计费）→ 满 24 字符塞 `BCTL` → `BCTL` 满 4 块（≈96 字符）`join` 成一个大条目放进 `BBUF`：7.4KB 源降到 ~77 条 ≈ 14KB，`STD_MANY` 峰值 167,857→141,390B、`NUM5` 117,015→108,584B、`STD_LIB2` 142KB（`charge_peak` 746KB→765KB，与旧方案同量级）。踩坑两则：(a) `BCTL` 必须在模块顶层声明（否则被当局部量，`pycomp` 报 `unknown method 'append'`）；(b) `BBUF.append(join(BCTL))` 这种"方法实参里嵌调用"的写法在 pyb 编译里出错（`ERROR: unknown method 'append' (line 0)`，pyb_sim 的 METHOD 分派问题），已改为先 `j = join(BCTL)` 再 `BBUF.append(j)`。**最新峰值**（`cc_heap.py`）：`NUM1` 94KB、`NUM2` 90KB、`NUM3` 101KB、`NUM4` 110KB、`NUM5` 109KB、`STD_LIB3` 117KB、`STD_LIB5` 119KB、`STD_LIB4` 125KB、`STD_STR2` 136KB（**上列在 WiFi 固件上全部编过**）、`STD_MANY` 141KB / `STD_LIB2` 142KB / `STD_ALL` 179KB（仍 OOM）。`cc_devcheck.py` 四个基线源 src vs pyb 输出逐字节一致（哈希与改前相同），`cc_test.py --compare` 74/74、55/55 opcode。

### 13.1 编译器流水线（`cc_proc_entry`）

1. `vfs_read_all(source)`；声明 `ExeDecl decl = parse_exe_decl(src.substr(0, 512))`。
2. `lexCpp(src)`：忽略 `//`、`/* */`；行首 `#` 整行忽略（`#include` 等）；字符串/字符字面量转义；数字（整数/浮点、u/l 后缀忽略）；标识符；双字符运算符 `== != <= >= && || ++ -- += -= *= /= %= << >> ::`；单字符 `+-*/%<>=(){}[];,.?:!&`。
3. `CppParser::parseProgram()`（`using ...;` 跳过；顶层必须是类型开头）：
   - 解析类型说明 `parseTypeSpec`：类型词 `int long short char bool unsigned signed float double auto size_t void string const static inline constexpr mutable volatile register extern`，支持 `std::string`；类型后 `*`/`&` 只用于判定字符串（`char*`/`string`）或忽略（数值指针按值拷贝）；`void` 且无 `*`/`string` → `isVoid`。
   - 函数：`类型 名 (参数列表) { 块 }`（`)` 后是 `;` 则为原型跳过；`const`/`noexcept` 忽略）；参数为 `类型 [名]`，数组参数 `[N]` 跳过。
   - 全局声明：`parseDeclList` 支持 `a, b=1`、数组 `int a[5]`（大小必须整数数字面量，1..1024）、数组 `{...}` 初始化列表、标量 `= 表达式`。
   - 语句 `parseStmt`：块、`if/else`、`while`、`for(init;cond;step)`（init 可为声明/表达式/空）、`return [expr]`、`break`、`continue`、空语句、`cout`/`std::cout << ...;`、`cin`/`std::cin >> ...;`、声明、表达式语句。
   - `cout` 链：`<<` 后若 `endl`/`std::endl` 记 endl，否则 `parseExpr()`；表达式语法不含 `<<`/`>>`，所以解析会在下一个 `<<` 停下。
   - `cin` 链：`>>` 目标为 `IDENT` 或 `IDENT[index]`；目标类型在代码生成时决定读 int 还是 string。
   - 表达式 `parseAssign`（右结合 `=`；`+= -= *= /= %=` 仅 IDENT 目标）→ `parseTernary`（`?:` 右结合 else 分支）→ `||` → `&&` → 比较 → `+ -` → `* / %` → 一元（`- + !` 与前缀 `++ --`，前缀自增仅 IDENT）→ 后缀（`[index]`（基必须 IDENT 数组）、`(args)`（被调必须 IDENT）、后缀 `++ --` 仅 IDENT）→ 原子（数字/字符字面量/字符串/标识符/`true false nullptr NULL`/`(expr)`）。
   - 不支持类/struct/模板/异常/lambda/switch/逗号表达式/位运算/多维数组；`static_cast` 等不识别（会报未知函数或语法错）。
4. `CodeGen`：
   - 全局变量先分配槽位：`VarInfo{isStr,isArray,size,isGlobal,slot}`；数组占 `size` 个槽；`globals` map；`funcId` map 按 `parseProgram` 顺序建立（所以**函数定义顺序无关**，支持递归与后定义前调用）。
   - 代码布局：`[全局初始化片段] [CALL main; HALT] [各函数体...]`；`CALL` 的 funcId 先占位后回填 `mainId`；没有 `main` 抛 `CError{"no int main() function found"}`。
   - 全局初始化：数组 `{...}` → 对每个元素 `PUSH_I64 idx; genExpr(val); ST_ARR_GLOBAL base`；标量初始化 `genExpr; ST_GLOBAL`；字符串全局无初始化时写空串；数组无初始化保持 0。
   - 函数：`rt.entry=here()`；新作用域栈；参数占 0..n-1 槽（按声明顺序）；`genStmt(body)`；末尾自动补 `PUSH_I64 0; RET`；`rt.slots=maxSlot`。
   - 局部声明 `genDecl`：分配 `size` 个连续槽（`nextSlot` 递增，`maxSlot` 记录）；数组初始化逐元素 `PUSH idx; val; ST_ARR_LOCAL`；标量 `expr; ST_LOCAL`；字符串无初始化写空串。
   - 槽位上限（两套编译器一致，cc_mini.py 同阈值）：单数组 ≤1024 元素；**函数局部槽 ≤2048**（`nextSlot/maxSlot > 2048` → `too many local slots` / `function too many locals`）；全局槽 ≤4000（`too many global variables`）。历史值 1000/1024 导致 `int a[1000]` 这类常见数组加几个局部变量就报 `too many local slots`，已提高；VM `OP_CALL` 在执行前按槽位计费（slots>64 时 `pm_charge(slots*8)`），`locals.assign` 失败 `catch (std::bad_alloc &)` → `Runtime error: out of memory`（不再 abort）。
   - 语句：`BLOCK` 作用域 push/pop（槽位不复用）；`IF`/`WHILE`/`FOR` 跳转与 `LoopCtx{breaks,conts,contKnown,contTarget}` 回填（`while` continue 回条件起点；`for` continue 回 step 起点，step 在 body 后生成并 patch）；`RETURN` 无表达式压 0；`COUT` 每项 `PRINT`/`PRINTNL`；`CIN` 读值后存槽位（数组元素先算下标再 `READ_INT/STR` + `ST_ARR`）；`EXPR` 生成后 `POP`。
   - 表达式：`NUM_I`→PUSH_I64；`NUM_D`→PUSH_DBL；`STR`→PUSH_STR + 字符串表索引；`IDENT`→LD_LOCAL/GLOBAL（数组名直接使用报错）；`UNARY`→NEG/NOT；`BIN`→`&&/||` 展开为跳转序列（返回 0/1），其余两操作数 + 指令；`ASSIGN`：IDENT → `genExpr; DUP; ST_*`（表达式值为新值）；INDEX → 先下标再值，`ST_ARR_*_KEEP`（弹栈值/下标，存后把值压回）；`AUG`：仅 IDENT，`LD; genExpr; 运算; DUP; ST`；`TERNARY`：JZ/JMP；`CALL`：先查 `funcId`（用户函数，同名优先），查不到再走 `genBuiltinCall`：`printf`(1..8 参数)→`OP_PRINTF argc`；`sqrt…log10`→`OP_MATH1 fn`；`pow/fmod/atan2`→`OP_MATH2 fn`；`getchar`→`OP_GETCHAR`；`readline`→`OP_READLINE`；`sort/reverse(arr,n)`→`OP_ASORT/OP_AREV u8 kind u16 base`；`find(arr,n,key)`→`OP_AFIND`（数组实参不求值，必须是当前作用域的数组名；参数个数/实参类型不对在编译期报错）；`INDEX`：下标 + `LD_ARR_*`；`INC`：前缀 `LD; PUSH 1; ADD/SUB; DUP; ST`，后缀 `LD; LD; PUSH 1; ADD/SUB; ST`（仅 IDENT）。
   - 编译错误统一 `CError{msg,line}`；`cc_proc_entry` 红字 `Compile error: %s (line %d)` 返回 1。
5. 序列化（`out`）：
   ```
   "MINIEXE1\n"
   snprintf("minver:%.2f\nmem:%dKB\nDATA\n", decl.minver, decl.mem_kb)
   u32 nStr;  { u32 len; bytes... } * nStr
   u32 nGlobals           // 所有全局槽位数（数组 size 计入）
   u32 nFuncs; { u32 entryPC; u32 frameSlots } * nFuncs
   u32 codeLen; code bytes
   ```
   （全部小端；`strings` 即 `cg.strings`）。`dst = stripExtToExe(arg->path)`（最后一个 `.` 换成 `.EXE`；无点则追加 `.EXE`）；`vfs_write_all`；成功打印 `Compiled <src> -> <dst> (<n> bytes)`；CC 声明固定 `CC_MEM_KB=192`、栈 16384（`runCC` 启动）。
6. 计费：源码 + tokens*24 + 1024；`code*2 + strings*32 + 512`；输出 `out.size()`。

### 13.2 字节码 ISA（`enum Op : uint8_t`，1..55）

| 值 | 名称 | 操作数 | 栈/行为 |
|---|---|---|---|
| 1 | `PUSH_I64` | i64 LE（8B） | 压整数 |
| 2 | `PUSH_DBL` | double LE（8B） | 压浮点 |
| 3 | `PUSH_STR` | u32 字符串索引 | 压字符串（>24B 计费） |
| 4/5 | `LD_LOCAL` / `ST_LOCAL` | u16 槽位 | 读/写当前帧局部（ST 弹栈） |
| 6/7 | `LD_GLOBAL` / `ST_GLOBAL` | u16 槽位 | 读/写全局 |
| 8 | `LD_ARR_LOCAL` | u16 基槽 | 弹下标，压局部数组元素 |
| 9 | `ST_ARR_LOCAL` | u16 基槽 | 弹值、弹下标，写入（不保留值） |
| 10 | `ST_ARR_LOCAL_KEEP` | u16 基槽 | 同上，写完把值压回（赋值表达式值） |
| 11 | `LD_ARR_GLOBAL` | u16 基槽 | 全局数组读 |
| 12/13 | `ST_ARR_GLOBAL` / `ST_ARR_GLOBAL_KEEP` | u16 基槽 | 全局数组写 / 保留值 |
| 14–19 | `ADD SUB MUL DIV MOD` / `NEG` | 无 | 见下；`ADD` 同时支持字符串拼接与数值加；`DIV` 两整数整除则返回整数，否则 double；`MOD` 仅整数；`NEG` 数值取负 |
| 20 | `NOT` | 无 | 真值取反 → 0/1 |
| 21–26 | `EQ NE LT GT LE GE` | 无 | 字符串或数值比较 → 0/1 |
| 27–29 | `JMP JZ JNZ` | u32 绝对目标 | JZ/JNZ 弹栈按真值跳 |
| 30 | `CALL` | u16 funcId + u8 argc | 从值栈弹出 argc 个参数（逆序装入局部 0..argc-1），压帧，跳到 entryPC；栈深度 ≤32；新帧槽位初始化为 int 0 |
| 31 | `RET` | 无 | 弹值；无帧报错；弹帧后把返回值压栈并跳回 retPC |
| 32/33 | `DUP` / `POP` | 无 | 复制栈顶 / 丢弃栈顶 |
| 34 | `PRINT` | 无 | 弹值：int `%lld`、double `%g`、string 原样输出（`term_putc`，不自动 flush） |
| 35 | `PRINTNL` | 无 | 换行 + `term_flush()` |
| 36/37 | `READ_INT` / `READ_STR` | 无 | 读输入下一个 token，压 int/string（行输入见 §13.3） |
| 38 | `HALT` | 无 | 结束；若栈非空取顶值作退出码（int 或 double 截断） |
| 39 | `PRINTF` | u8 argc | 弹 argc 个值（args[0]=格式串，args[1..]=值）；按 C 风格格式输出到终端（不换行）；压入 int=输出字节数。支持 `%%` 与 `%[flags -+0# ][width≤3][.prec≤3][length l/h/z/j/t/L]<d i u x X c s f F e E g G>`；参数不足/格式错/`%s` 收到非串时 `VMError` |
| 47 | `SLEN` | 无 | 弹 string → 压 int 长度（非 string 报 `slen: expected string`） |
| 48 | `SCHAR` | 无 | 弹 idx、弹 s → 压 int 字符码（越界 -1；`schar: index must be int`） |
| 49 | `SCHR` | 无 | 弹数值 → 压 1 字节 string（1..255；0 或越界 → 空串） |
| 50 | `SSUB` | 无 | 弹 len、弹 start、弹 s → 压子串（夹取范围；len>24 计费；`ssub: start/len must be int`） |
| 51 | `SFIND` | 无 | 弹 sub、弹 s → 压 int 下标或 -1（`sfind: expected string`） |
| 52 | `SPRINTF` | u8 argc | 同 `PRINTF` 的格式引擎（`vmDoPrintf(argv, &res)`）但结果**压 string**、不输出；>24B 计费；错误前缀 `sprintf: bad arg count` / `missing sprintf arguments` |
| 53 | `TIME` | u8 fn | fn 0：压 int `esp_timer_get_time()/1000`（开机毫秒）；fn 1：弹数值 ms（>0 时 `vTaskDelay`），压 int 0（语句表达式会被 `POP`，保证栈平衡） |
| 54 | `RAND` | u8 fn | fn 0：LCG `s_vm_rand = s_vm_rand*1103515245u + 12345u` → 压 `(s_vm_rand>>16)&0x7FFF`（默认种子 1，与 vm_sim 同算法）；fn 1：弹 seed 写入状态，压 int 0 |
| 55 | `ARRRED` | u8 fn(0 sum,1 count,2 min,3 max) + u8 kind + u16 base | fn0/2/3：弹 n；fn1：弹 key、弹 n；数组范围检查（`<name>: range out of bounds`）；sum 全 int→int 否则 double（非数值 `expected number for arrsum`）；count 用 `vmEq`；min/max 用 `vmCmp`（`arrmax: mixed types`），n≤0 报 `arrmin: empty array`/`arrmax: empty array`；结果压栈 |
| 40 | `MATH1` | u8 fn | 弹 1 值（数值→double）；压 double。fn：0 sqrt, 1 fabs, 2 floor, 3 ceil, 4 round, 5 trunc, 6 sin, 7 cos, 8 tan, 9 asin, 10 acos, 11 atan, 12 exp, 13 log, 14 log10, **15 sinh, 16 cosh, 17 tanh, 18 log2, 19 cbrt** |
| 41 | `MATH2` | u8 fn | 弹 b 再弹 a（double）；压 double。fn：0 pow(a,b), 1 fmod(a,b), 2 atan2(a,b)（a=C 的 y） |
| 42 | `GETCHAR` | 无 | 等一个按键；`KC_CHAR`→int(字符)，Enter→10，退格→8（均终端回显）；压 int；其它按键忽略；循环内 `proc_check_kill` |
| 43 | `READLINE` | 无 | 读一整行（回显、退格编辑，同 `nextInputToken` 行循环；最长 200 字节）；压 string（不含换行）；>24B 计费 |
| 44 | `ASORT` | u8 kind(0=当前帧,1=global) + u16 base | 弹 n(int)；就地升序排序数组 [base, base+n)（插入排序；数值按 double、字符串按字典序，混合类型报 `sort: mixed types`；越界报 `sort: range out of bounds`）；压 int 0 |
| 45 | `AREV` | u8 kind + u16 base | 弹 n(int)；就地反转；压 int 0；越界报 `reverse: range out of bounds` |
| 46 | `AFIND` | u8 kind + u16 base | 栈上 n 在下、key 在顶：弹 key、弹 n；按 `vmEq` 找第一个相等元素；压 int 下标或 -1；越界报 `find: range out of bounds` |

> 标准库扩展（39..46）来自 `tools/MINIEXE_EXT_STDLIB.md`：编译器把 `printf`→PRINTF、`sqrt…log10`→MATH1、
> `pow/fmod/atan2`→MATH2、`getchar`→GETCHAR、`readline`→READLINE、`sort/reverse/find(数组名, …)`→ASORT/AREV/AFIND。
> 用户若定义了同名函数，走普通 `CALL`。旧 `.EXE`（只用 1..38）不受影响。
> C++ 回退编译器（`compiler.cpp`）与 SD 编译器（`cc_mini.py`）都实现了这套内建；回退编译器仍忽略 `#include`
> （头文件里用 MiniC++ 写的 `puts/putchar/min/max/abs/...` 只在 SD 编译器下生效）。

> 说明：`NEG`、`NOT`、比较等无操作数；操作码顺序固定为枚举值，修改 ISA 需同步 `compiler.cpp` 枚举与 VM `switch`，并考虑旧 `.EXE` 兼容性。

### 13.3 VM（`vm_proc_entry`）

- 读入 `data` → `pm_charge(data.size()+1024)` → 校验前 8 字节 `MINIEXE1` → 按行读到 `DATA` → 二进制解析（`nStr ≤ 4096`、`nGlobals ≤ 4000`、`nFuncs ≤ 512`、code 截断校验）→ 执行。
- 结构：`stack: vector<VVal>`（上限 512）；`frames: vector<Frame{locals,retPC}>`（上限 32）；`pc`；`globals: vector<VVal>`（初始 int 0）。
- `VVal`：`I(int64)/D(double)/S(std::string)`；真值：int≠0、double≠0、string 非空；`==`/比较：字符串按字典序，数字跨 I/D；算术按上表。
- 输入：`READ_INT/READ_STR` 调用 `nextInputToken()`：当 token 缓冲空时用 `kbd_get(50ms)` 读一整行（回显、BS、Enter 结束），按空白切分；空行会继续读下一行直至有 token；token >100B 计费。`READ_INT` 用 `strtoll`（非数字部分解析为 0 前缀）。
- 主循环每轮 `proc_check_kill(p)`；`pc` 越界、操作数截断、栈下溢/上溢、非法槽位/数组下标/函数号、除零、`%` 非整数、类型不符、坏 opcode 等抛 `VMError` → 红字 `Runtime error: %s` 返回 1。
- 结束时 `term_flush()`，返回 `exitCode`（顶层 `CALL main` 返回值；HALT 取出）。
- 计费：除初始数据外，字符串压栈 >24B、字符串拼接 >24B、输入 token >100B、调用帧局部槽 >64 时 `pm_charge`；`OP_READLINE` 行 >24B 也计费。
- 输入模型：`READ_INT/READ_STR` 走 `nextInputToken()`（一次读一整行并按空白切成 token 缓冲）；`OP_GETCHAR`/`OP_READLINE` 直接读键盘事件（`kbd_get(50ms)` 循环 + `proc_check_kill`），**不共用** token 缓冲。因此 `read_int(); read_str(); readline();` 依次输入两行 `7 apple`、`hello` 时，`readline()` 读到的是新的一行 `hello`（不是 `apple` 之后剩下的东西）。`OP_GETCHAR`：`KC_CHAR`→字符 ASCII、`KC_ENTER`→10、`KC_BS`→8，均回显；其它按键忽略。

### 13.4 标准库扩展（opcode 39..46 + 内建函数 + SD 头文件）

规范文档：`tools/MINIEXE_EXT_STDLIB.md`。两份编译器（`src/compiler.cpp` 的 C++ 回退 + `tools/cc_mini.py` 的 SD 编译器）都与 `tools/vm_sim.py` 对齐。

- **四个头文件**（`tools/devfiles/LIB/` → SD `B:\LIB\`）：
  - `IOSTREAM.H`：`void print(int x) { cout << x; }`、`println(x)`、`newline()`、`read_int()`（`int x; cin >> x;`）、`read_str()`；`string s = readline();` 是内建。
  - `CSTDIO.H`：`int puts(string s) { cout << s << endl; return 0; }`、`int putchar(int c) { printf("%c", c); return c; }`；`printf` / `getchar` 是内建。
  - `CMATH.H`：`abs(x)`（`if (x < 0) return -x;`，int/double 通用，因为 MiniC++ 运行时按值类型处理）、`hypot(a,b)`、`deg2rad/rad2deg`；数学函数是内建。
  - `ALGORITHM.H`：`min/max/clamp`（源码，泛型按运行时值）；`sort/reverse/find` 是内建（数组名 + n，作用于当前帧 locals 或 globals 的连续槽位）。
  - `MINILIB.H`：`#include <cmath>` + `#include <algorithm>` 后保留 `gcd/pow_i/isqrt/sum_to/is_prime/cmp_int`。
- **编译器内建（调用名 → opcode，用户自定义同名函数优先）**：
  - `printf(a0,...)` 1..8 个实参 → `OP_PRINTF argc`（错误：`printf needs 1..8 arguments`）
  - `sqrt fabs floor ceil round trunc sin cos tan asin acos atan exp log log10` → `OP_MATH1 fn`（0..14；错误：`<name> needs 1 argument`）
  - `pow fmod atan2` → `OP_MATH2 fn`（0..2；错误：`<name> needs 2 arguments`）
  - `getchar()` / `readline()` → `OP_GETCHAR` / `OP_READLINE`（错误：`getchar takes no arguments` / `readline takes no arguments`）
  - `sort(arr, n)` / `reverse(arr, n)` / `find(arr, n, key)` → `OP_ASORT/OP_AREV/OP_AFIND u8 kind u16 base`；第一个实参必须是 `IDENT` 且 lookup 到数组（`undeclared array: X` / `not an array: X` / `sort: first argument must be an array name` / `<name> needs N arguments`）
- **printf 实现（`vmDoPrintf` / `vmPrintfPiece`）**：逐字节扫描格式串；`%%`→`%`；`%` 后解析 flags（`- + 0 #` 空格）、宽度（≤3 位）、`.精度`（≤3 位）、长度修饰符（`l h z j t L` 忽略）、转换字符；为每个转换拼 `%<flags><width>.<prec><len><conv>` 子格式调用 `snprintf`（256B 栈缓冲，超长时堆重试）。`d/i/u/x/X/c` 接受 int 或 double（截断）；`s` 必须 string（`printf: %s expects string`）；`f/F/e/E/g/G` 数值→double；未知转换 → `printf: bad format specifier`；参数不足 → `printf: not enough arguments`。返回输出字节数。错误消息：`printf: format not a string` 等。
- **sort/reverse/find**：`vmCmp(a,b,"sort")`：两 string→字典序、两数值→double、混合→`sort: mixed types`；`ASORT`=插入排序（原地、`[base, base+n)`），`AREV`=原地反转；`AFIND` 用 `vmEq`；越界/负 n → `<sort|reverse|find>: range out of bounds`；返回值：sort/reverse→0，find→下标或 -1。
- **C++ 回退编译器（`src/compiler.cpp`）**：`genBuiltinCall` 与 VM 实现同上；回退编译器**仍忽略 `#` 行**（不展开 include），所以头文件里的源码函数（print/puts/min/max/abs…）只在 SD 编译器下存在，回退编译器只有内建（printf/数学/getchar/readline/sort/reverse/find）。另修复了此前 `isTypeStartHere()` 的自递归（会导致回退编译器任何程序都栈溢出重启）。
- **mini_shim/vm_sim**：PC 参考 VM 的 `GETCHAR/READLINE` 从 `--stdin` 行（每行补 `\n`）取字符、不回显；`READ_INT/READ_STR` 仍按行 token 缓冲（见 §13.3 输入模型）。

### 13.5 标准库扩展 2（opcode 47..55 + 新头文件）

在 §13.4 基础上补齐 `<cstring>/<string.h>`、`<string>`、`<cctype>`、`<cstdlib>/<stdlib.h>`、`<ctime>/<time.h>`、`<climits>/<limits.h>`、`<cassert>`、`<cstdint>`（规范同步写进 `tools/MINIEXE_EXT_STDLIB.md`）。

- **VM 新 opcode 47..55** 见 §13.2 表：`SLEN/SCHAR/SCHR/SSUB/SFIND`（字符串存取）、`SPRINTF`（格式化到字符串，`vmDoPrintf` 增加 `std::string *out` 参数，原 `OP_PRINTF` 传 `nullptr`）、`TIME`（`millis()/delay()`）、`RAND`（LCG 与 `vm_sim.py` 完全一致，默认种子 1）、`ARRRED`（`arrsum/arrcount/arrmin/arrmax`）。
- **编译器内建名**（`compiler.cpp::genBuiltinCall` 与 `cc_mini.py::g_builtin_call` 同步；用户同名函数优先）：
  - `printf`/`sprintf`：1..8 实参（`printf needs 1..8 arguments` / `sprintf needs 1..8 arguments`）
  - 一元数学新增 `sinh cosh tanh log2 cbrt`（→ MATH1 fn 15..19）
  - `slen(s)`、`chr(c)` 需 1；`schar(s,i)`、`sfind(s,sub)` 需 2；`ssub(s,st,n)` 需 3（`<name> needs N argument(s)`）
  - `millis()` 0 参（`millis takes no arguments`）；`delay(ms)` 1 参（→ TIME fn 1）
  - `rand()` 0 参；`srand(seed)` 1 参（→ RAND fn 0/1）
  - `arrsum(a,n)`、`arrmin(a,n)`、`arrmax(a,n)` 需 2；`arrcount(a,n,key)` 需 3；第一个实参必须是数组名（`<name>: first argument must be an array name`、`undeclared array: X`、`not an array: X`）
  - `exit(code)`：genExpr 后 `OP_HALT`（栈顶作退出码）
  - `assert(cond)`：genExpr + `JNZ pass` + `PUSH_STR "Assertion failed (line N)\n"; OP_PRINT; PUSH_I64 1; OP_HALT; pass: PUSH_I64 0`（N = 编译期 token 行号；是语句，也可当表达式用）
  - VM 栈平衡约定：凡"无自然返回值"的内建（`delay`/`srand`）也压一个 0，因为 `Stmt::EXPR` / `g_stmt` 的表达式语句总会在其后发 `OP_POP`。
- **头文件**（MiniC++ 源码，`tools/devfiles/LIB/` → `B:\LIB\`）：`CSTRING.H`（strlen/strcmp/strncmp/strcat/strchr/strrchr/strstr/strrev/strsub/strdup，全部用 `slen/schar/chr/ssub/sfind` 实现，约 1.7KB）、`STRING.H`（`#include <cstring>` + `to_string/to_string_f/str_upper/str_lower/str_trim/str_ltrim/str_rtrim/str_repeat/str_replace/starts_with/ends_with/str_contains`，约 2.8KB）、`CCTYPE.H`（isdigit/isalpha/isalnum/isspace/isupper/islower/ispunct/isxdigit/toupper/tolower，纯比较，~1.5KB）、`CSTDLIB.H`（atoi/atof/rand_range/rand_int，~2.7KB）、`CTIME.H`（seconds/sleep_ms/seconds_since，~0.7KB）、`CLIMITS.H`（常量，~1.2KB）、`CASSERT.H`（只有注释）、`CSTDINT.H`（只有注释）；`CSTDIO.H`/`CMATH.H`/`ALGORITHM.H` 增补（见 README 表）。`STRING.H` 的 `to_string_f(x,prec)` 运行时拼格式串 `"%." + to_string(prec) + "f"` 再 `sprintf`。
- **C 风格头名**：`#include <xxx.h>` 先找 `B:\LIB\cxxx.h`（`CSTRING.H` 等），因此 `<string.h>` 只给 C 函数（11 个），而 `<string>` 给 C++ 封装（含 `#include <cstring>`，23 个）；`<stdio.h>`→`CSTDIO.H`、`<math.h>`→`CMATH.H` 等同理。
- **PC 对齐**：`vm_sim.py` 增加 47..55 实现（`c_printf` 复用于 SPRINTF；`TIME` 用确定性 `self.ms`：`millis()` 返回它，`delay(ms)` 加 `ms`；`RAND` 用与固件相同的 LCG；`ARRRED` 与固件同语义/同错误文本前缀）；`cc_test.py` `NOPCODES=55`、`ALL_OPS` +9，新增 `t35..t44`（cstring/string/cctype/cstdlib/ctime/assert/arrred/math3/sprintf/exit）与 `e33..e35`（arrsum 数组名/参数数、sprintf 实参）。`cc_test.py` 74 项三模式全过、55/55 opcode。
- **未用函数剔除**（见 §13.0）：`cc_mini.py` 的 `g_expr` 在 `EK_CALL` 处 `FUQQ.append(fid)`；driver 以 `main` 为根做 `FUQQ` 工作队列 `p_funcbody`，其余函数写 stub + `slots=0`。回退编译器（`compiler.cpp`）仍是"编译所有函数"（不做剔除，版本输出与 SD 编译器的 EXE 不再逐字节相同属预期：`--compare` 比较的是 `cc_mini.py` 源码模式 vs `cc_mini.pyb` 字节码模式，两者都是同一份 cc_mini 逻辑）。

### 13.6 标准库扩展 3（纯头文件增量，无新 opcode）

这一轮**没有改 VM/编译器**（opcode 仍 1..55），只加/扩头文件（全部在 `tools/devfiles/LIB/` → 设备 `B:\LIB\`，共 15 个文件 27,131B）：

- **新 `CFLOAT.H`（`<cfloat>` / `<float.h>`，1,815B）**：MiniC++ 没有 `#define`，浮点字面量也不支持 `e` 指数（词法器只认 `digits.digits`，`1e308` 会被拆成 `1`+标识符），所以 `flt_max/flt_min/flt_eps/dbl_max/dbl_min/dbl_eps` 都是函数，内部用 `cfloat_pow10(n)`（×10⁷ 分块循环）算出来；`flt_dig()/dbl_dig()` 返回 6/15；工具 `is_nan(x)`（`x != x`）、`is_inf(x)`（`cfloat_pow10(308)*10.0` 作无穷阈值）、`is_finite(x)`、`nearly_equal(a,b,eps)`、`lerp(a,b,t)`、`sign_of(x)`。
- **新 `NUMERIC.H`（`<numeric>`，2,471B）**：`lcm(a,b)`（内联欧几里得，不依赖 `minilib` 的 `gcd`，避免与 `MINILIB.H` 重复定义）、`absdiff`、`is_even/is_odd`、`between(x,lo,hi)`、`mid3`、`ipow`、`digit_sum/digit_count/reverse_int/is_palindrome_int`、`tri(n)`、`fib(n)`。**关键语言坑**：MiniC++ 的 `/` 只有在 `a % b == 0` 时才返回 int，否则返回 double（`vm_sim.py` 的 DIV 逻辑），所以所有"整数除法"都写成 `(n - n % 10) / 10` 这类减法后再整除的形式，否则后续 `%` 会报 `Runtime error: % needs integers`（实测 `floor_div -4.5` 就是这么来的）。
- **扩 `CMATH.H`**（+`hypot3/clamp01/smoothstep/round_to`）、**`CTIME.H`**（+`uptime_s/uptime_ms/uptime_str/ms_to_s/since_ms`，同样用 `(m - m%1000)/1000` 的写法）、**`CSTDLIB.H`**（+`randf/rand_uniform/parse_hex/hex_digit/div_floor/mod_floor`，`div_floor` 用 `r=a%b; q=(a-r)/b;` 再按符号修正）、**`STRING.H`**（+`str_pad_left/str_pad_right/str_count/str_truncate/str_capitalize/str_swapcase/str_insert/str_remove`）、**`IOSTREAM.H`**（+`read_line()` 包装内建 `readline()`；`CSTDIO.H` 只补文档，避免同名重复定义）、**`CCTYPE.H`**（注释乱码修好）。`CMATH.H` 现在 2,110B、`CSTDLIB.H` 4,262B、`STRING.H` 4,726B、`CTIME.H` 1,388B、`CSTDIO.H` 1,096B、`IOSTREAM.H` 1,080B。
- **设备验证用例**：`B:\TESTS\NUM1.CPP`（numeric）/`NUM2.CPP`（cfloat）/`NUM3.CPP`（ctime+cmath）/`NUM4.CPP`（cstdlib）/`NUM5.CPP`（string）都是**只用 `printf` 内建、只 include 一个头**的小程序（省编译内存）；`STD_LIB3.CPP`（iostream+numeric+cfloat）、`STD_LIB4.CPP`（iostream+cstdlib+ctime+cmath）、`STD_LIB5.CPP`（iostream+cstdio+string，含 `read_line()` 交互）是多头组合。PC 侧用 `mini_shim.py cc_mini.py <src>` + `vm_sim.py <exe>` 先过一遍再上传（输出与设备一致：`NUM1`→`lcm 12 42 0 / absdiff 7 7 / evenodd 1 1 / between 1 0 / mid3 5 5 / ipow 1024 81 / digits 15 5 1 / rev 21 -54 / pal 1 0 / tri 55 fib 55 1`；`NUM2`→`dig 6 15 / nearly 1 0 / lerp 12.50 / sign -1.0 1.0 / finite 1 0 / inf 1 0 / big 1 1 1 / eps 1`；`NUM3`→`up 1 1 1 / ms2s 1.50 / hypot3 3.00 / clamp01 1.00 0.00 0.25 / smooth 0.50 / round_to 3.14 3.00`；`NUM4`→`hex 31 255 -16 / div -4 1 3 1 / rand 1 1 / atoi 42 atof 3.50`；`NUM5`→`padl [007] padr [ab...] / count 2 2 / trunc [hel] [hi] / cap [Hello] [] / swap [AbCd Xy] / ins [hello] [hi!] / rem [abc] / up [HI THERE]`）。
- **设备编译内存结论**（`-DMINIOS_WIFI=1` 固件，boot 堆 190KB，编译期可用 ~129KB free / largest ~45-57KB）：估算峰值 ≤136KB 的现在能编过（`STD_STR2` 之前失败现在通过）；`STD_LIB2`（142KB）/`STD_MANY`（141KB）仍 OOM；单头小用例很稳。WiFi 固件的代价见 `README.md`「WiFi」节；`-DMINIOS_WIFI=0` 可换回 +42KB 堆。

---

## 14. 关键数据格式速查

### 14.1 可执行声明扫描（`parse_exe_decl` 前 512 字节）

```
minver:<浮点>            # 可带空格；冒号或等号；默认 1.0
mem:<整数>[KB]           # 可带空格；默认 60；钳制 4..1024
```
扫描大小写不敏感（实现里小写化后找 `"minver"` 与 `"mem"` + 可选空白 + `:`/`=`）。

### 14.2 文本网格/帧缓冲设备

- `A:\dev\screen`：`TextCell { uint16_t ch; uint16_t fg; uint16_t bg; }`（本机小端），数组顺序 row-major；写入时按 `cols*rows*6` 字节拷贝。
- `A:\dev\fb`：`uint16_t` RGB565 小端，`w*h` 个，row-major。

### 14.3 setupinfo 默认文件

```text
screen_resolution:240*135
memsize:400
systemver:1.0
core_number:2
MACW:<来自 eFuse WiFi STA>
MACB:<来自 eFuse BT>
WIFI_ON:0
BT_ON:0
name:MINI-OS
display_mode:text
PSRAM:0
SPEAKER:5
SD_SWAP:1024
FLASH_SWAP:256
```

### 14.4 进程/内存文本

- `pm_mem_text()`：`MEM: used %dKB / total %dKB / free %dKB (soft pool)\n` + `SWAP: used %dKB / %dKB on <path> (out %uKB, in %uKB)\n`（无交换文件时 `SWAP: off (no swap file)\n`）+ `HEAP: free %uKB, min-free %uKB\n`（`esp_get_free_heap_size()/esp_get_minimum_free_heap_size()`）。
- `proc_ps_text()`：行格式 `%-4d %-16s %4d/%-4dKB      %s%s`（`used` 为 `charged_bytes`，含换入交换区部分）

### 14.5 MiniEXE（`.EXE`）文件

```
MINIEXE1\n
minver:1.00\n
mem:48KB\n
DATA\n
u32 nStr
  repeat nStr: u32 len, len bytes
u32 nGlobals
u32 nFuncs
  repeat nFuncs: u32 entryPC, u32 frameSlots
u32 codeLen
code bytes
```
所有 u32/i64/double 小端；`code` 起始为全局初始化 + `CALL main` + `HALT`，函数体随后。

---

## 15. 内存 / 资源预算

- 静态 RAM（构建报告，含 WiFi）：**148,124 / 327,680 字节（45.2%）**；`-DMINIOS_WIFI=0` 时约 36.3%（118,896 + 图形内建）。差 25,276B 主要 = 链入 WiFi/lwIP 后的静态 .bss（`nm` 实数：`g_cnxMgr` 4,104、`s_wifi_nvs` 1,484、`gWpaSm` 1,196、`dns_table` 1,184、`bus` 1,064 …），迷宫/Doom 内建 +约 3KB（`s_maze_deftex` 32×32×2 = 2,048B + `s_zcol[240]` 960B + 精灵槽表）。其中 `g_screen._fb` 64,800B、`Screen::popup` 的 save 静态带 15,360B、`g_screen` 合计 ~68KB；`bench_table.h` 的 const 表在 flash rodata（不占静态 RAM，只加 ~205KB 镜像）。任务栈（TE 8KB、CCEDIT/PYEDIT 16KB、PY/REPL 24KB、BAT 8KB、VM 12KB、CC 16KB、kbd 4KB）在堆上按需分配。启动时实测堆空闲：WiFi 版 `HEAP: boot free=193KB`（RX 链路静态化后比无 WiFi 少 37KB）；**`MINIOS_WIFI=0` 版 `boot free=232KB`**。`WIFI ON` 再吃 ~58KB（剩 130KB），`WIFI OFF` 只回一部分（剩 171KB）。**并发任务受真实堆约束**：每个 PY 任务 24KB 栈 + 解释器堆 ≈40KB，`proc_spawn` 门禁 `free ≥ stack+40KB`，实测最多 **4 个并发 PY 任务**（`serial_mt6.log`），VM 轻任务（12KB 栈）可占满 8 个槽（`serial_mt7.log`）；WiFi 版堆更紧时门禁更早触发。
- 脚本/模块 token 表提前释放：`lexPy` 返回的 `deque<Tok>` 在内层作用域里 `parseProgram()` 后立即销毁（脚本与模块加载都如此），不再占着 ~70KB 的 token 堆跑整个脚本——贪吃蛇 `A:\SNAKE.PY`（4,490B、~1300 词元）在 10KB 栈+token 常驻时先踩栈金丝雀，改 24KB 栈后又因 token+AST+random 模块 OOM（`__cxa_allocate_exception` 在抛 bad_alloc 时无堆可用 → abort/terminate），两处修复后稳定运行。
- **MiniPython 列表的 `Value` 尺寸是硬约束**：`sizeof(Value)=80B`，`append` 走 `std::vector<Value>` 倍增（1→1024 → 需要 81,920B 连续块，且扩容时旧块还在）。脚本启动后只剩 ~170KB 堆、最大连续块 ~119KB 时，**625 元素的列表**（`A:\MAZE.PY` 最初 CELLS=12 → 25×25 墙网格）会在扩容时抛 `std::bad_alloc` → `ERROR: out of memory (heap) free=169444 largest=118772`（`serial_mazedbg.log`：`heap_free()` 探针显示第 1 个列表 `d1 vis 151796` 后第 2 个失败）；降到 CELLS=10（441 元素，需 ~41KB 连续块）稳定。写脚本时：大数组优先用**字符串**（`join` 一次成型）、能用房间格自身标记状态就别另建 `visited` 表。
- Flash（app 分区 3MB）：构建报告 **1,630,875 字节（51.8%）**（含 WiFi/lwIP + `MINIOS_WIFI` 开关 + `PAGE` + import/模块系统 + RECV ACK/落盘校验 + gc + getkey/scr_* + gfx_* 内建/球面缓存/迷宫渲染/精灵 z 缓冲 + PY 栈 24KB + `BENCH` 内核与 205KB 基准表 + `CCEDIT` + `PYEDIT` + `REPL` + opcode 47..55/新内建 + `DELTREE` + `**` 幂 + `START` 后台任务/终端锁/堆门禁 + `pybMethod` 20 方法 + `SPR_MIN_TY` + 字节码 160KB 规则）；`firmware.bin` **1,740,016 字节**。`-DMINIOS_WIFI=0` 时约 Flash 979KB（31.1%）/ 镜像 ~1.08MB。
- 字节码脚本内存（v2）：`B:\GAMES\DOOM.PY` **25,338 字节**（6,550 指令 / 222 字符串 / 94 全局 / 33 函数），`runFile` 对 `MINIPYB1` 统一按 160KB 进程上限；常驻 ≈75KB（镜像 25KB + 字符串常量 22KB + 全局 7.4KB + 18 个列表槽 12KB + 帧/临时）。`DOOM test` 跑完 `HEAP free 175KB, min-free 56KB`；`MAZE/EARTH/SNAKE/hello.py` 连着跑后 `min-free 7KB`。
- 图形模式性能（`A:\EARTH.PY`，见 §12.8）：球体 9,845 px/帧；直算 54.0ms/帧（14 fps）→ 逐像素缓存后 9.9ms/帧（39 fps），刷新 15.7ms/帧（240×135×2B `pushImage`）是上限；纹理构建（解释器逐像素拼 72×36 地图）≈0.73s；实测期间 `HEAP min-free 7KB`（脚本 AST+纹理+38KB 球面缓存把 ~214KB 用得很紧；堆不够时 `gfx_sphere` 自动退回直算）。
- 图形模式性能（`A:\MAZE.PY` 3D 迷宫，见 §12.8）：`render_us 7,719–8,701`（240 列 DDA + ~21,000 墙像素 + mip 混合；非 mip 旧版 5,577–6,185，单级 mip 版 10,396）、`flush_us 15,080–16,032`、`frame_us 23,752–24,138` → **41–42 fps**；迷宫生成（字节码递归回溯，10×10 格）`build_us ≈193ms`；堆：`HEAP free 192KB`（运行前后不变，脚本的 `wall`/`stack` 列表 441+100 个 `Value`，峰值需 ~41KB 连续块），`min-free 105KB`；静态 RAM 146,908 / Flash 1,602,243，`firmware.bin` 1,710,784 B。
- MiniPython 模块堆占用（实测，`heap_free()` 内建）：脚本启动前可用 ≈214KB（`[HEAP] boot free=237KB`，`Interp`/`tok`/脚本 AST 占 ~23KB）；加载 `heapq` 后剩 ~125KB（≈43KB AST）、`bisect` ≈17KB、`os_path` ≈35KB、`math` 十几 KB；3 模块同进程堆最低 ~71KB 可正常跑，8 模块同进程在 os_path 词法/解析时 `bad_alloc` → `ERROR: out of memory (heap) free=... largest=...`（`py_proc_entry` 捕获 `std::bad_alloc` 与 `std::bad_alloc` 的 graceful 处理；软内存池不参与，见 §12.7）。`A:\MPYLIB\full\` 完整源码树 436 文件 ≈1.36MB 已从设备删除省空间（PC 端 `tools/mpylib/full/` 保留）。
- MINIPYB1 字节码（`B:\BIN\CC.PY`）：**37,902 字节（10,324 条静态指令 / 340 字符串 / 138 全局槽 / 129 函数）**，远小于 96KB `vfs_read_all` 上限；`cc_heap.py` 估算设备 C++ Value 堆峰值（Value 80B 模型，已含共享长串去重、globals 向量与值栈槽）：`bb_add` 块拼接后——`NUM1.CPP` **94,019B**、`NUM2.CPP` 89,503B、`NUM3.CPP` 100,795B、`NUM4.CPP` 110,153B、`NUM5.CPP` 108,584B、`STD_LIB3.CPP` 116,705B、`STD_LIB5.CPP` 118,999B、`STD_LIB4.CPP` 124,609B、`STD_STR2.CPP` 136,345B（**以上在 WiFi 固件上全部编过**，`serial_num*.log`/`serial_lib3/45/many.log`）；`STD_MANY.CPP` 141,390B、`STD_LIB2.CPP` 142,324B、`STD_ALL.CPP` 178,947B（仍 OOM：`free=129200/129212 largest=42996/45044`）；charge 峰值（`--stats`）：`NUM5` 445KB、`NUM4` 959KB、`STD_STR2` 591KB、`STD_LIB2` 765KB、`STD_TEST` 214KB（旧值 746KB 量级不变）。相关工具 `tools/CC_MEM.md`（内存模型与瘦身思路）、`tools/cc_devcheck.py`（4 个真机源 src vs pyb 字节级一致检查）、`tools/cc_heap.py`（峰值估算）。
- FFat 分区：`0x4F0000`（5,177,344 字节），`DIR` 显示总量 4980KB（FAT 元数据占少量）；`erase_flash` 重装后默认文件（readme/DOCS/hello.*/setupinfo）= 8 个文件 4 个目录 ≈11KB，加 `MPYLIB` **20 模块 29.6KB** + `SNAKE.PY` 4.5KB + `EARTH.PY` 4.7KB + `MAZE.PY` 4.9KB + `MPYT/*` → `A: 4980KB total, 4732KB free`（`DIR A:\MPYLIB` 20 file 29576B，`serial_regress8.log`）；无卡启动会在 A: 建 `A:\SWAP.SYS` 256KB（删掉后 free 回到 4856KB，`serial_newcard_verify.log`）。
- SD 卡（`B:`）：由卡本身容量决定（旧 32GB 卡整卡 FAT32 后卷 30539MB / raw 30543MB；换新 64GB 卡出厂 exFAT，开机询问答 Y 格式化 FAT32 后卷 **59630MB** / raw **59638MB**，`B: 59630MB total, 59628MB free`）；不占 Flash。本轮格式化为空卡 —— `BIN/CC.PY` + `LIB` **15 头（27,131B）** + `TESTS` 若干源用 `tools/serial_upload_tree.py` / `serial_put_dir.py` 恢复（`SUMMARY ok=30 fail=0 bytes=62146` 的上轮记录），`B:\SWAP.SYS` 由 `vmem_begin()` 按 `setupinfo` 的 `SD_SWAP`（默认 1024KB）自动重建。
- 软内存池：默认 400KB，不与真实 SRAM 一一对应（`malloc` 实际用堆，计费仅用于配额/隔离演示）；不要把它理解为“真给进程划 400KB 物理内存”。总内存的“严格按 setupinfo”指 `pm_begin(g_setup.memsize)` 与 `pm_set_total_kb` 都钳制到 ≤400，`MEM` 的 total 永远等于 setupinfo 的 memsize，`pm_charge` 先查进程上限、再查系统总量，物理部分不超过 total，超出部分才记入 swap。
- WiFi 已接入（§25）：静态 +25KB、开机堆 −37KB、射频开启再 −58KB；**副作用**是编译期多头大用例更容易 OOM——WiFi 版固件（boot 堆约 190KB）下 `STD_LIB2`（142KB）/`STD_MANY`（141KB）编不过（`free=129200 largest=42996`），而 `STD_STR2`（136KB）经 `bb_add` 瘦身后已能编过；按需用 `-DMINIOS_WIFI=0` 构建（无 `WIFI` 命令，堆回到 232KB，`STD_MANY` 可编）。BT 仍未接入。

---

## 16. 测试与验收

### 16.1 串口自动化（`tools/serial_run.py` / `tools/serial_boot.py`）

```powershell
python F:\1231\Mini_OS\tools\serial_run.py COM4 115200 <plan.txt> <log.bin>
python F:\1231\Mini_OS\tools\serial_boot.py COM4 115200 <boot.txt> 9
```
- `serial_boot.py`：打开串口后用 DTR/RTS 复位（`dtr=False; rts=True` → 0.15s → `rts=False`），抓开机日志；若日志出现 `(Y/N)` 会自动回 `n` 并只再抓 3 秒（**不会格式化 SD 卡**），用于验证开机 SD 探测/提示路径。
- 打开串口 115200，按 plan 顺序执行并持续把收到的字节写入日志（含固件串口镜像与回显）。
- plan 行语法：
  - `# ...` 注释/空行；
  - `WAIT <ms>` 等待并采集；
  - `SEND <文本>` 发送 `<文本>+\r`，再采集 0.7s；
  - `RAW <可含 \xNN 转义>` 原样发送（python `unicode_escape` 解码），采集 0.7s；例：`RAW \x13` = Ctrl+S（TE 保存），`RAW \x1b` = ESC，`RAW \r` = 回车；
  - `CTRL <整数>` 发送单字节。
- 注意：`SEND`/`RAW` 的采集窗口是固定 0.7s；TE 编辑/保存、OOM 弹窗（2.8s）等需要后续 `WAIT` 留够时间；长命令依赖 kbd 队列 512 承受串口突发。
- 首次测试用 `tools/serial_io.py`（早期简单回显验证）。
- `tools/serial_choice.py <port> <baud> <answer> <logfile> [secs]`：复位并抓日志，见到 `(Y/N)` 就用 `<answer>`（如 `y`）应答并继续抓 30 秒（格式化 64GB 卡约数秒）；用于验证开机格式化询问的 Y 分支（**会真的清空 SD 卡**）；`serial_boot.py` 只自动答安全的 `n`。

### 16.2 剧本与日志

| plan | 覆盖 |
|---|---|
| `tools/plan_core.txt` | 核心 shell：VER/DIR/TYPE setupinfo/MEM/PS/ECHO/重定向/COPY/REN/DEL/MD/CD/RD/SETIPINFO/设备 mem/RUN hello.bat/HELP → `serial_core.log` |
| `tools/plan_scripts.txt` | 批处理、MiniPython、TE 新建/保存/重开/放弃保存、未知命令 → `serial_scripts.log` |
| `tools/plan_cc.txt` | `CC hello.cpp` 运行、坏源码、`.TXT/.CPP` 未知扩展名；用 `ECHO` 构造 `t2.cpp`；用 `ECHO` 构造 OOM 脚本并触发 OOM → `serial_cc.log`（首轮因命令排队乱序，已由 raw ECHO + 队列 512 修复） |
| `tools/plan_t2.txt` | 追加 `}` 后编译/运行 `t2.cpp`（输入 7 → 输出 14） → `serial_t2.log` |
| `tools/plan_final.txt` | SCRDUMP、WIFI/BT 保存提示、graph/text 切换、分辨率 120×67 与恢复、`ECHO > console`、`minver:2.0` 拒绝、OK 脚本 → `serial_final.log` |
| `tools/plan_fresh.txt` | `erase_flash` 重装后默认文件、默认 setupinfo、SCRDUMP → `serial_fresh.log` |
| `tools/plan_docs.txt` | `erase_flash` 重装后确认 `A:\DOCS` 文件夹在 `DIR` 中可见、`DOCS\MANUAL.TXT`/`DEV.TXT` 可读 → `serial_docs.log` |
| `tools/plan_dir.txt` | 设备端 `MD/嵌套目录/DIR/CD/RD` 验证文件夹显示为 `<DIR>`（测完已清理） → `serial_dir.log` |
| `tools/plan_dev.txt` | 根目录 `DIR` 列出 `dev <DIR> DIR`、`CD dev` 后列出 4 个设备、返回根目录 → `serial_dev.log` |
| `tools/plan_sd_dir.txt` | `DRIVES` 与 `DIR B:\`（外接 503MB FAT 卡，只读）→ `serial_sd_dir.log`（开机另见 `serial_sd_boot.log`：`B: SD card 503MB total, 481MB free`） |
| `tools/plan_sd_rw.txt` | `B:` 切换、`MD/CD/ECHO >/TYPE/COPY/DEL/CD ../RD`、`CD B:\DOS`、`TYPE B:\README.TXT`、`A:` 切回、`DRIVES`；测试目录 `M_TEST` 自建并清理 → `serial_sd_rw.log` |
| `tools/plan_fmt.txt` / `plan_fmt2.txt` / `plan_fmt3.txt` | `FORMAT B:` → `Y` → `f_mkfs(FM_FAT32)`（pdrv=1, FR_OK）→ 容量 30539MB；建 `BIN/LIB/TESTS`、写 `TEST.TXT`、`A:` 不变 → `serial_fmt.log`/`serial_fmt2.log`/`serial_fmt3.log` |
| `tools/plan_pytest.txt` | `RECV` 上传（`serial_put.py`）+ MiniPython 新内建 `ARGV/chr/join/pack_u32/pack_i64/pack_double` 与二进制读写 → `serial_pytest.log` |
| `tools/plan_vmem.txt` | `MEM`/`SWAP`/`HEAP`、`mem:600KB` 的 `BIG.PY` 跑通（swap out 137KB/in 125KB）、`mem:4KB` 仍 OOM → `serial_vmem.log` |
| `tools/plan_csmall.txt` | 小 `.PY` 编译成 MINIPYB1（531B）在设备字节码 VM 运行：`argc 3/arg1 hello/arg2 world/join ABC/u32len 4/i64len 8/same 1/binlen 4/sum 6` → `serial_csmall.log` |
| `tools/plan_c1.txt`–`plan_c6.txt` | 设备上 `CC B:\TESTS\STD_TEST.CPP` / `ISA.CPP`（`B:\BIN\CC.PY` 30,584B 字节码）编译并运行：STD_TEST 8 行、ISA 28 行（含 `IN:` 输入 7/hello → `GOT 7 hello`）、`hello.cpp`→`hello.EXE` 348B 输出正确、坏源码 `ERROR: Compile error: syntax error near ';' (source line 1) (line 0)` → `serial_c1..c8.log`、`serial_compiler.log`（最终） |
| `tools/plan_std_cmath.txt` / `plan_std_cstdio.txt` / `plan_std_algo.txt` / `plan_std_iostream.txt` / `plan_std_getchar.txt` | 标准库四头文件（SD 编译器 `B:\BIN\CC.PY` + `B:\LIB\*.H`）：`STD_CMATH.CPP`→1019B EXE（sqrt/pow/fabs/floor/ceil/round/trunc/fmod/atan2/exp/log/log10/sin/cos/tan/abs/hypot）、`STD_CSTDIO.CPP`→757B（printf 各格式/宽度/精度/%%、puts、putchar）、`STD_ALGO.CPP`→1711B（sort 数值/字符串、reverse、find、min/max/clamp）、`STD_IOSTREAM.CPP`→411B（print/println/newline/read_int/read_str/readline；STDIN 7 / hello / full line here）、`STD_GETCHAR.CPP`→205B（STDIN `ab⏎` → `codes 97 98 10`）→ `serial_std_*.log` |
| `tools/plan_std_err.txt` | 编译错误：`STD_BAD1.CPP`（`sort(5,3)`）→ `sort: first argument must be an array name`；`STD_BAD2.CPP`（`printf()`）→ `printf needs 1..8 arguments`；`CC hello.cpp`→`hello.EXE` 348B 运行 `Hello from MiniC++! / Sum 1..10 = 55` → `serial_std_err.log` |
| `tools/plan_std_regress.txt` | 回归：新 `CC.PY` + 新头文件下 `STD_TEST.CPP`（`#include <minilib.h>` → 8 行）与 `ISA.CPP`（28 行，`IN:` 输入 7/hello → `GOT 7 hello`）→ `serial_std_regress.log` |
| `tools/plan_std_fallback.txt` | 回退编译器（`REN B:\BIN\CC.PY CC.BAK` 后 `CC` 走内置 `cc_proc_entry`）：`STD_FALLBACK.CPP` → 710B EXE，输出 `1 2 3 4 / sqrt 3.00 / len=5 / ret=6 / pow 256 / rev 5 1 / find 2 -1 / atan2 0.7854 / ch=97 / line=[b]` → `serial_std_fallback5.log` |
| `tools/dir_probe` 系列 | `plan_dir_probe.txt` / `plan_dir_probe2.txt` / `plan_dir_dbg.txt` 用于排查 `A:` 根目录 readdir 失效（`DIR A:\` 只见 dev）；结论是 `A:` FAT 根目录损坏（`erase_flash` 重建后恢复；`DIR A:\` 正常列出 6 文件 + 2 dir） |
| `tools/plan_final2.txt` | 最终回归：VER/DIR A:/DIR B:/DRIVES/MEM/TYPE setupinfo/hello.bat/hello.py/BIG.PY/OOM4/dev mem → `serial_final2.log`（另 `plan_oom.txt` → `serial_oom.log`） |
| `tools/plan_mpylib_final.txt`（+ `plan_import.txt`/`plan_import2.txt`/`plan_import3.txt`/`plan_import5.txt`） | **import/模块库最终验收**：`t_import`（math.sqrt/floor/pi/cos/`import as`/`from math import sqrt, pi as P`）、`t_fromstar`、`t_def`（默认参数）、`t_time`（ticks/sleep 实测 50ms 间隔、ticks_add/diff）、`t_os`（getcwd/listdir/exists/mkdir/chdir）、`t_osrw`（write_text/rename/remove）、`t_random`（seed 可复现/randint/choice×20 全有效/shuffle 和不变/uniform）、`t_math2`（isclose/degrees/radians/pow/atan2/isinf/nan/finite/fabs）、`t_misc`（heapq.heapify/heappush/heappop + bisect_left/right + insort + os_path.join/splitext/dirname/basename + nlargest/nsmallest）、`t_misc2`（string/operator/errno/stat/keyword）、`t_localmod`（脚本同目录 mylib 模块 `val 7 twice(21)=42`）、错误路径 `e1..e5`（`ImportError: module 'nosuchmod' not found (search: script dir, A:\MPYLIB\, B:\MPYLIB\)`、`AttributeError: module 'math' has no attribute 'nosuch'`、`ImportError: cannot import name 'nosuch' from 'math'`、`ImportError: dotted module name 'os.path' is not supported`、`TypeError: wrong number of arguments`）、回归 `RUN hello.py` → `serial_mpylib_final.log`；各阶段日志 `serial_import.log`/`serial_import2.log`/`serial_import3.log`/`serial_import5.log` |
| `tools/plan_heap.txt` / `plan_heap2.txt` / `plan_step.txt` / `plan_dbg.txt` / `plan_tmisc.txt` / `plan_check_heap.txt` / `plan_x.txt` | 模块堆占用与定位：`t_heap.py`（逐模块 `heap_free()`：h0 214780 → heapq 171608 → bisect 154832 → string 152768 → operator 135844 → errno 130940 → stat 126312 → keyword 119868 → os_path 处 `bad_alloc`）、`t_heap2`（heapq+bisect+os_path → 125752）、`t_step1/2/3`（3 个导入逐行验证 + heapify/heappop 输出）、`x1/x2/x3`（nlargest/nsmallest、os_path、bisect 单独验证）、`t_misc` 修复后全通过（`serial_heap.log`/`serial_heap2.log`/`serial_step.log`/`serial_dbg*.log`/`serial_tmisc2.log`/`serial_x.log`/`serial_check_heap.log`） |
| `tools/plan_snake.txt` | **贪吃蛇验收**：`RUN A:\SNAKE.PY test`（demo → `demo score 0 len 3 head 15 9` / `demo food 1 13 moves 11`）+ `SCRDUMP`（网格：青色 `#` 边框、`@` 蛇头(15,9)、`o` 蛇身(15,10)(15,11)、`*` 食物(1,13)、顶栏 `SNAKE SCORE 0`）→ `RUN A:\SNAKE.PY` 后串口注入 `s` / `d` / `q`（`getkey` 收键、退出清屏、`A:\dev\console` 换行、提示符返回）→ `DIR A:\` 见 `SNAKE.PY 4490` → `serial_snake3.log`（早期失败版：`serial_snake.log` 栈金丝雀、`serial_snake2.log` `__cxa_allocate_exception` abort） |
| `tools/plan_z.txt` / `plan_z2.txt` / `plan_zwall.txt` | 蛇逻辑分解验证：`z_scr.py`（`getkey 0 30 17`、`scr_clear/scr_text/scr_put/scr_flush`）、`z_rng.py`（`rng 13 1`、list）、`z_food.py`（`food 391`）、`z_move.py`/`z_move2.py`（逐步 `step i dir r col row` → 最终 head 15 9）、`z_wall.py`（`eat 1 4 254` 吃食→分数1 长度4；`wall down steps 7 r -1 len 3`；`wall right steps 15 r -1 len 3`）→ `serial_z.log`/`serial_z2.log`/`serial_zwall.log` |
| `tools/plan_earth.txt` / `plan_earth2.txt` | **旋转地球 + 帧率/性能验收**：`EARTH test` → `earth tex_ms 728`、`earth frames 80 px 9845`、`earth render_us 9862 flush_us 15675 frame_us 25537`、`earth fps 39` + 30×17 ASCII 采样（`.`/`#`/`*`，含 FPS/底栏文字噪点）；交互 `EARTH` + `q` → 69 帧同样统计、清屏回提示符 → `serial_earth4.log`、`serial_earth_inter2.log`（早期版本：`serial_earth.log` 多行字面量语法错、`serial_earth2.log` 80 帧无让出触发 `task_wdt`、`serial_earth3.log` 直算 `render_us 53969 / fps 14`） |
| `tools/plan_earth_regress.txt` | 图形改动后回归：`EARTH test`（39 fps）+ `SNAKE test` + `RUN hello.py` + `t_misc` + `MEM`（`HEAP min-free 7KB`）→ `serial_earth_regress.log` |
| `tools/plan_earth_lower.txt` / `plan_earth_i2.txt` | `earth test` / `EARTH test` 进不去的排查：源码版报 `ERROR: out of memory (heap) free=203180 largest=98292`（`serial_earth_lower.log`、`serial_earth_dbg.log`，`heap_free` 插桩显示解析后仅剩 71KB）→ 改 MINIPYB1 字节码 `A:\EARTH.PY`（4,733B）后：`earth` 交互 5s/203 帧/`frame_us 23269`/**42 fps**、`RUN A:\EARTH.PY test` 同；`serial_earth5.log`（字节码 test）、`serial_earth6.log`（小写交互 + RUN）、`serial_earth7.log`（缓存 largest-block 保护后复测） |
| `tools/plan_bench.txt` / `plan_bench_sec.txt` | **性能测试（`BENCH`）**：`BENCH`（全节）+ `VER`/`MEM`（跑完堆正常）→ `serial_bench1.log`（未加防折叠护栏的首版，乘法/64bit 被 GCC 折叠）、`serial_bench2.log`（护栏后最终数值）；`BENCH CPU`/`BENCH XYZ`(usage)/`BENCH ALU`/`BENCH FLASH`/`BENCH MEM` 逐节调用 → `serial_bench_sec.log`；回归 `plan_bench_regress.txt`（VER/MEM/DIR A:/hello.py/SNAKE test/MEM，跑完 HEAP free 235KB）→ `serial_bench_regress.log` |
| `tools/plan_std2a.txt` / `plan_std2b.txt` | **新标准库验收**（SD 编译器 `CC` + 6 头文件新测试）：`STD_STR2`（3956B 输出 10 行全对）、`STD_CHDR`（C 风格头名，1798B，5 行）、`STD_LIB2`（4447B，13 行含 `rand 16838 5758`/`arr sum 15 ...`/`assert ok`）、`STD_ASSERT`（255B → `before assert` / `Assertion failed (line 37)` + `exit code 1`）→ `serial_std2a.log`（旧编译器 6 头 OOM 现场：`ERROR: out of memory (heap) free=176192 largest=63476`）、`serial_std2b.log`（最终全过） |
| `tools/plan_pyide_test.txt` / `plan_ide1.txt` / `plan_ide2.txt` / `plan_ide3.txt` | **PYEDIT + REPL 验收**：`PYEDIT test` 自检（cls `111038280|000011111102000400666|200055555|77777839498|`、`match '('@5 -> 7`、t1..t5、屏幕模型 pal 里 `c8` 光标/`49` 配对/`07` 内建、OUTPUT 面板）→ `serial_pyide_test.log`；`PYEDIT A:\PYIDET1.PY` 键入+自动缩进+退格+Ctrl+S+Ctrl+R → `v 42`，`TYPE` 校验缩进、`RUN` 复现 → `serial_ide1.log`；`PYEDIT A:\PYIDET2.PY` + Ctrl+T 终端（`a=6`/`a*7`→`42`/`print("in term")`/Ctrl+D）→ `serial_ide3.log`（`serial_ide2.log` 为首次失败版：REPL 是全新解释器，IDE 里键入的 `a=6` 不在 REPL 里 → `NameError: a is not defined`，属预期） |
| `tools/plan_repl.txt` / `plan_pybprobe.txt` | **REPL 与字节码 VM 迭代器修复验证**：`REPL` 会话（`x = 5 + 3`/`x`→8/`print("hi", x*2)`→`hi 16`/`def f(a, b=10):` 续行/`f(1)`→11/`[1, 2, 3]`/`import math`/`math.sqrt(16)`→4/`1/0`→`ERROR: division by zero (line 1)`/Ctrl+D 退出）→ `serial_repl.log`；`B:\PYB_PROBE.PY`（`for ii in range(len(p))` 计数 + `base_of` 函数）→ `serial_pybprobe.log`（Value union 改动后 `for 0`/`base ` 的回归现场，修 `V_ITER` 模式字段为 `sub` 后 `for 14`/`base X.CPP`） |
| `tools/plan_regress2.txt` | **新固件回归**：`CCEDIT test` 自检 + `CC ISA.CPP`（2132B，28 行 + 输入 7/hello → `GOT 7 hello`）+ `STD_TEST`（1564B 8 行）+ `STD_ALGO`（1673B 10 行）+ 清理（DEL PYIDET1/2、hello.cpp.EXE、B:\PYB_PROBE.PY）→ `serial_regress2.log` |
| `tools/plan_ide_test.txt` | **CCEDIT 自检**（无图形）：`CCEDIT test` → 词法配色类串（`111033338808|...`）、`[`/`{` 配对下标、`f(`→`f()` pos=2、`)` 跳越 pos=4、空对 Backspace、`int main() {`+Enter → `{\n  \n}`、续行缩进、行首 `}` 回退、屏幕模型 chr/pal 30 列 × 16 行（含光标 `0x80`/配对 `0x40` 标记、`pal02` 中 `c9`/`49`）、OUTPUT 面板 30 列换行（`Compiled IDET2.CPP -> IDET2.EX` / `E (348 bytes)`）、`depth_colors` 6 色循环 → `serial_ide_test.log` |
| `tools/plan_ide_edit.txt` | CCEDIT 交互：`CCEDIT A:\IDET1.CPP`（新建）→ `RAW int x = f(`（自动补 `()`）→ `RAW )`（跳越）→ Ctrl+B 编译 → 面板/串口出现 `ERROR: Compile error: expected declaration ...`（编译错误路径）→ ESC 回编辑器 → Ctrl+S → ESC 退出 → `TYPE` 显示 `int x = f()#include <iostream>` → `serial_ide_edit.log` |
| `tools/plan_ide_build.txt` | CCEDIT 键入完整程序 + 保存 + 编译运行：`CCEDIT A:\IDET4.CPP`（空文件）→ `RAW int main() {` + Enter（大括号展开）→ `RAW cout << "hi!" << endl;` + Enter（引号自动成对 + 缩进）→ Ctrl+S → Ctrl+R → 串口出现 `Compiled IDET4.CPP -> IDET4.EXE (88 bytes)` + `hi!` → ESC/ESC → `TYPE A:\IDET4.CPP`（2 空格缩进、自动 `}`）→ `IDET4` 运行 `hi!` → `serial_ide_build3.log`（早期版 `serial_ide_build.log` 因 sink 里重复 `Serial.write` 导致字符翻倍、`serial_ide_build2.log` 修复后） |
| `tools/plan_ide_edit2.txt` | CCEDIT 自动缩进/去缩进串口验证：`int f() {`+Enter+`return 1;`+Enter+`}` → 文件得到 `{\n  return 1;\n}`（+自动配对的 `}`）→ `serial_ide_edit2.log` |
| `tools/plan_ide_prompt.txt` | CCEDIT 退出提示：输入 `xyz` → ESC（提示）→ ESC（取消）→ Ctrl+Q（提示）→ `y` 保存退出 → `TYPE A:\IDET5.CPP` = `xyz` → `serial_ide_prompt.log` |
| `tools/plan_ide_clean.txt` | 清理 IDE 测试文件（`DEL A:\IDET1..5.CPP/EXE`）并 `DIR A:\` 确认恢复默认文件 → `serial_ide_clean.log` |
| `tools/plan_repl_pow.txt` / `plan_pow_dev.txt` / `plan_mkmpyt.txt` | MiniPython `**`/`**=`/`//=`/链式比较：REPL 16 行（`2**10`→1024、`2**3**2`→512、`-2**2`→-4、`2**-1`→0.5、`4**0.5`→2、`10**9`→1000000000、`x **= 2`→9、`y //= 2`→3、`0<5<10`→1、`0<15<10`→0、`1<2<3<4`→1、`3>2>1`→1）→ `serial_repl_pow.log`；`A:\MPYT\t_pow.py`（源码解释）与 `A:\MPYT\t_powb.py`（`pycomp` 字节码）输出一致（`1024 512 -4 0.5 2 25 3 1 0 1 9 16 81 1000000000`）+ `MEM`/`DRIVES`/`SETIPINFO memsize=500`（clamp 400）/`DIR A:\` → `serial_pow_dev.log`；`MD A:\MPYT` → `serial_mkmpyt.log` |
| `tools/plan_regress3.txt` / `plan_earth_final.txt` | 重装后回归：`RUN hello.py`、`RUN A:\SNAKE.PY test`、`DELTREE A:\T2`（2 文件 2 目录）、`CC hello.cpp`（310B）+`hello`、`EARTH test`（`frame_us 23724 fps 42`）+ `SETIPINFO memsize=300/400` → `serial_regress3.log`、`serial_earth_final.log` |
| `tools/plan_clean2..6.txt` / `plan_rdtest*.txt` / `plan_check_b.txt` / `plan_newcard_verify.txt` / `plan_probe2.txt` | 清盘重建后的清理与排查：删 `A:\SDTEST.TXT`/`A:\SWAP.SYS`/`A:\MAIN.PY`；**`DELTREE A:\MPYLIB\FULL` 停在 `rmdir failed: A:\MPYLIB\FULL\micropython\bluetooth\aioble`（空目录但 f_unlink 拒绝）**，`RD`/`MD` 对照确认是新目录能删、该条目删不掉 → 最终用 `erase_flash` 重建 A:；新卡未插好时 `DRIVES`+`B:` 复探（`drive B: not ready`，`serial_probe2.log`）；新 64GB 卡答 Y 格式化后 `DIR B:\`/`DRIVES`/`CC hello.cpp`+`hello`/`MEM`/`DIR A:\` → `serial_clean2..6.log`、`serial_rdtest*.log`、`serial_check_b.log`、`serial_newcard_verify.log` |
| 新卡探测日志 | `serial_sd_newcard_n.log`（未插好 → `B: no SD card`）、`serial_sd_newcard_probe.log`/`probe2.log`（`-DMINIOS_SD_TEST` 诊断：`[SD] probe cmd0 try=0 -> 0xFF` ×20 全 0xFF）、`serial_sd_newcard_probe3.log`（插紧后 `cmd0 -> 0x01`、`cmd8 r8=0x01 r7=00 00 01 AA present=1` → 弹格式化询问，自动答 N）、`serial_sd_newcard_final.log`（正式固件：`B: SD card 59630MB total, 59628MB free` / `B: card raw 59638MB (volume 59630MB)`） |

| `tools/plan_mt1.txt` ~ `plan_mt8.txt` | **多任务 / swap 验收（本轮）**：`plan_mt1` 两个后台 PY + `START hello.py`（回收 `[BG] ... rc=0`）+ `KILL 2/3`（`rc=-2`）+ `MEM` 归零 → `serial_mt1.log`；`plan_mt2` swap 溢出（`MEM used 400/400`、`SWAP used 188KB out 193KB`；`KILL 2` 后 `used 107KB`、swap 仍 188KB；`KILL 3` 后 `SWAP used 0KB (out 193KB, in 188KB)`）→ `serial_mt2.log`；`plan_mt3` 两 380KB 进程占满 RAM+swap（`SWAP used 345KB out 353KB`）+ 第三个 `START` 被 `not enough memory: needs 800KB, free 679KB (RAM 0 + swap 679)` 拒绝 → `serial_mt3.log`；`plan_mt4` 后台 OOM（`[BG] PY.EXE pid=2 KILLED (OOM): OUT OF MEMORY: PY.EXE killed (need 1000 > limit 200KB)`）+ 进程表/堆上限 → `serial_mt4.log`；`plan_mt5` 复现并验证 `KILL` 自删 bug 修复（诊断打印 `[KILL]`/`[EXIT]`/`[REAP]`）→ `serial_mt5.log`~`serial_mt5d.log`；`plan_mt6` 前台 `RUN hello.py` 与后台并存 + 第 4 个并发 PY 任务被堆门禁拒（`heap too low: free 77KB largest 31KB, need 64KB for 24576B stack`）→ `serial_mt6.log`（首版无门禁时 `abort()` 重启，见 §23.4）；`plan_mt7` VM 占位 `A:\MPYT\t_spin.exe` ×7 占满进程表（第 8 个 `process table full (8/8)`）+ `KILL 3` 后槽位复用（pid=10）→ `serial_mt7.log`；`plan_mt8` 删残留 `A:\SWAP.SYS` + 前台 OOM 弹窗（`[POPUP] ...`）→ `serial_mt8.log` |
| `tools/plan_regress4.txt` | **proc/term 改动后全量回归**：`VER / DIR A: / DRIVES / MEM / RUN hello.py / RUN hello.bat / SNAKE test / CC hello.cpp + hello / t_pow.py / CCEDIT test / PYEDIT test / BENCH CPU / DELTREE / PS / MEM / DIR B:` 全部通过 → `serial_regress4.log` |
| `tools/plan_bigcc.txt` | **新 `CC.PY`(37,902B) 真机编译验证**：`DIR B:\BIN` 见 `CC.PY 37855`；`CC B:\TESTS\STD_TEST.CPP` → 1564B、`STD_STR2` → 3956B、`STD_LIB2` → 4447B、`STD_MANY.CPP`（6 头 ~40 函数）→ 3962B，**EXE 大小与 PC 字节码编译器完全一致**；编译后 `MEM: HEAP free 231KB min-free 55KB`、`SWAP (out 45883KB, in 35078KB)`（大源编译计费会溢出到 swap 记账）→ `serial_bigcc.log` |
| `tools/plan_bigcc2.txt` | 上一步 EXE 逐个运行（输出在源文件同目录 `B:\TESTS\`：`STD_TEST.EXE` 8 行、`STD_STR2.EXE` 10 行、`STD_LIB2.EXE` 12 行、`STD_MANY.EXE` 13 行）——每行都与 PC `vm_sim` 输出一致；`MEM: HEAP free 232KB, min-free 205KB` → `serial_bigcc2.log` |
| `tools/plan_bigcc3.txt` | 越界用例：`CC B:\TESTS\STD_ALL.CPP`（13 头全 include，估算峰值 167KB）→ `ERROR: out of memory (heap) free=172084 largest=94196` + `exit code 1`，`STD_ALL.EXE` 未生成；`MEM` 正常 → `serial_bigcc3.log` |
| `tools/plan_pages.txt` | **终端页面**：`PAGE`→`Page 1/10`；`PAGE 2`→`[PAGE] 2` + 新页标题 `--- page 2 ---`；`PAGE 1` 整屏还原 DIR 输出；串口 `ESC 3`/`ESC 0`→`[PAGE] 3`/`[PAGE] 10`；`PAGE 11`/`PAGE 0`→`page out of range`；`display_mode=graph` 下 `PAGE 2` 被拒（`[PAGE] unavailable (graph mode)`）；`MEM` 堆 232→220KB（3 页）→ `serial_pages.log`（见 §24） |
| `tools/plan_memprot.txt` | **内存保护压测**：`SETIPINFO memsize=500`→`clamped`（total 400）、`=0`→`invalid memsize`+`nothing saved`、`=4`→`min 32KB, clamped`（total 32）；`PY t_oomhi.py` 超限被杀+弹窗；`START t_memhold 300 A/B/C` → `MEM used 400KB/400KB` + `SWAP 188KB→482KB (out 494KB)`；第 4 个 `START` 被 `not enough memory: needs 800KB, free 542KB (RAM 0 + swap 542)` 拒；`KILL 3/4/5` 后 `MEM/SWAP` 归零（`out 494KB, in 482KB`）→ `serial_memprot.log`（见 §8.4） |
| `tools/plan_wifi1.txt` | **WiFi 扫描**：`WIFI` 状态（未开射频时 `mac=` 取自 setupinfo）；`WIFI SCAN` → `[WIFI] init heap=195KB` / `ready … heap=137KB` / 13 个网络（`0 rssi -26 ch11 WPA3 MyWifi` 最强）；`WIFI OFF` → `[WIFI] off heap=177KB`；`MEM` 堆 195→136→177KB → `serial_wifi1.log`（见 §25） |
| `tools/plan_wifi2.txt` | **WiFi 连接与数据通路**（密码已替换为 `********`）：`WIFI CONNECT MyWifi <pass>` → `WiFi connected: ip=192.168.1.82 gw=192.168.1.1 rssi=-26`；`WIFI` 状态 `CONNECTED / ssid / gw / mask / rssi`；`WIFI TCP 1.1.1.1 53`→`OK 227ms`、`WIFI TCP www.baidu.com 80`→`dns=183.240.99.224 OK 45ms`；`WIFI HTTP example.com /`→`HTTP/1.1 200 OK`（888 bytes）、`www.baidu.com /`→`HTTP/1.0 200 OK`（4096 bytes）→ `serial_wifi2.log` |
| `tools/plan_regress5.txt` | **WiFi 版固件回归**：`VER / WIFI / MEM / DIR A: / DRIVES / DIR B: / RUN hello.py / RUN A:\SNAKE.PY test / CC B:\TESTS\STD_MANY.CPP`（**此例失败**：`out of memory (heap) free=133896 largest=51188`）/ `CC hello.cpp + hello / BENCH CPU / CCEDIT test / PYEDIT test / PAGE 2+1 / START t_memhold 300 + KILL / SETIPINFO memsize=4 与 400 / MEM` → `serial_regress5.log` |
| `tools/plan_cc_wifi.txt` | WiFi 版固件下的编译边界：`ISA.CPP`(2132B)、`STD_CMATH`(951B)、`STD_CSTDIO`(719B)、`STD_ALGO`(1673B)、`STD_IOSTREAM`(375B) 全部编译成功；`STD_STR2` 失败（`free=133928 largest=51188`）→ `serial_cc_wifi.log` |
| `tools/plan_final4.txt` | 最终固件（含 WiFi）冒烟：`WIFI`（`mac=B0:81:84:96:E6:A0` 来自 setupinfo）/ `MEM`（`HEAP free 195KB`）/ `hello.py` / `PAGE 2+1` / `WIFI ON`（195→130KB）/ `WIFI`（`DISCONNECTED active=1`）/ `WIFI OFF`（→171KB）/ `VER` / `CC STD_LIB2` 与 `STD_STR2`（WiFi OFF 后因堆碎片失败 `largest=31732`）→ `serial_final4.log`；`serial_wifi0_boot.log` 为 `-DMINIOS_WIFI=0` 构建的开机日志（`boot free=232KB`） |
| `tools/plan_maze1.txt` | **3D 迷宫屏保测试**：`VER` / `WIFI`（`STOPPED active=0`）/ `RUN A:\MAZE.PY test` → `maze map 21 cells 10 build_us 184643`、`frames 60 px 21038`、`render_us 6076 / flush_us 15121 / frame_us 21197`、`fps 47` + 30×17 ASCII 走廊画 / 之后再 `WIFI`（仍 `active=0`）/ `MEM`（`HEAP free 192KB`）/ `DIR A:\`（`MAZE.PY 4950`）→ `serial_maze2.log`（同内容复跑 `serial_maze1.log`） |
| `tools/plan_maze2.txt` | **交互模式**：`RUN A:\MAZE.PY`（随机种子）跑 3s → 串口 `q` 退出 → `maze frames 142 / render_us 6185 / flush_us 15844 / frame_us 22029 / fps 45` 回提示符；`VER`/`MEM`/`DIR A:\` 正常 → `serial_maze3.log` |
| `tools/plan_maze3.txt` | 清理 + **裸命令**：`DEL A:\MAZEDBG.PY` → `Deleted`；`MAZE test`（`runFile` 自动补 `.PY`）同样输出统计与采样画 → `serial_maze4.log` |
| `tools/plan_mazedbg.txt` | 内存探针（`tools/mpytests/maze_dbg.py` → `A:\MAZEDBG.PY`，569B 字节码）：逐阶段 `heap_free()` → `d0 169444 / d1 vis 151796` 后第 2 个列表（625 元素）`append` 扩容抛 `ERROR: out of memory (heap) free=170292 largest=118772` → 定位到"大列表需要大连续块"→ 降到 CELLS=10（441 元素）→ `serial_mazedbg.log` |
| `tools/plan_maze4.txt` | **长时间交互稳定性**：`RUN A:\MAZE.PY` 跑 12s → 524 帧（`render_us 6270 / flush_us 15852 / frame_us 22123 / fps 45`）→ 串口 `q` 退出 → `MEM: HEAP free 192KB, min-free 105KB`（无泄漏）→ `serial_maze5.log` |
| `tools/plan_regress6.txt` | 迷宫固件回归：`VER / RUN hello.py / SNAKE test / EARTH test`（80 帧，`render_us 8946 / flush_us 15607 / frame_us 24554 / fps 40`）/ `CC hello.cpp` → 310B / `DIR A:\`（含 `MAZE.PY 4950`）/ `DRIVES`（A: 4980KB total 4820KB free；B: 30539MB）→ `serial_regress6.log` |
| `tools/plan_maze6.txt` | **闪色/速度修正第一版**（加 mip，速度未改）：`MAZE test` → `px 32230`、`render_us 10396 / fps 39`、ASCII 画整屏 `#` → 排查`tools/mz_probe.py` 发现是相机停在墙前 0.728（`lineH 185 > 135`），不是渲染错 → `serial_maze6.log`（`_mzpc` 见 `mzprobe.out`：`perp min 0.728 max 0.728`） |
| `tools/plan_maze7.txt` | **mip 混合带收窄后**：`MAZE test` → `px 32400`（贴墙）、`render_us 8701 / fps 42`；交互 `RUN A:\MAZE.PY` 9s+`x` → 366 帧 `render_us 7719 / flush_us 16032 / frame_us 23752 / fps 42`；`MEM`（`HEAP free 192KB, min-free 105KB`）→ `serial_maze7.log` |
| `tools/plan_maze8.txt` | **去浮动 + 稳定验证**：交互 `RUN A:\MAZE.PY` 12s+`x` → 482 帧 `render_us 8194 / flush_us 15943 / frame_us 24138 / fps 41`；`RUN A:\MPYT\mz_fixed.py`（固定地图固定相机）→ `mx ray px 20894` + 走廊透视画；`MEM` 正常 → `serial_maze8.log` |
| `tools/plan_mzfix.txt` | 定点渲染自检 `RUN A:\MPYT\mz_fixed.py`（7×7 固定地图、相机 (1.5,1.5)、`ang=0`）→ `mx ray px 20894` + 30×17 走廊画 → `serial_mzfix.log`（用于区分"渲染几何错"与"相机贴墙"） |
| `tools/plan_chk1.txt` | **复现"maze/earth 不能用"**：`VER` / `MAZE test` → `ERROR: truncated bytecode code (line 0)` / `EARTH test` 同样 / `MEM` → `serial_chk1.log` |
| `tools/plan_chk2.txt` | 现场取证：`DIR A:\` → `EARTH.PY 4096`（应 4733）、`MAZE.PY 4856`（应 4912）、`SNAKE.PY 4490` ✓；`DIR B:\GAMES`（`DOOM.PY 11984`）、`DIR B:\LIB`（13 头）→ `serial_chk2.log` |
| `tools/plan_chk3.txt` | 重新上传后的验证：`MAZE test`（`frames 60 px 32400 / fps 41`，采样画整屏 `#` = 相机贴墙，已另修）+ `EARTH test`（`px 9845 / fps 41` + 球体 ASCII）→ `serial_chk3.log` |
| `tools/plan_doom2_test.txt` | Doom v2 首版 `RUN B:\GAMES\DOOM.PY test`（24,903B 字节码）：`doom target 0 alive 5 score 100 hit 1 / doom levels 3 map 32x32 sector 1 ranged 1 / maze_us 4948 bill_us 179 flush_us 14954 / rend_us 25703 logic_us 3893 / frame_us 30241 fps 33 / hp 75 ammo 34 fired 2 live_shots 0 save_ok 1` + 17 行走廊 ASCII → `serial_doom2_test.log` |
| `tools/plan_doom2_test2.txt` | 加 `lv_ok` 关卡自检后复跑：`doom levels 3 lv_ok 3 ...`（三张图都能加载、出生点可站、实体表非空）+ `MEM`（`HEAP free 175KB, min-free 56KB`）+ `BENCH CACHE` 回归 → `serial_doom2_test2.log` |
| `tools/plan_doom2_play.txt` | 交互全流程：`RUN B:\GAMES\DOOM.PY` → `DOOM2 title` → `\r`（新游戏）→ `DOOM2 sector 1 COOLING TUNNELS` → `RAW w/w/d/e/s/f` → `ESC` → `DOOM2 exit sector 1 score 0 hp 100`；`DIR B:\GAMES` 见 `DOOM.SAV 171`；`TYPE B:\GAMES\DOOM.SAV` 输出 `DOOMSAVE2 / L 0 / P 5.59945 4.59767 0.0772512 / S 100 39 0 11.7387 / E 0..7 / I 0..5` → `serial_doom2_play.log` |
| `tools/plan_doom2_cont.txt` | **读档续玩**：`RUN B:\GAMES\DOOM.PY` → `RAW c` → `DOOM2 loaded save lv 1 hp 100` → 简报 `\r` → `ESC` 存盘退出；`TYPE` 显示坐标/弹药沿用存档（`S 100 38 0 14.0838`）→ `serial_doom2_cont.log` |
| `tools/plan_doom2_reg.txt` | 本轮回归：`MAZE test`（新采样：走廊 ASCII + `fps 41`）/ `EARTH test`（`fps 42`）/ `SNAKE test` / `RUN hello.py` / `RUN B:\GAMES\DOOM.PY test` / `MEM`（`min-free 7KB`）→ `serial_doom2_reg.log` |
| `tools/plan_title.txt` | 标题版面自检：`VER` / `RUN B:\GAMES\DOOM.PY test` → **`doom title_oob 0 lines 8 maxlen 27`** + `frame_us 30223 fps 33` / `DIR B:\GAMES`（`DOOM.PY 25338`、`DOOM.SAV 171`）/ `MEM`（`HEAP free 175KB, min-free 56KB`）→ `serial_title1.log` |
| `tools/plan_pg2.txt` | 图形程序里的终端叠加层 + `VER`/`CLOCK`：`VER`（只两行）/ `CLOCK` / `CD DOCS`→`cd docs`（大小写规范化）/ `PAGE`/`PAGE 2`/`PAGE 1` / `A:\MAZE.PY` 交互中 `ESC 3` → `[PAGE] 3 (overlay)` → `x` → `[PAGE] overlay closed` → `ESC` 退出 / `B:`→`CD GAMES`→`DOOM` → `\r` → `ESC 1` → `[PAGE] 1 (overlay)` → 再 `ESC 1` → `z` 关闭 → `ESC` 退出 → `serial_pg2.log` |
| `tools/plan_pg3.txt` | `cd` 大小写规范化全套：`MD A:\TestDir` + `cd testdir` → `A:\TestDir>` / `CD b:\games` → `B:\GAMES>` / `cd ..` → `B:\>` / `A:` / `RD A:\TestDir` / `cd docs\..` → `A:\>` → `serial_pg3.log` |
| `tools/plan_regress7.txt` | 本轮回归：`DIR A:\` / `hello.py` / `SNAKE test` / `EARTH test`（41fps）/ `CC hello.cpp` 310B + `hello` / `MEM` / `DIR B:\TESTS` / `MAZE test`（41fps，走廊 ASCII）→ `serial_regress7.log` |
| `tools/plan_pg4.txt` | 页内容隔离 + 新页提示符 + `VER`/`CLOCK`：`PAGE 2` → `ECHO page2-marker` → `SCRDUMP`（第 0 行 `A:\>Page 2/10`）→ `PAGE 1` → `PAGE 2` → `SCRDUMP` → `PAGE 1` → `VER` → `CLOCK` → `serial_pg4.log` |
| `tools/plan_pg5.txt` | `SNAKE` 文本程序运行中切页：`SNAKE` → `RAW \x1b2`（`[PAGE] 2 (overlay)`）→ `RAW x`（`overlay closed`，键被吞）→ `RAW q` 退出 → `PAGE 2` + `SCRDUMP`（页 2 只含自己的内容，无蛇棋盘）→ `PAGE 1` → `SNAKE test` → `DIR A:\` → `serial_pg5.log` |
| `tools/plan_pg6.txt` | 图形叠加层 + 回归：`MAZE` 交互 → `RAW \x1b3` → `RAW z` → `RAW \x1b` 退出（291 帧 / fps 60）/ `EARTH test` 40fps / `hello.py` / `CC hello.cpp` 310B / `hello` / `MEM` → `serial_pg6.log` |
| `tools/plan_swap2.txt` | **交换区大小配置（本轮）**：`MEM`→`SWAP 1024KB on B:\SWAP.SYS`；`SETIPINFO SD_SWAP=512`→`[VMEM] create B:\SWAP.SYS 512KB`+`Swap: B:\SWAP.SYS 512KB`+`SD_SWAP=512 OK (swap 512KB on B:\SWAP.SYS)`；`MEM`→512KB、`DIR B:\SWAP.SYS`→`524288 bytes`；`SETIPINFO FLASH_SWAP=500` 再 `SD_SWAP=0`→`[VMEM] create A:\SWAP.SYS 500KB`+`MEM`→`on A:\SWAP.SYS`；`FLASH_SWAP=0`→`Swap: off (SD_SWAP=0, FLASH_SWAP=0)`+`MEM`→`SWAP: off (no swap file)`；恢复 `SD_SWAP=1024 FLASH_SWAP=256`→`B:\SWAP.SYS 1024KB`；`SD_SWAP=abc`→`swap size must be a number in KB (0 = off)`+`nothing saved`；`FLASH_SWAP=9999`→`FLASH_SWAP=9999 OK (swap size range 0..2048KB, clamped; ...)`；`TYPE A:\setupinfo.txt` 见 `SD_SWAP:1024`/`FLASH_SWAP:256`；`DEL A:\SWAP.SYS` → `serial_swap2.log` |
| `tools/plan_swap3.txt` | `SETIPINFO SD_SWAP=1536` → `[VMEM] create B:\SWAP.SYS 1536KB` / `MEM`→`1536KB` → `serial_swap3.log`；随后 `serial_boot.py` 复位抓启动日志（`serial_swap_boot.log`）：`Swap: B:\SWAP.SYS 1536KB (soft pool + swap)`（配置持久生效）|
| `tools/plan_num.txt` | **新 C++ 库单头用例**（WiFi 固件）：`CC B:\TESTS\NUM1.CPP`→`NUM1.EXE 2128B`→`lcm 12 42 0 / absdiff 7 7 / evenodd 1 1 / between 1 0 / mid3 5 5 / ipow 1024 81 / digits 15 5 1 / rev 21 -54 / pal 1 0 / tri 55 fib 55 1`；`NUM2.CPP`→`dig 6 15 / nearly 1 0 / lerp 12.50 / sign -1.0 1.0 / finite 1 0 / inf 1 0 / big 1 1 1 / eps 1`；`NUM3.CPP`→`up 1 1 1 / ms2s 1.50 / hypot3 3.00 / clamp01 1.00 0.00 0.25 / smooth 0.50 / round_to 3.14 3.00`；`NUM4.CPP`→`hex 31 255 -16 / div -4 1 3 1 / rand 1 1 / atoi 42 atof 3.50`；`NUM5.CPP`（string）**此轮旧编译器下 OOM**（`free=129236 largest=42996`）→ `serial_num.log` |
| `tools/plan_num5.txt` | 换新 `CC.PY`(37,902B, `bb_add` 分块) 后复跑：`NUM5.CPP`→`NUM5.EXE 2649B`→`padl [007] padr [ab...] / count 2 2 / trunc [hel] [hi] / cap [Hello] [] / swap [AbCd Xy] / ins [hello] [hi!] / rem [abc] / up [HI THERE]`；`STD_LIB3.CPP`（iostream+numeric+cfloat）→`3662B`→22 行全对；`MEM`（`HEAP free 190KB, min-free 34KB`、`SWAP out 10474KB in 8539KB`）→ `serial_num5.log` |
| `tools/plan_lib3.txt` | 新头文件多头用例（旧 `CC.PY`）：三个都报 `out of memory (heap)`（`STD_LIB3` `free=128944 largest=57332`）→ 触发 `bb_add` 分块优化 → `serial_lib3.log` |
| `tools/plan_lib45.txt` | 新 `CC.PY` 下 `STD_LIB4.CPP`→`3395B`（12 行全对）、`STD_LIB5.CPP`→`2720B`（`padl [007] ... line [hello world]`，输入 `hello world`）→ `serial_lib45.log` |
| `tools/plan_lib_many.txt` | 编译内存边界：`STD_STR2.CPP`→`4100B`+10 行输出全对（**此例现在能编过**）；`STD_LIB2`/`STD_MANY` 仍 `out of memory (heap) free=129212/129200 largest=45044/42996`；`MEM`（`min-free 10KB`、`SWAP out 17741KB in 13690KB`）→ `serial_lib_many.log` |
| `tools/plan_mpy3a.txt` | REPL 里连导入 `binascii`/`base64`/`struct`：`hex 4869 Hi / hex2 1 4869 Hi / b64 TWFu Man / b64b TQ== M TWE= Ma / url YX5i 1 / rt 1`，**`import struct` 时 `abort()` 重启**（5.1KB 模块 AST 吃穿堆，`Backtrace: 0x4037fc29...`）→ `serial_mpy3a.log` |
| `tools/plan_mpy3.txt` | 新模块逐个跑脚本（`RUN A:\MPYT\t_lib3*.py`）：`t_lib3a`（binascii+base64）、`t_lib3s`（struct 紧凑版：`p1 05000000 [5] / p2 fffe [-2] / p3 fbffffffffffffff [-5] / p4 18 [1, -2] [7] / p5 [-32768] [65535]`）、`t_lib3b`（`mean 5 median 4.5 2 / mode 5 / pv 2.66667 sd 2 / fn 1 0 1 / flt [a.py, B.PY]`）、`t_lib3g`（`g1 [A:\DOCS\DEV.TXT, A:\DOCS\MANUAL.TXT] / g2 [A:\MPYLIB\binascii.py] / g3 []`）、`t_lib3t`（`t0 [1970, 1, 1, 0, 0, 0, 3, 1] / fmt 1970-01-01 00:00:00 / t2 [2023, 11, 14, 22, 13, 20, 1, 318] / fmt2 2023-11-14 1700000000`；`now 00:00:27.2293` 是"秒带小数"bug，已修）、`t_lib3m`（`fact 120 479001600 / comb 120 1 0 / perm 20 120 / gl 6 6 12 0 / prod 24 0.75 / ang 180 1`）、`t_lib3u`（`const 7 0 / stack: 0 / GC: total: 260800 used: 102384 free: 158416`）→ `serial_mpy3.log` |
| `tools/plan_regress8.txt` | 本轮全量回归：`t_lib3t`（修后 `now 00:00:10 3`）/ `hello.py` / `SNAKE test` / `EARTH test`（42fps）/ `MAZE test`（41fps）/ `CC hello.cpp`+`hello`（`hello.EXE 328B`，因 IOSTREAM 新增 `read_line()`）/ `CC STD_TEST.CPP`→1654B+8 行 / `DIR B:\LIB`（15 file 27131B）/ `DIR A:\MPYLIB`（20 file 29576B）/ `DRIVES` / `MEM` → `serial_regress8.log` |

### 16.3 复现步骤

```powershell
# 1) 构建并烧录
F:\1231\Mini_OS\build.ps1
F:\1231\Mini_OS\build.ps1 upload
# 2) 跑验收剧本（例如 core）
python F:\1231\Mini_OS\tools\serial_run.py COM4 115200 F:\1231\Mini_OS\tools\plan_core.txt F:\1231\Mini_OS\serial_core.log
# 3) 看日志
Get-Content F:\1231\Mini_OS\serial_core.log -Raw
```
> 注意：板子当前文件系统里的测试文件（如 `t2.cpp`/`oom.py`/`1234.TXT`）属于前面剧本留下的；要回到默认干净状态用 §1.4 的 `erase_flash` 再上传，首次启动会自动重建默认文件。

---

## 17. 扩展指南

### 17.1 加一个 shell 内置命令
1. 在 `shell.cpp` 写 `static void cmdXxx(const std::vector<std::string>& a, ShellOut& out)`，输出统一用 `out.printf/print/error`（自动支持 `>`/`>>` 重定向）；
2. 在 `isBuiltin` 名单加入大写命令名；在 `execTokens` 的内置分支加 `else if (up == "XXX") cmdXxx(a, out);`；
3. 在 `cmdHelp` 补一行（30 列内）；
4. 若命令会耗时，循环内调用 `proc_check_kill(proc_current())` 和/或 `vTaskDelay(1)`；
5. 若需要新的可执行类型，同时改 `runFile` 的扩展名白名单/入口表与 `execTokens` 的查找顺序。

### 17.2 加一个虚拟设备文件
在 `parseDev` 认可的 2 段路径基础上，改 `vfs_open`（`MFile::Kind` 分派）、`vfs_read/vfs_write`、`vfs_list`、`devSize`；设备常量名在 `A:\dev` 目录回调中列出。建议新设备保持“读/写都按 pos 偏移”的语义，和 `fb`/`screen` 一致。

### 17.3 加一条字节码指令
1. `compiler.cpp`：在 `enum Op` **末尾**追加（保持旧值稳定）；若需操作数，在 `putByte` 后按固定宽度写（u16/i32/i64）；
2. `CodeGen` 中生成；
3. VM `switch (op)` 实现（弹参数/判错/压结果）；必要时更新文档 ISA 表与 VM 校验；
4. 若改变了 `.EXE` 格式（而非仅追加指令），同步改 VM 头解析或升 `MINIEXE1` 魔数。

### 17.4 给解释器加内建函数
- `interp_py.cpp` `callBuiltin` 里增加 `if (name == "...") { ...; return true; }`；记得对产生的大字符串/列表调用 `pm_charge`；若需要阻塞输入，复用 `readLineEcho()`。
- 新语法：改 `Parser` 的词法/优先级函数，`Interp::eval/exec` 对应处理。

### 17.5 启用 WiFi/BT（TODO 路线）
- `setupinfo` 已有 `WIFI_ON/BT_ON` 字段与 `SETIPINFO` 保存；在 `main.cpp` 初始化之后（或按需）根据 `g_setup.wifiOn/btOn` 调用 WiFi/BT 启动代码；
- 需同步评估 RAM（协议栈占用）与 `memsize` 默认/上限（当前 400KB 软池，真 SRAM 512KB）；
- 建议把连接/状态也暴露为 `A:\dev\net`（文本）以保持“一切皆文件”。

### 17.6 字体 / 屏幕
- 换字体：改 `tools/gen_font.py` 或直接替换 `font5x7.h` 的 `mini_font5x7[95][5]`（列主序，LSB 为行 0）；字模逻辑画布在 `Screen::drawGlyphRect` 里固定为 6×8（5 列字模+1 列间隔，8 行），换更宽字模需同步改该函数与 `FONT_W/FONT_H`、`MAX_COLS/MAX_ROWS`（`config.h` 与 `Screen` 默认值）。
- 中文：当前没有 CJK 字库；可行方案是生成 16×16 点阵表 + 等宽/双宽单元与 Unicode 码点（`TextCell.ch` 为 uint16_t，需换成 codepoint/索引并扩展行高与网格换算；改动面较大，用户已确认 v1 先不做）。

### 17.7 外设文件化
SD 卡已落地为 `B:` 盘（§6.4）；RTC、扬声器、麦克风、GPIO 等目前只由 M5 初始化、未暴露文件；可按 §17.2 的方式逐个加设备（例如 `A:\dev\rtc` 文本读写时间戳、`A:\dev\beep` 写入毫秒数响一声、`A:\dev\sdcard` 显示卡类型/总容量/挂载状态），保持 shell 重定向与 Python `read_text/write_text` 都能直接操作。

---

## 18. 排错手册

| 现象 | 原因/处理 |
|---|---|
| `DIR A:\` 报 `not found`、`setupinfo` 全部打不开 | 检查 `vfs.cpp::fatResolve` 是否误用 `/ffat/...` 前缀（FFat FS 层自动加 mountpoint，必须用 `/name`）；检查 `partitions.csv` 是否烧录到 0x8000 |
| 设备上已有脚本报 `ERROR: truncated bytecode code (line 0)` | `.pyb` 文件被写短（上传截断）：`cmdRecv` 现在 `vfs_size()` 复核（`RECV error: wrote N but file size is M`），`serial_put.py` 要求 `RECV ok <n> bytes` 的 n == 本地长度；重新上传即可（`MAZE.PY` 4856→4939、`EARTH.PY` 4096→4733 走过这一遭） |
| 启动串口 `E (...) vfs_fat_spiflash: f_mount failed ... No filesystem detected` | 首次/擦除后 FFat 尚未格式化，正常；代码随即 `FFat.begin(true)` 格式化并 `[setupinfo] created default...` |
| 构建报 `PermissionError: ... .platformio\platforms.lock` 或 `Unknown development platform` | 用 PIO 6.2（`F:\1231\.pio-venv\...`），设 `PLATFORMIO_CORE_DIR=F:\1231\.piohome`；不要用 PATH 的 4.2.1 |
| 构建报 `Failed to extract VCRUNTIME140.dll` | PyInstaller 版 esptool 失败；确认 `extra_scripts = post:pre_esptool.py` 且 `F:\1231\bin\esptool.exe` 存在（复制自 pioenv Scripts）；仅改 `pre:` 不生效 |
| 串口输入长命令错位/丢字符 | `kbd` 队列必须 512（`kbd.cpp::kbd_begin`）；测试脚本每条命令间留足采集/执行时间（`WAIT`）；长命令回声每字符刷新屏幕较慢 |
| 编译报 `'BIN' 未声明/常量错误` 一类 | Arduino `Print.h` 定义了宏 `DEC/HEX/OCT/BIN`；不要用这些名字做枚举/成员，改用带前缀名（参考 `E_BINOP/V_INT/S_EXPR`） |
| `M5Cardputer.Keyboard.KeysState` 编译错误 | 写成 `Keyboard_Class::KeysState ks;` |
| 屏幕文本可见但串口无输出、或反之 | `term_*` 同时写屏幕与 `Serial.write`；`TE`/`SCRDUMP` 等直接写 cells 的内容不会自动进串口（`SCRDUMP` 本身打印文本）；以串口验证时用 `SCRDUMP`/`TYPE` |
| 图形模式下底部 16px 黑条 | `gfxCellH = 135/17 = 7`，`17*7=119`；需要全屏像素时直接写 `A:\dev\fb` 或改映射（在 `Screen` 里用拉伸映射需处理图形滚动一致性） |
| 长输出折行/看起来乱 | 屏宽 30 列，终端自动折行；不是数据损坏；用 `SCRDUMP` 看网格或读串口日志确认 |
| TE 退出后屏幕全黑 | 正常：TE 退出时按设计清屏，shell 立即重印提示符；若卡住看是否在 `Save changes?` 状态栏等待 `Y/N/ESC` |
| OOM 弹窗后 shell 没回来 | `proc_wait` 弹窗 2.8s 后返回；确认没有在非任务上下文调用 `pm_charge`；看串口 `[OOM]`/`[POPUP]` 行与 `PS` |
| 运行 `.EXE` 报 `bad .EXE format` | 文件不是 `CC` 产物或首 8 字节不是 `MINIEXE1`；重新 `CC` 编译；`CC` 失败时旧 `.EXE` 可能还在 |
| 运行脚本报 `requires Mini_OS >= 2.00` | 源码首行 `minver` 高于固件 `1.0`；改声明 |
| 同名 `.CPP` 与 `.EXE` 大小写不一致 | FAT 大小写不敏感由 `fatResolve` 处理；显示名以输入为准；`CC` 输出统一 `.EXE` 后缀 |
| 串口脚本发 `ECHO` 创文件后内容缺引号/缩进 | 使用 raw ECHO 规则：整段带空格/`>`/`>>` 的文本用一对双引号包住（见 §9.1）；例：`ECHO "  cin >> x;" >> t2.cpp` |
| 想恢复出厂文件系统 | `esptool erase_flash` + 重新上传；首次启动重新格式化和生成默认文件 |
| 开机 `B: no SD card` / 未插卡时 `B:` 报 `drive B: not ready` | 确认卡插好（Cardputer 无卡检测脚，靠 MISO 上拉 + CMD0/CMD8 探测）；仍不行先断电重插；空卡座/探测失败不会进入 `SD.begin` |
| 开机出现 `Format SD card ... (Y/N)` | 卡在但 FAT 挂载失败（非 FAT/无文件系统/读错误）；`Y` 会 `SD.begin(..., format_if_empty=true)` 格式化（`f_mkfs(FM_ANY)`，仅在 `f_mount` 返回 13 时生效），`N`/ESC/Enter/20 秒超时则不格式化；测试脚本用 `serial_boot.py` 会自动答 `n` |
| `B:` 报 `drive B: not ready`，`DRIVES` 显示 `present, not formatted/ready` | 之前拒绝了格式化或格式化失败；重新访问 `B:` 会再次询问，或重启后按 `Y`；`SD` 格式化失败多为卡本身 I/O 错误/不支持 |
| `REN` 报 `cannot rename across drives` | `REN` 只能同盘内重命名；跨盘请 `COPY A:\x B:\y` 后 `DEL` 源文件 |
| 卡上 `DIR B:` 提示符是 `A:\>` | 正常：`DIR B:\` 只列出 B: 目录，不改变当前盘；要切换用 `B:` 或 `CD B:\...` |
| 运行中拔 SD 卡后访问 `B:` 失败 | 无卡检测脚，不自动降级；重新插卡/重启恢复（重启会重新探测与挂载） |
| `FORMAT B:` 显示 `B: format failed` | 看串口 `[SD] fmt: init pdrv=... -> N`：`-1` 表示 `sdcard_init` 拿不到 diskio 号/探测失败；`0` 为成功（`f_mkfs` 的 `FRESULT`，0=FR_OK）。已挂载状态下直接 `SD.end()` 后 `sdcard_init`，不要走 `probeCard()`（实测 `SD.end()` 后 `probeCard()` 的 CMD0/CMD8 不应答） |
| `RECV error: got X / N` | 串口上传丢字节；现在协议是「256B/块 + 每块 ACK `K`」，主机等不到 `K`（8s）报 `NO ACK at X/N` 并整文件重试；设备端 `readBytes` 短读（<块长）也按错误结束；检查是否在 RECV 期间又发了命令（`g_kbd_serial_pause` 期间的字节都被当作文件内容）；旧固件的 96B/4ms 连发协议在 FFat 写盘卡顿时会稳定丢字节（19KB 丢 415B），已废弃 |
| 运行 `.py` 报 `ImportError: module 'x' not found` | `x` 不在脚本所在目录 / `A:\MPYLIB\` / `B:\MPYLIB\`（文件名须 `<模块名>.py`，大小写不敏感）；`A:\MPYLIB\full\...` 里的原始 micropython-lib 文件**不在**搜索路径（它们不保证能在 MiniPython 子集下运行） |
| `ImportError: dotted module name 'os.path' is not supported` | import 只支持单层模块名；`os.path` 用扁平模块 `os_path`（`from os_path import join` 或 `import os_path`） |
| `ERROR: ImportError: syntax error in module 'x' (...)` | 模块源码含 MiniPython 子集不支持的语法（类/字典/异常/跨行字面量等）；用 `TYPE A:\MPYLIB\x.py` 看源码并按子集改写 |
| `ERROR: out of memory (heap) free=... largest=...` | 源码解释器的真实堆耗尽（与软内存池无关）——脚本 AST（≈18–20B/源码字节：earth.py 7KB → ≈133KB）与 import 的模块 AST（每模块 ≈15–45KB）常驻堆：启动可用 ≈214KB；实测 3 个模块 + 脚本正常（最低 ~71KB），8 个同进程 OOM；`EARTH.PY` 源码版（AST 133KB+纹理 5KB+球面缓存 38KB）多轮后也 OOM。对策：大脚本用 `python tools/pycomp.py file.py` 编译成 MINIPYB1 字节码（`A:\EARTH.PY` 即这样，4,733B，内存 ~10KB）；`pycomp.py` 的 `BUILTINS` 表要含脚本用的内建名（已补 gfx/getkey/scr/时间/数学/os/heap）；减少同时 import 的模块数；`heap_free()` 可在脚本内查余量；词法 token 已用 `deque` 且 parse 后即释放 |
| `AttributeError: module 'x' has no attribute 'y'` | 模块里没有函数/变量 `y`；若 `y` 是函数则直接 `x.y(...)` 调用；`mod.attr` 只能读模块全局变量（函数名不能当值传递——无函数值） |
| `ImportError: cannot import name 'x' from 'mod'` | `from mod import x` 的 `x` 既不是 mod 的函数也不是 mod 的全局变量 |
| 脚本里 `import` 后 `python` 脚本被 `pycomp` 编译失败（字节码） | `MINIPYB1` 字节码 VM 不支持 `import`（只有 28 条指令）；带 import 的脚本走**源码解释器**（不要 `pycomp`）；`cc_mini.py` 等被 pycomp 编译的程序本来也不用 import |
| `CC` 报 `ERROR: truncated bytecode code` | `B:\BIN\CC.PY` 上传不完整（RECV 失败）→ 重新 `serial_put.py` 上传 `tools/cc_mini.pyb` 到 `B:\BIN\CC.PY` |
| `CC` 中途 `abort()`/`operator new` | 编译器在设备上内存不足：确认用字节码 `CC.PY`（非源码 `.PY`）、`TH`；`tools/pyb_sim.py --heap`/`cc_heap.py` 估算峰值；回收 `session` 里其它进程（`MEM`/`PS`） |
| 长时间编译后 `task_wdt` 重启 | 长忙循环未让出 CPU；`run_pyb` 已每 8192 指令 `vTaskDelay(1)`，其它任务里加长循环需同样处理 |
| `MINIPYB1` 源码（`.PY`）跑出 `ERROR: ... (line 0)` | 字节码无行号表，运行期错误的行号固定 0；编译类错误把源码行写在消息里（`source line N`） |
| `DIR A:\` 只列出 `dev`（或只看到一部分条目），但 `TYPE`/打开文件都正常；重启后 `[setupinfo] created default...` 又出现 | `A:` 的 FAT 根目录损坏（常见于写盘同时被硬复位，例如刚开机自动生成样例文件时立刻复位）。`A:` 无日志/journal，根目录 readdir 失效但按名查找仍可用。恢复：`esptool erase_flash` 后重烧固件（`A:` 重建，SD 卡 `B:` 不受影响） |
| `CC` 报 `unknown function: printf` / `sort` / `sqrt` 等 | 设备上的 `B:\BIN\CC.PY` 是旧版本（28,320B，无标准库内建）；上传新的 `tools/devfiles/BIN/CC.PY`（30,584B）。`#include <cmath>` 找不到头文件时会被当成内置头忽略，不会报错 |
| `CC` 报头文件里的函数 `min/abs/puts/print` 找不到（而 `printf/sort/sqrt` 能用） | 走的是**回退编译器**（没有 `B:\BIN\CC.PY`/`A:\BIN\CC.PY`）——回退编译器忽略 `#include`，不加载头文件源码；把 `CC.PY` 放回 `B:\BIN\`，或只用内建函数 |
| 编译错误行号比源文件行号大几十行 | `source line N` 是 include 展开后的文本行号（头文件内容被内联在前面）；按展开后行号理解即可 |
| `printf("%s", x)` 运行时报 `Runtime error: printf: %s expects string` | `%s` 只接受字符串值；数值用 `%d/%g/%.2f`；`printf` 没有 `*` 宽度/精度、`%n` 等完整 C 特性 |
| `Guru Meditation Error ... Stack canary watchpoint triggered (PY.EXE)` | 源码解释器 `eval/exec` 递归较深踩爆 PY 任务栈；任务栈已从 10240 提到 **24576**（`shell.cpp::runFile`），仍溢出就把长表达式链/深层嵌套拆成多条赋值语句（每层 `Value` 局部 ≈200B）；`MINIPYB1` 字节码路径栈压力小 |
| `abort() was called at PC ...` 且回溯里有 `__cxa_allocate_exception` / `_Znwj` | 抛 `bad_alloc` 时堆已彻底耗尽（异常对象本身也要堆分配）→ `std::terminate`；通常是脚本 token 表/模块 AST 常驻堆太多或一次 import 太多模块（贪吃蛇 4490B 脚本在 token 常驻时就触发过）。现已把脚本/模块的 `deque<Tok>` 在 parse 完立即释放、PY 栈 24KB；仍不够就减少同时 import 的模块数、拆小脚本或改用 MINIPYB1（字节码路径不支持 import） |
| `getkey()` 一直返回 0 / 按键没反应 | `getkey` 只读 `kbd_get(&ev,0)`（非阻塞）：串口注入需 `tools/serial_run.py` 的 `SEND`（会追加 `\r`，即一个 KC_ENTER=13 事件，脚本里当作未知键忽略）；物理键需 M5Cardputer 键盘任务正常运行（`kbd_begin`）；方向键返回 301..304 而不是字符，脚本要单独判断 |
| `gfx_sphere: no texture (call gfx_tex(w,h,data) first)` / `gfx_tex: bad w/h/data size` | 先 `gfx_tex(w,h,data)`，`data` 为 w*h*2 字节 RGB565 小端字符串（`len(data) ≥ w*h*2`，w≤512 h≤256）；`gfx_sphere` 需 4 参数（cx,cy,r,rot） |
| 图形脚本跑几秒被 `task_wdt` 重启（`CPU 0: PY.EXE`） | 脚本死循环不让出 CPU（地球 demo 80 帧循环最初没让出 → 5s 看门狗）。循环里每帧/每若干步 `sleep_ms(1)`（`vTaskDelay(1)` 让 idle 任务喂狗）；`run_pyb` 编译已每 8192 指令让出 |
| 图形脚本 `ERROR: out of memory (heap)` 或 `gfx_sphere` 很慢 | 球面缓存占 3×包围盒字节（R=56 → 38KB），脚本 AST+纹理+缓存把 ~214KB 堆用紧（实测 `min-free 7KB`）；`esp_get_free_heap_size() < np*3+16384` 时 `gfx_sphere` 自动退回逐像素直算（慢，不崩）。减少脚本体积/不 import 模块/缩小半径可省；`EMPTY` 别同时跑 `MEM` 大输出 |
| 图形模式下 `print` 结果把地球盖花 | 图形模式 `term` 输出走 `putCell` → 字符点阵直接画进 fb；交互不要 `print`，只 `gfx_text`；统计信息留到 `gfx_mode(0)` 后再 `print` |
| `BENCH` 的 ALU 数字异常小（如 mul/int64 循环像没了、div 走了魔法乘） | GCC -O2 把基准内核优化掉了：重复 `a=a*k` 折成 `a*=k^8`、重复 `a=a+k` 折成闭式 `a+8kn`（循环消失，被 `mull/muluh/nsau/src` 取代）、常量除数 `/3` 换成魔法乘移位、浮点常量折进指令。修法：每步后 `asm volatile("" : "+r"(v))` 钉住累加器，操作数从 `static volatile` 全局读；改完用 `tools\dump_bench.bat`（objdump）数指令核对（§20.1）。首版 `serial_bench1.log` 就是这样量错的（mul32 3 次 mull 折叠成 1 次、add64 整个循环被删、div32 变魔法乘），护栏后 `serial_bench2.log` 才对 |
| `BENCH` 的 `div32` 与 `div32big` 数值不同 | 硬件除法器是「提前结束」式的：小被除数（`1000003/3`）约 3 周期级，大被除数（`0xFFFFFFFF/(a\|1)`）约 7 周期级；都用硬件 `quou`（objdump 可见），不是软件除法。正常现象 |
| `BENCH` 的 `chase 4KB flash` 与 `chase 4KB DRAM` 数字相同（3.63） | S3 的 L1 D-cache **只缓存外部存储**（flash / PSRAM），内部 SRAM 是直访；两者 load-use 都 ≈2.6 周期，所以相同是正确结果，不要拿 DRAM 表当「cache hit 基线」 |
| `BENCH FLASH` 的 `esp_flash_read 4B` 50µs、64KB 仅 12.6MB/s | 这是非缓存的轮询 SPI 读路径，单次调用有固定事务开销；缓存路径（const 表/指针读）约 25–30 MB/s。要测闪存带宽看 `memcpy flash->DRAM` 那行 |
| `CCEDIT` 的编译输出每个字符重复一遍（`EERRRROORR::`） | 输出捕获钩子 `capSink` 里又 `Serial.write(c)` 了一遍——`term_putc` 本身已经先镜像串口了；从 sink 里删掉 `Serial.write`（§21.4）。早期 `serial_ide_build.log` 就是这个问题 |
| `CCEDIT` 退出后屏幕/提示符异常 | 退出时 `g_screen.setMode(prev)` 后要 `term_clear()`（清字符网格并 `commit` → 重画文本画面 + flush）；`term_begin()` 重置行列。进入时 `setMode(DM_GRAPH)` + `fillScreen(0)` |
| `CC` 报 `ERROR: out of memory (heap) free=... largest=...`（新标准库编译） | MiniPython 字节码 VM 的 `Value`(80B) 值表 + 头文件函数表把编译期堆吃满。**已瘦身**（词元环 `TKP>=5` 压缩、词表改逗号串 `word_in`、函数记录 6→2 整型、参数表 `PNAMES`+`PPK`、表达式池 5→4、`g_expr` 局部 23→13）：可编过的最坏用例变成 `STD_MANY.CPP`（6 头 ~40 函数）估算 137.6KB，设备实测编译成功；旧 6 头 43 函数 OOM 现场（`serial_std2a.log`）应已可过。**仍超限**：`STD_ALL.CPP`（13 头全 include，估算 167KB）在设备报 `free=172084 largest=94196` —— 决定因素是**最大连续块 ≈94KB**，不是总量。缓解：单个 `.cpp` 控制 6–8 个头、40 多个函数；少 `#include`（每个头都会把全部函数编进函数表）；或拆成多个 `.cpp` 分别编译；用 `python tools/pyb_sim.py tools/cc_mini.pyb <file.cpp> --heap` 估峰值（`serial_bigcc.log`/`serial_bigcc3.log`） |
| `for i in range(...)` 在字节码脚本里 0 次迭代（源码解释正常） | `run_pyb` 的 `V_ITER` 曾把迭代模式存在 `Value.i`，与 `range` 字段 `rg.r1..r3` 共用 union 后互相踩（`i=2` 覆盖 `rg.r1`）→ 迭代器认为已结束。已把模式改到 `sub` 字段（`GET_ITER` 设 `it.sub=0/1/2`、`ITER_NEXT` 读 `it.sub`）；`serial_pybprobe.log` 回归 |
| `assert` 失败退出码/输出 | `assert(cond)` 为假：打印 `Assertion failed (line N)`（N 是展开 include 后的编译期行号，所以比源文件原行号大，例如 STD_ASSERT 源第 5 行显示 line 37）并用 `OP_HALT` 退出码 1（shell 打 `exit code 1`）；为真时压 0（语句表达式随后 `POP`） |
| `CC` 在 WiFi 版固件上突然 OOM（`free=133928 largest=51188`），无 WiFi 构建的同一文件能编 | 链入 WiFi/lwIP 后开机堆 232KB→195KB（§25）；多头大用例（`STD_STR2`/`STD_LIB2`/`STD_MANY`）撞上编译期峰值。要么 `-DMINIOS_WIFI=0` 重编（无 `WIFI` 命令），要么把源拆成多个 `.cpp`/少 include；`WIFI ON` 用过之后堆只剩 130KB（`OFF` 后 171KB 且更碎）更糟——先复位再编译 |
| `'WiFi' was not declared in this scope` / 明明 `#include <WiFi.h>` 却一堆未定义 | 自己的头文件不能叫 `wifi.h`：Windows 大小写不敏感的构建里 `#include <WiFi.h>` 会命中 `src/wifi.h`（本轮就踩了，改名 `wifinet.h/wifinet.cpp` 解决）。同理别把 Arduino 库同名头放 `src/` |
| WiFi 相关编译错误 `'WL_WRONG_PASSWORD' was not declared` | Arduino-ESP32 的 `wl_status_t` 没有这个枚举（只有 `WL_IDLE_STATUS/WL_NO_SSID_AVAIL/WL_SCAN_COMPLETED/WL_CONNECTED/WL_CONNECT_FAILED/WL_CONNECTION_LOST/WL_DISCONNECTED/WL_STOPPED`）；密码错只会以 `WL_CONNECT_FAILED`/`WL_DISCONNECTED` 表现 |
| `WIFI` 状态里 `mac=00:00:00:00:00:00` | `WiFi.macAddress()` 在射频未开（`WIFI ON`/扫描之前）时返回全 0；`wifi_mac()` 已回退到 `setupinfo` 的 `MACW`（`serial_final4.log` 见 `mac=B0:81:84:96:E6:A0`） |
| `WIFI SCAN` 只扫到几个/连接 15 秒超时 | 扫描是阻塞的（2–3s，含隐藏 SSID）；连接超时看 `WIFI` 状态（`NO_SSID`/`CONNECT_FAILED`）；2.4GHz only（S3 无 5GHz）；信号弱时先看 RSSI（`-80` 以下不稳） |
| `WIFI HTTP` 报 `HTTP failed (no response)` | 只支持明文 80 端口（HTTPS 会拿到 `400 Bad Request`/空响应）；主机不可达/DNS 失败时 `WIFI TCP host 80` 先看解析与连通；`WIFI HTTP host /path` 的 path 必须以 `/` 开头 |
| 切页后屏幕内容错乱/页面是"乱的" | 改过 `screen_resolution` 后旧快照仍按 30×17 整块搬移 → 行列数变了会错位（`CLS` 重画）；图形程序里切页是叠加层（`[PAGE] N (overlay)`），要按任意其他键关闭叠加层才回到程序画面（`[PAGE] overlay closed`），叠加层里按 ESC 不会退游戏；切页只换显示，输入与 shell 是同一个 |
| `[PAGE] out of memory (need 3060B)` | 每页快照要 3060B 堆（10 页 ≈30KB）；WiFi 射频开着（堆 ~130KB）或后台进程多时可能失败——`WIFI OFF`/`KILL` 释放后再切 |
| `SETIPINFO memsize=4` 显示 `OK (memsize min 32KB, clamped)` 但 `total` 变成 294KB 而不是 32KB | `pm_set_total_kb` 不会把总量压到低于当前已用（294KB 有进程在用）——这是保护：先 `KILL` 掉进程再设小；`SETIPINFO` 有任一项失败时末尾改打 `nothing saved to A:\setupinfo.txt` |
| shell 里按 Ctrl+字母 出现杂字符（如 Ctrl+Q 变 `q`） | `kbd` 串口层把 0x01..0x1A 映射成 `KC_CHAR + KM_CTRL`，早期 shell 的 `readLine` 不看 `mods` 把字母当前输入；已在 `shell.cpp::readLine` 忽略带 `KM_CTRL` 的 `KC_CHAR`（PYEDIT/CCEDIT/REPL 自己按 ctrl 处理） |
| `serial_put.py` 上传后发现本地文件尾部多了 `RECV ...` 行 | 命令行 `[log]` 参数误传成了要上传的本地文件（日志是追加写，会写坏文件头/尾）；`[log]` 要用独立路径或省略（`serial_put.py COM4 115200 B:\LIB\X.H tools\devfiles\LIB\X.H`）。本阶段踩过一次 `CCTYPE.H`，文件内容损坏表现为 `Compile error: expected declaration, got 'RECV'` |
| `CCEDIT` 里 Ctrl+B/Ctrl+R 没反应（串口） | 串口 `0x02`/`0x12` 等控制字符原来被 `>= 0x20` 过滤丢弃；`kbd.cpp` 现在把未特殊处理的 `0x01..0x1A` 映射成 `KC_CHAR + KM_CTRL`（`0x02`=Ctrl+B、`0x12`=Ctrl+R、`0x01`=Ctrl+A、`0x05`=Ctrl+E）；物理键盘 Ctrl+字母本来就会带 `KM_CTRL` |
| 在 IDE 里编译一个刚新建（空）的 `.CPP` | 新文件是空文件（与 TE 一致），空源会得到编译错误；先写代码或打开设备自带 `hello.cpp`（`CCEDIT hello.cpp`） |
| 卡在但不是 FAT 时开机打印 `B: no SD card`、从不弹格式化询问 | `probeCard()` 里每次 `pinMode(PIN_SD_MISO, INPUT_PULLUP)` 会把已复用的 SPI 引脚重置回普通 GPIO → `SD.begin` 失败后的「再确认一次卡还在」探卡读不到响应（恒 0xFF）→ `s_present=false`。修法：`pinMode(MISO)+s_spi.begin()` 只做一次（`s_spi_on` 标志），见 §6.4 实测 `probe1=1 probe2=0` → 修复后 `probe2=1` |
| 开机打印完 `B: no SD card` 后整机无输出（卡死在显示提交） | SD 失败路径调用了 `s_spi.end()`（停总线/解绑引脚），之后首次 `term_printf` 内部的 `term_flush → pushImage` 卡住；改为只 `endTransaction()`、不再 `s_spi.end()` |
| 非 FAT 卡开机选 `Y` 后还是提示格式化失败 / 挂载不上 | 开机询问的 Y 路径原来用 `SD.begin(...,format_if_empty=true)`，现统一走 `mkfsFat32ThenMount()`（与 `FORMAT B:` 同一份实现：`sdcard_init` → `f_mkfs(FM_FAT32)` → `sdcard_uninit` → `SD.begin(false)`）；注意 `SD.end()` 之后**不能**再 `probeCard()`（CMD0/CMD8 不应答） |
| `SETIPINFO memsize=400` 提示被钳制 / 还是 320 | 上限已改为 `SYS_MEM_MAX_KB=400`（默认也 400）；设备上的旧 `setupinfo.txt` 里若是 `memsize:320`，系统会**严格按文件**用 320KB —— 要 400 就 `SETIPINFO memsize=400`（写入主文件+备份并 `pm_set_total_kb` 立即生效） |
| `DELTREE` 报 `rmdir failed: A:\...` | 那个目录的 FAT 项异常（列举为空但 `f_unlink` 拒绝，`MPYLIB\FULL\micropython\bluetooth\aioble` 实测遇到）；`RD` 同样失败。可用 `esptool erase_flash` 重建 A: 后从 `tools/devfiles`/`tools/mpylib` 重新上传需要的文件 |
| `python tools/pycomp.py x.py` 报 `unsupported operator Pow` | 旧版 `pycomp.py` 没有 `**`：需 `BINOPS["**"]=13`、`AST_BINOPS[ast.Pow]="**"`（本轮已加），同时设备 `run_pyb` 的 `bops[]` 含 `**` 且 `bop >= 14` 才报错；`pyb_sim.py` 的 `BOPNAMES`/`apply_bin` 同步 |
| 链式比较 `0 < x < 10` 结果怪 | 旧解析器按左结合算成 `(0<x) < 10`；现 `parseCmp` 编译成 `and` 短路链（`pycomp.py::c_compare` 同步），中间项重复求值 |
| 卡明明插着却报 `B: no SD card`（换新卡后） | 先查物理：新卡第一次没推到底时 `probeCard` 的 CMD0 20 次全 `0xFF`（`-DMINIOS_SD_TEST` 诊断可见 `cmd0 try=0 -> 0xFF`）；重新插紧后立刻 `0x01` + CMD8 `r7=00 00 01 AA` 正常。软件侧为此把探卡从「1 次 CMD0 / 10 字节窗口」加硬成「160 时钟 + CMD0 最多 20 次×50ms + 16 字节响应窗口」，热插/上电慢的卡容错更好 |
| `KILL <后台 pid>` 后整机没输出（shell 像死了） | **`proc_current()` 原来是全局单变量 `s_current`**：后台任务启动后把它设成自己 → `proc_kill` 的 `if (p == s_current) proc_exit_current(p,-2)` 误判「自杀」→ **loopTask（shell）被 vTaskDelete** → 之后无 shell（kbd 任务还活着，屏幕/串口静默）。诊断日志 `serial_mt5c.log`：`[EXIT] pid=3 code=-2 task=0x3fcefa98 name=loopTask` 紧跟 `[EXIT] pid=3 ... name=PY.EXE`。修法：`proc_current()` 按任务句柄查进程表（`s_procs[i].task == xTaskGetCurrentTaskHandle()`），`proc_init_self()` 登记 `p->task`；`s_current` 删除。复测 `serial_mt5d.log`/`serial_mt2.log` 正常 |
| 并发启动第 5 个 `.PY` 后台任务时 `abort() was called at PC ... on core 0` 并重启 | 真实堆耗尽：5 个 PY 任务 = 5×24KB 栈 + 解释器堆，`std::string/Value` 分配 `bad_alloc`，而抛异常要 `__cxa_allocate_exception` 再 malloc → 也无堆 → `abort()`（dump：`E esp_core_dump_flash: Core dump flash config is corrupted!`、`Rebooting...`）。修法：`proc_spawn` 加堆门禁（`free ≥ stack+40KB && largest ≥ stack+16KB`，不够就返回失败 + `proc_spawn_error()` 文案 `heap too low: free 77KB largest 31KB, need 64KB for 24576B stack`），并给 `procTrampoline` 加 `catch(std::bad_alloc&)` 兜底。实测最多 4 个并发 PY 任务（`serial_mt6.log`，修复前崩溃现场见 §23.4） |
| `START` 后任务跑着但没看到内存释放 / 一直占着 `MEM` | 后台进程在被 `KILL`/退出后只在**下一条 shell 命令**开头被 `proc_reap_background()` 回收（打印 `[BG] ...`）。挂在提示符不动时它已结束的槽仍算 `used`（`PS` 里状态 `END`）与软内存占用，随便敲一条命令（如 `MEM`）即可回收 |
| 小脚本（几 KB 字节码）跑起来报 `ERROR: out of memory (heap) free=169444 largest=118772` | 不是字节码大，是 **Python 列表**：`sizeof(Value)=80B`，`append` 走 vector 倍增，625 个元素要 1024×80=81,920B 的**连续**块（扩容时旧块还在）。`A:\MAZE.PY` 最初 CELLS=12（25×25=625 格 `wall` 列表）就在这一步崩（`serial_mazedbg.log` 用 `heap_free()` 探针看到 `d1 vis 151796` 之后失败）；降到 441 元素（CELLS=10）稳定。写脚本规矩：大数组用字符串（`join` 一次成型）、能用现有格子标记状态就别另建表、列表别超过 ~500 元素 |
| 3D 迷宫"太快 + 颜色都在闪" | 四个来源：① 相机 1.7 格/秒太快（改 0.75）；② 纹理有逐像素噪声 + 高对比砖缝（每帧都在跳，改成每块砖固定色差 + 低对比）；③ 远处无 mip 欠采样（加 32/16/8 三级 mip + 级间混合，混合带收窄省 40% 采样）；④ **`pitch` 上下浮动让地平线整行在两种底色间来回切**（脚本改 `pitch=0`）。另把侧向遮光 0.72→0.88、亮度下限 0.18→0.40、衰减 1.55-0.42p→1.25-0.26p（远处不再压黑）。代价：`render_us` 6.1→8.7ms（41–42 fps） |
| PC 上能跑的 MiniPython 脚本，在 `pycomp.py` 编译时报 `unsupported operator BitXor` / `unsupported operator Pow` | 字节码编译器只支持有限运算符：`+ - * / // % ** == != < > <= >= in` 与 `+= -= *= /= %= //= **=`——没有位运算（`^ & | << >>`）也没有 `~`。`in_d ^ 1` 这类写法改成查表/分支（`maze.py` 的 `rev_dir()`） |
| PC 参考实现（`tools/maze_pc_test.py`）跑脚本报 `NameError: join` / `UnboundLocalError: _seed` / `ord() expected string` | CPython 语义与 MiniPython 不同：`join` 是 MiniPython **内建**（`join(list)`，PC 上要 stub 成 `"".join(...)`）；函数内给模块变量赋值在设备上是改全局（`Scope::set` 向上找），CPython 里会成局部变量（harness 用 `ast` 自动注入 `global` 模拟）；`urandom(n)` 设备返回**字节串（字符）**所以用 `ord(u[0])`，PC 的 `os.urandom` 返回 bytes（下标是 int）→ stub 转成 `str` |
| `CC` 报 `ERROR: out of memory (heap) free=129236 largest=42996` | 编译期堆不够（WiFi 固件 boot 堆 190KB，编译时 free ~129KB、最大连续块 ~45-57KB）。本轮实测门槛：估算峰值 ≤136KB 能过（`NUM1..5`/`STD_LIB3/4/5`/`STD_STR2`），≥141KB 挂（`STD_LIB2`/`STD_MANY`/`STD_ALL`）。对策：① 只 include 真用到的头；② 拆成几个 `.cpp`；③ 把常用小函数写进源文件；④ `-DMINIOS_WIFI=0` 重编（开机堆 +42KB）；⑤ 确认 `B:\BIN\CC.PY` 是最新的 37,902B 版本（旧 37,855B 版 `bb_add` 每 24 字符一条，峰值高 ~8-36KB，`NUM5` 会挂）|
| `Runtime error: % needs integers`（自己写的头/程序里） | MiniC++ 的 `/` 只有 `a % b == 0` 时才返回 int，否则返回 double（`floor_div(-7,2)` 一度算出 `-4.5`）。整数除法统一写成 `r = a % b; q = (a - r) / b;`（或 `(n - n % 10) / 10`）|
| `<cfloat>` 里没有 `FLT_MAX`/`DBL_MAX` 常量、`#define` 也不生效、`1e308` 写不出来 | MiniC++ 没有宏（`#` 行由词法器跳过），浮点字面量只认 `digits.digits`（没有 `e` 指数）。`CFLOAT.H` 所以用函数 `dbl_max()`/`flt_max()` 等（内部 `cfloat_pow10()` 算），`is_inf()` 用 `pow10(308)*10.0` 作阈值 |
| `import struct` 时 `abort() was called at PC ... Backtrace: ... Rebooting...`，随后串口命令被 shell 当命令执行 | 源码模块的 AST ≈20B/源码字节常驻堆：5.1KB 的 `struct.py` 初版在 REPL（前面已 import binascii+base64）里把堆吃穿，`bad_alloc` 时 `__cxa_allocate_exception` 也拿不到堆 → abort。已把 `struct.py` 压到 3.4KB 并逐模块跑；**新模块尽量 ≤3.5KB，多个 import 用脚本/新进程（`RUN`），别在一个 REPL 里堆太多模块**（`serial_mpy3a.log`）|
| `time.gmtime()` 后 `time.strftime("%H:%M:%S", t)` 出现小数秒（`00:00:27.2293`） | `time()` 内建返回 double（带小数秒），`_from_secs()` 忘记取整；已加 `s = int(secs)`（`serial_mpy3.log` 里的 `now 00:00:27.2293` 已修成 `00:00:17`）|
| `SETIPINFO SD_SWAP=512` 打印两行 `Swap:`，`SETIPINFO FLASH_SWAP=500` 也打印 `Swap: B:\SWAP.SYS ...` | 设计如此：每个 swap 键保存成功后都会调用 `vmem_begin()` 重建（`[VMEM] create ...` 只在大小不符时出现），而 B: 优先所以只改 `FLASH_SWAP` 时仍显示 B: 的交换文件 |
| `SETIPINFO SD_SWAP=0` 之后 `A:\SWAP.SYS` 还在、A: 空间少了一截 | 旧交换文件不会自动删除（`ensureSwapFile` 只建/重写当前选用的那个）。要回收空间：`DEL A:\SWAP.SYS`（`serial_swap2.log` 末尾就是这么做）|
| 连续跑几个 `serial_put.py` 后设备"哑了"：`serial_put` 卡住、`serial_run` 超时、`s.write` 阻塞 | 设备侧串口/USB 状态被复位/半连接卡住。用 esptool 的 RTS 硬复位：`F:\1231\bin\esptool.exe --port COM4 --before default_reset --after hard-reset --chip esp32s3 chip_id`；复位后设备**不会主动输出**，发一个 `\r` 才会出 `A:\>`。另外 `serial_put.py` 一次只跑一个（批量用循环会让下一个撞上设备刚复位/启动的窗口，`_up_c5.txt` 只有启动横幅）|

---

## 19. 已知限制与坑（开发须知）

1. **无 MMU**：ESP32-S3 没有通用 MMU；进程隔离是“声明 + 软计费 + 代码纪律”，不是硬件页保护。解释器/VM/编辑器只能通过 `vfs` API 访问文件，不能写任意地址；但同级任务理论上共享地址空间（这是平台现实，文档如实说明）。
2. **软分配是近似**：计费按估算（源码、AST、字符串/列表、栈帧等），不是精确的分配器用量；用于触发 OOM 演示与防止明显超声明，不要当作精确账本；`pm_charge` 不可失败（OOM 时直接终止任务，不返回）。
3. **全局 `std::string/vector` 在固件里使用堆**（Arduino/ESP-IDF 堆），未计入 `memsize` 软池；大输出/长脚本仍受真实 SRAM 与栈限制。各进程栈（8–16KB）和递归深度限制（MiniPython 64、VM 帧 32、编译递归）是实际约束。
4. **FAT 路径大小写与长文件名**：依赖 FFat 的 LFN 配置（当前 Arduino-ESP32 默认堆栈式 LFN、CP850）；`fatResolve` 对不存在的末段按输入大小写创建，之后大小写不敏感匹配；`REN` 目标存在会失败。
5. **`vfs_read_all` 上限 96KB**：`TYPE` 走流式不受此限（上限 100KB）；`CC`/解释器读源码受它限制；`fb` 设备 64,800B 在范围内。
6. **TE 缓冲 4KB、shell 输入行 120 字符**：超出会截断（TE 有 `TRUNCATED` 提示）；串口自动化构造长文件需用多行追加。
7. **单 app / 无 OTA**：`otadata` 存在但未实现切换；升级固件需 USB 烧录。
8. **WiFi 已接入但代价明确**（§25）：链入 WiFi/lwIP 后静态 DRAM +25KB、开机堆 232→195KB、Flash +619KB，射频开启再吃 ~58KB 堆；`MINIOS_WIFI=0` 可回到原状态。BT 仍未接入（`BT_ON` 只存值）；`WIFI_ON:1` 仅下次开机自动开射频，不存 SSID/密码（凭据不落盘）。
9. **无中文点阵**：运行期字符串须 ASCII，建议中文只放在源码注释与文档中。
10. **AUG 索引双求值（MiniPython）**：`a[i] += v` 会求值 `i` 两次；有副作用时请写成 `idx=i; a[idx]+=v`。
11. **MiniPython `and/or` 返回 0/1**、作用域 `set` 会修改已存在外层变量（与标准 Python 不同）；写脚本按子集约定即可。
12. **MiniC++ 限制**：无类/结构体/模板/异常/lambda/switch/位运算/多维数组/指针引用语义/逗号表达式；`int/int` 可整除才保持 int，否则变 double；`cin` 按空白 token 读取；`scanf` 不支持，`printf` 是编译器内建（格式受限：无 `*` 宽度/精度、`%n`、文件流）；函数重载、默认参数、可变参数、命名空间别名均不支持；`const char*`/`string` 是值语义。数组参数不支持（`sort/reverse/find` 只接受当前作用域的数组名）。函数体语法严格，错误会报行号。
13. **进程同步模型**：shell 默认阻塞等待前台进程；后台执行用 `START`（§23，无管道/无作业控制/无 `&`）；`KILL` 可杀后台进程，前台进程运行期间 shell 不读命令所以杀不到它。
14. **弹窗阻塞**：`popup` 在任务上下文 `delay`，不轮询按键；若在非显示任务/无显示锁上下文调用需注意死锁（目前仅在 shell 回收 `proc_wait` 中调用）。
15. **`ECHO` 原始模式的引号规则**：整段包引号会被剥掉；内部引号保留；构造 C++ 的 `>>` 必须包引号；这是测试脚本易踩坑处（详见 §9.1）。
16. **串口突发**：测试脚本一次写整行依赖 kbd 队列 512 与 shell 消费速度；过长的多命令行连发可能积压（每命令间用 `WAIT`/`SEND` 自带 0.7s 采集窗口一般足够）。
17. **任务栈余量**：CC 栈 16KB 跑较深递归 AST/嵌套表达式可能溢出；若扩展语法增加递归深度，需同步加大 `runCC` 的 stack 参数（`shell.cpp`）并测试。
18. **代码生成器字符串序列化细节**：`cc_proc_entry` 里先写 0 再 `resize` 回退重写 `gcount` 是历史写法（功能正确）；改序列化时直接按 §14.5 顺序写更清晰。
19. **`proc_kill` 强杀安全**：超时后 `vTaskDelete` 在任务可能处于 `malloc` 中间时存在堆风险（当前仅用于演示/无后台任务）；扩展后台任务时建议让进程协作式检查 `kill_req`（解释器/VM 已逐句检查）。
20. **未做的外设**：RTC、音频、GPIO、屏幕翻转未做系统层抽象；M5 初始化已完成，可按 §17.2/§17.7 扩展。
21. **SD 卡（B:）限制**：只支持 FAT（FAT16/FAT32；不支持 exFAT）；无卡检测脚，空卡座靠 MISO 上拉 + CMD0/CMD8 探测；运行中拔卡/换卡不自动降级或重挂（访问 I/O 失败，重启恢复）；格式化询问只在开机或首次访问 `B:` 时出现（20s 超时按否），另有 `FORMAT B:` 整卡格式化命令（Y 确认；`SD.end()` 后不要再 `probeCard()`，直接 `sdcard_init` + `f_mkfs(FM_FAT32)`，实测 32GB 卡 ~数秒且期间阻塞无按键响应）；交换文件 `B:\SWAP.SYS` 占 1MB 卡空间；`RECV` 上传时 `g_kbd_serial_pause` 暂停串口键事件（物理键盘仍可用），上传失败会丢弃残余字节；`DIR B:` 的 `Free` 为 MB 取整；跨盘不能用 `REN`；`vfs_read_all` 96KB/`TYPE` 100KB 上限同样适用于 SD 文件（`B:\BIN\CC.PY` 37,902B 在限内）；`A:` 的 FAT 没有日志，写盘同时硬复位可能损坏根目录（`DIR A:\` 只见 `dev`，文件仍可按名读取），用 `erase_flash` 重建。
22. **虚拟内存是软池级**：`vmem` 只做"物理软池 400KB + 交换区（`setupinfo` 的 `SD_SWAP`/`FLASH_SWAP` KB，默认 1024KB/256KB，0=关）"的配额与记账（`SWAP.SYS` 为溢出后备存储，文件在启动时创建/校验大小），不是 MMU 页表换页，没有逐页换入换出；`MEM` 的 `out/in KB` 是累计换出/换入统计；交换文件缺失/不可写时打印 `Swap: unavailable (...)` 并 `SWAP: off (no swap file)`，进程申明上限实际上仍由物理池约束（`mem:` 可声明到 1024KB 但超物理池且无交换区时会 OOM）；运行期改 `SD_SWAP`/`FLASH_SWAP` 会立刻重建交换文件（`ensureSwapFile` 按新大小重写），但**旧交换文件不会自动删**（切到 A: 后 `B:\SWAP.SYS` 还留着，手动 `DEL`）；`SD_SWAP` 上限 16384KB、`FLASH_SWAP` 上限 2048KB（A: 总共约 4.9MB，留出文件空间）；交换文件是逐块写零的，设很大值（几 MB 以上）会让 `SETIPINFO` 卡住几秒到几十秒。
23. **编译器本体在 SD（MINIPYB1 字节码）**：`CC` 优先 `B:\BIN\CC.PY`（**37,902B**，129 函数/138 全局槽；`tools/cc_mini.py` 由 `tools/pycomp.py` 预编译，`tools/devfiles/BIN/CC.PY` 为部署副本），其次 `A:\BIN\CC.PY`，都没有才退回固件内置原生编译器 `cc_proc_entry`。字节码必须用 `.PY` 扩展名（shell 只认 `.EXE/.PY/.BAT`；`py_proc_entry` 按前 8 字节 `MINIPYB1` 分派 `run_pyb`）。编译输出 `Compiled <src> -> <dst> (<n> bytes)`；编译错误 `ERROR: Compile error: ... (source line N) (line 0)` 且 `runFile` 会打印 `exit code 1`（内置路径不打印 exit code）；`run_pyb` 每 8192 条指令 `vTaskDelay(1)` 防任务看门狗（长编译约 10–30s）；失败时旧 `.EXE` 可能还在（与旧编译器一致）。`#include <name>`：**`.h` 结尾先找 C 前缀头 `B:\LIB\c<name>` / `A:\LIB\c<name>`**，再找 `B:\LIB\<name>`/`<name>.H`、`A:\LIB\...`（大小写不敏感），include-once；都找不到且属于内置头才忽略；否则报 `include file not found`。**未用函数剔除**：只生成 `main` 可达函数体，其余 stub。**编译期内存（瘦身后，值 80B 模型，WiFi 固件 boot 堆 190KB）**：估算 ≤136KB 的能编过（`NUM1..5` 89–110KB、`STD_LIB3` 117KB、`STD_LIB5` 119KB、`STD_LIB4` 125KB、`STD_STR2` 136KB，均设备实测通过）；`STD_MANY.CPP` 141KB / `STD_LIB2.CPP` 142KB / `STD_ALL.CPP`（13 头）179KB 报 `out of memory (heap) free≈129KB largest≈43–45KB`——**最大连续块是硬约束**（`bb_add` 改成 24/96 字符分块后拼装缓冲从 ~50KB 降到 ~14KB，是这轮把 `STD_STR2` 从失败救回来的关键）。单个编译单元请控制 6–8 个头、40 多个函数；`<string>` 会连带 `<cstring>` 的 11 个函数；`tools/pyb_sim.py --heap` 可离线估峰值、`tools/cc_devcheck.py` 校验 4 个真机源 src/pyb 一致（见 §13.0/§13.6/§18）。
24. **MINIPYB1 字节码与内存**：MiniPython 的 C++ `Value` 现为 **80B**（原 96B：`i`/`d`/`rg.r1..r3` 合并为一个 24B union，`sub` 字段占用原填充；`pyb_sim.py --heap` 模型 `VALUE=80`），每个 list 元素/栈槽/帧槽都是 Value，所以设备上的大脚本必须控制 list 元素数量与递归深度；源码解释器 `lexPy` 对 64KB 脚本需 ~2MB（token+AST），设备（堆 ~232KB）会 `operator new` abort → 大脚本用 `pycomp.py` 预编译为字节码（`B:\BIN\CC.PY`）；`tools/pyb_sim.py --heap`、`tools/cc_heap.py` 可估算 C++ Value 堆峰值（旧 96B 模型最坏 129,667B，t34_math_stdlib.cpp；新模型按 80B 同比例缩小）；`cc_mini.py` 的 `CCH=64` 让软计费峰值约 237KB（`mem:1024KB` 声明下安全），改回 `CCH=24` 可把计费峰值降到 ~90KB（+5KB 堆）。`run_pyb` 与 AST 解释器语义一致性由 `tools/pyb_selftest.py`（11 项）与 `cc_test.py --compare`（**74 项逐字节**）保证。
25. **任务看门狗**：长 CPU 忙循环必须周期性 `vTaskDelay(1)`（`run_pyb` 已加；今后在任务里加长循环也要加），否则空闲任务饿死 5 秒后 `task_wdt` 触发并重启（实测 25s 等待内编译 ISA.CPP 曾触发）。
26. **标准库 / 内建函数的边界**：`iostream/cstdio/cmath/algorithm/cstring/string/cctype/cstdlib/ctime/climits/cassert/cfloat/numeric` 里能用的是「MiniC++ 源码头文件 + 编译器内建」的组合，不是完整 C++ 标准库——`<cfloat>` 没有宏/常量（用 `dbl_max()` 等函数，浮点字面量也不支持 `e` 指数）、`<numeric>` 只有标量工具（无 `accumulate/iota` 容器版），其它限制如下：——没有 `std::string`/`vector`/容器类/流对象/文件流（`fstream`、`fopen`、`fprintf`）、`printf`/`sprintf` 无 `*` 宽度/精度与 `%n`、无浮点格式的 locale/舍入细节保证（直接走 `snprintf`）、`scanf` 不支持；字符串没有 `s[i]` 下标（用 `schar(s,i)`/`ssub`）；数组算法（`sort/reverse/find/arrsum/arrmin/arrmax/arrcount`）只接受**当前作用域的数组名**（不能把数组传给用户函数），混合类型报 `<name>: mixed types`（不崩溃）；`arrmin/arrmax` 空数组报 `<name>: empty array`；`assert` 是编译器内建（行号是展开 include 后的编译期行号）；`CLIMITS.H` 里常量按 64 位 int 语义给出（`INT_MAX=2147483647` 只是常量，VM 整数本身是 64 位）。`#include <cmath>` 找不到文件时会被当内置头忽略（不报错），所以「库没上传」表现为 `unknown function: sqrt` 而不是 include 错误。
27. **头文件源码会编进每个程序（但未用函数只占 stub）**：`#include <iostream>` 会把 `IOSTREAM.H` 里的函数放进函数表（`hello.EXE` 348B、`STD_TEST.EXE` 1564B、`ISA.EXE` 2132B）；包含多个头按 include-once 去重（`MINILIB.H` 带入 `cmath`+`algorithm` 不会重复）；**从 main 不可达的头文件函数只发 `PUSH 0; RET` stub**（所以标准库函数没被调用时 EXE 很小），但函数表行与解析阶段内存仍然随头文件函数数增加（见 §13.0 的编译内存限制）。
28. **回退编译器（`cc_proc_entry`）与 SD 编译器的差别**：回退编译器不展开 `#include`（`#` 行整行忽略），所以头文件源码函数（`print/puts/min/max/abs/hypot/clamp/...`）在回退路径下不存在，只能用内建（`printf/数学/getchar/readline/sort/reverse/find`）；它的错误文案与 SD 编译器略有差异（例如 `sort(5,3)` 报 `sort: first argument must be an array name` 两边一致，`printf()` 报 `printf needs 1..8 arguments` 两边一致；数组参数等未规定文案不保证逐字一致）。另修复了 `CppParser::isTypeStartHere()` 每调用一次就自递归的旧 bug（会导致任何程序编译时栈溢出重启）。
29. **`readline`/`getchar` 与 `cin >>` 不共享缓冲**：`cin >> x` 一次读一整行并缓存其中的空白 token，`getchar/readline` 则直接读键盘；因此 `read_int()` 之后紧跟 `readline()`，会把输入流里「下一行」交出去（实测：输入 `7 apple` 不换行再 `hello` → `read_int` 得 7、`readline` 得 `hello`，`apple` 留在 token 缓冲里给下一次 `cin >>`）。`getchar` 返回字符 ASCII / 回车 10 / 退格 8（带回显），在串口输入下即发送的字节；键盘输入的长行仍受 kbd 队列 512 限制。
30. **MiniPython `import` 的限制**：只支持单层模块名（`import a`、`from a import b`、`import a as c`；`import os.path` 报 dotted 不支持）；模块文件必须是 `<模块名>.py`（源码，经源码解释器解析，不支持 MINIPYB1 字节码模块）；无 `__name__`/`__init__.py` 包机制、无 `sys.path`；模块缓存按名字，无热重载；`from a import b` 只把函数复制进调用方函数表、把全局变量复制进当前作用域（函数体仍绑定自己的模块作用域，改模块全局变量用函数赋值即可，见 §12.4 Scope 语义）；`mod.func` 不能当值传递（无函数值），`mod.attr` 只能读变量；循环 import 只保证「先登记后执行」，部分初始化时访问对方成员可能拿到未定义名字（按 `NameError` 处理）。
31. **模块 AST 常驻内存（源码解释器的代价）**：每个 import 的模块被解析成 AST 并常驻进程（函数体要反复执行），`heapq.py`≈43KB、`bisect.py`≈17KB、`os_path.py`≈35KB、`math.py`≈十几 KB；脚本可用堆约 214KB，3 个模块 + 脚本可跑（最低 ~71KB），8 个模块同进程 OOM（`ERROR: out of memory (heap) free=... largest=...`，来自 `std::bad_alloc` 的 catch，而不是软池 OOM）；`MINIPYB1` 字节码路径（`run_pyb`）目前不支持 `import`，带 import 的脚本走源码解释器。`A:\MPYLIB\full\` 的 436 个原始 micropython-lib 文件仅作参考/移植蓝本（需要类/异常/字典/元组/生成器/MicroPython 内置 C 模块，多数无法在 MiniPython 子集下运行），不参与 import 查找。
32. **已移植的 `A:\MPYLIB` 模块范围**：`math time os os_path random heapq bisect string operator errno stat keyword gc` + `binascii base64 struct statistics fnmatch glob micropython`（共 20 个，源码在 `tools/mpylib/`，用 MiniPython 子集重写，函数名/API 尽量对齐 MicroPython 版本；多返回值用 list 代替 tuple）。**没有** `json`/`collections`（namedtuple/deque/OrderedDict 需类与字典）、`itertools`/`functools`（需函数值/生成器）、`re`/`hashlib`/`zlib`、`array`/`io`（需类）；`struct` 是紧凑子集（`pack(fmt, values_list)`/`unpack`/`calcsize`，没有 `*args`、无浮点格式 `f`/`d`、无重复计数、`Q` 按有符号 64 位）；`time` 无墙钟（无 RTC/对时，`gmtime()` 把开机秒数当 1970-01-01 UTC 算）。模块函数内部调用同名解释器内建是有意为之（`E_CALL` 先查内建）；脚本自定义与这些内建同名的函数会被内建遮蔽（`def sqrt(x)` 仍会调到内建 sqrt）。**模块大小要克制**：源码 AST ≈20B/源码字节常驻堆，单个模块 ≤3.5KB 较稳（`struct.py` 初版 5.1KB 在 REPL 里 import 直接 `abort()`）。
33. **交互脚本（游戏）与内建屏幕/键盘**：`getkey()`/`scr_cols/scr_rows/scr_clear/scr_put/scr_text/scr_flush` 是给贪吃蛇这类循环交互脚本的快路径（直接读写 `g_screen` 文本单元 + `kbd_get(0)`）；`A:\dev\screen`（3060B 原始单元）与 `A:\dev\console`（读一个键、写字符）文件接口照旧可用。写 `A:\dev\screen` 每次都要整段 3060B 字符串（join 结果永久计入软内存，默认 `mem:60KB` 下约 20 帧 OOM），所以游戏循环该用 `scr_*` 内建；PY 任务栈 24576、脚本/模块 token 表 parse 后释放都是为跑动 `A:\SNAKE.PY` 补的；`A:\SNAKE.PY` 源码在 `tools/apps/snake.py`，`RUN A:\SNAKE.PY test` 走自检模式（固定种子、保留画面）。
34. **图形模式 `gfx_*` 与旋转地球（`A:\EARTH.PY`）**：帧缓冲 240×135 RGB565，无硬件加速/无 DMA 双缓冲（`pushImage` 整帧 ≈15.7ms，帧率上限 ≈64fps）；`gfx_sphere` 逐像素缓存（`s_sph_idx` 25.5KB + `s_sph_shade` 12.7KB @R=56）在 `gfx_tex` 换纹理/换尺寸/换脚本时释放，**总空闲 < np*3+16KB 或最大连续块 < np*2+8KB 时自动退回直算（慢但稳）**；旋转按纹理列量化（72 列纹理 → 每列 5° 经度；要更细就加宽纹理或提高 tw）；`gfx_text` 为 8×8 单色点阵、无中文；纹理构图（72×36 ASCII 地图逐像素拼 RGB565 串）≈0.71–0.77s 为一次性成本（字节码路径下仍是解释器执行，所以时间差不多）；图形模式里 `print` 会 `putCell` 画花帧缓冲，交互不要打印；`A:\EARTH.PY` 现为 MINIPYB1 字节码（4,733B，源码 `tools/apps/earth.py`），源码版 AST 133KB 在堆碎片化后会 OOM；交互点击 `q` 退出后 `HEAP min-free` 约 7KB（字节码版一般更宽松），缩小半径（R=56→40 省约 18KB 缓存）或避免额外 import 更稳。
35. **图形 IDE（`CCEDIT`，§21）的限制**：视图 30 列 × 14 行（小屏，超宽行水平滚动）；无撤销/重做、无选区/剪贴板、无鼠标/触摸；Tab 只插空格；着色为 C++ 关键字/标识符/函数/数字/字符串/注释/预处理/括号（8+6 类），不做类型检查/lint；文件上限 8KB（超出截断）；**编译/运行是阻塞的**（`shell_exec_line` 在 IDE 任务里同步执行，编译 ≈10–30s，屏幕停在 `Compiling ...` 面板）；被运行的程序独占键盘（它的 `cin` 走 `kbd_get`，IDE 在 `proc_wait` 等它结束）；IDE 声明 `mem_kb=96` 但缓冲是堆上的 `std::string/vector`（软计费只限额、不计这些分配）；`CCEDIT test` 自检不走图形路径（只验证编辑/配色/面板模型），画面由 `paint()` 按同一套 cell 模型绘制；IDE 运行期间 `SCRDUMP` 看到的字符网格是进入前的文本画面（IDE 用帧缓冲），退出时恢复文本模式。
36. **标准库第二批（§13.5）与编译内存**：头文件 `CSTRING.H STRING.H CCTYPE.H CSTDLIB.H CTIME.H CLIMITS.H CASSERT.H CSTDINT.H`（第二批时 `B:\LIB\` 共 13 个头 17,662 字节；**本轮加 `CFLOAT.H`/`NUMERIC.H` 并扩旧头后为 15 个头 27,131 字节**，见 §13.6）各含 2~12 个 MiniC++ 源码函数，全部会被解析进编译器的函数表。**编译器已瘦身**（`tools/CC_MEM.md` 记录模型）：`STD_MANY.CPP`（6 头 ~40 函数）估算 137.6KB、设备编译成功；**边界是最大连续块而不是总量**——`STD_ALL.CPP`（13 头全 include，估算 167KB）设备报 `free=172084 largest=94196`。单个编译单元请控制 6–8 个头、40 多个函数；`<string>` 会连带 `<cstring>` 的 11 个函数；`tools/pyb_sim.py --heap` 可离线估峰值、`tools/cc_devcheck.py` 校验 4 个真机源 src/pyb 一致。
37. **`PYEDIT`（§22）与 `REPL`（§12.9）的限制**：PYEDIT 界面/编辑能力与 CCEDIT 同（30×14 小屏、无撤销/选区/剪贴板、文件 ≤8KB、只支持 MiniPython 子集语法着色）；**Ctrl+T 的终端是全新解释器**（不共享编辑器文件里的变量/函数——它只是「进 MicroPython 终端」），REPL 里定义的变量/函数跨行保持，但退出即丢；REPL 不支持多行缩进块的**自动**续行判断（只看行尾 `:`/`\`，块内第一行不带 `:` 就结束，需要空行/继续写 `:` 结尾行）、不支持 `_` 上一条结果、不支持 Tab 补全；`Ctrl+C` 只能取消当前输入行（不能打断正在执行的死循环——用 `KILL pid` 或等看门狗）；图形/键盘独占脚本（EARTH/SNAKE）在 IDE 里跑会占屏，退出后 IDE 重画恢复；`Value` 的 union 改动（§13.5/§19.24）后不要再在 `Value` 上新增与 `i/d/rg` 并存的标量字段（用 `sub` 这种填充位字段或扩 enum）。
38. **shell 串口输入与 Ctrl 键**：`kbd.cpp` 串口层把 0x01..0x1A 都映射成 `KC_CHAR + KM_CTRL`（`0x03/0x13/0x11` 特例为 `c/s/q`）；shell 的 `readLine` 忽略 `KM_CTRL` 字符（避免 Ctrl+Q 变出 `q` 之类杂字符），TE/CCEDIT/PYEDIT/REPL 各自处理 ctrl 组合。
39. **多任务（`START`）与 swap 的边界（§23）**：进程表 `PROC_MAX=8`（含 shell → 最多 7 个后台）；**真实堆比进程表更早撞墙**——每个 PY 任务 24KB 栈 + 解释器堆 ≈40KB，`proc_spawn` 堆门禁实测最多 **4 个并发 PY 任务**（VM/BAT 轻任务可占满 8 槽）；后台任务在被 `KILL`/退出后于**下一条 shell 命令**开头回收（`[BG] ...` 行），挂在提示符不动时已结束槽位仍算 `used`；后台 OOM 只打印串口 `[OOM]` + `[BG] ... KILLED (OOM)`，不弹红色横幅（前台 OOM 仍弹窗）；无管道/无作业控制/无 `&` 语法糖、无 `jobs/fg/bg`、无抢占式配额（软内存池 400KB 与 swap 1024KB 是共享池，超物理部分才溢出到 swap，没有每进程独立配额）；工作目录（`vfs_cwd`）与终端光标是全局共享的，后台任务 `chdir` 会影响 shell；`KILL` 检查点在解释器/VM/BAT 的语句与循环处，原生 `BENCH` 等无检查点的同步命令只能 Ctrl+C/复位；`START` 只接受文件（`.EXE`/`.PY`/`.BAT`），图形/交互式内置（TE/CCEDIT/PYEDIT/REPL）只能前台；shell 在 core 1（loopTask）、子进程与 kbd 在 core 0（prio 2 / 3），所以后台任务不会饿死 shell，但高 CPU 的 Python 死循环会占满 core 0（kbd 仍抢占优先）。
40. **终端页面（§24）**：只支持文本模式（图形帧缓冲不入快照、图形模式下拒绝切页）；每页惰性占 3060B 堆（10 页 ≈30KB，WiFi/后台进程多时会 `[PAGE] out of memory`）；快照不含终端颜色状态、滚动历史与 cwd；切页不改 shell/进程状态（只是换显示）；改 `screen_resolution` 后旧快照按 30×17 搬移会错位；串口用 `ESC`+数字 触发切页（真机上 ESC 后 4ms 内的数字也会被当成切页）。
41. **WiFi（§25）**：只做 STA 扫描/连接/明文 HTTP/TCP；无 AP 模式、无配网、无 HTTPS/TLS（不链 mbedTLS）、无断线重连策略、凭据不落盘（重启要重新 `WIFI CONNECT`，密码明文出现在串口日志里）；`WIFI SCAN`/`WIFI CONNECT` 阻塞（2–3s / ≤15s）期间 shell 不响应输入；链入 WiFi 使开机堆 232→195KB 并让多头大编译用例 OOM（`-DMINIOS_WIFI=0` 可还原），射频开启后堆 ≈130KB、`OFF` 后 ≈171KB（回不到 195KB）。
42. **内存池上限（§8.4）**：`memsize` 钳制 32..400KB；`pm_set_total_kb` 不会低于当前已用（设小会被已用量顶住）；`RAM + swap full` 那条 OOM 因启动前 `decl.mem_kb > pm_virt_free_kb()` 检查而极难在脚本里触发（只有并发竞争才可能走到）；`SETIPINFO` 有失败项时打 `nothing saved to A:\setupinfo.txt`。
43. **3D 迷宫（`gfx_maze*` + `A:\MAZE.PY`，§12.8）**：只有竖直墙（无门/楼梯/斜坡），墙高与走廊宽都固定 1 单位（贴近侧墙时侧墙会铺满竖直视野，这是射线投射在窄走廊里的正常表现）；**地平线固定（脚本传 `pitch=0`）**——`pitch` 一变，`y<horizon` 的分类会让某一整行在两种底色间来回切，看着就是闪；纹理可 `gfx_tex` 替换（单级，无 mip），内置纹理有 32/16/8 三级 mip + 级间混合（混合带收窄：`wb<40` 单采 A、`wb>216` 改用 B），但没有透视校正与各向异性过滤、边缘无抗锯齿；`gfx_maze_map` 上限 200×200 格、`gfx_maze` 每列最多迭代 96 步（视距约 96 格，出界按墙处理）；`A:\MAZE.PY` 是 MINIPYB1 字节码（4,939B，1,435 指令）；**脚本侧硬约束是 Python 列表的 `Value` 尺寸**：441 个元素的 `wall` 列表已需 ~41KB 连续块，625 个元素（CELLS=12）会在设备上 `bad_alloc`（§18 行、§15 预算）；`MAZE test` 用固定种子（20240917）以便与 PC 参考实现比对采样画，交互模式用 `urandom(4)` 播种（每次迷宫不同），**采样前回到起点朝向来一帧**（否则采到的是贴墙视角、整屏 `#`）；`getkey` 任意键退出（含 `q`/ESC），退出时 `gfx_mode(0)` + `gfx_clear(0)` + `write_text("A:\dev\console","\n")` 回到干净提示符；帧率 41–42 fps（`render_us` 7.7–8.9ms + `pushImage` 15.1ms），脚本每帧 `sleep_ms(1)` 防看门狗。
44. **Doom v2（`B:\GAMES\DOOM.PY`，§26.3）**：3 关卡 / 8 敌人槽 / 6 道具槽 / 8 弹道槽；剧情是纯 ASCII 英文（点阵无中文）；存档是纯文本 171B、只存"关卡+坐标+HP/AM/SC+时间+敌人存活与血量+道具存活"，读档时敌人回到关卡初始坐标；`test` 模式用 `B:\GAMES\DOOMT.SAV` 做存读往返后删除；远程敌人只有"发弹"一种攻击、弹道无弹跳/无溅射；`SPR_MIN_TY 0.45` 使贴脸精灵不再放大（想要贴脸巨物效果需调小它并接受最近邻放大）；`HEAP min-free ≈7KB`；字节码脚本内存按 160KB 上限计（§26.7）。
45. **字节码 `.pyb` 上传与内存（§26.7）**：`RECV` 现在会 `vfs_size()` 复核落盘字节数（不符报 `RECV error: wrote N but file size is M`），主机 `serial_put.py` 要求 `RECV ok <n> bytes` 的 `n == len(data)`；即便这样，设备侧 `vfs_write` 部分写（FFat 满/坏块）仍可能只报错不恢复，所以**上传后一定 `DIR` 看一眼大小**（或跑一次 `test`）。`MINIPYB1` 文件没有 `minver:/mem:` 头，统一按 160KB 进程上限；字符串常量是拷贝进堆的，大字符串表（地图行）很吃内存。
46. **终端叠加层 / `VER` / `CLOCK` / cwd 大小写（§24.1.1、§9.2）**：`Opt+数字` 在图形程序里只显示终端页**叠加层**（不含图形帧缓冲快照），任意非 `Opt+数字` 键只关叠加层并**吞掉该键**（所以叠加层里按 ESC 不会退游戏，得关掉后再按）；叠加层显示的是持久化页快照，未用过的页是空白 + `--- page N ---`；`VER` 现在只打版本 + 构建日期（`__DATE__ __TIME__`，改代码重编才变）；`CLOCK` 只给开机以来相对时间（`millis()`，复位归零，不读 RX8130 RTC）；`vfs_chdir` 会把路径换成磁盘真实大小写（`cd docs` → `A:\DOCS>`），虚拟 `A:\dev` 固定小写，磁盘上不存在的级保留用户输入。
47. **交换区大小配置（`SD_SWAP`/`FLASH_SWAP`，§7.1）**：两个键都是 KB、0=关；`SD_SWAP=0` 且 SD 在位时退回 `A:\SWAP.SYS` 用 `FLASH_SWAP`；`FLASH_SWAP=0` 且 `SD_SWAP=0` 时 `MEM` 显示 `SWAP: off (no swap file)`（此时 `mem:` 申明超过 `memsize` 的部分必 OOM）；钳制 `SD_SWAP` 0..16384、`FLASH_SWAP` 0..2048；`SETIPINFO` 改它是**立即重建文件**（512B 块写零，几 MB 会卡几秒），交换区正在使用时只提示 `swap in use; new size applies at next boot`；切走之后旧交换文件残留（手动 `DEL`）；`MEM`/`VER` 以外的显示（如 `DRIVES`）只显示盘容量，不显示交换区大小。
48. **标准库扩展 3（`CFLOAT.H`/`NUMERIC.H` + 旧头新增函数，§13.6）**：纯 MiniC++ 源码头文件，无新 opcode/VM 改动（opcode 仍 1..55），所以回退编译器（忽略 include）依旧看不到这些函数；头文件里所有整数除法都写成 `(a - a % b) / b` 形式（MiniC++ 的 `int/int` 除不尽返回 double，否则 `%` 会报 `% needs integers`）；`CFLOAT.H` 的常量是函数（`dbl_max()` 等），比较/自检不要写浮点字面量指数；新增函数**都编进了每个 include 该头的程序**（未用只是 stub，但解析期内存与函数表行仍随头文件增长——`STRING.H` 现在 4.7KB 是最重的头，单独 include + 一个 `printf` 的程序估算峰值 109KB，设备可编过；再叠别的头就要注意 136KB 门槛）。

---

## 20. 性能测试（`bench` / `BENCH` 命令）

### 20.1 方法

- 计时：`rdcc()` = `asm volatile("rsr %0, ccount" : "=r"(v))`（Xtensa 周期计数寄存器，240MHz）；`BENCH CPU` 先用 20ms 窗口把 ccount 与 `esp_timer_get_time()` 对表（实测 240.00 MHz）。
- 内核：全部内联汇编 / `IRAM_ATTR` 函数（指令进 IRAM，避免自身被 I-cache 未命中干扰）；每个测试在 `portENTER_CRITICAL(&s_mux)` 关中断的临界区里跑 **5 次取最小值**（`TIME_MIN_U32/F/D` 宏，min-of-5 过滤中断抖动），每次之间 `vTaskDelay(1)`。
- 单量测试防编译器优化（**关键坑**，见 §18）：
  - `a = a * k` 重复 8 次会被 GCC -O2 折叠成 `a *= k^8`（循环里只剩 1 条 `mull`，整循环还用了 `loop` 硬件循环）——依赖链数值会小 8 倍。
  - `a = a + k` 重复 n 次会被折成闭式 `a + 8kn`（循环直接消失，被 `mull/muluh/nsau/src` 替代）。
  - 常量除数（`/3`）被替换成魔法乘加移位，不是除法。
  - 修法：每个累加步后放空 `asm volatile("" : "+r"(a))`（或 64 位版本的 `"+r"(lo), "+r"(hi)`，无指令产生），乘/除/浮点操作数从 `static volatile` 全局读（`s_bk32/s_bk64lo/s_bk64hi/s_bf/s_bd`）。
  - 校验法：`F:\1231\Mini_OS\tools\dump_bench.bat`（`xtensa-esp32s3-elf-objdump.exe -d --no-show-raw-insn .pio\build\minios\src\bench.cpp.o` → `_bench.dis`，并把含 `k_` 的行索引到 `_bench.fn`），逐条数内核指令；实测内核指令数：k_alu_dep/k_alu_indep 10/iter、k_loop 2、k_ldsum 7、k_stsum 5、k_copy 8、k_chase8 18（8 步）、k_stride_mask 18（4 次访问）、k_mul32 11（8 mull + 1 mov + 循环）、k_div32 4（`loop` 硬件循环：addi+quou ×2）、k_div32big 同、k_add64 36（8×4+2 mov+循环）、k_mul64 26（4×6+循环）、k_fadd/k_fmul 8（`loop` + 8×add.s/mul.s）。
- 循环开销基线：`k_loop`（`addi.n + bnez`，2 条）= **4.00 cyc/iter** → 取分支代价 ≈2 cyc；ALU 各测试的「cyc/op」显示已扣掉这 4 cyc/iter（raw 值另列）。
- 基准数据表 `src/bench_table.h`（205KB，`tools/gen_bench_table.py` 生成）：
  - `kBenchChase4k[1024]`（4KB，32B 对齐）：随机单环置换，每项存下一项的字节偏移 → 指针追逐一步 = `l32i + add`（2 条）。放 flash（const）测 D$ 命中延迟，放 DRAM（`heap_caps_malloc` + xorshift 建同样置换）测 SRAM 直访延迟。
  - `kBenchSeq[16384]`（64KB，64KB 对齐）：`((i*2654435761) ^ (i<<13))`；用 `mask = base | (span-1)` 在 4/8/16/32/64KB 子区间内回绕扫描（4 次访问/迭代），测 D$ 容量拐点与行大小。
  - 自适应迭代数：先跑小样估计每 op 周期，再按 ~1.5M 周期（≈6ms）定 iters（`run_span/run_chase` 有 warm 预热）。

### 20.2 实测结果（COM4，`serial_bench2.log`）

| 项目 | 数值 |
|---|---|
| 芯片 | ESP32-S3，2 核，240MHz，rev v0.2，idf v6.1.1，8MB flash，mode=QIO，speed=80MHz（镜像头），I$ 16KB 8 路 + D$ 32KB 8 路，行 32B，无 PSRAM |
| ccount 校准 | 240.00 MHz（vs esp_timer 20001µs） |
| **IPC** | **1.00**（单发射上限；独立 addi 流 loop-corrected 1.00 cyc/op = 240 M instr/s；含 4cyc 循环开销的 raw 10 条/iter = 0.83） |
| 循环开销 | `addi.n + bnez` = 4.00 cyc/iter（2 条 + 取分支 ~2） |
| int32 add（依赖链） | 1.00 cyc/op |
| int32 mul（`mull`） | 2.13 cyc/op（112.9 M ops/s） |
| int32 div（硬件 `quou`） | 4.00 cyc/op（含 1 条 addi，小被除数）／大被除数 `0xFFFFFFFF/(a\|1)` = 8.00 cyc/op（延迟随数值 ~3–7 cyc；不是软件除法） |
| int64 add（add/saltu/add/add = 4 条） | 4.85 cyc/op（49.5 M ops/s） |
| int64 mul（3 mull/muluh + 2 add） | 6.25 cyc/op（38.4 M ops/s） |
| SRAM 带宽（32KB 缓冲，IRAM 内核，含循环开销 / net） | 读 213.2 / 383.7 MB/s；写 239.9 / 479.5 MB/s；拷 191.9 / 319.8 MB/s |
| libc `memcpy` 32KB | 20,522 cyc/copy = 383.2 MB/s（0.63 cyc/byte） |
| FP32 add / mul（硬件 FPU，依赖链） | 4.00 / 4.00 cyc/op（60.0 M ops/s） |
| FP32 div（软件 `__divsf3`，callx8） | 51.76 cyc/op（4.64 M ops/s） |
| `sqrtf`（libm） | 78.36 cyc/op（含 1 条 add.s） |
| `sinf`/`cosf`（libm，内部走 double 软浮点） | 2787.5 cyc/call |
| double add / mul（软件 `__adddf3`/`__muldf3`） | 53.39 / 98.96 cyc/op |
| **D$ 命中延迟**（4KB flash 表指针追逐，l32i+add） | 3.63 cyc/step（load-use ≈ 2.6 cyc） |
| SRAM 直访延迟（4KB DRAM 表追逐） | 3.63 cyc/step（与 D$ 命中同：S3 的 L1 只缓存外部存储（flash/PSRAM），内部 SRAM 是直访） |
| D$ 容量拐点（stride 32 扫描） | 4/8/16/32KB 全命中 6.25 cyc/access；**64KB = 286.68 cyc/access（每次 miss）** → D$ 32KB |
| 缓存行大小（64KB span，stride 4/8/16/32/64/128B） | 32.43 / 72.55 / 118.73 / 286.47 / 279.59 / 279.53 cyc/access → 每 32B 换行 → **行 32B** |
| **flash 行填充 miss** | 286.68 cyc ≈ **1.2 µs / 32B 行**；miss penalty = 280.4 cyc |
| 经 D$ 读 flash（stride 4B 顺序） | 32.43 cyc/4B = 29.6 MB/s |
| flash→DRAM `memcpy` 64KB | 614,435 cyc = 25.6 MB/s（300.02 cyc/32B） |
| `esp_flash_read` 原始（非缓存/轮询） | 4B/次 50.2 µs/call（err=0x0）；64KB 连续 5,207 µs = 12.6 MB/s |

### 20.3 结论/读法

- Xtensa LX7（S3）单发射：**IPC 上限 1.0**，add 1 周期、mul 2 周期、div 3–7 周期（硬件 `quou`）；int64 与 double 是 4–6 条指令或 libgcc 调用（5–6 倍 int32 代价、double 是 float 的 13–25 倍）。
- 32KB D$ 命中 load-use ≈2.6 周期；闪存 miss ≈280 周期（≈1.2µs，等于 ~110 条指令的时间）。可缓存 flash 读带宽 ~25–30 MB/s（32B/286cyc）。
- `esp_flash_read` 单次 50µs 是 SPI 事务/轮询开销，不适合小读多次；读 64KB 也只有 12.6 MB/s（比 D$ 路径还慢），大批量读用内存映射（const 表/普通指针）更快。
- FPU 只加速单精度 add/mul（4 周期）；div/sqrt/sin/cos 全走软件库，**sinf/cosf 尤其慢（2787 周期）**；图形/信号类脚本要避免频繁调用，或用查表/多项式近似。
- `pushImage` 15.7ms/帧（240×135×2B）与 25–30MB/s 的 flash 带宽、15.7ms 的 SPI 刷新一起构成图形模式 ~42fps 的瓶颈（§12.8）。

---

## 21. 图形 IDE（`CCEDIT`）

`src/ccedit.cpp`（约 900 行）+ `src/ccedit.h`：一个固件内置进程 `CCEDIT.EXE`（`runCcEdit` 用 `proc_spawn(..., 96KB, ccedit_proc_entry, &arg, 16384, true)` 起任务，`ScriptArg.path` = 文件名）。它直接画 **240×135 帧缓冲**（`g_screen.setMode(DM_GRAPH)`），是「C++ 编译器图形界面」：编辑器 + 语法高亮 + 在 IDE 里编译/运行并显示输出。

### 21.1 几何与配色

- 8×8 字格（`drawGlyphRect(c*8, r*8, c*8+8, r*8+8, ch, fg, bg)`；`font5x7` 是 5×7 点阵 + 1px 间隔）→ 30 列 × 16 行：
  - 行 0：标题栏（深蓝 `rgb565(0,70,140)`）`文件名[*] 行:列`；
  - 行 1..14：代码区（黑底，`IDE_CODE_ROWS=14`）；
  - 行 15：状态栏（深灰 `rgb565(45,45,55)`）默认 `Esc ^S save ^B build ^R run`，2.5 秒内显示临时消息（`Saved` / `Save FAILED` / `Save changes? Y/N/ESC` 提示）；
  - OUTPUT 面板时行 0 换成橙色 `rgb565(150,70,0)` 的 `OUTPUT  Esc=back ^R=run`。
- 状态类 `enum : uint8_t { CL_DEF=0, CL_KW=1, CL_ID=2, CL_FN=3, CL_NUM=4, CL_STR=5, CL_CMT=6, CL_PP=7, CL_BR=8 }`（`CL_BR..CL_BR+5` = 括号深度 0..5），`palColor(idx)` 映射成 RGB565：
  - 0 标点/空白 `rgb565(205,205,205)`；1 关键字/类型 `rgb565(0,230,255)`；2 变量/标识符 `rgb565(130,190,255)`；3 函数名 `rgb565(255,240,60)`；4 数字 `rgb565(255,150,60)`；5 字符串/字符 `rgb565(120,255,120)`；6 注释 `rgb565(135,135,135)`；7 预处理 `rgb565(255,110,255)`；
  - 8..13 括号（彩虹）`rgb565(255,80,80)` 红 / `(255,205,60)` 琥珀 / `(90,255,100)` 绿 / `(70,200,255)` 天蓝 / `(255,100,255)` 品红 / `(190,140,255)` 紫。
- 屏幕模型 `IdeCell g_cells[16][30]`（`{char ch; uint8_t pal;}`）：低 4 位 = 颜色类，`0x80` = 光标格（`paint` 用白底黑字），`0x40` = 括号配对高亮格（括号色底黑字）。`buildEditor()` / `buildOutput()` 只填模型，`paint()` 统一绘制并 `g_screen.flush()`（`pushImage` 15.7ms）。自检（`CCEDIT test`）靠 dump 这个模型做验收。

### 21.2 着色（`relex()`）与彩虹括号

`relex()` 每次编辑后对整份缓冲（≤8KB）做一遍线性扫描，结果存 `std::vector<uint8_t> g_col`（与 `g_buf` 等长）：

- `//...` → 到行尾 CL_CMT；`/*...*/` → 跨行 CL_CMT；
- `"..."` / `'...'`（处理 `\` 转义）→ CL_STR，未闭合到行尾为止；
- 行首（此前只有空白）的 `#` → 整行 CL_PP（包括 `<iostream>`）；
- 数字（含 `.`、字母后缀、`e±`）→ CL_NUM；
- 标识符：在 `kKeywords[]`（`int long short char bool void unsigned signed float double auto const string struct class static inline using if else while for do return break continue switch case default true false null nullptr endl sizeof`）→ CL_KW；否则向后跳过空格看下一个字符是否 `(` → **CL_FN（函数）**，否则 CL_ID（变量）；
- `(`/`[`/`{` → 颜色 = `CL_BR + depth%6`，然后 `depth++`；`)`/`]`/`}` → 先 `depth--`（下限 0）再同色 → **同深度同色、配对括号同色（彩虹括号）**，例如 `f(a[b])` 里 `(`=深度1、`[`=深度2、`]`=深度2、`)`=深度1。

配对扫描 `findMatch(pos)`：只统计**配色类为括号**的字符（`isBrClass(g_col[i])`，因此自动跳过字符串/注释里的括号），从 pos 起按同类型计数到 0；返回配对下标或 -1。`buildEditor()` 用光标处（或 `g_pos-1`）的括号调它，把两者都打上 `0x40` 标记。

### 21.3 编辑操作（自动缩进 / 括号自动补全）

缓冲区 `std::string g_buf`、光标 `g_pos`（字符下标 0..size）、`g_mod` 改动标记；每次改动 `insertAt/eraseAt` 后立即 `relex()`。行换算：`lineStartOf/lineEndOf/lineIndexOf/lineStartAt/lineCount`，可见区 `g_top`（垂直）与 `g_xoff`（水平滚动列）。

- `typeChar(c)`：
  - `(` `[` `{` → 插入 `c + matchingClose(c)` 两个字符，光标落在中间（**自动补全**）；
  - `)` `]` `}` → 若光标处字符就是同一个右括号 → 光标 +1（**跳越**，不重复插入）；否则插一个；`}` 额外规则：若本行光标前只有缩进（≥`IDE_INDENT`）→ 先删掉一级缩进（**自动回退**）再插入；
  - `"` / `'` → 光标处已是同引号则跳越，否则插成对引号、光标居中；
  - 其它可打印字符直接插入；缓冲到 `IDE_BUF_MAX=8192` 就忽略。
- `doEnter()`：取当前行缩进 `ind`；若光标前最后一个非空格字符是 `(` `[` `{` → 新行 `ind+IDE_INDENT`；**`{` 紧跟 `}` 时展开为三行**：插入 `"\n" + 新缩进 + "\n" + ind`，光标停在中间那行缩进末尾（`{\n  |\n}`）；否则插 `"\n" + 缩进`（**自动缩进**）。
- `doBackspace()`：光标处在空括号/引号对中间时**成对删除**；前一个字符是 `\n` 时把上一行并过来并吞掉本行缩进；否则删前一个字符。`doDelete()` 删光标处字符。`doTab()` 补空格到 2 列对齐（`IDE_INDENT=2`）。`moveVertical(dir)` 上下移动并尽量保持列（超出行尾则截到行尾）。

### 21.4 编译/运行与输出捕获

- 按键 `Ctrl+B` → `doBuild(false)`（保存 + 编译）；`Ctrl+R` → `doBuild(true)`（保存 + 编译 + 运行）。
- `doBuild`：`saveFile()`（`vfs_write_all(g_file, g_buf)`，失败则留在编辑器并提示 `Save FAILED`）→ `g_cap = "Compiling <name> ...\n"`，切到面板并 `paint()` → `term_set_sink(capSink, nullptr)` → **`shell_exec_line("CC " + g_file)`**（复用 shell 的 `runCC`/`runFile`：起 `B:\BIN\CC.PY` 字节码编译器，或 `A:\BIN\CC.PY`，最后回退固件内置 `cc_proc_entry`）→ 判成功：`g_cap` 含 `"Compiled"` 且不含 `"ERROR"` → Ctrl+R 时再 `shell_exec_line(<同名 .EXE 路径>)` 运行编译产物 → `term_set_sink(nullptr,nullptr)` → 回面板显示。
- `capSink(ctx, data, len)`（在子进程任务里被 `term_putc` 调用）：`\r` 忽略、`\b` 退格 pop、其余追加到 `g_cap`（上限 6000 字符，超出截掉头部）；遇 `\n` 或距上次 ≥40ms 就 `buildOutput()+paint()` 实时刷新面板（面板 30 列硬换行、`g_pfollow` 时自动跟到底部、▲▼ 手动滚动、Ctrl+E 回到底部）。
- 之所以能这样：`CCEDIT` 任务在 `shell_exec_line` 里同步等待（`proc_wait`），期间没有别的任务在画屏；**sink 里不要 `Serial.write`**（`term_putc` 已先镜像串口，重复写会让串口字符翻倍）。`CC` 进程的 `runFile` 需要 `pm_virt_free_kb() ≥ 1024`（`CC.PY` 头部 `mem:1024KB`），软池 400KB + swap 1024KB 足以满足；IDE 自己只声明 96KB。

### 21.5 按键表

| 键 | 动作 |
|---|---|
| 可打印字符 | 插入（括号/引号自动配对，右括号跳越，行首 `}` 自动去缩进） |
| Enter | 换行 + 自动缩进（`{`/`(`/`[` 后再加一级；`{|}` 展开三行） |
| Backspace | 删前一个字符；空括号/引号对中间成对删；行首并入上一行并吞缩进 |
| Delete | 删光标处字符 |
| Tab | 插空格到 2 列对齐 |
| ← → ↑ ↓（串口 `ESC[A..D`） | 移动光标（上下保持列；水平/垂直滚动随光标） |
| Ctrl+A / Ctrl+E | 行首 / 行尾 |
| Ctrl+S | 保存（`Saved` / `Save FAILED`） |
| Ctrl+B | 保存 + 编译（面板显示输出，Esc 返回） |
| Ctrl+R | 保存 + 编译 + 运行（面板实时显示程序输出；Esc 返回） |
| Ctrl+Q / Esc | 退出（有改动时状态栏 `Save changes? Y/N/ESC`：Y 保存退出、N 放弃退出、ESC 取消） |
| 面板中 ↑↓ / Ctrl+E / Esc / Enter / Ctrl+B / Ctrl+R / Ctrl+Q | 滚动 / 回到底部 / 回编辑器 / 回编辑器 / 再编译 / 再编译运行 / 回编辑器 |

### 21.6 自检（`CCEDIT test`）与测试剧本

`CCEDIT test`（或 `selftest`）不走图形路径，直接对 `g_buf` 调编辑函数并 `Serial.printf` 打印：

1. `cls:` 一行词法类字符串（`|` = 换行），e.g. `111033338808|00222200005555000044400001111006666|0033392a2a90|8|777777777777|`；
2. `match '['@56 -> 58`、`match '{'@11 -> 62`；
3. 编辑序列：`t1_after_open f()` pos=2、`t2_skip_close f(a)` pos=4、`t3_pair_bs f(a)` pos=4、`t4_brace_enter int main() {\n  \n}` pos=15、`t5_cont_indent ... \n  cout << 1;\n  \n}` pos=28、`t6_dedent ... \n}\n}` pos=27；
4. `chr01..15` / `pal01..15`：屏幕模型（字符 + 颜色类 + 光标 0x80 / 配对 0x40；光标停在 `(` 上时该格 `c9`、配对 `)` 格 `49`）；
5. `depth_colors:` 深度 0..7 的颜色（6 色循环）；
6. 输出面板模型（`g_cap` 设为 `Compiled ... (348 bytes)\n--- run ---\nHello IDE\n` → 30 列换行后 `chr01/02` 显示换行结果）。

设备实测见 §16.2 的 `plan_ide_*` 行（`serial_ide_test.log`、`serial_ide_edit.log`、`serial_ide_edit2.log`、`serial_ide_build3.log`、`serial_ide_prompt.log`、`serial_ide_clean.log`）。

### 21.7 文件解析与新建

与 TE 一致：参数原样 → 无扩展名再加 `.CPP` → 都不存在则新建（**空文件**，与 TE 相同；设备自带 `hello.cpp` 可作示例）→ `A:\MAIN.CPP` 为无参默认文件名。读取 `vfs_read_all`，去掉 `\r`，超过 8KB 截断。退出时 `g_screen.setMode(prev)`；`prev==DM_TEXT` 时 `term_clear()`（清字符网格并重画文本画面），否则 `flush()`。

---

## 22. 图形 IDE（`PYEDIT`，MiniPython）与终端入口

`src/pyedit.cpp`（≈900 行）与 `ccedit.cpp` 同构（同样的 30×16 帧缓冲布局、`IdeCell{g_cells[16][30]}`、`palColor` 调色板、`paint()`、`capSink` 捕获、`askSave()`、事件合并重绘主循环），差异如下：

### 22.1 词法着色 `relex()`（Python 规则）

- `#` 起注释到行尾（任意位置）；字符串 `'...'`/`"..."` 带 `\` 转义，**三引号**（`'''`/`"""`）跨行扫到结束；数字（含 `.`、`e±`）；空白的处理不产生颜色位。
- 标识符分类：`kKeywords[]`（`def return if elif else while for in not and or import from as True False None break continue pass global lambda class try except finally raise del is with yield assert nonlocal async await`）→ `CL_KW`（青）；`kBuiltins[]`（80+ 个 MiniPython 内建名：`print len range int float str abs min max input delay sleep read_text write_text append_text file_exists chr ord join pack_* error sqrt ... getkey scr_* gfx_*`）→ `CL_BI`（品红，调色板在 §21.1 类 7 位置，颜色 `rgb565(255,110,255)`）；否则"后跟 `(`"→ `CL_FN`（黄），否则 `CL_ID`（浅蓝）。
- 括号 `( [ {` 与 `) ] }` 按 depth 取 `CL_BR + depth%6`（彩虹）；`findMatch` 与 `buildEditor` 的光标/配对标记（0x80 / 0x40）与 CCEDIT 完全相同。

### 22.2 编辑操作

- `PY_INDENT = 4`：`doEnter` 继承当前行缩进，行尾 `:` 再加 4；**智能回退**：`lineEndOf(g_pos)` 之后若有下一行，且其首词是 `else`/`elif`/`except`/`finally`（`wordAtIs` 检查词边界）→ `newInd -= 4`（不小于 0）；`doTab` 补到 4 列；`typeChar` 括号/引号自动配对与跳越、右括号无回退；`doBackspace` 成对删除、行首合并吞缩进。（CCEDIT 的 `}` 自动回退在 Python 版本去掉，因为 `}` 是字典语法。）
- 与 CCEDIT 相同：`doDelete`、`moveVertical`、`Ctrl+A/E`、水平/垂直滚动。

### 22.3 按键表

| 键 | 编辑器 | 输出面板 |
|---|---|---|
| 字符 / Enter / BS / DEL / Tab / ←→↑↓ | 编辑/移动 | — |
| **Ctrl+S** | 保存（`Saved` / `Save FAILED`） | — |
| **Ctrl+R**（**Ctrl+B** 同义） | 保存 → `RUN <文件>`，输出进 OUTPUT 面板 | 重跑 |
| **Ctrl+T** | 保存（有改则存）→ 进**终端模式**（`g_panel=2`）：`shell_exec_line("REPL")`，期间按键由 REPL 读；结束后回面板 | 同 |
| Esc / Enter | 退出（有改先问 Y/N/ESC） | 回编辑器 |
| Ctrl+E | 行尾 | 跟随到底部 |
| Ctrl+A | 行首 | — |
| ↑/↓ | 上下行 | 面板滚动（关闭跟随） |
| Ctrl+Q | 退出 | 回编辑器 |

- 终端模式（`g_panel==2`）：`buildOutput()` 标题行显示 `TERMINAL  Ctrl+D=quit`；`capSink` 在任意 `g_panel != 0` 都重画（所以 `>>>` 提示、键入回显、输出实时刷到面板）；REPL 输出全部经 `term_putc`→sink，同时已由 `term_putc` 镜像到串口，所以串口日志里也能看到会话。退出后 `g_cap += "\n--- terminal closed ---\n"`、`g_panel=1`。
- `doRun()`：`term_set_sink(capSink,nullptr)` → `shell_exec_line(std::string("RUN ")+g_file)` → 关 sink → 面板（`g_cap` 上限 6000、`capSink` 处理 `\b`/`\r`/`\n`、`>=40ms` 或换行时重绘）。
- `PYEDIT test` → `pyedit_selftest()`：打印 `[pyide]` 前缀的行（cls 串、`match '('@5 -> 7`、t1..t5 编辑序列与 pos、屏幕模型 dump 含光标 `c8` 与配对 `49`、深度配色、OUTPUT 面板 dump）；实测（`serial_pyide_test.log`）：`print(f(2))` 类串 `77777839498`（print 内建 7、`(`=8、`f`=3、`(`=9、`2`=4、`)`=9、`)`=8），`def f(x):` 中 `f(`→3，`if x > 0:` + Enter → `\n    `（pos=14）。
- 文件解析：同 CCEDIT，扩展名 `.PY`、默认 `A:\MAIN.PY`、新建空文件模式；`ScriptArg.path` 原样。

---

## 23. 多任务与 swap（后台进程 `START`）

> 本轮新增：`START` 后台执行 + 回收 + 终端锁 + 多任务安全修复；并做了 swap/多任务验收（`serial_mt1..8.log`、`serial_regress4.log`）。

### 23.1 语义与 API

- **shell**（`src/shell.cpp`）：`START 文件 [参数]` → `cmdStart` → `runFile(target, joinArgs(a,2), out, /*background=*/true)`；扩展名省略时按 `.EXE .BAT .PY` 探测（同 `execTokens`）。`runFile` 的 `background` 分支：`ScriptArg` 用 `new` 分配（前台是栈变量，因为前台会 `proc_wait`；后台必须活到任务结束）+ `arg_free=[](void*a){delete (ScriptArg*)a;}`，`proc_spawn(..., background=true, arg_free)` 后**不** `proc_wait`，打印 `Started <名> pid=%d mem=%dKB (background)` 立刻返回。
- **proc**（`src/proc.h/.cpp`）：`Proc` 新增 `bool background; void (*arg_free)(void*);`；`int proc_reap_background();`（非阻塞回收，见 §8.3）；`const char *proc_spawn_error();`（失败原因）；`proc_current()` 改为按任务句柄查表（`s_current` 删除）。`proc_kill` 的「自杀」分支现在用 `p == proc_current()`，只有**当前任务**杀自己才会走 `proc_exit_current`。
- **回收时机**：`proc_reap_background()` 在 `shell_run()` 每轮（打印提示符前）与 `execTokens()` 开头各调一次 → 所以「下一条命令执行前」就能看到 `[BG]` 行、`PS`/`MEM` 已是清理后的状态。
- **终端锁**（`src/term.h/.cpp`）：`term_lock()/term_unlock()`（`xSemaphoreCreateRecursiveMutex`，`term_begin()` 里创建）；`term_putc`/`term_puts`/`term_printf`/`term_flush`/`term_clear`/`term_setColor`/`term_goto`/`term_scroll` 内部加锁；`term_putc` 拆出 `term_putc_locked()` 避免每字符加解锁开销。`interp_py` 的 `print` 改为把整行拼成 `std::string` 后一次 `term_puts()`（一次加锁 → 行级原子，多任务打印不再字符交错）。
- **堆门禁**（`proc_spawn`）：`freeh = esp_get_free_heap_size(); largest = heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT); need = stack + 40*1024; if (freeh < need || largest < stack + 16*1024) → 失败`，`s_spawn_err = "heap too low: free %uKB largest %uKB, need %uKB for %uB stack"`。shell 打印 `cannot spawn process (%s)`。**不要删掉这道门禁**（见 23.4 的 abort）。
- **测试脚本**：`tools/mpytests/t_memhold.py`（`# minver:1.0 mem:800KB`，`ARGV[1]`=要占的 KB，每轮 `"0123456789"*100` 计费 1000B，占完 `while True: sleep_ms(50)` 等 `KILL`）、`tools/mpytests/t_oomhi.py`（`mem:200KB` 却占 400KB → 后台 OOM）、`tools/mpytests/t_spin.cpp`（`while(1) delay(100)` 的 VM 占位，115B EXE，用来占满进程表）。设备上在 `A:\MPYT\`。

### 23.2 实测结果（COM4，见 `serial_mt1..8.log`）

| 场景 | 命令 | 结果 |
| --- | --- | --- |
| 基本并发 + 回收 | `START A:\MPYT\t_memhold.py 50 mt1` / `... 20 mt2` / `START hello.py` | pid 2/3/4；`PS` 见 3 行；`hello.py` 跑完 `[BG] PY.EXE pid=4 finished rc=0`；`MEM used 71KB/400KB`（50+21） |
| 杀后台 | `KILL 2` / `KILL 3` | `killed pid 2` + `[BG] ... rc=-2`；杀完 `MEM used 0KB / free 400KB` |
| 前台+后台并存 | `START ... 120 bgA` then `RUN hello.py` | `PS` 见 shell + `PY.EXE 119/800KB RUN`，`MEM used 119KB`，前台退出后不变 |
| **swap 溢出** | `START ... 300 memA` then `START ... 300 memB` | 第一个 `MEM used 294KB / free 106KB, SWAP 0`；第二个 `MEM used 400KB / free 0KB, SWAP used 188KB / 1024KB (out 193KB, in 0KB)` |
| swap 归还 | `KILL 2` then `KILL 3` | `KILL 2` 后 `MEM used 107KB`、`SWAP used 188KB`（pid3 仍占）；`KILL 3` 后 `MEM used 0KB / free 400KB`、`SWAP used 0KB (out 193KB, in 188KB)` |
| RAM+swap 全满 | 两个 `380KB` 进程后 `START ... 950 bigC` | `MEM used 400KB / free 0KB`、`SWAP used 345KB (out 353KB)`；第三个被 `not enough memory: needs 800KB, free 679KB (RAM 0 + swap 679)` 拒；杀完 `out 353KB, in 345KB` |
| 后台 OOM | `START A:\MPYT\t_oomhi.py` | `[OOM] OUT OF MEMORY: PY.EXE killed (need 1000 > limit 200KB)`；下条命令 `[BG] PY.EXE pid=2 KILLED (OOM): ...`；shell 与其它进程不受影响 |
| 进程表满/槽复用 | `START A:\MPYT\t_spin.exe` ×8 | 前 7 个 pid=3..9，第 8 个 `cannot spawn process (process table full (8/8))`；`KILL 3` 后再 `START` 得 pid=10（槽位复用），`MEM` 见 8 个 `VM.EXE 2/60KB` |
| 并发 PY 上限 | `START t_memhold.py` ×6（第 2 个是 bgA） | 第 4 个之后被拒 `heap too low: free 77KB largest 31KB, need 64KB for 24576B stack`（4 个并发 PY 任务 ok） |
| 回归 | `plan_regress4.txt` | `VER/DIR/DRIVES/MEM/hello.py/hello.bat/SNAKE test/CC hello.cpp+hello/t_pow/CCEDIT test/PYEDIT test/BENCH CPU/DELTREE/PS/DIR B:` 全过 |

### 23.3 线程/并行模型（重要）

- `loopTask`（shell `shell_run`→`readLine`→`shell_exec_line`）跑在 **core 1**（`CONFIG_ARDUINO_RUNNING_CORE=1`）；`kbd` 任务 core 0 / prio 3；进程任务 `xTaskCreatePinnedToCore(..., prio 2, core 0)`。所以 shell 与后台任务/前台进程真并行，且 kbd（prio 3）能抢占 prio 2 的进程；高 CPU 的 Python 死循环会占满 core 0 但不饿死 shell（core 1）。
- 共享状态：`vfs_cwd`（`cd`）、`term` 光标（已锁）、`g_screen`（`screen_lock()` 递归锁 + `term_lock`）、`pm_*` 计数（`pm_charge/uncharge` 无锁，但 `s_used_bytes` 是 `size_t` 单次加减，实测多任务并发计费未出错；如要严格可加临界区/自旋锁——现版本只在两个核心上、且计费调用不是高频）。**若以后加严重并发，第一件事是给 `pm_charge/uncharge` 与 `vfs` 加锁**。

### 23.4 本轮踩的两个坑（都在 `serial_mt5*.log`、`serial_mt6.log`）

1. **`KILL` 把 shell 自己删掉了**（现象：`KILL 3` 后整机没输出，`serial_mt2.log` 早先的“挂死”就是它）。根因是 `proc_current()` 用的全局 `s_current`：`proc_init_self()` 设为 shell，但任何后台任务一启动就把它改成自己（`procTrampoline` 里的 `proc_set_current(p)`），于是 shell 视角的「当前进程」永远是最近启动的那个子进程；`proc_kill` 里 `if (p == s_current) { proc_exit_current(p,-2); }` 命中 → **loopTask 被 `vTaskDelete`**（诊断打印：`[EXIT] pid=3 code=-2 task=... name=loopTask` + `[EXIT] pid=3 ... name=PY.EXE`）。修法：按任务句柄查进程表（见 §8.3），`s_current` 删除。教训：**多任务下任何「全局变量存当前任务」的写法都要改成按 `xTaskGetCurrentTaskHandle()` 查/查表**。
2. **并发第 5 个 PY 任务 `abort()` 重启**（`abort() was called at PC 0x4206488b on core 0` + backtrace + `Rebooting...`）。根因：真实堆被 5×(24KB 栈 + 解释器堆) 吃掉，脚本里分配 `bad_alloc`，而 C++ 抛异常要 `__cxa_allocate_exception` 再 malloc → 也无堆 → `abort()`。修法：`proc_spawn` 加堆门禁 + `procTrampoline` 加 `catch`（见 §8.3/23.1），文案 `cannot spawn process (heap too low: free 77KB largest 31KB, need 64KB for 24576B stack)`，实测最多 4 个并发 PY 任务。顺带把 `proc_spawn` 的失败原因做成 `proc_spawn_error()`，不再一律说 `process table full`（VM 轻任务仍会真撞到 8 槽，见 `serial_mt7.log`）。

## 24. 终端页面（`pages`：10 张屏、`Opt+数字`、`PAGE`）

### 24.1 数据与 API

```cpp
// src/pages.h
#define TERM_PAGES 10
void pages_begin();           // main.cpp 在 term_begin() 之后、kbd_begin() 之前调用
void pages_app_enter();       // 前台程序独占文本网格（嵌套计数）：shell.cpp 的 FgAppScope 调用
void pages_app_exit();
bool pages_switch(int page);  // 1..TERM_PAGES；shell 空闲=真切页，程序在跑=叠加层；成功/失败
int  pages_current();         // 1..TERM_PAGES
bool pages_overlay_active();  // 是否正显示终端页叠加层（appOwnsGrid()==false 时自动清零）
void pages_overlay_close();   // 关闭叠加层：解冻 + commit（文本重画网格 / 图形推最新帧）+ 串口 [PAGE] overlay closed

// src/pages.cpp
struct PageSnap { TextCell *cells; int col; int row; bool used; };
static PageSnap s_pages[TERM_PAGES];  // cells 惰性分配
static int s_cur = 0;                 // 0..9 → 页 1..10（shell 当前页）
static int s_overlay = 0;             // 0=无；否则叠加层显示的页号
static int s_appDepth = 0;            // 前台程序独占网格的嵌套计数（>0 = 网格属于程序）
static bool appOwnsGrid() { return g_screen.mode() != DM_TEXT || s_appDepth > 0; }
static bool snapshotCurrent();        // 存当前网格+光标到 s_cur 槽（仅真切页时）
static void freshPageContent(int idx);          // 新页：清空 + 顶部 CYAN 的 cwd 提示符（vfs_cwd()+">"），col=plen / row=0
static bool overlayShow(int page);    // 叠加层（见 24.1.1）

// shell.cpp（写在 runFile 之前）
struct FgAppScope { bool active; explicit FgAppScope(bool a); ~FgAppScope(); };  // 构造 pages_app_enter / 析构 pages_app_exit
//   runFile: FgAppScope fgScope(!background);   runTE/runCcEdit/runPyEdit/runRepl/runCC: FgAppScope fgScope(true);
//   （都在 proc_spawn 之前建，作用域包住 proc_wait，函数 return 时析构）

// 为叠加层新加的 screen API（src/screen.h）
void renderCellsFrom(const TextCell *cells);  // 把外部网格渲染进 _fb（不动 _cells）
void setFrozen(bool f);   bool frozen() const;   void pushNow();  // flushLocked 直推，忽略冻结
// screen.cpp: flush() { if (_frozen) return; flushLocked(); }；setMode(DM_TEXT) 会清 _frozen；popup 两处 flush 也判 _frozen
```

- 一页 = 自己的整屏文本网格（`MAX_CELLS` = 30×17 = 510 个 `TextCell`，6B/个 → **3060 字节**）+ 光标 `col/row`；缓冲**用到该页时**才分配（`pageBuf(idx)`），所以开着页面功能不用页不花堆。
- **页内容隔离（本轮修正）**：`appOwnsGrid()` = `g_screen.mode() != DM_TEXT || s_appDepth > 0`。shell 空闲（false）时切页才做真正的"搬网格"；有前台程序（`SNAKE.PY`/`TE`/`REPL`/`PY`/`BAT`/`CC`/图形程序）时网格归程序，切页只当叠加层显示，**不读不写任何页网格** —— 修掉了「跑贪吃蛇时切页把别的页画花」（蛇的 `scr_*`/`term` 写入永远只落在它自己的 `g_screen._cells` 上）。
- `pages_switch(page)` 流程（全程持 `term_lock()`）：
  1. 校验页号；
  2. **`appOwnsGrid()` 为真**：`idx == s_cur`（程序所在页）→ 若正有叠加层则关掉（解冻 + `commit()` + `[PAGE] n`），否则只打 `[PAGE] n`；`idx != s_cur` → `overlayShow(page)`（见 24.1.1）。两条路径都**不动页网格和 `s_cur`**；
  3. **shell 空闲**：若正有叠加层先解冻；`snapshotCurrent()` 存当前页（失败 → `[PAGE] out of memory (need 3060B)`）；目标页 `used == false` → `freshPageContent(idx)`（清空 + 顶部一行 `vfs_cwd()+">"`，如 `A:\>`，`COL_CYAN`，col=提示符长度 / row=0）→ `memcpy` 进 `g_screen.cells()`；回来过的页直接 `memcpy` 整屏；`s_cur = idx` → `term_goto(saved.col, saved.row)` → `g_screen.commit()`；
  4. 串口打印 `[PAGE] n`（自动化测试标记，不走 `term_putc`，不占屏）。
- **24.1.1 叠加层（`Opt+数字` 在任何程序里都能用）**：`overlayShow(page)` = `if (idx == s_cur && !s_pages[s_cur].used && mode != DM_TEXT) snapshotCurrent();` → `if (!used) freshPageContent(idx);` → `g_screen.setFrozen(true)` → `g_screen.renderCellsFrom(页快照)` → `g_screen.pushNow()` → `s_overlay = page` → 串口 `[PAGE] N (overlay)`。**不改 `g_screen._cells`、不改 `s_cur`、不改 `_mode`**：文本程序继续往 `_cells` 画（`Screen::flush()` 因冻结直接 return，`pushImage` 不发生），图形程序继续往 `_fb` 画。
  - `kbd.cpp::kbdTask`：叠加层生效时（`pages_overlay_active()`）**只有 `Opt+数字`/串口 `ESC+数字` 走 `pages_switch` 换页**，其余任何按键（字符/回车/ESC/退格/串口任意字节）只做 `pages_overlay_close()` 并吞掉该键；程序结束回到 shell 后 `pages_overlay_active()` 里 `appOwnsGrid()` 为假 → 自动 `s_overlay=0` + `setFrozen(false)`。
- 前台程序标记：`shell.cpp` 所有前台 `proc_spawn` 之前放 `FgAppScope fgScope(true)`（`runFile` 用 `FgAppScope fgScope(!background)`，后台 `START` 不算）。`SNAKE.PY` 是**文本**程序，模式一直是 `DM_TEXT`，所以本轮 s_appDepth 就是它的判据。
- 切页只改显示层：`term` 的 `s_col/s_row/s_fg/s_bg`、shell 的行缓冲、`vfs` 的 cwd 是全局共享的，因此切页后输入的命令回显在新页、提示符也打在新页（同一个 shell 的 10 张屏）。
- 接入点：`src/kbd.cpp::kbdTask` 在把 `ks.word` 压入队列前拦 `(mods & KM_OPT) && c>='0' && c<='9'` → `pages_switch(c=='0' ? TERM_PAGES : c-'0')`（不写队列，前台程序跑着也能切）；串口 `0x1B` 后紧跟 `1..9`/`0` 走同一逻辑（真机 ESC 后 4ms 内跟数字也会被当切页）。
- `PAGE` 命令（§9.2）：`PAGE` 查询 `Page <n>/10  (Opt+1..9, Opt+0 = page 10)`；`PAGE n` 切换并在成功后打 `Page n/10`。

### 24.2 实测（`serial_pages.log`，COM4）

- `PAGE` → `Page 1/10`；`DIR A:\`（一整屏文件列表）→ `PAGE 2` → `[PAGE] 2` + `Page 2/10`；`SCRDUMP` 见新页第 0 行 `--- page 2 ---`、第 1 行 `Page 2/10`、其余空（`FB nonblack=501/32400`）。
- `PAGE 1` → `[PAGE] 1`；`SCRDUMP` 显示整屏 DIR 输出被**完整还原**（`FB nonblack=4372/32400`，与切页前一致）。
- 串口 `RAW \x1b3`（ESC+3）→ `[PAGE] 3`、新页 `--- page 3 ---`；`RAW \x1b0`（ESC+0）→ `[PAGE] 10`、`--- page 10 ---`；`PAGE` → `Page 10/10`。
- 越界：`PAGE 11` → `page out of range: 11 (1..10)`；`PAGE 0` → `page out of range: 0 (1..10)`（当前页不变）。
- 图形模式叠加层实测（`serial_pg2.log`，本轮）：`A:\MAZE.PY` 交互运行中 `RAW \x1b3` → `[PAGE] 3 (overlay)` → `RAW x` → `[PAGE] overlay closed`（x 被吞）→ `RAW \x1b` → 迷宫正常退出 `maze frames 292 px 32400 / render_us 9001 flush_us 8433 / fps 57`；`B:\GAMES\DOOM` 交互运行中 `RAW \x1b1` → `[PAGE] 1 (overlay)` → 再 `RAW \x1b1` → `[PAGE] 1 (overlay)`（叠加层换页）→ `RAW z` → `[PAGE] overlay closed` → `RAW \x1b` → `DOOM2 exit sector 1 score 0 hp 100`。回归（`serial_regress7.log`）：`hello.py / SNAKE test / EARTH test 41fps / CC hello.cpp 310B / MAZE test 41fps / MEM / DIR` 全过。
- 堆：`MEM` 显示 `HEAP free` 232KB（0 页）→ 223KB（2 页快照）→ 220KB（3 页），每页 ~3KB，与 3060B 相符。
- **页内容隔离实测（`serial_pg4.log` / `serial_pg5.log` / `serial_pg6.log`，本轮）**：
  - `PAGE 2`（shell 空闲真切页）：`SCRDUMP` 第 0 行 = `A:\>Page 2/10`（新页顶部就是 `A:\>` 提示符，`Page 2/10` 打在光标处）、第 1 行 `A:\>ECHO page2-marker`、第 2 行 `page2-marker`；`PAGE 1` → `PAGE 2` 回来仍是页 2 自己的内容（不是页 1 的内容）。
  - `SNAKE` 交互运行时 `RAW \x1b2` → `[PAGE] 2 (overlay)` → `RAW x` → `[PAGE] overlay closed`（x 被吞，蛇没动）→ `RAW q` 退出；随后 `PAGE 2` + `SCRDUMP` 里是**页 2 自己的内容**（`A:\>Page 2/10` / `A:\>SCRDUMP`），**没有被蛇的棋盘覆盖**；`SNAKE test` 仍 `demo score 0 len 3 head 15 9 / demo food 1 13 moves 11`。
  - `MAZE`（图形）交互中 `RAW \x1b3` → `[PAGE] 3 (overlay)` → `RAW z` → `[PAGE] overlay closed` → `RAW \x1b` → `maze frames 291 ... fps 60` 正常退出；回归 `EARTH test` 40fps / `hello.py` / `CC hello.cpp`→310B / `hello` / `MEM`（`HEAP free 187KB min-free 74KB`）全过。
  - `VER` → `Mini_OS version 1.0.0` + `Build date: Dec 24 2026 00:03:30`；`CLOCK` → `Uptime: 00:00:36  (36 s)` + `millis: 36010 ms`。

### 24.3 已知边界

- shell 空闲时切页 = 快照/还原整屏；**有前台程序时只能显示叠加层**（页面内容只属于自己那页，程序运行中切换不会互相覆盖；程序画面在关闭叠加层时由 `commit()` 重画网格/推最新帧）；程序在叠加层期间自行退出则叠加层自动失效；快照不含终端颜色状态与滚动历史（只有当前整屏）；
- 改 `screen_resolution` 后旧快照仍按 30×17 整块搬移 → 行列数变了会错位（`CLS` 重画即可）；
- 每页固定占 3060B 堆（10 页 ≈30KB）；WiFi 版固件堆更紧（§25），极端情况 `pages_switch` 会因 `heap_caps_malloc` 失败而报 `[PAGE] out of memory (need 3060B)`（不会崩）；
- 页面与 shell 输入是同一个（不是 10 个终端实例）；前台程序期间的终端叠加层里**输入不了命令**（按键只用来关叠加层）；后台任务（`START`）打印永远进"当前显示的页"；
- `pages_app_enter/exit` 依赖 `FgAppScope` 的作用域：以后新增前台进程入口必须同样包一层，否则文本程序切页会把页网格搬走。

## 25. WiFi（`wifinet`：STA / SCAN / CONNECT / TCP / HTTP）

### 25.1 构建开关与依赖

- `platformio.ini`：`build_flags += -DMINIOS_WIFI=1`（默认 1）。`=0` 时 `src/wifinet.cpp` 只编译桩函数、不 `#include <WiFi.h>` → Arduino 的 `WiFi`/`Network` 库与 `libesp_wifi.a`/`liblwip.a` 都不被链接。
- **重命名坑**：头文件不能叫 `wifi.h` —— 在 Windows 大小写不敏感的构建里 `#include <WiFi.h>` 会命中自己的 `src/wifi.h`（症状：`'WiFi' was not declared in this scope` 满屏）。叫 `wifinet.h` 才不撞。
- 依赖：Arduino-ESP32 内置 `libraries/WiFi`（`WiFi.h` 汇总 `WiFiSTA.h/WiFiScan.h/WiFiClient.h`…）；`WiFiClient` 现在是 `typedef NetworkClient WiFiClient`（`libraries/Network`）。API 用法：`WiFi.mode(WIFI_STA)`、`WiFi.setSleep(false)`、`WiFi.scanNetworks(false, true)`、`WiFi.SSID(i)/RSSI(i)/channel(i)/encryptionType(i)`、`WiFi.begin(ssid, pass)`、`WiFi.status()`（`wl_status_t`：`WL_IDLE_STATUS/WL_NO_SSID_AVAIL/WL_SCAN_COMPLETED/WL_CONNECTED/WL_CONNECT_FAILED/WL_CONNECTION_LOST/WL_DISCONNECTED/WL_STOPPED`）、`WiFi.localIP()/gatewayIP()/subnetMask()/macAddress()`、`WiFi.hostByName(host, ip)`、`WiFi.disconnect(bool wifioff, bool eraseap)`；注意本版 `wl_status_t` **没有** `WL_WRONG_PASSWORD`（写了编译不过）。

### 25.2 模块 API（`src/wifinet.h/.cpp`）

| 函数 | 说明 |
|---|---|
| `bool wifi_ensure()` | 惰性开射频：`WiFi.mode(WIFI_STA)` + `setSleep(false)` + `setAutoReconnect(true)`；打印 `[WIFI] init heap=%uKB` / `[WIFI] ready mac=%s heap=%uKB` |
| `void wifi_shutdown()` | `WiFi.disconnect(true,false)` + `WiFi.mode(WIFI_OFF)`，打印 `[WIFI] off heap=%uKB`（只还回部分堆） |
| `void wifi_autostart()` | `g_setup.wifiOn` 为 1 时 `wifi_ensure()` + `[WIFI] autostart (WIFI_ON=1)`（`main.cpp` 启动时调用，默认 0 不触发） |
| `int wifi_scan_blocking()` | `WiFi.scanNetworks(false, true)`（阻塞、含隐藏），结果进 `std::vector<WifiScanItem>` 并按 RSSI 降序插入排序；返回数量或 -1 |
| `bool wifi_scan_item(i, *ssid,*rssi,*chan,*enc)` / `wifi_enc_name(enc)` | 读缓存项；加密名映射 `WIFI_AUTH_*` → `OPEN/WEP/WPA/WPA2/WPA2E/WPA3/WAPI/ENC` |
| `bool wifi_connect(ssid, pass, timeout_ms)` | `disconnect(false,false)` → `delay(60)` → `WiFi.begin()` → 轮询 `status()` 每 120ms；**硬失败 2.5s 提前返回**（`WL_NO_SSID_AVAIL`/`WL_CONNECT_FAILED`） |
| `wifi_status_name()/is_connected()/ip()/gw()/netmask()/mac()/rssi()/ssid()` | 状态名与当前连接信息；未激活时 `mac()` 回退到 `g_setup.macw`（`WiFi.macAddress()` 在没开射频时返回全 0） |
| `bool wifi_tcp_test(host, port, timeout_ms, *ms_out, *ip_out)` | `WiFi.hostByName` 解析 → `WiFiClient::connect(ip, port, timeout)` → 记录耗时并 `stop()` |
| `bool wifi_http_get(host, path, *status, *preview, *total_bytes, timeout_ms)` | 手搓 HTTP/1.0：`GET <path> HTTP/1.0\r\nHost: …\r\nUser-Agent: Mini_OS/1.0\r\nConnection: close\r\n\r\n`，循环 `available()/read()` 收 ≤4096B，取首行状态行 + `\r\n\r\n` 后 200B 预览（换行转空格）；不跟 3xx、不支持 HTTPS（不链 mbedTLS，省 Flash） |

- shell 侧 `cmdWifi`（§9.2）只做参数解析与打印；`MINIOS_WIFI=0` 构建下直接打 `WiFi not built in this firmware (build flag MINIOS_WIFI=0)`。

### 25.3 实测（`serial_wifi1.log`、`serial_wifi2.log`、`serial_cc_wifi.log`）

- 内存：开机 `HEAP free=195KB`（无 WiFi 构建 232KB）；`WIFI SCAN` → `[WIFI] init heap=195KB`、`[WIFI] ready mac=00:00:00:00:00:00 heap=137KB`（射频/驱动/lwIP ≈58KB）；`WIFI OFF` → `[WIFI] off heap=177KB`；`WIFI ON` 再开 → `130KB`，`OFF` → `171KB`（回不到 195KB，库内结构常驻）。
- 扫描：`WIFI SCAN` → `Scanning...` → `13 network(s):`（`0 rssi -26 ch11 WPA3 MyWifi`、`1 rssi -46 ch 1 WPA2 mu`、`2 rssi -60 ch11 WPA2 DIRECT-34-HP M233 LaserJet` … `6 … (hidden)`）。
- 连接：`WIFI CONNECT MyWifi <pass>` → `WiFi connected: ip=192.168.1.82 gw=192.168.1.1 rssi=-26`（约 1.5s 内）；`WIFI` → `WiFi: CONNECTED  active=1  ip=192.168.1.82  mac=B0:81:84:96:E6:A0` + `ssid=MyWifi gw=192.168.1.1 mask=255.255.255.0 rssi=-27`。
- 数据通路：`WIFI TCP 1.1.1.1 53` → `TCP 1.1.1.1:53 dns=1.1.1.1 OK 227ms`；`WIFI TCP www.baidu.com 80` → `TCP www.baidu.com:80 dns=183.240.99.224 OK 45ms`；`WIFI HTTP example.com /` → `HTTP/1.1 200 OK` + 正文预览（`(888 bytes read)`）；`WIFI HTTP www.baidu.com /` → `HTTP/1.0 200 OK`（`(4096 bytes read)`）。
- 软内存：全程 `MEM: used 0KB / total 400KB`（WiFi 不进软池，只占真实堆）。
- 编译副作用（`serial_cc_wifi.log`、`serial_regress5.log`）：WiFi 版固件 `CC` 能编 `ISA.CPP`/`STD_CMATH`/`STD_CSTDIO`/`STD_ALGO`/`STD_IOSTREAM`，但 `STD_STR2`/`STD_LIB2`/`STD_MANY` 报 `out of memory (heap) free=133928 largest=51188`；`WIFI OFF` 之后堆更碎（`free=109548 largest=31732`）连 `STD_LIB2` 也失败 → 大编译前复位或改用 `-DMINIOS_WIFI=0` 构建。
- `-DMINIOS_WIFI=0` 构建：`RAM 118,896 (36.3%)`、`Flash 979,327 (31.1%)`、镜像 1,082,928B、`HEAP: boot free=232KB`（`serial_wifi0_boot.log`）。
- 回归：`hello.py`、`SNAKE test`、`CC hello.cpp`+运行、`BENCH CPU`、`CCEDIT test`、`PYEDIT test`、`PAGE`、`START`/`KILL`、`SETIPINFO memsize` 全过（`serial_regress5.log`、`serial_final3.log`、`serial_final4.log`）。

### 25.4 已知边界

- 只做 STA；无 AP/配网/断线重连策略（`setAutoReconnect(true)` 由库处理）；凭据不落盘（`setupinfo` 不存 SSID/密码，重启后需重新 `WIFI CONNECT`，密码会明文出现在串口日志里——测试后请删除含密码的日志/plan）；
- 只支持明文 HTTP（`WIFI HTTP` 不跟 3xx、不做 HTTPS/TLS）；`WIFI SCAN` 与 `WIFI CONNECT` 是**阻塞**调用（扫描约 2–3s、连接 ≤15s），期间 shell 不响应输入，但 `kbd` 任务仍在跑（按键会排队）；
- WiFi 与显示/键盘共用堆：射频开着时可用堆 ~130KB，此时大脚本/大编译/多任务容易 OOM（先 `WIFI OFF` 或复位）；
- 射频开启会与 SD 卡 SPI 共存（实测 25MHz SPI + WiFi 同时工作正常）。

## 附录 A：函数/文件对照（常用入口）

| 功能 | 文件 | 函数/符号 |
|---|---|---|
| 启动 | `src/main.cpp` | `setup()` |
| 屏幕 | `src/screen.h/.cpp` | `Screen::begin/setResolution/setMode/putCell/renderText/commit/popup`，`g_screen`，`screen_lock/unlock` |
| 终端 | `src/term.cpp` | `term_putc/puts/printf/clear/setColor/scroll/flush`，`term_lock/term_unlock`（多任务行级输出锁） |
| 键盘 | `src/kbd.cpp` | `kbd_begin/kbd_get/kbdTask`，`KeyEvent` |
| VFS | `src/vfs.cpp` | `vfs_resolve/fatResolve/vfs_open/vfs_read/vfs_write/vfs_list/vfs_begin/vfs_drive_info/vfs_last_error`，`fsFor` |
| SD 卡 | `src/sdcard.cpp` | `sdcard_begin/sdcard_ensure_mounted/sdcard_mounted/sdcard_present/sdcard_total_bytes/sdcard_used_bytes/sdcard_card_bytes/sdcard_format_fat32`，`probeCard/promptFormat` |
| 虚拟内存 | `src/vmem.cpp` | `vmem_begin/vmem_ready/vmem_path/vmem_total_kb/vmem_used_kb/vmem_free_kb/vmem_alloc_swap/vmem_free_swap/vmem_out_total_kb/vmem_in_total_kb` |
| 配置 | `src/setupinfo.cpp` | `setupinfo_begin/setupinfo_set/setupinfo_text/setupinfo_apply_screen/apply_mem`，`g_setup` |
| 进程/内存 | `src/proc.cpp` | `pm_charge/pm_uncharge/pm_alloc/pm_free/pm_virt_free_kb/proc_spawn/proc_wait/proc_reap_background/proc_spawn_error/proc_current/proc_oom_abort/proc_kill/parse_exe_decl/proc_ps_text` |
| Shell | `src/shell.cpp` | `shell_run/shell_exec_line/tryRawEcho/execTokens/runFile/runTE/runCC/runPy/runRun/cmdFormat/cmdRecv/cmdStart/cmdDeltree/cmdPage/cmdWifi/shellConfirm`，`ShellOut` |
| 终端页面 | `src/pages.h/.cpp` | `pages_begin/pages_switch/pages_current`，`PageSnap`，`pageBuf` |
| WiFi | `src/wifinet.h/.cpp` | `wifi_ensure/wifi_shutdown/wifi_autostart/wifi_scan_blocking/wifi_scan_item/wifi_enc_name/wifi_connect/wifi_disconnect/wifi_status_name/wifi_ip/wifi_gw/wifi_netmask/wifi_mac/wifi_rssi/wifi_ssid/wifi_tcp_test/wifi_http_get` |
| TE | `src/te.cpp` | `te_proc_entry` |
| BAT | `src/interp_bat.cpp` | `bat_proc_entry` |
| PY | `src/interp_py.cpp` | `py_proc_entry/repl_proc_entry`，`lexPy/Parser/Interp`，`run_pyb/setupArgv`（MINIPYB1 字节码 VM），`replReadLine/replLineContinues` |
| PYEDIT | `src/pyedit.cpp` | `pyedit_proc_entry`，`relex/findMatch/buildEditor/buildOutput/paint/capSink/doRun/doTerm/handleEvent/pyedit_selftest` |
| CCEDIT | `src/ccedit.cpp` | `ccedit_proc_entry`，`relex/buildEditor/doBuild/capSink/ccedit_selftest` |
| CC/VM | `src/compiler.cpp` | `cc_proc_entry/vm_proc_entry`，`lexCpp/CppParser/CodeGen/genBuiltinCall`，`Op`（1..55），`VVal`，`vmCmp/vmDoPrintf/vmPrintfPiece/genBuiltinCall`；`tools/cc_mini.py`（SD 编译器本体，MINIPYB1）/ `tools/pycomp.py` / `tools/pyb_sim.py`；`tools/MINIEXE_EXT_STDLIB.md`（标准库扩展规范）；`tools/devfiles/LIB/*.H`（标准库头源） |
| 串口测试 | `tools/serial_run.py` / `tools/serial_put.py` / `tools/serial_boot.py` | `serial_run.py <port> <baud> <plan> <log>`；`serial_put.py <port> <baud> <remote> <local>`；`serial_boot.py <port> <baud> <log> [secs]` |

## 附录 B：常用命令与设备速查

```text
A:\>HELP
A:\>DIR                 DIR A:\dev
A:\>CD sub              CD ..
A:\>TYPE setupinfo.txt  TYPE A:\dev\mem
A:\>COPY a b            DEL a          REN a b
A:\>MD sub              RD sub
A:\>ECHO text           ECHO text > f  ECHO text >> f
A:\>VER MEM PS          KILL pid
A:\>SETIPINFO name=X    SETIPINFO display_mode=graph
A:\>SETUPINFO
A:\>TE 1234             TE.EXE 1234.TXT
A:\>CC hello.cpp        hello
A:\>RUN hello.py        hello.py
A:\>RUN hello.bat       hello.bat
A:\>SCRDUMP             (调试：网格+帧缓冲统计)
A:\>DRIVES              (A:/B: 容量 + 卡原生容量)
A:\>FORMAT B:           Y 确认后整卡 FAT32（清空）
A:\>RECV f n            串口上传 n 字节到 f（配 tools/serial_put.py）
A:\>DIR B:\             列出 SD 根目录
A:\>B:                  B:\>          切换/切回盘符
A:\>COPY A:\x B:\y      跨盘复制
A:\>CC hello.cpp        → hello.EXE（编译器本体：B:\BIN\CC.PY）
A:\>TYPE B:\LIB\MINILIB.H      (SD 标准库头在 B:\LIB\：IOSTREAM.H CSTDIO.H CMATH.H ALGORITHM.H MINILIB.H)
```
MiniC++ 标准库用法示例（SD 编译器 + `B:\LIB\*.H`）：
```cpp
// minver:1.0 mem:256KB
#include <iostream>
#include <cstdio>
#include <cmath>
#include <algorithm>
int main() {
  int a[4] = {3, 1, 4, 2};
  sort(a, 4);                                  // 内建：原地升序
  printf("sqrt=%.4f a=%d,%d,%d,%d\n", sqrt(2.0), a[0], a[1], a[2], a[3]);
  println("done");                             // IOSTREAM.H 源码函数
  printf("find=%d\n", find(a, 4, 4));          // 内建：下标或 -1
  return 0;
}
```

---

## 26. 2.5D 渲染与游戏（`B:\GAMES\DOOM.PY`）+ 扬声器 `SPEAKER`

### 26.1 新增内建（`src/interp_py.cpp::callBuiltin`）

| 内建 | 实现要点 |
|---|---|
| `gfx_maze_map(map,w,h)` | 已有（迷宫/Doom 共用）。`s_maze_map` 存 `'0'`/`' '`/`'.'` = 通路，其余 = 墙；`w,h ≤ 200`。`gfx_cell/gfx_los/gfx_walk` 也读同一个网格 |
| `gfx_maze(cx,cy,ang,pitch)` | 已有；本轮**额外**写逐列 z 缓冲 `static float s_zcol[PANEL_W]`（每列 `perp`，未命中 1e9）并记录相机快照 `s_cam_cx/cy/ang/horizon/valid`（`s_cam_w/h` 校验分辨率），供精灵遮挡 |
| `spr_tex(id,w,h,data)` | `id` 0..7、`w,h ≤ 64`，`data` 为 RGB565 小端串（`w*h*2` 字节），存进 `std::vector<uint16_t> s_spr_tex[8]`；像素 `0x0000` = 透明；返回 1 |
| `gfx_billboard(id,wx,wy,h,yoff)` | 公告板精灵。用 `s_cam_*` 做相机变换：`invDet=1/(planeX*dirY-dirX*planeY)`，`tx=invDet*(dirY*relX-dirX*relY)`，`ty=invDet*(-planeY*relX+planeX*relY)`（`ty` 就是与墙一致的垂直深度）；**`tyS = max(ty, SPR_MIN_TY=0.45)` 只用于视觉尺寸**（`unit=H/tyS`、`drawH`、`drawW`、`sx`、`ybase/ytop`），`ty < 0.05` 直接不画；z 遮挡仍用 `ty >= s_zcol[x]`、遮光仍用 `ty`；逐列最近邻采样，`s8` 距离遮光（同墙的 `1.25-0.26*ty` 夹 0.40..1.0）。**必须先 `gfx_maze`**（否则 `gfx_billboard: call gfx_maze first`）；纹理未定义报 `sprite not defined` |
| `Interp::pybMethod(obj, mid, args)` | **MINIPYB1 `METHOD` 指令的方法表扩到 20 个**（`pycomp.py::METHODS`、`pyb_sim.py::do_method` 同步）：0 append；1 upper、2 lower、3 strip、4 `split([sep])`（0 参按空白切，1 参按分隔符切，切出 >2 个元素时 `pm_charge(32+8n)`）、5 `find(sub[,start])`、6 `replace(old,new)`、7 `startswith`、8 `endswith`、9 `isdigit`、10 `join(list)`；11 `pop([i])`、12 `insert(i,v)`、13 `clear`、14 `reverse`、15 `sort`（字符串字典序 / 数值，插入排序）、16 `extend(list)`、17 `count`、18 `remove`、19 `index`。语义与源码解释器 `E_METHOD` 分支逐条对齐；`mid >= 20` → `bad method id`；类型不符 → `unknown method (string/list expected)` |
| `gfx_cell(x,y)` | 1 = 墙（含越界），用 `mazeIsWallCell()`（`floorf` 取格） |
| `gfx_los(x0,y0,x1,y1)` | 网格 DDA 视线（`t` 段参数 `sdx/sdy += 1/|dx|`，越过 1 或到目标格即通）；比"逐 0.18 单位采样"省迭代、结果一致 |
| `gfx_walk(x,y[,r])` | 半径 `r`（默认 0.24）圆能否站（四角 `mazeIsWallCell`），供玩家/敌人碰撞 |
| `keydown(code)` | 读 TCA8418 当前按键状态（`kbd_down()`，`src/kbd.cpp`）：`ks.word` 逐字符比对（大小写互通）+ `space/enter/backspace/tab/esc` + 方向键 301..304；不消费事件队列，配合 `getkey()`（只有按下事件、无自动重复）实现连续移动 |
| `beep(freq,ms)` / `volume()` | 走 `sound_beep()` / `sound_volume()`，返回当前音量档位 |

`py_proc_entry` / `repl_proc_entry` 开头调用 `spriteResetAll()`（释放 8 张精灵纹理 + 着色缓冲 + 相机状态 + z 缓冲），避免上一个脚本的贴图常驻堆。

### 26.2 扬声器模块（`src/sound.h/.cpp`）

- `sound_begin()`（`main.cpp::setup()` 紧跟 `M5Cardputer.begin(cfg,true)` 调用）、`sound_set_volume(v)`、`sound_volume()`、`sound_beep(freq,ms)`、`sound_stop()`；底层 `M5Cardputer.Speaker.setVolume(level*25)`（0/10 → 0/255）与 `Speaker.tone(freq, ms)`（M5Unified 的 `spk_task` 异步播放，脚本不阻塞）。**0 档 = 关**：`sound_beep()` 直接 return。
- `setupinfo` 新键 `SPEAKER:0..10`（`Setup::speaker`，默认 5）：`setupinfo_make_default()` 设 5；`parseIntoSetup` 解析（钳 0..10）；`setupinfo_text()` 输出 `SPEAKER:%d`；`sanitizeSetup()` 再钳一次；`setupinfo_set("speaker")` 用 `strtol` 校验（非数字 → `speaker must be a number 0..10` + 不落盘），越界报 `speaker range 0..10, clamped`，**立即 `sound_set_volume(v)` 并试听 880Hz/60ms**（0 档不响）；`setupinfo_apply_speaker()` 在开机 `setupinfo_begin()` 之后应用。`VER` 打印 `Speaker: %d/10`。
- `kbd_down()` 加在 `src/kbd.cpp`（`M5Cardputer.Keyboard.keysState()` 直接读，跨任务访问无锁：kbd 任务每 10ms 更新一次缓冲）。

### 26.3 游戏脚本 `tools/apps/doom.py` → `B:\GAMES\DOOM.PY`（**放 SD 卡上**）

- 产物（v2）：`pycomp.py` 编译成 MINIPYB1 **25,338 字节 / 6,550 指令 / 222 字符串 / 94 全局 / 33 函数**；源码 `tools/apps/doom.py`（1,192 行，其中 `# === MAPS BEGIN/END ===` 之间的关卡块由 `tools/gen_doom_maps.py` 生成并写回；`doom_check.py` 校验 3 张图的行宽/落点/BFS 连通/敌人类型）。源码不含 `import`（字节码 VM 无模块系统）。
- **三关卡**（每关 32×32，`MAPS = [join(M1), join(M2), join(M3)]`，`SPX/SPY/SPA` + `E1..E3`（x,y,type 三元组）+ `I1..I3`（x,y,type）+ `LEVEL_NAMES` 全是生成器输出的常量）：
  - 生成方式（`tools/gen_doom_maps.py`）：L1 = 10 个矩形房间 + 13 条 L 形走廊连接（`map1()`）；L2 = 15×15 单元回溯法迷宫（奇数格为房间、偶数格为通道）+ 2 个 5×4 房间（`map2()`）；L3 = 30×30 大厅 + 9 组 3×3 柱阵 + 中央 5×5 核心（四向开门）（`map3()`）。实体落点由 `pick_cells()` 从 BFS 距离 4..60 的地板里按 `random.Random(seed)` 抽样、互相曼哈顿距离 ≥3；`face_angle()` 保证出生朝向正前方 3 格是通路。脚本最后 `assert` 全图连通（`reach == floors`）。
  - 敌人/道具槽位固定：`NE_MAX 8` / `NI_MAX 6` / `NP_MAX 8` 弹道；每个敌人 `ET[i]`（0 = 近战恶魔，100 血；1 = 远程邪教徒，80 血）。
- **剧情**：`TITLE`（**8 行**：`HELLGATE PROTOCOL` / `Three sectors went dark.` / `You are the last operator.` / `Purge all three to seal it.` / 空行 / `ENTER  new game` / `C      continue (save)` / `ESC    back to terminal`，从 `y=34` 画，末行 y=104..111）、`BRIEF1..3`（每关 6–7 行任务简报，从 `y=28` 画，`gfx_text(8, 122, LEVEL_NAMES[LV], C_ACC, 0)` 报关名）、`ENDING`（6 行结局，从 `y=26` 画）——1 行 = 1 个字符串常量，`draw_page(lines, y0, fg)` 逐行 `gfx_text(8, y0+i*10, ...)`。**版面预算（硬约束）**：8×8 字模 → 每行 ≤28 字符（`8+28*8=232 ≤ 240`）、`y0 + (n-1)*10 + 8 ≤ 135`。原版 TITLE 12 行贴死底边（用户反馈"屏幕看不下"），顺带修了 HUD y=128→126、fps x=196→188 两处溢出；`DOOM test` 开头画一遍标题页并逐像素扫底/右留边打印 `doom title_oob 0 lines 8 maxlen 27`（`serial_title1.log`），PC 侧 `tools/doom_pc_check.py` 结尾校验所有 `gfx_text`（越界 → `SCREEN VIOLATIONS` 退出码 1）。状态机 `STATE`：0 标题（`show_title`：ENTER 新游戏 / C 读档 / ESC 退出）→ 1 简报（`show_brief`，等键或 1.5s）→ 2 游戏（`do_frame`）→ 3 死亡（`show_dead`：R 读档重试 / ENTER 回标题 / ESC 退出）→ 4 清关（`show_clear`：ENTER 进下一关 + `save_game()`，第 3 关清完转 5）→ 5 通关（`show_victory`：`remove(SAVE_PATH)` 删档，ESC/ENTER 回终端）。
- **存档**：`SAVE_PATH = "B:\\GAMES\\DOOM.SAV"`；`save_game()` 拼文本（`DOOMSAVE2` / `L lv` / `P px py pa` / `S hp am sc tsecs` / 8×`E i alive hp` / 6×`I i alive`，171 字节）→ `write_text`；`load_game()` 用 `read_text` + `split("\n")` + 每行 `split(" ")` + `int()/float()` 还原（先 `load_level(lv)` 建关卡，再覆盖坐标与敌人/道具存活状态），失败返回 0（回退新游戏）。自动存档点：ESC 退出、清关换关；手动：`F`（102）。`test` 模式用 `B:\GAMES\DOOMT.SAV` 做存读往返校验后删除，不动玩家档。
- **远程敌人**：`update_enemies(dt)` 里 `ET[i] == 1` 时，有视线且 `d2 > 36` 才靠近（1.1 格/秒），冷却 `ECD` 归零且 `2.25 < d2 < 64` 时 `spawn_shot()` 发一颗等离子弹（`QX/QY/QDX/QDY/QAL/QLIFE` 8 槽，速度 4.2 格/秒，寿命 5s，伤害 9）；`update_shots(dt)` 逐槽推进：`gfx_walk(nx, ny, 0.12) == 0` 撞墙消失、与玩家 `d2 < 0.30` 命中扣血 + `HURT` 闪红条、寿命到消失。近战分支保持原逻辑（10 格内追 1.25 格/秒，1.15 格内每 1.2s 咬 7 点）。玩家碰撞 `ent_free(x,y)` 额外挡敌人（距离² < 0.42 即不让进），避免贴脸。
- **精灵贴图**（`px2(c)=chr(c%256)+chr(c//256)`，逐行 `join`）：`tex_demon()` 24×32、`tex_cultist()` 24×32（紫袍 + 黄眼 + 法杖 + 青球）、`tex_fireball()` 12×12（径向三色：外 220,60,20 / 中 255,170,40 / 内 255,250,190）、`tex_health()` 16×16、`tex_ammo()` 16×16；`init_tex()` → `spr_tex(0..4, ...)`（精灵 id：0 恶魔、1 血包、2 弹药、3 邪教徒、4 火球）。
- **`rgb(r,g,b)` 正确写法**（本轮修过）：`(r // 8) * 2048 + (g // 4) * 32 + (b // 8)` —— 绿色必须除 4 进 6 位；写成 `g // 8` 会让 HUD 绿字发青、枪身灰发紫、fps 发洋红、精灵灰色部位发紫（`serial_doom2_test.log` 之前的版本就是这个 bug）。
- 循环：`do_frame()` = `getkey()` 排空（ESC=27 存盘退出、空格/Enter 开火、`F`=102 存档、`R`=114 读档、`w/s/a/d/q/e` 一帧冲量）→ `keydown()` 连续操作 → `do_move()`（3.4 格/秒、2.4 rad/s）→ `do_fire()`（`SHOT_CD 0.32`、cone 点积 ≥0.975、`gfx_los`、−40 血、击杀 +100）→ `update_enemies` → `update_shots` → `update_items` → 计时衰减 → 死亡/清关判定 → `render_all(FPS)` → 0.4s 窗口算 fps → `sleep_ms(1)`。
- 渲染：`gfx_maze` → 视锥剔除（`fw>0.05 && |lt|<fw*0.9`）收集敌人/道具/弹道到 `SRT_D/SRT_K`（24 槽）→ 按距离插入排序（远→近）→ `gfx_billboard`（`kk<NE_MAX` 敌人：`ET==1` 用 id3 高 0.90、否则 id0 高 0.85；`kk<NE_MAX+NI_MAX` 道具：`IT==0` id1 高 0.34/偏移 0.06、`IT==1` id2 高 0.30/偏移 0.06；其余弹道 id4 高 0.26/偏移 0.44）→ `draw_hud()`（一行 `HP100 AM40 L1 H6 S100`，key = `((HP*100+AM)*100+alive)*10+LV` 变了才重建串；准星、枪身两矩形、枪口闪光、受伤上下红条、`SAVED` 提示 1.4s、右上 `n fps`）→ `gfx_flush()`。
- `test` 模式（`DOOM test`）：先做版面自检（`gfx_clear` → `draw_page(TITLE, 34)` → 扫 `y=114..134` 与 `x=236..239` 的 `gfx_get`，打印 `doom title_oob 0 lines 8 maxlen 27`）→ 计时（10×`gfx_maze`、10×`gfx_billboard`、6×`gfx_flush`、10×`render_all`、10×逻辑）→ 60 帧仿真（直行 + 第 10/20/30 帧开火）→ **回到出生点渲染一帧再取 30×17 ASCII 采样**（否则采样的是跑完 60 帧后的贴墙视角）→ `pick_spot()` 把玩家挪到敌人旁（四方向试 1.7 格可站且有视线）连开 3 枪验证命中/击杀（`hit`）→ 站到远程敌人旁跑 1.2s 逻辑验证它会开火（`fired`/`live_shots`）→ 三张关卡依次 `load_level()` 校验（`lv_ok`）→ `DOOMT.SAV` 存读往返（`save_ok`）→ 打印 6 行统计 + 17 行 ASCII（`E` 红、`W` 亮灰、`G` 灰、`.` 蓝主导、`#` 其它）。

### 26.4 性能：为什么这么写（`tools/mpytests/doom_prof.py`）

实测（COM4，`serial_doom_prof*.log`，单位 µs/次或每帧）：

| 项 | 值 |
|---|---|
| 解释器简单循环 `acc=acc+i` | 13.7 µs/次（≈6–8 条 VM 指令 → **≈1.8µs/指令**） |
| 内建调用固定开销 | `gfx_rect` 72、`gfx_text`(4 字) 117、`gfx_text`(17 字) 268、`str(x)+" fps"` 99、`sqrt` 49、`keydown` 67、`cos/sin` 56 |
| C 内建工作量 | `gfx_los` 123、`gfx_walk` 112、`gfx_maze` 4,280、`gfx_flush` 14,940、`gfx_billboard`（11 格外）150 /（2 格近）473 |
| 一版游戏（解释器里做碰撞/视线循环） | `logic_us 8,541`、`frame_us 51,130` → **19 fps** |
| 下沉 C 内建后（v1） | `logic_us 2,254–2,517`、`rend_us 26,398`、`frame_us 29,712` → **33 fps**（空走廊 ~40，贴脸多敌人 ~30） |
| v2（3 关卡 + 弹道 + 8 敌 + 5 精灵 + 玩家挡敌人） | `maze_us 4,953`、`bill_us 177`、`flush_us 14,942`、`rend_us 25,704`、`logic_us 3,893`、`frame_us 30,308` → **33 fps**（`serial_doom2_test2.log`） |

v2 新增的 `logic_us` 增量（2,517 → 3,893，+1.4ms）来自：`ent_free()` 每次移动遍历 8 个敌人、`update_shots()` 遍历 8 条弹道、视锥收集多 8 个弹道槽、`update_enemies()` 增加 `ET==1` 分支。仍远低于 `gfx_maze + gfx_flush` 的 20ms 地板。

结论/规律：帧时间的固定地板是 `gfx_flush`（15.0ms，`pushImage` 64.8KB）+ `gfx_maze`（4.3ms）≈19.3ms；剩下 10ms 里 Python 每多 ~500 条指令就多 ~0.9ms，所以热路径（碰撞、视线、排序、HUD 串）必须下沉或缓存。精灵着色外提（`s_spr_shade` 先整张贴图按距离着色再 blit）把近处大精灵从 ~0.56µs/px 降到 ~0.13µs/px（与墙一致）；`s_spr_shade` **必须用堆惰性分配**——放 64×64 静态数组会吃 8KB `.bss`，开机堆 191→183KB，实测 `SNAKE test`（源码版 AST 大）直接 `abort()` 重启（`serial_doom_reg.log`），改堆后恢复（`serial_doom_reg2.log`）。

### 26.5 排错

| 现象 | 原因 / 处理 |
|---|---|
| `gfx_billboard: call gfx_maze first` | 帧里没先调 `gfx_maze`（相机快照/z 缓冲来自它） |
| `gfx_billboard: sprite not defined` | 该 id 没 `spr_tex` 定义；`spr_tex: bad w/h/data size (w,h <= 64)` 是数据长度不够 `w*h*2` |
| `gfx_los/gfx_walk/gfx_cell: no maze` | 没调 `gfx_maze_map` 或网格为空 |
| 游戏里按了 `w` 只走一小步 | 预期：`getkey()` 只有按下事件；连续移动靠 `keydown()`（物理键盘按住时才有）；串口测试每帧发一次 `w` 需要循环发 |
| 射击打不中 | 瞄准锥是点积 0.975（±12.8°），恶魔会移动+追人；`gfx_los` 要通；用 `DOOM test` 的自动瞄准验证（`target N alive M score 100`） |
| 帧率低（19fps 那种） | 检查是不是在每帧 Python 循环里逐格做碰撞/视线；改成 `gfx_los/gfx_walk` + 视锥剔除 + HUD 缓存 |
| 某个源码脚本 `abort()` 重启、日志有 `Backtrace: ... 0x420...` | 开机堆被静态 `.bss` 挤掉（本轮踩过：+8KB 静态数组）；把大缓冲改成惰性堆分配（`std::vector` + swap 释放），并用 `MEM` 看 `HEAP free/min-free` |
| `Set IPINFO speaker=abc` 之类的报错 | `speaker must be a number 0..10`；`=12`/`=-3` 会钳制并提示 `clamped`；`=0` 静音 |
| 没有声音 | 先 `VER` 看 `Speaker: n/10`，为 0 时 `SETIPINFO speaker=5`；再检查是否在真正的 Cardputer 扬声器上（模拟器/其他板卡没有） |
| `SNAKE test` 里的演示 `demo score/len/food` 不在 | 那是 `SNAKE test` 固定种子演示模式的输出；普通 `SNAKE` 是交互模式（按键退出） |
| 物理键盘打不出空格 | 卡带键盘的空格是独立大键，`keysState().space` 置位但**不进 `ks.word`**；`src/kbd.cpp` 的 kbdTask 已补 `if (ks.space) pushKey(KC_CHAR, ' ', mods);`（否则 shell 命令带空格和游戏空格开火在物理键盘上都收不到，只有串口能打） |
| `MAZE test` / `EARTH test` 报 `ERROR: truncated bytecode code (line 0)` | 设备上的 `.pyb` 被写短了（实测 `A:\MAZE.PY` 4856/4912、`A:\EARTH.PY` 4096/4733）：老 `RECV` 收完不校验实际文件大小、主机也只 grep `RECV ok`。已修：`cmdRecv` 关闭后 `vfs_size()` 复核（不符报 `RECV error: wrote N but file size is M`），`serial_put.py` 解析 `RECV ok <n> bytes` 必须等于本地长度；重新上传即恢复（`serial_chk3.log`） |
| 画面颜色不对（HUD 绿字发青、枪身发紫、右上 fps 发洋红） | `doom.py` 的 `rgb()` 把绿色写成 5 位（`g//8`）；RGB565 应 `(r//8)*2048 + (g//4)*32 + (b//8)` |
| 走一步整屏颜色就变一批（"墙在变色"） | 其实是**贴脸精灵**：玩家能走进敌人身体 → `gfx_billboard` 的 `ty→0` 时 `unit=H/ty` 把 32 行贴图放大几十倍屏高，几行纹理糊满屏、走一步换一批颜色。已修：`SPR_MIN_TY 0.45`（视觉尺寸钳制）+ `ent_free()` 不让玩家穿过敌人 |
| `MAZE test` 打印的 ASCII 画全 `#` | 旧版采样的是 60 帧跑完后的视角，相机常正好贴墙前 → 整屏墙；`maze.py` 现在采样前回到起点朝向来一帧（`serial_doom2_reg.log`） |
| 字节码脚本报 `NameError: function 'split' is not defined` 或 `unknown method 'split'` | MINIPYB1 的 `METHOD` 表原来只有 append/upper/lower/strip；现在扩到 20 个（见 26.1），`pycomp.py` 与 `pyb_sim.py` 同步 |
| 标题页/简报文字"屏幕看不下"（被底边或右边裁掉） | `gfx_text` 是 8×8 点阵、无自动换行：**每行 ≤28 字符**（`x + len*8 ≤ 240`）、**`y0 + (n-1)*10 + 8 ≤ 135`**（行距 10）。原 TITLE 12 行（y=10..120）贴死底边、`"Six hostiles hold the tunnels."` 30 字符越右界、HUD 在 y=128 超 1px、fps 文本 `x=196` 越右界。已重排：TITLE 8 行从 y=34、BRIEF1..3 各 6–7 行从 y=28、HUD y=126、fps x=188。新自检：`DOOM test` 打印 `doom title_oob 0 lines 8 maxlen 27`（设备逐像素扫底/右留边），`tools/doom_pc_check.py` 结尾校验所有 `gfx_text` 越界（`SCREEN VIOLATIONS` / `screen ok`） |

### 26.6 已知边界

- **3 张 32×32 关卡**（每关 6–8 敌人 + 3–4 道具），固定槽位 8 敌人 / 8 弹道 / 6 道具；单武器 hitscan；无门/钥匙/高度变化/天花板贴图；近战"追+咬"与远程"保持 3..6 格放弹"两种 AI，无寻路（直线 + 贴墙滑）、无死亡精灵/尸体；精灵无 mip（只做距离遮光）且放大是最近邻；`spr_tex` ≤ 64×64、最多 8 张；`gfx_billboard` 必须紧跟 `gfx_maze`。
- 剧情/简报只有 ASCII 英文（`gfx_text` 只有 8×8 点阵，无中文/缩放），存档不含敌人坐标（读档时敌人回到关卡初始位置，只保留存活/血量）。
- `PY` 字节码脚本不支持 `import`（模块系统只在源码解释器里）；Doom 用自写 LCG 不需要随机数源。
- 声音只有单音通道（`Speaker.tone`，后一声停前一声），没有混音/WAV/背景音乐；`SPEAKER` 只在 `setupinfo`/`SETIPINFO`（无面板 UI）。
- `DOOM v2` 运行峰值 `HEAP min-free` ≈7KB（脚本 25KB 字节码 + 5 张程序化贴图 + 每帧排序/字符串峰值）；开机堆 193KB（`MINIOS_WIFI=1`），`MEM` 里 `HEAP free 175KB`。

### 26.7 字节码脚本（`.pyb`）的内存与上传约定

- **内存**：`.pyb` 里没有 `minver:/mem:` 头（pycomp 编译时把注释剥掉了），`shell.cpp::runFile` 对 `MINIPYB1` 文件**统一按 160KB 进程上限**计（`if (head.compare(0,8,"MINIPYB1")==0 && decl.mem_kb < 160) decl.mem_kb = 160;`）。缘由：VM 常驻 = 字节码镜像（`prog.size+512`）+ 字符串常量（每个 `PUSH_STR` 拷出一份 `std::string`；地图 3×1024 字符 = 96 个 32 字符行串）+ 全局/列表池（94 全局 + 18 个列表槽）+ 调用帧。`doom.pyb` 25KB → 实占 ≈75KB，旧的 60KB 默认上限会直接 OOM 掉。
- **上传校验**：`RECV <path> <n>` + 256B 分块、每块等 `'K'` ACK；收尾 `vfs_size()` 复核（`RECV error: wrote N but file size is M` / `RECV error: got X / Y bytes`），主机 `serial_put.py` 必须解析到 `RECV ok <n> bytes` 且 `n == len(data)` 才算成功，否则整轮重试（最多 4 次）。
- **PC 预检**：`tools/doom_pc_check.py`（`pyb_sim` + `gfx_*`/文件/时钟打桩）能在上传前跑 `doom.pyb` 的 `test` / `play` 两种入口；`DOOM_KEYS=13,13,119,27` 用逗号分隔的键码驱动标题/简报/游戏/退出流程。`pyb_sim` 为此补了设备端数学内建（`sqrt/exp/log/log10/sin/cos/tan/asin/acos/atan/floor/ceil/fabs/trunc/sinh/cosh/tanh/log2/cbrt`、`pow/fmod/atan2/copysign`、`isfinite/isinf/isnan`、`ord`、`float("3.5")`、`int("7")`）。

