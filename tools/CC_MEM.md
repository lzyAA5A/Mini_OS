# cc_mini runtime memory (device heap audit)

目标：让 `cc_mini.pyb`（MINIPYB1 字节码）在 ESP32-S3 的 ~189KB 可用堆里安全跑完
一个源文件的编译。**本轮只改 `tools/cc_mini.py` 的内部数据结构**，字节码格式
（`MINIPYB1_SPEC.md`）、`pycomp.py` 生成的指令、以及 `src/` 下的 C++ 一行没动，
所以设备端不需要改任何 C++，只要换 `cc_mini.pyb`。

## 1. 为什么内存这么紧

设备 `Value`（`src/interp_py.cpp:856`）是 `uint8_t t + uint8_t sub + union{i,d,rg(24)}
+ std::string(24) + shared_ptr(8)`：**32 位构建约 64B，源码注释按 80B 记账**。
估计器取 **80B（保守）**。列表是 `shared_ptr<vector<Value>>`，`push_back`
**容量翻倍**：n 个元素的 list 实际占 `next_pow2(n) * 80 + 56` 字节。
所以"一个 144 元素的 list"= 256 槽 = 20.5KB，"一个 24 元素的 list"= 32 槽 = 2.6KB，
**每条 list 都有 56B 头 + 最高 2× 的容量浪费** —— 减少 list 条数与元素数同样重要。

测量工具（都在 `tools/`）：
```
python cc_heap.py                       # 所有 cctests + devfiles 的峰值表
python cc_heap.py path/a.cpp path/b.cpp # 指定源文件
python pyb_sim.py cc_mini.pyb <src> --heap --map cc_mini.pyb.map   # 峰值 + top-16 归属
```
`pyb_sim.py` 里的 `heap_alloc()` 就是模型：Value=80、LIST_HDR=56、STR_SSO=15
（>15B 的 string 另外算 `len+9`）、globals 向量 `nGlob*80`、每个活帧
`nLocals*80`、值栈 `len*80`、字节码镜像 `file size+9`、字符串表 `nStr*8`、
函数表 `nFunc*20`。每 500 条指令采样一次，记录峰值与其归属（全局槽/栈/帧）。
`PYB_PROF=1 PYB_PROF_OUT=prof.txt` 还能导出逐 pc 指令数（`_prof.py` 可聚合到源码行）。

两个已经修掉的**估计器自身**缺陷（影响了之前所有数字）：
- 被两个根同时引用的长字符串被重复计数（`SRC` 既在全局槽又在值栈上）→ 现在按
  `id()` 去重（与 list 一样），单这一项每个峰值少算 ~4–8KB。
- `globals` 向量与值栈本身的槽位以前没算进去。

## 2. 本轮改动与效果（同一估计器，含字节码镜像）

| 源文件 | 改动前（旧估计器） | 改动后（修正后估计器） | 编译期新增（去掉字节码镜像） |
|---|---|---|---|
| STD_STR2.CPP（最坏） | 178 748 B (174.6 KB) | 129 466 B (126.4 KB) | 86 311 B (84.3 KB) |
| STD_LIB2.CPP | 162 052 B (158.3 KB) | 129 230 B (126.2 KB) | 86 075 B (84.1 KB) |
| STD_CHDR.CPP | 166 918 B (163.0 KB) | 122 136 B (119.3 KB) | 78 981 B (77.1 KB) |
| STD_TEST.CPP | 139 476 B (136.2 KB) | 97 652 B (95.4 KB) | 54 497 B (53.2 KB) |
| ISA.CPP | 123 029 B (120.1 KB) | 101 418 B (99.0 KB) | 58 263 B (56.9 KB) |
| cctests 最坏 (t36_string) | 159 854 B (156.1 KB) | 113 615 B (111.0 KB) | 70 460 B (68.8 KB) |
| t22_big / t19_deep | 150 195 / 115 642 B | 111 492 / 96 847 B | 68.3 / 53.7 KB |

对照：37.9KB 字节码 + 10KB PY 栈加载后设备约剩 **189KB** → 最坏源余量 ≈ 100KB。

说明：**"改动前"一列是旧估计器量的**（它把 SRC 这类被两个根同时引用的长串
重复算了 ~4–8KB）。那 4–8KB 属于估计器修正、不属于代码改动：只算代码改动的
话，STD_STR2 大约 170KB → 129.5KB（−24%），STD_LIB2 154KB → 129.2KB（−16%）。
**常驻部分 = 字节码镜像 37 855 + 字符串表 340*8 + 函数表 129*20 = 43 155 B**
（设备上 `vfs_read_all` 之后它已经在堆上了，实测的 199KB 可用量已经把它扣掉）。
"编译期新增"一列 = 峰值 − 43 155 B。峰值每 500 条指令采样一次，±1KB 抖动正常。

改动清单（全部在 `cc_mini.py`，`cc_lint.py` 通过）：
1. **lexer 不再把整个文件吞进 token 环形缓冲**（本轮之前修的）：`lx_token` 的每个
   分支 `lx_emit(...); continue` → `return`，之前它会把剩余源文件全部词法化进
   `TK_K/TK_S/TK_I/TK_P`（5 条 list × 数千元素 ≈ 数 10KB）。
2. **token 环提前压缩**：`tk_adv()` 在 `TKP >= 5` 就压缩（原 16），环长度 ≤ 8 →
   每表 696B（原 1336B），4 张表省 2.6KB。
3. **词表改成逗号分隔字符串**：`TYPEWORDS / QUALS / NUMTYPE / COPS2 /
   BUILTIN_HDRS` 从 list（每个元素 80B + 容量翻倍，共 ~7.9KB）变成一条字符串
   （~190B），判定统一走 `word_in(w,t) = (","+w+",") in t`（1 条 BIN 指令，
   把原来的逐字循环版从"占 45% 编译指令"降到可忽略；`MATHS1/MATHS2` 用
   `idx_in()` 取 opcode 序号，顺序必须保持 EXT stdlib 的编号）。
4. **函数表 6 int/函数 → 2 int/函数**（`FINT[fid*2+0] = line + (param0+1)*1e6 +
   bodyP*1e12`，`FINT[fid*2+1] = bodyL + enter*1e6 + slots*1e12`）：
   36 个函数从 216 元素(cap 256, 20.5KB) 降到 72 元素(cap 128, 10.3KB)。
   同时 **`FUQQ`（可达性队列）被取消**：`enter` 字段就地当标记
   （0 未入队 / 1 已入队 / ≥5 已生成，函数体最早就从偏移 5 开始）。
5. **形参表 3 条 list → 1 条 list + 1 条字符串**：`PNAME/PSTR/PNEXT` →
   `PNAMES`（拼接的大字符串）+ `PPK[pid] = isstr + len*2 + start*200 +
   (next+1)*2e8`。STD_STR2 上省 10.3KB。
6. **表达式节点池 5 条 list → 4 条**：去掉 `EX_V` —— NUMI 字面量改存
   `pack_i64(v)` 的 8 字节串（放进原来的 `EX_S`），INC 的前缀标志塞进
   `EX_KL` 的最低比特（`kind*2e7 + line*2 + flag`）。省 1.3–2.6KB。
7. **`g_expr()` 局部变量 23 → 13**（分支复用同一批名字：`e,k,nm,v,op,j1,j2,j3,
   lb,ops,rights,ii,a`）。它是编译期最深的栈帧之一（表达式嵌套每层压一帧），
   每帧 `nLocals*80`，省下的 10 槽在嵌套 5 层时就是 4KB。
8. 零碎的：`bb_get()` 用后清空 `BBUF/BCT`；`bb_add()` 三级打包（≤4B 拼进 24B 块、
   ≤24B 拼进 96B 块、更长独立成块）；`serialize()` 先释放 `STRS`；
   `main()` 在序列化前释放 `EX_*/V*/PPK/PNAMES/GNAME+GPK+.../TK_*/CHARB/词表`；
   代码块大小 `CCH = 64`（越大越省 Value 槽，但 `em()` 的逐字节拼接 charge
   是 O(CCH²)，64 是两者的折中）；变量表早就打包成 `VNAME/VFL/VPK`、
   `GNAME/GFL/GPK`。

## 3. 现在的峰值归属（STD_STR2，128.6KB，含镜像 43.1KB）

| 归属 | 字节 | 说明 |
|---|---|---|
| `<frames>` | ~14–17 K | 19–25 层调用帧 × 平均 6–9 个局部槽 × 80B |
| `<globals vec>` | 10 960 | 137 个模块级全局槽 × 80B |
| `FINT` | 10 296 | 72 元素 → cap 128（容量翻倍，见 §1） |
| `SRC` | 8 375 | 展开 `#include` 后的源文本（必须常驻） |
| `CB` | 7 779 | 字节码块（每块 ≤64B 的 string Value） |
| `STRS` | 5 503 | 被编译程序的字符串常量表 |
| `EX_KL/EX_S/EX_AB/EX_CN` | 10 464 | 4 × cap 32 |
| `PPK` / `FNAME` | 10 352 | 形参/函数名 |
| `SCVARS` + `VNAME/VFL/VPK` | 3 408 | 作用域/局部表 |
| `TK_K/TK_S/TK_I/TK_P` | 1 504 | token 环（cap 8） |
| 其它（CHARB/ARGV/常量串/...） | ~2 K | |

（`cc_heap.py` 只打印数值表；要看某一列的归属，用
`python pyb_sim.py cc_mini.pyb <src> --heap --map cc_mini.pyb.map`，
它按全局槽名打印 top 归属。）

## 4. 还没做的（按收益/风险排序，留作下一轮）

1. `<globals vec>`：约 80 个模块级常量（`OP_*` 55 个、`K_*`、`EK_*`）各占 80B。
   要再省只能把常量内联成字面量（可读性差）或合并标量；每删一个省 80B。
2. `frames`：`lx_token` 现在还有 24 个局部（最深帧），`g_decl_list` 11、
   `p_postfix` 9。按 `g_expr` 的做法复用局部名还能再省 ~2–3KB。
3. `EX_AB`/`EX_CN` 可合成一条：4 个子节点号各 12 位 → `(A+1)*4096³ + ...`
   （2.8e14 < 2⁶³）。需要保证节点数 < 4096，省 2.6KB。
4. `CB`：`CCH` 再放大要先把 `em()`/`setb()` 的 charge 从 O(CCH²) 改成
   chunked/join（现在 64 时 charge 峰值 560–695KB，声明 mem 1024KB）。
5. `SRC` 8.4KB / `STRS` 5.5KB 是数据本身，省不了；`#include` 展开后的文本
   如果很大（多个头文件），峰值会跟着涨，看 `cc_heap.py` 输出。

## 5. 稳定性

- `cc_test.py`（源码模式）：**74 passed / 0 failed**，opcode coverage 55/55。
- `cc_test.py --pyb`（字节码模式）与 `--compare`（两种模式 .EXE 逐字节比对）：**74/74**。
- `pyb_selftest.py`：11/11（真 shim 源码执行 vs pycomp+pyb_sim 字节码执行）。
- `cc_lint.py`：干净。
- 设备源：`STD_TEST.CPP / ISA.CPP / STD_STR2.CPP / STD_LIB2.CPP` 在
  源码模式与字节码模式下产出**逐字节相同**的 .EXE
  （sha256 前缀 4adc30508f775ab5 / 28168d25113fbbf2 / a67fd36c12071e90 /
  97b311195b635615）。
- 字节码：`cc_mini.pyb` **37 855 B**（< 90KB 上限）、10 309 条指令、340 个常量串、
  137 个全局槽、129 个函数；编译 4KB 级源文件 1.5M–3.6M 条指令、
  最大调用深度 22–34（设备限 64）、charge 峰值 189–695KB（声明 mem:1024KB）。
