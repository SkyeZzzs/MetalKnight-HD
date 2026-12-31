// 图片放大 4 倍：Real-ESRGAN 的小型网络 realesr-general-x4v3，纯处理器计算
#pragma once
#include <stdint.h>
int up_load(const uint8_t *weights, long len);  // 1 = 可用
void *up_new(void);                             // 每个线程一份工作内存
void up_free(void *ctx);
int up_run(void *ctx, const uint8_t *rgb, int w, int h, uint8_t *out);  // out：4w × 4h × 3；中途被叫停返回 0
extern volatile int up_stop;
const char *up_kind(void);
