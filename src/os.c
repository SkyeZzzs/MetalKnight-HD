// 操作系统接口的三种实现：macOS / Linux 共用 POSIX 部分，Windows 用宽字符接口（路径里可以有中文）
#include "os.h"
#include "sdlmin.h"
#include <stdlib.h>
#include <string.h>
static void slash_off(char *s) {
    size_t n = strlen(s);
    while (n > 1 && s[n - 1] == '/')
        s[--n] = 0;
}
#ifdef _WIN32
// ---------- Windows ----------
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
static wchar_t *W(const char *s, wchar_t *b, int cap) {  // UTF-8 → UTF-16，并把 / 换成反斜线
    if (!MultiByteToWideChar(CP_UTF8, 0, s, -1, b, cap))
        b[0] = 0;
    for (wchar_t *p = b; *p; p++)
        if (*p == '/')
            *p = '\\';
    return b;
}
static void U(const wchar_t *w, char *o, int cap) {
    if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, o, cap, NULL, NULL))
        o[0] = 0;
    for (char *p = o; *p; p++)
        if (*p == '\\')
            *p = '/';
}
#define WP 1600
FILE *os_fopen(const char *path, const char *mode) {
    wchar_t a[WP], m[8];
    int i = 0;
    for (; mode[i] && i < 7; i++)
        m[i] = mode[i];
    m[i] = 0;
    return _wfopen(W(path, a, WP), m);
}
int os_stat(const char *path, long long *size, uint64_t *mtime, int *isdir) {
    wchar_t a[WP];
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(W(path, a, WP), GetFileExInfoStandard, &d))
        return 0;
    if (size)
        *size = ((long long)d.nFileSizeHigh << 32) | d.nFileSizeLow;
    if (mtime)
        *mtime = ((((uint64_t)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime) / 10000000ull) -
                 11644473600ull;
    if (isdir)
        *isdir = (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    return 1;
}
static int mk1(const char *p) {
    wchar_t a[WP];
    return CreateDirectoryW(W(p, a, WP), NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
}
int os_remove(const char *path) {
    wchar_t a[WP];
    W(path, a, WP);
    return DeleteFileW(a) || RemoveDirectoryW(a);
}
int os_rename(const char *from, const char *to) {
    wchar_t a[WP], b[WP];
    return MoveFileExW(W(from, a, WP), W(to, b, WP), MOVEFILE_REPLACE_EXISTING);
}
int os_list(const char *path, OsEntry **out) {
    char q[WP];
    wchar_t a[WP];
    WIN32_FIND_DATAW d;
    snprintf(q, sizeof q, "%s/*", path);
    HANDLE h = FindFirstFileW(W(q, a, WP), &d);
    if (h == INVALID_HANDLE_VALUE)
        return -1;
    int n = 0, cap = 64;
    OsEntry *e = malloc(cap * sizeof *e);
    do {
        if (!wcscmp(d.cFileName, L".") || !wcscmp(d.cFileName, L".."))
            continue;
        if (n == cap)
            e = realloc(e, (cap *= 2) * sizeof *e);
        U(d.cFileName, e[n].name, sizeof e[n].name);
        e[n].dir = (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        e[n].link = (d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
        n++;
    } while (FindNextFileW(h, &d));
    FindClose(h);
    *out = e;
    return n;
}
uint8_t *os_map(const char *path, long long *len) {
    wchar_t a[WP];
    HANDLE f = CreateFileW(W(path, a, WP), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return NULL;
    LARGE_INTEGER s;
    void *p = NULL;
    if (GetFileSizeEx(f, &s) && s.QuadPart) {
        HANDLE m = CreateFileMappingW(f, NULL, PAGE_READONLY, 0, 0, NULL);
        if (m) {
            p = MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0);
            CloseHandle(m);
        }
        *len = s.QuadPart;
    }
    CloseHandle(f);
    return p;
}
void os_unmap(uint8_t *p, long long len) {
    (void)len;
    if (p)
        UnmapViewOfFile(p);
}
static struct {
    uint8_t *base;
    uint64_t len;
} rs[8];
static int nrs;
static LONG CALLBACK rs_fault(EXCEPTION_POINTERS *x) {  // 第一次碰到某一段内存时才向系统要，免得一次占掉 1 GB
    EXCEPTION_RECORD *r = x->ExceptionRecord;
    if (r->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || r->NumberParameters < 2)
        return EXCEPTION_CONTINUE_SEARCH;
    uint8_t *a = (uint8_t *)r->ExceptionInformation[1];
    for (int i = 0; i < nrs; i++)
        if (a >= rs[i].base && a < rs[i].base + rs[i].len) {
            uint8_t *q = rs[i].base + ((a - rs[i].base) & ~(uint64_t)0xffff), *e = rs[i].base + rs[i].len;
            return VirtualAlloc(q, e - q < 0x20000 ? e - q : 0x20000, MEM_COMMIT, PAGE_READWRITE) ? EXCEPTION_CONTINUE_EXECUTION
                                                                                                  : EXCEPTION_CONTINUE_SEARCH;
        }
    return EXCEPTION_CONTINUE_SEARCH;
}
void *os_reserve(uint64_t n) {
    uint8_t *p = nrs < 8 ? VirtualAlloc(NULL, n, MEM_RESERVE, PAGE_READWRITE) : NULL;
    if (!p)
        return NULL;
    if (!nrs)
        AddVectoredExceptionHandler(1, rs_fault);
    rs[nrs].len = n;
    rs[nrs++].base = p;
    return p;
}
int os_cores(void) {
    SYSTEM_INFO s;
    GetSystemInfo(&s);
    return s.dwNumberOfProcessors;
}
static HANDLE procs[16];
long os_spawn(char *const argv[]) {
    wchar_t cmd[8000], a[WP];
    int n = 0;
    for (int i = 0; argv[i]; i++) {
        W(argv[i], a, WP);
        if (i && argv[i][0] == '-' && !strchr(argv[i], ' '))
            n += swprintf(cmd + n, 8000 - n, L" %ls", a);
        else
            n += swprintf(cmd + n, 8000 - n, i ? L" \"%ls\"" : L"\"%ls\"", a);
    }
    STARTUPINFOW si = { .cb = sizeof si };
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi))
        return 0;
    CloseHandle(pi.hThread);
    for (int i = 0; i < 16; i++)
        if (!procs[i]) {
            procs[i] = pi.hProcess;
            return i + 1;
        }
    return 0;
}
int os_wait(long pid, int *code) {
    HANDLE h = procs[pid - 1];
    if (WaitForSingleObject(h, 0) == WAIT_TIMEOUT)
        return 0;
    DWORD c = 1;
    GetExitCodeProcess(h, &c);
    CloseHandle(h);
    procs[pid - 1] = NULL;
    *code = c;
    return 1;
}
void os_kill(long pid) {
    TerminateProcess(procs[pid - 1], 1);
}
const char *os_tar(void) {  // Windows 10 1803 起自带
    static char p[WP];
    wchar_t b[WP];
    if (!GetSystemDirectoryW(b, WP))
        return NULL;
    U(b, p, WP - 10);
    strcat(p, "/tar.exe");
    return os_stat(p, NULL, NULL, NULL) ? p : NULL;
}
int os_pick(int folder, const char *title, char *out, int cap) {
    IFileOpenDialog *d = NULL;
    int ok = 0;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&d)))
        return 0;
    wchar_t t[300];
    MultiByteToWideChar(CP_UTF8, 0, title, -1, t, 300);
    IFileOpenDialog_SetTitle(d, t);
    DWORD o = 0;
    IFileOpenDialog_GetOptions(d, &o);
    IFileOpenDialog_SetOptions(d, o | FOS_FORCEFILESYSTEM | (folder ? FOS_PICKFOLDERS : 0));
    IShellItem *it = NULL;
    if (SUCCEEDED(IFileOpenDialog_Show(d, GetActiveWindow())) && SUCCEEDED(IFileOpenDialog_GetResult(d, &it))) {
        wchar_t *p = NULL;
        if (SUCCEEDED(IShellItem_GetDisplayName(it, SIGDN_FILESYSPATH, &p))) {
            U(p, out, cap);
            CoTaskMemFree(p);
            ok = out[0] != 0;
        }
        IShellItem_Release(it);
    }
    IFileOpenDialog_Release(d);
    return ok;
}
void os_paths(char *res, char *data, int cap) {
    wchar_t b[WP];
    GetModuleFileNameW(NULL, b, WP);
    wchar_t *q = wcsrchr(b, L'\\');
    if (q)
        *q = 0;
    U(b, res, cap);
    if (SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA | CSIDL_FLAG_CREATE, NULL, 0, b) == S_OK) {
        char a[WP];
        U(b, a, WP);
        snprintf(data, cap, "%s/DarkFront HD", a);
    } else
        snprintf(data, cap, "%s/data", res);
    if (getenv("MKRES"))  // 测试用
        snprintf(res, cap, "%s", getenv("MKRES"));
    if (getenv("MKSAVE"))
        snprintf(data, cap, "%s", getenv("MKSAVE"));
}
double os_free_space(const char *path) {
    wchar_t a[WP];
    ULARGE_INTEGER f;
    return GetDiskFreeSpaceExW(W(path, a, WP), &f, NULL, NULL) ? f.QuadPart / 1048576. : -1;
}
const char *os_name(void) {
    return "Windows";
}
#else
// ---------- macOS / Linux ----------
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
FILE *os_fopen(const char *path, const char *mode) {
    return fopen(path, mode);
}
int os_stat(const char *path, long long *size, uint64_t *mtime, int *isdir) {
    struct stat s;
    if (stat(path, &s))
        return 0;
    if (size)
        *size = s.st_size;
    if (mtime)
        *mtime = s.st_mtime;
    if (isdir)
        *isdir = S_ISDIR(s.st_mode);
    return 1;
}
static int mk1(const char *p) {
    return !mkdir(p, 0755) || errno == EEXIST;
}
int os_remove(const char *path) {
    return remove(path) == 0;
}
int os_rename(const char *from, const char *to) {
    return rename(from, to) == 0;
}
int os_list(const char *path, OsEntry **out) {
    DIR *d = opendir(path);
    if (!d)
        return -1;
    int n = 0, cap = 64;
    OsEntry *e = malloc(cap * sizeof *e);
    struct dirent *q;
    char p[2000];
    while ((q = readdir(d))) {
        if (!strcmp(q->d_name, ".") || !strcmp(q->d_name, ".."))
            continue;
        if (n == cap)
            e = realloc(e, (cap *= 2) * sizeof *e);
        snprintf(e[n].name, sizeof e[n].name, "%s", q->d_name);
        e[n].link = q->d_type == DT_LNK;
        e[n].dir = q->d_type == DT_DIR;
        if (q->d_type != DT_DIR && q->d_type != DT_REG) {
            snprintf(p, sizeof p, "%s/%s", path, q->d_name);
            os_stat(p, NULL, NULL, &e[n].dir);
        }
        n++;
    }
    closedir(d);
    *out = e;
    return n;
}
uint8_t *os_map(const char *path, long long *len) {
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return NULL;
    struct stat s;
    void *m = MAP_FAILED;
    if (!fstat(fd, &s) && s.st_size > 0)
        m = mmap(0, s.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (m == MAP_FAILED)
        return NULL;
    *len = s.st_size;
    return m;
}
void os_unmap(uint8_t *p, long long len) {
    if (p)
        munmap(p, len);
}
void *os_reserve(uint64_t n) {
#ifndef MAP_NORESERVE
#define MAP_NORESERVE 0
#endif
    void *p = mmap(0, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0);
    return p == MAP_FAILED ? NULL : p;
}
int os_cores(void) {
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    return n < 1 ? 1 : (int)n;
}
long os_spawn(char *const argv[]) {
    pid_t p;
    posix_spawn_file_actions_t a;
    posix_spawn_file_actions_init(&a);
    posix_spawn_file_actions_addopen(&a, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&a, 1, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&a, 2, "/dev/null", O_WRONLY, 0);
    setenv("LC_ALL", "en_US.UTF-8", 1);  // 解压时文件名里的中文才不会出错
    int e = posix_spawnp(&p, argv[0], &a, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&a);
    return e ? 0 : p;
}
int os_wait(long pid, int *code) {
    int s;
    pid_t r = waitpid(pid, &s, WNOHANG);
    if (r == 0)
        return 0;
    *code = r > 0 && WIFEXITED(s) ? WEXITSTATUS(s) : 1;
    return 1;
}
void os_kill(long pid) {
    kill(pid, SIGTERM);
}
const char *os_tar(void) {
    static const char *T[] = { "/usr/bin/bsdtar", "/usr/bin/tar" };
#ifdef __APPLE__
    int n = 2;
#else
    int n = 1;  // Linux 的 tar 是另一种，不认得这些格式
#endif
    for (int i = 0; i < n; i++)
        if (os_stat(T[i], NULL, NULL, NULL))
            return T[i];
    return NULL;
}
double os_free_space(const char *path) {
    struct statvfs v;
    return statvfs(path, &v) ? -1 : (double)v.f_bavail * v.f_frsize / 1048576;
}
#ifdef __APPLE__
#include <dlfcn.h>
// 不带苹果的开发包也能编译：直接用 Objective-C 运行库调用系统的“打开”窗口
int os_pick(int folder, const char *title, char *out, int cap) {
    (void)folder;
    void *h = dlopen("/usr/lib/libobjc.A.dylib", RTLD_LAZY);
    if (!h)
        return 0;
    void *(*cls)(const char *) = (void *(*)(const char *))dlsym(h, "objc_getClass");
    void *(*sel)(const char *) = (void *(*)(const char *))dlsym(h, "sel_registerName");
    void *msg = dlsym(h, "objc_msgSend");
    if (!cls || !sel || !msg)
        return 0;
#define GET(o, s) ((void *(*)(void *, void *))msg)((void *)(o), sel(s))
#define SETB(o, s, v) ((void (*)(void *, void *, signed char))msg)((void *)(o), sel(s), v)
#define SETO(o, s, v) ((void (*)(void *, void *, void *))msg)((void *)(o), sel(s), (void *)(v))
#define NSSTR(c) ((void *(*)(void *, void *, const char *))msg)(cls("NSString"), sel("stringWithUTF8String:"), c)
    int ok = 0;
    void *pool = GET(GET(cls("NSAutoreleasePool"), "alloc"), "init"), *p = GET(cls("NSOpenPanel"), "openPanel");
    if (p) {
        SETB(p, "setCanChooseFiles:", 1);
        SETB(p, "setCanChooseDirectories:", 1);
        SETB(p, "setAllowsMultipleSelection:", 0);
        SETO(p, "setMessage:", NSSTR(title));
        if (((long (*)(void *, void *))msg)(p, sel("runModal")) == 1) {
            void *u = GET(p, "URL"), *s = u ? GET(u, "path") : NULL;
            const char *c = s ? (const char *)GET(s, "UTF8String") : NULL;
            if (c) {
                snprintf(out, cap, "%s", c);
                ok = 1;
            }
        }
    }
    GET(pool, "drain");
    return ok;
}
const char *os_name(void) {
    return "macOS";
}
#else
int os_pick(int folder, const char *title, char *out, int cap) {
    (void)folder;
    (void)title;
    const char *p = getenv("PICK");
    if (!p)
        return 0;
    snprintf(out, cap, "%s", p);
    return 1;
}
const char *os_name(void) {
    return "Linux";
}
#endif
void os_paths(char *res, char *data, int cap) {
    char *b = SDL_GetBasePath();
    snprintf(res, cap, "%s", b ? b : ".");
    slash_off(res);
#ifndef __APPLE__
    if (getenv("MKRES"))
        snprintf(res, cap, "%s", getenv("MKRES"));
    else {
        char t[1200];
        snprintf(t, sizeof t, "%s/assets.pak", res);
        if (!os_stat(t, NULL, NULL, NULL))
            snprintf(res + strlen(res), cap - strlen(res), "/../share/darkfront-hd");
    }
#endif
    char *p = getenv("MKSAVE") ? NULL : SDL_GetPrefPath("", "DarkFront HD");
    snprintf(data, cap, "%s", getenv("MKSAVE") ? getenv("MKSAVE") : p ? p : "/tmp");
    slash_off(data);
}
#endif
// ---------- 共用 ----------
int os_mkdirs(const char *path) {
    char q[1600];
    snprintf(q, sizeof q, "%s", path);
    slash_off(q);
    if (os_stat(q, NULL, NULL, NULL))
        return 1;
    for (char *c = q + 1; *c; c++)
        if (*c == '/') {
            *c = 0;
            if (c[-1] != ':')
                mk1(q);
            *c = '/';
        }
    return mk1(q);
}
void os_rmtree(const char *path) {
    int d = 0;
    if (!os_stat(path, NULL, NULL, &d))
        return;
    if (d) {
        OsEntry *e;
        int n = os_list(path, &e);
        for (int i = 0; i < n; i++) {
            char q[1600];
            snprintf(q, sizeof q, "%s/%s", path, e[i].name);
            if (e[i].link)
                os_remove(q);
            else
                os_rmtree(q);
        }
        if (n >= 0)
            free(e);
    }
    os_remove(path);
}
void os_touch(void *p, size_t n) {
    for (size_t i = 0; i < n; i += 4096)
        ((volatile uint8_t *)p)[i] = ((volatile uint8_t *)p)[i];
    if (n)
        ((volatile uint8_t *)p)[n - 1] = ((volatile uint8_t *)p)[n - 1];
}
