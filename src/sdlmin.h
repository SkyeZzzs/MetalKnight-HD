// SDL2 最小声明（与官方头文件二进制一致）
#pragma once
#include <stdint.h>
typedef struct SDL_Window SDL_Window;
typedef void *SDL_GLContext;
typedef struct {
    uint32_t scancode, sym;
    uint16_t mod;
    uint32_t unused;
} SDL_Keysym;
typedef union {
    uint32_t type;
    struct {
        uint32_t type, ts, win;
        uint8_t event, p1, p2, p3;
        int32_t d1, d2;
    } window;
    struct {
        uint32_t type, ts, win;
        uint8_t state, repeat, p2, p3;
        SDL_Keysym keysym;
    } key;
    struct {
        uint32_t type, ts, win, which, state;
        int32_t x, y, xrel, yrel;
    } motion;
    struct {
        uint32_t type, ts, win, which;
        uint8_t button, state, clicks, p1;
        int32_t x, y;
    } button;
    struct {
        uint32_t type, ts, win, which;
        int32_t x, y;
        uint32_t dir;
        float px, py;
        int32_t mx, my;
    } wheel;
    struct {
        uint32_t type, ts;
        char *file;
        uint32_t win;
    } drop;
    uint8_t pad[64];
} SDL_Event;
enum {
    SDL_QUIT = 0x100,
    SDL_WINDOWEVENT = 0x200,
    SDL_KEYDOWN = 0x300,
    SDL_KEYUP = 0x301,
    SDL_MOUSEMOTION = 0x400,
    SDL_MOUSEBUTTONDOWN = 0x401,
    SDL_MOUSEBUTTONUP = 0x402,
    SDL_MOUSEWHEEL = 0x403,
    KMOD_LCTRL = 0x40,
    KMOD_RCTRL = 0x80,
    KMOD_LALT = 0x100,
    KMOD_RALT = 0x200,
    KMOD_LGUI = 0x400,
    KMOD_RGUI = 0x800
};
int SDL_Init(uint32_t f);
void SDL_Quit(void);
const char *SDL_GetError(void);
SDL_Window *SDL_CreateWindow(const char *t, int x, int y, int w, int h, uint32_t f);
SDL_GLContext SDL_GL_CreateContext(SDL_Window *w);
int SDL_GL_SetAttribute(int a, int v);
int SDL_GL_SetSwapInterval(int i);
void *SDL_GL_GetProcAddress(const char *n);
void SDL_GL_SwapWindow(SDL_Window *w);
void SDL_GL_GetDrawableSize(SDL_Window *w, int *a, int *b);
void SDL_GetWindowSize(SDL_Window *w, int *a, int *b);
SDL_Window *SDL_GetMouseFocus(void);
uint32_t SDL_GetMouseState(int *x, int *y);
int SDL_SetWindowFullscreen(SDL_Window *w, uint32_t f);
int SDL_ShowCursor(int t);
void SDL_StopTextInput(void);
int SDL_PollEvent(SDL_Event *e);
int SDL_PushEvent(SDL_Event *e);
void SDL_Delay(uint32_t ms);
uint64_t SDL_GetPerformanceCounter(void);
uint64_t SDL_GetPerformanceFrequency(void);
int SDL_ShowSimpleMessageBox(uint32_t f, const char *t, const char *m, SDL_Window *w);
void SDL_SetWindowTitle(SDL_Window *w, const char *t);
void SDL_SetWindowGrab(SDL_Window *w, int g);
char *SDL_GetBasePath(void);
char *SDL_GetPrefPath(const char *o, const char *a);
typedef struct {
    int freq;
    uint16_t format;
    uint8_t channels, silence;
    uint16_t samples, padding;
    uint32_t size;
    void (*callback)(void *, uint8_t *, int);
    void *userdata;
} SDL_AudioSpec;
uint32_t SDL_OpenAudioDevice(const char *d, int c, const SDL_AudioSpec *w, SDL_AudioSpec *o, int ch);
void SDL_PauseAudioDevice(uint32_t d, int p);
void SDL_LockAudioDevice(uint32_t d);
void SDL_UnlockAudioDevice(uint32_t d);
void SDL_CloseAudioDevice(uint32_t d);
typedef struct {
    uint32_t format;
    int w, h, refresh_rate;
    void *driverdata;
} SDL_DisplayMode;
int SDL_SetHint(const char *n, const char *v);
int SDL_GetWindowDisplayIndex(SDL_Window *w);
int SDL_GetCurrentDisplayMode(int d, SDL_DisplayMode *m);
void SDL_RaiseWindow(SDL_Window *w);
uint32_t SDL_GetWindowFlags(SDL_Window *w);
typedef struct {
    int x, y, w, h;
} SDL_Rect;
int SDL_GetDisplayUsableBounds(int d, SDL_Rect *r);
int SDL_GetDisplayBounds(int d, SDL_Rect *r);
void SDL_SetWindowSize(SDL_Window *w, int a, int b);
void SDL_SetWindowPosition(SDL_Window *w, int x, int y);
// 线程、拖放
typedef struct SDL_Thread SDL_Thread;
typedef struct SDL_mutex SDL_mutex;
typedef int (*SDL_ThreadFunction)(void *);
#ifdef _WIN32
#include <process.h>
SDL_Thread *SDL_CreateThread(SDL_ThreadFunction f, const char *name, void *d,
                             uintptr_t (*b)(void *, unsigned, unsigned (*)(void *), void *, unsigned, unsigned *),
                             void (*e)(unsigned));
#define SDL_CreateThread(f, n, d)                                                                                                \
    SDL_CreateThread(f, n, d,                                                                                                    \
                     (uintptr_t(*)(void *, unsigned, unsigned (*)(void *), void *, unsigned, unsigned *))_beginthreadex,         \
                     (void (*)(unsigned))_endthreadex)
#else
SDL_Thread *SDL_CreateThread(SDL_ThreadFunction f, const char *name, void *d);
#endif
void SDL_WaitThread(SDL_Thread *t, int *status);
int SDL_SetThreadPriority(int p);  // 0 低 1 普通
SDL_mutex *SDL_CreateMutex(void);
int SDL_LockMutex(SDL_mutex *m);
int SDL_UnlockMutex(SDL_mutex *m);
void SDL_free(void *p);
enum { SDL_DROPFILE = 0x1000 };
void SDL_HideWindow(SDL_Window *w);
int SDL_HasAVX(void);
int SDL_HasAVX2(void);
