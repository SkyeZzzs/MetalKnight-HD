// 操作系统接口：文件、目录、内存、子进程、选择文件的对话框。所有路径都是 UTF-8、用 / 分隔
#pragma once
#include <stdint.h>
#include <stdio.h>
FILE *os_fopen(const char *path, const char *mode);
int os_stat(const char *path, long long *size, uint64_t *mtime, int *isdir);  // 存在返回 1
int os_mkdirs(const char *path);                                              // 连同上级目录一起建立
int os_remove(const char *path);
int os_rename(const char *from, const char *to);  // 目标已存在时覆盖
void os_rmtree(const char *path);
typedef struct {
    char name[600];
    int dir, link;  // link：指向别处的链接
} OsEntry;
int os_list(const char *path, OsEntry **out);       // 返回项目数，-1 = 打不开；用完 free(*out)
uint8_t *os_map(const char *path, long long *len);  // 只读映射整个文件
void os_unmap(uint8_t *p, long long len);
void *os_reserve(uint64_t n);       // 保留一大段清零的内存，用到时才真正占用
void os_touch(void *p, size_t n);   // 让系统调用可以直接写入这段内存
int os_cores(void);                 // 处理器核心数
long os_spawn(char *const argv[]);  // 在后台启动程序，返回进程号，0 = 失败
int os_wait(long pid, int *code);   // 1 = 已结束
void os_kill(long pid);
const char *os_tar(void);  // 系统自带的 bsdtar（认得 RAR、7z、ZIP），没有返回 NULL
int os_pick(int folder, const char *title, char *out, int cap);  // 系统的“打开”对话框，取消返回 0
void os_paths(char *res, char *data, int cap);                   // 程序资源目录、用户数据目录
double os_free_space(const char *path);                          // 剩余空间（MB），-1 = 不知道
const char *os_name(void);
