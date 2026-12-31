// 规则改动（全部只有这一处）：所有机甲（双足、轮式、履带、飞行；敌我一样）的移动速度统一降为原来的 50%。
// 做法：速度公式、寻路、转弯、让路等待仍是原版代码，只是“赶路”的那一步每两步才执行一次。
// 这样无论速度值是多少（1、3、5 这样的单数也一样）、直走斜走还是飞行，同一段路的用时都正好是原来的两倍，不受取整影响。
// 接收命令、选路线、装填、瞄准、开火、炮弹飞行、伤害、维修、生产照旧每步都执行，伤害系统不变。
#include "cpu.h"
#include "sys.h"
#include "host.h"
#include "os.h"
#include "rules.h"
int mech_pct = 50;  // 移动速度占原版的百分比
int gfx_opt = -1;
static int acc, go = 1;  // acc：移动时钟走到两次移动之间的哪里（百分数）；go：这一步机甲走不走
int mech_go(void) {
    return go;
}
float mech_frac(float a) {
    return (acc + mech_pct * a) * .01f;
}  // 画面插值用：a 是这一步已过去的比例
// 443db0：主循环每走一步，在更新全部物体之前调用一次
static int h_tick(void) {
    acc += mech_pct;
    go = acc >= 100;
    if (go)
        acc -= 100;
    return -1;
}
// 446820：地面机甲走一步（含行进中的转弯）。返回 1 = 仍在路上
static int h_walk(void) {
    if (go)
        return -1;
    R[EAX] = 1;
    return 0;
}
// 446f30 / 446fa0：前面的格子被占，等对方让开。等待也按同样的节奏，谁让谁、绕不绕路就和原版一样
static int h_wait(void) {
    if (go)
        return -1;
    R[EAX] = 0;
    return 0;
}
// 46bce0：飞行机甲水平飞行一步（起飞、降落、悬停、瞄准不在这里）。+62c 是“已飞到”标记，上一次飞行留下的 1
// 要清掉，否则会以为新目的地已经到了
static int h_fly(void) {
    if (go)
        return -1;
    R32(R[ECX] + 0x62c) = 0;
    R[EAX] = 1;
    return 0;
}
// 设置文件：用户数据目录里的 settings.txt，每行“名字 = 数值”
void settings_load(void) {
    char p[1200], l[300];
    snprintf(p, sizeof p, "%s/settings.txt", save_dir);
    FILE *f = os_fopen(p, "r");
    char w[20];
    int v;
    while (f && fgets(l, sizeof l, f))
        if (sscanf(l, " mech-speed = %d", &v) == 1)
            mech_pct = v < 1 ? 1 : v > 100 ? 100 : v;
        else if (sscanf(l, " graphics = %19s", w) == 1)
            gfx_opt = !strcmp(w, "high") ? 0 : !strcmp(w, "medium") ? 1 : !strcmp(w, "low") ? 2 : -1;
    if (f)
        fclose(f);
    else if ((f = os_fopen(p, "w"))) {
        fprintf(f,
                "# DarkFront HD settings (read when the program starts)\n\n"
                "# Walking, driving and flying speed of all machines in percent of the original game, 1 to 100.\n"
                "# 50 = half speed (standard of this version), 100 = the original game.\n"
                "mech-speed = %d\n\n"
                "# Quality of the battlefield: auto, high, medium or low.\n"
                "# auto = high; lower only while the graphics card is too slow for the screen.\n"
                "graphics = auto\n",
                mech_pct);
        fclose(f);
    }
    char *e = getenv("MECH_SPEED");
    if (e)
        mech_pct = atoi(e) < 1 ? 1 : atoi(e) > 100 ? 100 : atoi(e);
    h_log("machine speed %d %%\n", mech_pct);
}
void rules_init(void) {
    if (mech_pct >= 100)
        return;
    cpu_hook(0x443db0, h_tick);
    cpu_hook(0x446820, h_walk);
    cpu_hook(0x446f30, h_wait);
    cpu_hook(0x446fa0, h_wait);
    cpu_hook(0x46bce0, h_fly);
}
