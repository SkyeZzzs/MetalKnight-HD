// 高清画面制作：把玩家自己那份游戏里的图片在本机放大 4 倍，存进 pictures.dat（只做一次）
#pragma once
typedef struct {
    volatile int state;           // 0 未开始 1 进行中 2 完成 3 已停止 4 出错
    volatile double done, total;  // 原图像素数
    volatile int pictures, all;
    int threads;
    double t0;
} Make;
extern Make mk;
int make_start(void);          // 开始（或接着上次）在后台线程里做
int make_portraits(void);      // 主线程每帧调用一次：用三维模型画一张面板上的部件图；返回还剩几张
void make_stop(void);          // 停下并保存已做好的部分
int make_over(int portraits);  // 可以收尾了；portraits：部件图还没画完
int make_finish(void);         // 线程都结束后收尾；返回 1 = 全部完成
