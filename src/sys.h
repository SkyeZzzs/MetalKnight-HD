// 标准头文件与各模块共用的小工具
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
void h_log(const char *fmt, ...);
void *h_bigalloc(uint64_t n);
