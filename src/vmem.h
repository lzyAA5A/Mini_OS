#pragma once
#include <stdint.h>
#include <stddef.h>

// 虚拟内存：软内存池 + 交换文件
// 软内存池（setupinfo memsize，默认/上限 400KB）是"物理"配额；交换文件把可分配的
// 虚拟内存总量扩展为 池 + 交换区。进程申明/分配超过物理池的部分计入交换区。
// 交换文件位置与大小由 setupinfo 决定：SD_SWAP(KB) → B:\SWAP.SYS（优先），
// FLASH_SWAP(KB) → A:\SWAP.SYS（SD 不可用或 SD_SWAP=0 时使用）；两个都 0 = 关闭 swap。
#define VMEM_SWAP_KB_SD 1024   // 旧默认值（存档/文档参考；实际大小读 g_setup.sdSwap）
#define VMEM_SWAP_KB_FLASH 256

// 启动时调用（vfs/sdcard 挂载之后）：准备交换文件
void vmem_begin();
bool vmem_ready();
// 交换文件显示路径（"B:\\SWAP.SYS" / "A:\\SWAP.SYS"；未启用为 ""）
const char *vmem_path();
int vmem_total_kb();
int vmem_used_kb();
int vmem_free_kb();
// 已累计写出的交换页字节（统计用）
uint32_t vmem_out_total_kb();
uint32_t vmem_in_total_kb();

// 交换区分配/释放（字节）；空间不足返回 false
bool vmem_alloc_swap(size_t bytes);
void vmem_free_swap(size_t bytes);
