// 对原程序的改动点（只涉及显示；规则改动都在 rules.c）
#include "cpu.h"
#include "sys.h"
#include "host.h"
int view_w = 1120, view_h = 632, in_battle;  // 战场画面的虚拟分辨率（原来 640x480）
void host_view(void);
static int h_mode(void) {
    u32 ra = R32(R[ESP]);
    int m = ARG(0);
    h_log("mode call from %x: %d %d\n", ra, ARG(0), ARG(1));
    in_battle = ra == 0x4826d3 || ra == 0x44b9b2 || ra == 0x42d29c;
    if (in_battle) {
        ARG(0) = 2;
        host_view();
    }  // 战场统一走“1024x768”那条路，实际尺寸由 view_w/h 决定
    return -1;
}
static int h_wait(void) {
    if (ARG(0) >= 3000) {
        R[EAX] = 0;
        return 1;
    }
    return -1;
}  // 原版切换显示模式后要干等 5 秒（等显示器同步），现在不需要
static const u32 LAY[] = { 0x40faf4, 0x4113c2, 0x41f33b, 0x41f543, 0x45776e, 0x4587d7, 0x458857, 0x458c8f, 0x459c3a,
                           0x459cac, 0x45a275, 0x45b577, 0x45b5f7, 0x45b675, 0x45b846, 0x45c287, 0x45c307, 0x45c536 };
int metric_canon(u32 ra) {
    for (unsigned i = 0; i < sizeof LAY / 4; i++)
        if (LAY[i] == ra)
            return 1;
    return 0;
}  // 这些地方按屏宽 640/800/1024 选面板布局：一律按 800x600 的布局
static int h_menubtn(void) {
    u32 t = R[ECX], p = ARG(0);
    (void)p;
    R32(t + 0x1c) = 15;
    R32(t + 0x20) = scr_h - 28;
    R32(t + 0x24) = 44;
    R32(t + 0x28) = 24;
    return 1;
}  // “菜单”按钮贴着底栏
void fast_init(void);
void rules_init(void);
void patch_init(void) {
    fast_init();
    rules_init();
    cpu_hook(0x411380, h_menubtn);
    cpu_hook(0x479a10, h_wait);
    cpu_hook(0x483610, h_mode);
}
// 仅测试用：把某一方以外（或某一方）的单位、建筑生命清零，用来检查任务结束画面
void cheat_kill(int mine) {
    u32 W = R32(0x52cde0), bt = R32(R32(0x52cddc) + 0x2a6c);
    int me = R32(bt + 0x4adf8), n = 0;
    for (int i = 1; i < 6000; i++) {
        u32 o = R32(W + 0x1523b + i * 5);
        if (o < 0x10000 || (o & 3) == 1)
            continue;
        u32 vt = R32(o);
        if (vt < 0x4bc000 || vt > 0x4ce000)
            continue;
        int hp = R32(o + 0x48), own = R32(o + 0x94), ty = R32(o + 0x24);
        if (hp < 1 || hp > 30000 || own < 0 || own > 9)
            continue;
        if (!(ty == 1000 || (ty >= 200 && ty < 320) || (ty >= 1100 && ty < 1106)))
            continue;
        if ((own == me) != (mine != 0) || own == 0)
            continue;
        R32(o + 0x48) = 0;
        n++;
    }
    h_log("killed %d objects (me %d)\n", n, me);
}
