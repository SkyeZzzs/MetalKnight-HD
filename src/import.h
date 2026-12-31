// 从玩家自己的游戏（文件夹、光盘或硬盘映像、压缩包）导入文件
#pragma once
enum { IM_IDLE, IM_LOOK, IM_UNPACK, IM_COPY, IM_DONE, IM_FAIL };
enum { IE_NONE, IE_NOTHING, IE_MISSING, IE_VERSION, IE_WRITE, IE_UNPACK, IE_SPACE, IE_NOGAME, IE_NOFILM };
typedef struct {
    volatile int state, err;
    volatile double done, total;  // 字节
    int game, films, music;       // 找到了什么：游戏本体、影片数、音乐数
    char detail[300];
} Import;
extern Import im;
void import_start(const char *src);  // 在后台线程里进行
void import_abort(void);
