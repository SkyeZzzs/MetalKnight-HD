// 图像处理小工具（浮点，通道交错存放），与 OpenCV 的同名运算结果基本一致
#pragma once
#include "cpu.h"
void im_gauss(float *a, int w, int h, int c, float sx, float sy);           // 高斯模糊，边界镜像
void im_cubic4(const float *a, int w, int h, float *o);                     // 单通道放大 4 倍，三次插值
void im_linear(const float *a, int w, int h, float *o, int W, int H);       // 单通道缩放，双线性
void im_area(const float *a, int w, int h, int c, float *o, int W, int H);  // 缩小，按面积平均
void im_fill(u8 *rgb, const u8 *m, int w, int h);               // 透明处填上最近的颜色，远处渐变为平均色
u8 *im_jpeg(const u8 *rgb, int w, int h, int quality, u32 *n);  // 用完 free
u8 *im_png2(const u8 *la, int w, int h, u32 *n);                // 两个通道：透明度、阵营色遮罩
float im_clip(float v, float a, float b);
