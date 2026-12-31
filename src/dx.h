#pragma once
#include "cpu.h"
typedef struct {
    int used, w, h, bpp, pitch;
    u32 mem, caps, back, obj, ck;
} Surf;
extern Surf sf[128];
extern u32 dd_pal[256], prim_obj;
extern int dd_bpp;
Surf *surf_of(u32 o);
void host_mode(int w, int h, int bpp);
typedef struct {
    int used, prim, dup, ch, bits, play, loop;
    u32 mem, n, rate, freq;
    s32 vol, pan;
    double pos;
} SBuf;
extern SBuf sb[2048];
