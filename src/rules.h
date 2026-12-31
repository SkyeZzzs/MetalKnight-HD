#pragma once
void settings_load(void);  // 读设置文件 settings.txt（没有就建一份）
void rules_init(void);
int mech_go(void);
float mech_frac(float a);
extern int mech_pct;
extern int gfx_opt;  // 设置里的画质：-1 = 自动，0 = 高，1 = 中，2 = 低
