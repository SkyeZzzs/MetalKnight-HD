// 32 位 x86 指令解释器：直接运行原版 mk.exe 的机器码（规则、数值、AI 全部不变）
#pragma once
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;
extern u8 *M;      // 游戏内存基址
extern u32 R[16];  // eax ecx edx ebx esp ebp esi edi，R[8] 恒为 0
enum { EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI };
#define R8(a) (*(u8 *)(M + (u32)(a)))
#define R16(a) (*(u16 *)(M + (u32)(a)))
#define R32(a) (*(u32 *)(M + (u32)(a)))
#define RS(a) (*(s32 *)(M + (u32)(a)))
#define PTR(a) ((void *)(M + (u32)(a)))
#define ARG(n) R32(R[ESP] + 4 + 4 * (n))  // 被调函数入口处的第 n 个参数
#define STOP 0x00020000u                  // 回到宿主的特殊返回地址
#define THUNK 0x00020010u                 // 系统函数入口区
typedef int (*HostFn)(void);              // 返回要弹出的参数个数；结果放 R[EAX]
typedef int (*HookFn)(void);              // 返回 -1：继续执行原代码；>=0：已处理，弹出这么多个参数
extern u32 cpu_teb;
extern u64 cpu_count;
void cpu_init(u32 text, u32 size);
void cpu_run(u32 pc);
u32 cpu_call(u32 fn, int n, const u32 *a);  // 从宿主调用游戏函数（this 放 R[ECX]）
u32 cpu_thunk(const char *name, HostFn f);  // 登记系统函数，返回其地址
void cpu_hook(u32 addr, HookFn f);
void cpu_backtrace(void);
extern u32 cpu_pc_now;
void die(const char *fmt, ...);
