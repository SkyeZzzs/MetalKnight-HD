// 影片：原版的 AVI（Indeo 4）或事先转换好的 MPEG-1
#pragma once
#include "cpu.h"
typedef struct Film Film;
struct Film {
    int w, h, rate;  // 画面大小、声音采样率（0 = 无声）
    double fps, len;
    void *mpg, *pend;  // MPEG-1：pl_mpeg 的状态、已解码但还没到时间的一帧
    const u8 *d;       // AVI：整个文件
    long long n;
    u32 *vi, *ai;        // 画面块、声音块在文件里的位置
    int nv, na, cv, ca;  // 总数与已播放到的位置
    u32 cpos;
    int ch, bits;
    void *dec;
    u8 *line;
    int intro, firehawk, samples;
    float (*bed)[2];          // 同一段影片中无人说话的伴奏
    const u8 *dialogue[2];    // 两位角色的英文录音
    int frames[2];
};
Film *film_open(const char *path);
int film_picture(Film *f, double t, u8 *rgba);      // 解码到时间 t：1 = 新画面，0 = 不变，-1 = 播完
int film_sound(Film *f, float (*out)[2], int max);  // 取下一段声音，返回样本数，0 = 没有了
void film_close(Film *f);
