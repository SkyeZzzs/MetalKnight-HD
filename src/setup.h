// 第一次启动：请玩家指出自己的游戏在哪里，把需要的文件复制到用户数据目录，再在本机制作高清画面
#pragma once
extern int game_english;
int choose_language(const char **from);  // 退出返回 0，保留启动时拖进来的文件
int setup_wanted(void);  // 高清画面还没做完
int setup_run(const char *from);  // from：直接从这里导入（拖到图标上的文件夹），NULL = 先问；返回 0 = 退出程序
