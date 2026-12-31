// 资源包：程序自带的（assets.pak 或整套 hd.pak、hd2.pak），加上在本机做好的高清图（pictures.dat）
#pragma once
#include "cpu.h"
#define PIC_VERSION 1                                                      // 做图方法的版本，改了就重做
void pak_open(void);                                                       // 重新扫描全部资源包
u8 *pak_get(const char *name, long *n);                                    // 找不到返回 NULL
int pak_complete(void);                                                    // 高清图齐全（自带，或本机已做完）
int pak_writer(const char *path);                                          // 打开（续写）pictures.dat
void pak_add(const char *name, const u8 *a, u32 na, const u8 *b, u32 nb);  // 追加一项（a、b 两段相连）
void pak_writer_end(int complete);
int pak_ready(const char *name);  // 续写时：这一项已经做好了
