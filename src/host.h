// 各模块之间的公共声明
#pragma once
#include "cpu.h"
extern char game_dir[1024], save_dir[1024];
extern int log_on, scr_w, scr_h, mouse_x, mouse_y, quitting;
extern u8 keys[256];
extern u32 main_wnd, game_entry, lasterr;
char *S(u32 a);
u32 g_static(u32 n);
u32 g_alloc(u32 n);
void g_free(u32 a);
u32 g_size(u32 a);
u32 load_module(const char *n);
u32 find_res(u32 mod, u32 type, u32 name);
u32 res_data(u32 mod, u32 h);
void win_load(const char *exe);
void post_msg(u32 h, u32 m, u32 w, u32 l);
u32 send_msg(u32 h, u32 m, u32 w, u32 l);
// 文件系统
u8 *fs_read(const char *n, long *len);
u8 *fs_read_save(const char *n, long *len);
FILE *fs_open(const char *n, const char *mode);
int fs_delete(const char *n);
char **fs_glob(const char *pat, int *n, char *dir);
void fs_stat(const char *dir, const char *n, long *sz, u32 *lo, u32 *hi);
// 宿主
u32 host_ms(void);
void host_poll(int idle);
void host_quit(int code);
void host_fatal(const char *m);
void host_message(const char *m);
void host_present(void);
int dx_DirectDrawCreate(void);
int dx_DirectSoundCreate(void);
int snd_mciSendString(void);
void snd_mix(s16 *out, int frames);
int host_film(const char *name);          // 该影片是否存在
enum { STORY_FILMS = 4 };                 // 片头和三种结局
int host_films(void);
u8 *host_res(const char *name, long *n);  // 程序自带资源
u8 *res_ptr(int id, u32 *len);
void die(const char *fmt, ...);
void patch_init(void);
struct SDL_Window *host_win(void);
double host_time(void);
