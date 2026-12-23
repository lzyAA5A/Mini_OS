#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string>

struct MFile;

// 挂载 A: 文件系统 (FFat) 并初始化当前目录
bool vfs_begin();
// 解析路径（支持相对/绝对、\ 和 /、大小写不敏感，A: 内部盘 / B: SD 卡），
// 返回规范显示路径如 A:\... 或 B:\...；非法返回空串（原因见 vfs_last_error）
std::string vfs_resolve(const char *path);
const char *vfs_cwd();
void vfs_cwd_set(const std::string &disp);
bool vfs_chdir(const char *path);

// 驱动器信息：'A' = 内部 FFat，'B' = SD 卡
bool vfs_drive_ready(char drive);
bool vfs_drive_present(char drive);
bool vfs_drive_info(char drive, uint64_t *total, uint64_t *used);
// 最近一次路径解析失败原因（空串表示无）
const char *vfs_last_error();

bool vfs_exists(const char *path);
bool vfs_is_dir(const char *path);
bool vfs_stat(const char *path, size_t *size, bool *isDir);
bool vfs_remove(const char *path);
bool vfs_mkdir(const char *path);
bool vfs_rename(const char *oldp, const char *newp);

std::string vfs_read_all(const char *path, bool *ok = nullptr);
bool vfs_write_all(const char *path, const void *data, size_t len);
bool vfs_append(const char *path, const void *data, size_t len);
size_t vfs_size(const char *path);

MFile *vfs_open(const char *path, const char *mode);
int vfs_read(MFile *f, void *buf, size_t n);
int vfs_write(MFile *f, const void *buf, size_t n);
void vfs_close(MFile *f);

typedef void (*VfsListCb)(const char *name, size_t size, bool isDir, void *ctx);
bool vfs_list(const char *path, VfsListCb cb, void *ctx);
