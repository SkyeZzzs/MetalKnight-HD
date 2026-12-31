#include "cpu.h"
#include "sys.h"
u8 *M;
u32 R[16];
u32 cpu_teb;
u64 cpu_count;
u32 cpu_pc_now;
typedef struct Op {
    void *h;
    void *rh;
    u32 imm, d;
    u8 a, b, x, s, len, sz, sub, k;
} Op;  // k: 0 = 内存操作数, 1 = 寄存器
static Op *ops;
static u32 TB, TS;
#define MAXT 1024
static HostFn thunks[MAXT];
static const char *tname[MAXT];
static int nthunk;
static HookFn hooks[512];
static int nhook;
static double F[8];
static s64 FI[8];
static u8 FX[8];
static int ft;
static u16 fcw = 0x27f, fsw;
static int df = 1, pfs = -1;
#define H_LIST(X)                                                                                                                \
    X(DEC)                                                                                                                       \
    X(HOOK)                                                                                                                      \
    X(BAD)                                                                                                                       \
    X(ADDrr) X(ADDrm) X(ADDmr) X(ADDri) X(ADDmi) X(ORrr) X(ORrm) X(ORmr) X(ORri) X(ORmi) X(ANDrr) X(ANDrm) X(ANDmr) X(ANDri)     \
        X(ANDmi) X(SUBrr) X(SUBrm) X(SUBmr) X(SUBri) X(SUBmi) X(XORrr) X(XORrm) X(XORmr) X(XORri) X(XORmi) X(CMPrr) X(CMPrm)     \
            X(CMPmr) X(CMPri) X(CMPmi) X(ZERO) X(MOVrr) X(MOVrm) X(MOVmr) X(MOVri) X(MOVmi) X(MOV8rr) X(MOV8rm) X(MOV8mr)        \
                X(MOV8ri) X(MOV8mi) X(MOV16rr) X(MOV16rm) X(MOV16mr) X(MOV16mi) X(LEA) X(PUSHr) X(PUSHi) X(PUSHm) X(POPr)        \
                    X(POPm) X(CALL) X(CALLr) X(CALLm) X(JMP) X(JMPr) X(JMPm) X(RET) X(RETn) X(JO) X(JNO) X(JB) X(JAE) X(JE)      \
                        X(JNE) X(JBE) X(JA) X(JS) X(JNS) X(JP) X(JNP) X(JL) X(JGE) X(JLE) X(JG) X(TESTrr) X(TESTmr) X(TESTri)    \
                            X(TESTmi) X(INCr) X(DECr) X(ALU8) X(ALU16) X(ALU32) X(TEST8) X(TEST16) X(INC8) X(INC16) X(INCm)      \
                                X(NOT) X(NEG) X(MUL) X(IMUL1) X(DIV) X(IDIV) X(IMULr) X(IMULm) X(SHIFT) X(SHLr) X(SHRr) X(SARr)  \
                                    X(SHXD) X(BT) X(BSF) X(BSWAP) X(MOVZX8) X(MOVZX16) X(MOVSX8) X(MOVSX16) X(CDQ) X(CWDE)       \
                                        X(CBW) X(CWD) X(XCHG) X(XCHG8) X(XLAT) X(LEAVE) X(NOP) X(MOVS) X(STOS) X(LODS) X(SCAS)   \
                                            X(CMPS) X(CLD) X(STD) X(CLC) X(STC) X(CMC) X(LAHF) X(SAHF) X(PUSHF) X(POPF) X(PUSHA) \
                                                X(POPA) X(SETCC) X(JECXZ) X(LOOP) X(FPU) X(INT3) X(FWAIT) X(PUSH16) X(POP16)     \
                                                    X(ENTER)
enum {
#define X(n) H_##n,
    H_LIST(X)
#undef X
        H_COUNT
};
static void **LT;
static int parity(u32 v) {
    v ^= v >> 4;
    return (0x9669 >> (v & 15)) & 1;
}  // 1 = 偶数个 1

static Op *decode(u32 pc) {
    Op *o = &ops[pc - TB];
    u32 p = pc;
    int osz = 4, rep = 0, h = H_BAD;
    u32 fs = 0;
    Op n = { 0 };
    n.b = n.x = 8;
    for (;; p++) {
        u8 c = R8(p);
        if (c == 0x66)
            osz = 2;
        else if (c == 0xf2 || c == 0xf3)
            rep = c;
        else if (c == 0x64)
            fs = cpu_teb;
        else if (c == 0x2e || c == 0x36 || c == 0x3e || c == 0x26 || c == 0xf0)
            ;
        else
            break;
    }
    u8 c = R8(p++);
    int reg = 0, mod = 0, rm = 0;
#define MODRM                                                                                                                    \
    do {                                                                                                                         \
        u8 m = R8(p++);                                                                                                          \
        mod = m >> 6;                                                                                                            \
        reg = (m >> 3) & 7;                                                                                                      \
        rm = m & 7;                                                                                                              \
        n.a = reg;                                                                                                               \
        if (mod == 3) {                                                                                                          \
            n.k = 1;                                                                                                             \
            n.b = rm;                                                                                                            \
        } else {                                                                                                                 \
            n.k = 0;                                                                                                             \
            n.d = fs;                                                                                                            \
            int bs = rm;                                                                                                         \
            if (rm == 4) {                                                                                                       \
                u8 s = R8(p++);                                                                                                  \
                n.s = s >> 6;                                                                                                    \
                int ix = (s >> 3) & 7;                                                                                           \
                n.x = ix == 4 ? 8 : ix;                                                                                          \
                bs = s & 7;                                                                                                      \
            }                                                                                                                    \
            if (bs == 5 && mod == 0) {                                                                                           \
                n.b = 8;                                                                                                         \
                n.d += R32(p);                                                                                                   \
                p += 4;                                                                                                          \
            } else {                                                                                                             \
                n.b = bs;                                                                                                        \
            }                                                                                                                    \
            if (mod == 1) {                                                                                                      \
                n.d += (s32)(s8)R8(p);                                                                                           \
                p++;                                                                                                             \
            } else if (mod == 2) {                                                                                               \
                n.d += R32(p);                                                                                                   \
                p += 4;                                                                                                          \
            }                                                                                                                    \
        }                                                                                                                        \
    } while (0)
#define IMMZ                                                                                                                     \
    do {                                                                                                                         \
        if (osz == 2) {                                                                                                          \
            n.imm = R16(p);                                                                                                      \
            p += 2;                                                                                                              \
        } else {                                                                                                                 \
            n.imm = R32(p);                                                                                                      \
            p += 4;                                                                                                              \
        }                                                                                                                        \
    } while (0)
#define B8(r) ((r) < 4 ? (r) * 4 : ((r) - 4) * 4 + 1)
#define SEL(rr, m) (n.k ? (rr) : (m))
    static const u8 ALUB[8] = { H_ADDrr, H_ORrr, 0, 0, H_ANDrr, H_SUBrr, H_XORrr, H_CMPrr };
    if (c < 0x40 && (c & 7) < 6) {  // add or adc sbb and sub xor cmp
        int op = c >> 3, f = c & 7;
        n.sub = op;
        n.sz = (f & 1) ? osz : 1;
        if (f < 4) {
            MODRM;
            if (n.sz == 1) {
                h = H_ALU8;
                n.a = B8(reg);
                if (n.k)
                    n.b = B8(rm);
                n.sub |= (f & 2) ? 16 : 0;
            } else if (n.sz == 2) {
                h = H_ALU16;
                n.sub |= (f & 2) ? 16 : 0;
            } else if (ALUB[op]) {
                if (n.k) {
                    if (f == 1) {
                        n.a = rm;
                        n.b = reg;
                    }
                    h = ALUB[op];
                    if ((op == 6 || op == 5) && n.a == n.b)
                        h = H_ZERO;
                } else
                    h = ALUB[op] + (f == 1 ? 2 : 1);
            } else {
                h = H_ALU32;
                n.sub |= (f & 2) ? 16 : 0;
            }
        } else {
            n.k = 1;
            n.a = 0;
            if (f == 4) {
                n.imm = R8(p++);
                h = H_ALU8;
                n.b = 0;
                n.sub |= 32;
            } else {
                IMMZ;
                if (osz == 2) {
                    h = H_ALU16;
                    n.b = 0;
                    n.sub |= 32;
                } else if (ALUB[op])
                    h = ALUB[op] + 3;
                else {
                    h = H_ALU32;
                    n.b = 0;
                    n.sub |= 32;
                }
            }
        }
    } else
        switch (c) {
        case 0x40 ... 0x47:
            n.a = c & 7;
            if (osz == 2) {
                h = H_INC16;
                n.k = 1;
                n.b = n.a;
                n.sub = 0;
            } else
                h = H_INCr;
            break;
        case 0x48 ... 0x4f:
            n.a = c & 7;
            if (osz == 2) {
                h = H_INC16;
                n.k = 1;
                n.b = n.a;
                n.sub = 1;
            } else
                h = H_DECr;
            break;
        case 0x50 ... 0x57:
            n.a = c & 7;
            h = osz == 2 ? H_PUSH16 : H_PUSHr;
            break;
        case 0x58 ... 0x5f:
            n.a = c & 7;
            h = osz == 2 ? H_POP16 : H_POPr;
            break;
        case 0x60:
            h = H_PUSHA;
            break;
        case 0x61:
            h = H_POPA;
            break;
        case 0x68:
            n.imm = R32(p);
            p += 4;
            h = osz == 4 ? H_PUSHi : H_BAD;
            break;
        case 0x6a:
            n.imm = (s32)(s8)R8(p++);
            h = H_PUSHi;
            break;
        case 0x69:
        case 0x6b:
            MODRM;
            if (c == 0x69)
                IMMZ;
            else
                n.imm = (s32)(s8)R8(p++);
            n.sub = 1;
            n.sz = osz;
            h = SEL(H_IMULr, H_IMULm);
            break;
        case 0x70 ... 0x7f: {
            s32 r = (s8)R8(p++);
            n.imm = p + r - TB;
            h = H_JO + (c & 15);
            break;
        }
        case 0x80:
            MODRM;
            n.sub = reg | 32;
            n.sz = 1;
            if (n.k)
                n.b = B8(rm);
            n.imm = R8(p++);
            h = H_ALU8;
            break;
        case 0x81:
        case 0x83:
            MODRM;
            if (c == 0x81)
                IMMZ;
            else
                n.imm = (s32)(s8)R8(p++);
            if (osz == 2) {
                h = H_ALU16;
                n.sub = reg | 32;
            } else if (ALUB[reg]) {
                h = ALUB[reg] + (n.k ? 3 : 4);
                if (n.k)
                    n.a = rm;
            } else {
                h = H_ALU32;
                n.sub = reg | 32;
            }
            break;
        case 0x84:
            MODRM;
            n.a = B8(reg);
            if (n.k)
                n.b = B8(rm);
            h = H_TEST8;
            break;
        case 0x85:
            MODRM;
            if (osz == 2)
                h = H_TEST16;
            else
                h = SEL(H_TESTrr, H_TESTmr);
            break;
        case 0x86:
            MODRM;
            n.a = B8(reg);
            if (n.k)
                n.b = B8(rm);
            h = H_XCHG8;
            break;
        case 0x87:
            MODRM;
            n.sz = osz;
            h = H_XCHG;
            break;
        case 0x88:
            MODRM;
            if (n.k) {
                n.a = B8(rm);
                n.b = B8(reg);
                h = H_MOV8rr;
            } else {
                n.a = B8(reg);
                h = H_MOV8mr;
            }
            break;
        case 0x8a:
            MODRM;
            n.a = B8(reg);
            if (n.k) {
                n.b = B8(rm);
                h = H_MOV8rr;
            } else
                h = H_MOV8rm;
            break;
        case 0x89:
            MODRM;
            if (n.k) {
                n.a = rm;
                n.b = reg;
                h = osz == 2 ? H_MOV16rr : H_MOVrr;
            } else
                h = osz == 2 ? H_MOV16mr : H_MOVmr;
            break;
        case 0x8b:
            MODRM;
            if (n.k)
                h = osz == 2 ? H_MOV16rr : H_MOVrr;
            else
                h = osz == 2 ? H_MOV16rm : H_MOVrm;
            break;
        case 0x8d:
            MODRM;
            h = n.k ? H_BAD : H_LEA;
            n.d -= fs;
            break;
        case 0x8f:
            MODRM;
            if (n.k) {
                n.a = rm;
                h = H_POPr;
            } else
                h = H_POPm;
            break;
        case 0x90:
            h = H_NOP;
            break;
        case 0x91 ... 0x97:
            n.a = c & 7;
            n.b = 0;
            n.k = 1;
            n.sz = osz;
            h = H_XCHG;
            break;
        case 0x98:
            h = osz == 2 ? H_CBW : H_CWDE;
            break;
        case 0x99:
            h = osz == 2 ? H_CWD : H_CDQ;
            break;
        case 0x9b:
            h = H_FWAIT;
            break;
        case 0x9c:
            h = H_PUSHF;
            break;
        case 0x9d:
            h = H_POPF;
            break;
        case 0x9e:
            h = H_SAHF;
            break;
        case 0x9f:
            h = H_LAHF;
            break;
        case 0xa0:
            n.d = fs + R32(p);
            p += 4;
            n.a = 0;
            h = H_MOV8rm;
            break;
        case 0xa1:
            n.d = fs + R32(p);
            p += 4;
            n.a = 0;
            h = osz == 2 ? H_MOV16rm : H_MOVrm;
            break;
        case 0xa2:
            n.d = fs + R32(p);
            p += 4;
            n.a = 0;
            h = H_MOV8mr;
            break;
        case 0xa3:
            n.d = fs + R32(p);
            p += 4;
            n.a = 0;
            h = osz == 2 ? H_MOV16mr : H_MOVmr;
            break;
        case 0xa4:
        case 0xa5:
            n.sz = c & 1 ? osz : 1;
            n.sub = rep;
            h = H_MOVS;
            break;
        case 0xa6:
        case 0xa7:
            n.sz = c & 1 ? osz : 1;
            n.sub = rep;
            h = H_CMPS;
            break;
        case 0xaa:
        case 0xab:
            n.sz = c & 1 ? osz : 1;
            n.sub = rep;
            h = H_STOS;
            break;
        case 0xac:
        case 0xad:
            n.sz = c & 1 ? osz : 1;
            n.sub = rep;
            h = H_LODS;
            break;
        case 0xae:
        case 0xaf:
            n.sz = c & 1 ? osz : 1;
            n.sub = rep;
            h = H_SCAS;
            break;
        case 0xa8:
            n.imm = R8(p++);
            n.k = 1;
            n.b = 0;
            n.sub = 1;
            h = H_TEST8;
            break;
        case 0xa9:
            IMMZ;
            n.k = 1;
            n.b = 0;
            n.a = 0;
            if (osz == 2) {
                n.sub = 1;
                h = H_TEST16;
            } else
                h = H_TESTri;
            break;
        case 0xb0 ... 0xb7:
            n.a = B8(c & 7);
            n.imm = R8(p++);
            h = H_MOV8ri;
            break;
        case 0xb8 ... 0xbf:
            n.a = c & 7;
            if (osz == 2) {
                n.imm = R16(p);
                p += 2;
                n.k = 1;
                n.b = n.a;
                h = H_MOV16mi;
            } else {
                n.imm = R32(p);
                p += 4;
                h = H_MOVri;
            }
            break;
        case 0xc0:
        case 0xc1:
        case 0xd0:
        case 0xd1:
        case 0xd2:
        case 0xd3:
            MODRM;
            n.sub = reg;
            n.sz = c & 1 ? osz : 1;
            if (n.k && n.sz == 1)
                n.b = B8(rm);
            if (c < 0xc2)
                n.imm = R8(p++) & 31;
            else if (c < 0xd2)
                n.imm = 1;
            else
                n.imm = 0xff;
            h = H_SHIFT;
            if (n.k && n.sz == 4 && n.imm && n.imm < 32) {
                if (reg == 4)
                    h = H_SHLr;
                else if (reg == 5)
                    h = H_SHRr;
                else if (reg == 7)
                    h = H_SARr;
            }
            break;
        case 0xc2:
            n.imm = R16(p);
            p += 2;
            h = H_RETn;
            break;
        case 0xc3:
            h = H_RET;
            break;
        case 0xc6:
            MODRM;
            n.imm = R8(p++);
            if (n.k) {
                n.a = B8(rm);
                h = H_MOV8ri;
            } else
                h = H_MOV8mi;
            break;
        case 0xc7:
            MODRM;
            IMMZ;
            if (osz == 2)
                h = H_MOV16mi;
            else if (n.k) {
                n.a = rm;
                h = H_MOVri;
            } else
                h = H_MOVmi;
            break;
        case 0xc9:
            h = H_LEAVE;
            break;
        case 0xc8:
            n.imm = R16(p);
            p += 2;
            if (!R8(p))
                h = H_ENTER;
            p++;
            break;
        case 0xcc:
            h = H_INT3;
            break;
        case 0xd7:
            h = H_XLAT;
            break;
        case 0xd8 ... 0xdf:
            MODRM;
            n.sub = c & 7;
            h = H_FPU;
            break;
        case 0xe0 ... 0xe2: {
            s32 r = (s8)R8(p++);
            n.imm = p + r - TB;
            n.sub = c & 3;
            h = H_LOOP;
            break;
        }
        case 0xe3: {
            s32 r = (s8)R8(p++);
            n.imm = p + r - TB;
            h = H_JECXZ;
            break;
        }
        case 0xe8: {
            s32 r = RS(p);
            p += 4;
            n.imm = p + r - TB;
            h = H_CALL;
            break;
        }
        case 0xe9: {
            s32 r = RS(p);
            p += 4;
            n.imm = p + r - TB;
            h = H_JMP;
            break;
        }
        case 0xeb: {
            s32 r = (s8)R8(p++);
            n.imm = p + r - TB;
            h = H_JMP;
            break;
        }
        case 0xf5:
            h = H_CMC;
            break;
        case 0xf8:
            h = H_CLC;
            break;
        case 0xf9:
            h = H_STC;
            break;
        case 0xfc:
            h = H_CLD;
            break;
        case 0xfd:
            h = H_STD;
            break;
        case 0xf6:
            MODRM;
            n.sz = 1;
            if (n.k)
                n.b = B8(rm);
            if (reg < 2) {
                n.imm = R8(p++);
                n.sub = 1;
                h = H_TEST8;
            } else {
                static const u8 t[8] = { 0, 0, H_NOT, H_NEG, H_MUL, H_IMUL1, H_DIV, H_IDIV };
                h = t[reg];
            }
            break;
        case 0xf7:
            MODRM;
            n.sz = osz;
            if (reg < 2) {
                IMMZ;
                if (osz == 2) {
                    n.sub = 1;
                    h = H_TEST16;
                } else if (n.k)
                    h = H_TESTri;
                else
                    h = H_TESTmi;
            } else {
                static const u8 t[8] = { 0, 0, H_NOT, H_NEG, H_MUL, H_IMUL1, H_DIV, H_IDIV };
                h = t[reg];
            }
            break;
        case 0xfe:
            MODRM;
            if (n.k)
                n.b = B8(rm);
            n.sub = reg;
            if (reg < 2)
                h = H_INC8;
            break;
        case 0xff:
            MODRM;
            if (reg < 2) {
                n.sub = reg;
                if (osz == 2)
                    h = H_INC16;
                else if (n.k) {
                    n.a = rm;
                    h = reg ? H_DECr : H_INCr;
                } else
                    h = H_INCm;
            } else if (reg == 2) {
                n.a = rm;
                h = SEL(H_CALLr, H_CALLm);
            } else if (reg == 4) {
                n.a = rm;
                h = SEL(H_JMPr, H_JMPm);
            } else if (reg == 6) {
                n.a = rm;
                h = SEL(H_PUSHr, H_PUSHm);
            }
            break;
        case 0x0f: {
            u8 e = R8(p++);
            switch (e) {
            case 0x80 ... 0x8f: {
                s32 r = RS(p);
                p += 4;
                n.imm = p + r - TB;
                h = H_JO + (e & 15);
                break;
            }
            case 0x90 ... 0x9f:
                MODRM;
                if (n.k)
                    n.b = B8(rm);
                n.sub = e & 15;
                h = H_SETCC;
                break;
            case 0xa3:
            case 0xab:
            case 0xb3:
            case 0xbb:
                MODRM;
                n.sub = (e >> 3) & 3;
                n.sz = osz;
                h = H_BT;
                break;
            case 0xba:
                MODRM;
                n.sub = (reg & 3) | 16;
                n.sz = osz;
                n.imm = R8(p++);
                h = reg >= 4 ? H_BT : H_BAD;
                break;
            case 0xa4:
            case 0xac:
                MODRM;
                n.imm = R8(p++) & 31;
                n.sub = e == 0xac;
                n.sz = osz;
                h = H_SHXD;
                break;
            case 0xa5:
            case 0xad:
                MODRM;
                n.imm = 0xff;
                n.sub = e == 0xad;
                n.sz = osz;
                h = H_SHXD;
                break;
            case 0xaf:
                MODRM;
                n.sub = 0;
                n.sz = osz;
                h = SEL(H_IMULr, H_IMULm);
                break;
            case 0xb6:
                MODRM;
                if (n.k)
                    n.b = B8(rm);
                n.sz = osz;
                h = H_MOVZX8;
                break;
            case 0xb7:
                MODRM;
                n.sz = osz;
                h = H_MOVZX16;
                break;
            case 0xbe:
                MODRM;
                if (n.k)
                    n.b = B8(rm);
                n.sz = osz;
                h = H_MOVSX8;
                break;
            case 0xbf:
                MODRM;
                n.sz = osz;
                h = H_MOVSX16;
                break;
            case 0xbc:
            case 0xbd:
                MODRM;
                n.sub = e & 1;
                h = H_BSF;
                break;
            case 0xc8 ... 0xcf:
                n.a = e & 7;
                h = H_BSWAP;
                break;
            }
            break;
        }
        }
    n.len = p - pc;
    n.rh = LT[h];
    n.h = o->h == LT[H_HOOK] ? LT[H_HOOK] : LT[h];
    if (n.h == LT[H_HOOK])
        n.k |= 0;
    if (o->h == LT[H_HOOK]) {
        n.h = o->h;
    }
    *o = n;
    return o;
}
static int hookid(u32 pc);
static u32 hookmap_pc[512];
static uint16_t hookat[0xc0000];
static int hookid(u32 pc) {
    return (int)hookat[pc - TB] - 1;
}  // 按地址直接查，不用逐个比

static double rnd(double v) {
    switch ((fcw >> 10) & 3) {
    case 0:
        return rint(v);
    case 1:
        return floor(v);
    case 2:
        return ceil(v);
    default:
        return trunc(v);
    }
}
#define STi(i) ((ft + (i)) & 7)
static void fpush(double v) {
    ft = (ft - 1) & 7;
    F[ft] = v;
    FX[ft] = 0;
}
static void fcmp(double a, double b) {
    fsw &= ~0x4500;
    if (a != a || b != b)
        fsw |= 0x4500;
    else if (a < b)
        fsw |= 0x100;
    else if (a == b)
        fsw |= 0x4000;
}
static double farith(int op, double a, double b) {
    switch (op) {
    case 0:
        return a + b;
    case 1:
        return a * b;
    case 4:
        return a - b;
    case 5:
        return b - a;
    case 6:
        return a / b;
    default:
        return b / a;
    }
}
static void fpu(Op *o) {
    int d = o->sub, reg = o->a, rm = o->b;
    u32 ea = R[o->b] + (R[o->x] << o->s) + o->d;
    if (!o->k) {
        double v;
        if (d == 0 || d == 4 || d == 2 || d == 6) {
            v = d == 0 ? *(float *)PTR(ea) : d == 4 ? *(double *)PTR(ea) : d == 2 ? (double)RS(ea) : (double)*(s16 *)PTR(ea);
            if (reg == 2 || reg == 3) {
                fcmp(F[ft], v);
                if (reg == 3)
                    ft = (ft + 1) & 7;
            } else {
                F[ft] = farith(reg, F[ft], v);
                FX[ft] = 0;
            }
            return;
        }
        switch (d * 8 + reg) {
        case 8:
            fpush(*(float *)PTR(ea));
            return;
        case 10:
            *(float *)PTR(ea) = (float)F[ft];
            return;
        case 11:
            *(float *)PTR(ea) = (float)F[ft];
            ft = (ft + 1) & 7;
            return;
        case 13:
            fcw = R16(ea);
            return;
        case 15:
            R16(ea) = fcw;
            return;
        case 24:
            fpush(RS(ea));
            return;
        case 26:
        case 27: {
            double q = rnd(F[ft]);
            RS(ea) = (q >= 2147483648.0 || q < -2147483648.0 || q != q) ? (s32)0x80000000 : (s32)q;
            if (reg == 3)
                ft = (ft + 1) & 7;
            return;
        }
        case 29:
        case 31: {
            u8 *q = PTR(ea);
            double v;
            if (reg == 5) {
                u64 m = *(u64 *)q;
                u16 se = *(u16 *)(q + 8);
                int e = se & 0x7fff;
                v = m ? ldexp((double)m, e - 16383 - 63) : 0;
                if (se & 0x8000)
                    v = -v;
                fpush(v);
            } else {
                v = F[ft];
                int e = 0;
                double a = v < 0 ? -v : v;
                u64 m = 0;
                u16 se = (v < 0) ? 0x8000 : 0;
                if (a > 0) {
                    double f = frexp(a, &e);
                    m = (u64)ldexp(f, 64 - 11) << 11;
                    se |= (u16)(e + 16382);
                }
                *(u64 *)q = m;
                *(u16 *)(q + 8) = se;
                ft = (ft + 1) & 7;
            }
            return;
        }
        case 40:
            fpush(*(double *)PTR(ea));
            return;
        case 42:
            *(double *)PTR(ea) = F[ft];
            return;
        case 43:
            *(double *)PTR(ea) = F[ft];
            ft = (ft + 1) & 7;
            return;
        case 47:
            fsw = (fsw & ~0x3800) | (ft << 11);
            R16(ea) = fsw;
            return;
        case 56:
            fpush(*(s16 *)PTR(ea));
            return;
        case 58:
        case 59:
            *(s16 *)PTR(ea) = (s16)rnd(F[ft]);
            if (reg == 3)
                ft = (ft + 1) & 7;
            return;
        case 61: {
            s64 q = *(s64 *)PTR(ea);
            fpush((double)q);
            FI[ft] = q;
            FX[ft] = 1;
            return;
        }
        case 63: {
            s64 q;
            if (FX[ft])
                q = FI[ft];
            else {
                double r = rnd(F[ft]);
                q = (r >= 9.2233720368547758e18 || r < -9.2233720368547758e18 || r != r) ? (s64)0x8000000000000000ull : (s64)r;
            }
            *(s64 *)PTR(ea) = q;
            ft = (ft + 1) & 7;
            return;
        }
        }
        die("fpu mem %d/%d at %x", d, reg, TB + (u32)(o - ops));
    }
    int i = STi(rm);
    switch (d) {
    case 0:
        if (reg == 2 || reg == 3) {
            fcmp(F[ft], F[i]);
            if (reg == 3)
                ft = (ft + 1) & 7;
        } else {
            F[ft] = farith(reg, F[ft], F[i]);
            FX[ft] = 0;
        }
        return;
    case 4:
    case 6:
        if (d == 6 && reg == 3 && rm == 1) {
            fcmp(F[ft], F[STi(1)]);
            ft = (ft + 2) & 7;
            return;
        }
        if (reg == 2 || reg == 3) {
            fcmp(F[ft], F[i]);
            if (reg == 3 || d == 6)
                ft = (ft + 1) & 7;
            return;
        }
        {
            static const u8 rv[8] = { 0, 1, 2, 3, 5, 4, 7, 6 };
            F[i] = farith(rv[reg], F[i], F[ft]);
            FX[i] = 0;
            if (d == 6)
                ft = (ft + 1) & 7;
        }
        return;
    case 1:
        switch (reg * 8 + rm) {
        case 0 ... 7: {
            double v = F[i];
            s64 q = FI[i];
            u8 x = FX[i];
            fpush(v);
            FI[ft] = q;
            FX[ft] = x;
            return;
        }
        case 8 ... 15: {
            double t = F[ft];
            F[ft] = F[i];
            F[i] = t;
            s64 q = FI[ft];
            FI[ft] = FI[i];
            FI[i] = q;
            u8 x = FX[ft];
            FX[ft] = FX[i];
            FX[i] = x;
            return;
        }
        case 16:
            return;
        case 32:
            F[ft] = -F[ft];
            FX[ft] = 0;
            return;
        case 33:
            F[ft] = F[ft] < 0 ? -F[ft] : F[ft];
            FX[ft] = 0;
            return;
        case 36:
            fcmp(F[ft], 0);
            return;
        case 37: {
            double v = F[ft];
            fsw &= ~0x4700;
            u64 b;
            memcpy(&b, &v, 8);
            if (b >> 63)
                fsw |= 0x200;
            if (v != v)
                fsw |= 0x100;
            else if (v - v != 0)
                fsw |= 0x500;
            else if (v == 0)
                fsw |= 0x4000;
            else
                fsw |= 0x400;
            return;
        }
        case 40:
            fpush(1);
            return;
        case 41:
            fpush(3.321928094887362347870);
            return;
        case 42:
            fpush(1.4426950408889634074);
            return;
        case 43:
            fpush(3.14159265358979323846);
            return;
        case 44:
            fpush(0.30102999566398119521);
            return;
        case 45:
            fpush(0.69314718055994530942);
            return;
        case 46:
            fpush(0);
            return;
        case 48:
            F[ft] = exp2(F[ft]) - 1;
            FX[ft] = 0;
            return;
        case 49: {
            double y = F[STi(1)], x = F[ft];
            ft = (ft + 1) & 7;
            F[ft] = y * log2(x);
            FX[ft] = 0;
            return;
        }
        case 50:
            F[ft] = tan(F[ft]);
            FX[ft] = 0;
            fpush(1);
            fsw &= ~0x400;
            return;
        case 51: {
            double y = F[STi(1)], x = F[ft];
            ft = (ft + 1) & 7;
            F[ft] = atan2(y, x);
            FX[ft] = 0;
            return;
        }
        case 56: {
            double a = F[ft], b = F[STi(1)];
            double q = trunc(a / b);
            F[ft] = fmod(a, b);
            FX[ft] = 0;
            s64 iq = (s64)q;
            fsw &= ~0x4700;
            if (iq & 1)
                fsw |= 0x200;
            if (iq & 2)
                fsw |= 0x4000;
            if (iq & 4)
                fsw |= 0x100;
            return;
        }
        case 58:
            F[ft] = sqrt(F[ft]);
            FX[ft] = 0;
            return;
        case 60:
            F[ft] = rnd(F[ft]);
            FX[ft] = 0;
            return;
        case 61: {
            int e = (int)trunc(F[STi(1)]);
            F[ft] = ldexp(F[ft], e);
            FX[ft] = 0;
            return;
        }
        case 62:
            F[ft] = sin(F[ft]);
            FX[ft] = 0;
            fsw &= ~0x400;
            return;
        case 63:
            F[ft] = cos(F[ft]);
            FX[ft] = 0;
            fsw &= ~0x400;
            return;
        }
        break;
    case 2:
        if (reg == 5 && rm == 1) {
            fcmp(F[ft], F[STi(1)]);
            ft = (ft + 2) & 7;
            return;
        }
        break;
    case 3:
        if (reg == 4 && rm == 2) {
            fsw &= 0x7f00;
            return;
        }
        if (reg == 4 && rm == 3) {
            fcw = 0x37f;
            fsw = 0;
            ft = 0;
            return;
        }
        break;
    case 5:
        if (reg == 0)
            return;
        if (reg == 2 || reg == 3) {
            F[i] = F[ft];
            FI[i] = FI[ft];
            FX[i] = FX[ft];
            if (reg == 3)
                ft = (ft + 1) & 7;
            return;
        }
        if (reg == 4 || reg == 5) {
            fcmp(F[ft], F[i]);
            if (reg == 5)
                ft = (ft + 1) & 7;
            return;
        }
        break;
    case 7:
        if (reg == 4 && rm == 0) {
            fsw = (fsw & ~0x3800) | (ft << 11);
            *(u16 *)&R[EAX] = fsw;
            return;
        }
        break;
    }
    die("fpu reg %d/%d/%d at %x", d, reg, rm, TB + (u32)(o - ops));
}
void cpu_init(u32 text, u32 size) {
    TB = text;
    TS = size;
    ops = h_bigalloc((u64)(size + 16) * sizeof(Op));
    R[8] = 0;
    cpu_run(0);  // 取得标签表
    for (u32 i = 0; i < size + 16; i++)
        ops[i].h = LT[H_DEC];
}
u32 cpu_thunk(const char *name, HostFn f) {
    if (nthunk >= MAXT)
        die("too many thunks");
    thunks[nthunk] = f;
    tname[nthunk] = name;
    return THUNK + 4 * nthunk++;
}
void cpu_hook(u32 addr, HookFn f) {
    hooks[nhook] = f;
    hookmap_pc[nhook++] = addr;
    hookat[addr - TB] = nhook;
    decode(addr);
    ops[addr - TB].h = LT[H_HOOK];
}
u32 cpu_call(u32 fn, int n, const u32 *a) {
    u32 sp = R[ESP], sv[4] = { R[EBX], R[EBP], R[ESI], R[EDI] };
    for (int i = n - 1; i >= 0; i--) {
        R[ESP] -= 4;
        R32(R[ESP]) = a[i];
    }
    R[ESP] -= 4;
    R32(R[ESP]) = STOP;
    cpu_run(fn);
    R[ESP] = sp;
    R[EBX] = sv[0];
    R[EBP] = sv[1];
    R[ESI] = sv[2];
    R[EDI] = sv[3];
    return R[EAX];
}
void cpu_backtrace(void) {
    h_log("pc=%08x eax=%08x ecx=%08x edx=%08x ebx=%08x esp=%08x ebp=%08x esi=%08x edi=%08x\n", cpu_pc_now, R[0], R[1], R[2], R[3],
          R[4], R[5], R[6], R[7]);
    int c = 0;
    for (u32 s = R[ESP]; s < R[ESP] + 4096 && c < 24; s += 4) {
        u32 v = R32(s);
        if (v > TB + 6 && v < TB + TS && (R8(v - 5) == 0xe8 || R8(v - 2) == 0xff || R8(v - 3) == 0xff || R8(v - 6) == 0xff)) {
            h_log(" %x", v);
            c++;
        }
    }
    h_log("\n");
}
u32 cpu_trace_lo = 1, cpu_trace_hi;
void cpu_run(u32 pc) {
    static void *L[] = {
#define X(n) &&L_##n,
        H_LIST(X)
#undef X
    };
    if (!LT) {
        LT = L;
        return;
    }
    register Op *o;
    register u32 *r = R;
    register u8 *m = M;
    u32 z = 1, cf = 0, ov = 0, ext, t;
#define EA (r[o->b] + (r[o->x] << o->s) + o->d)
#ifdef TRACEPC
#define NEXT                                                                                                                     \
    do {                                                                                                                         \
        o += o->len;                                                                                                             \
        cpu_pc_now = TB + (u32)(o - ops);                                                                                        \
        goto * o->h;                                                                                                             \
    } while (0)
#else
#define NEXT                                                                                                                     \
    do {                                                                                                                         \
        o += o->len;                                                                                                             \
        goto * o->h;                                                                                                             \
    } while (0)
#endif
#define JMPOFF(off)                                                                                                              \
    do {                                                                                                                         \
        u32 q_ = (off);                                                                                                          \
        if (q_ < TS) {                                                                                                           \
            o = &ops[q_];                                                                                                        \
            goto * o->h;                                                                                                         \
        }                                                                                                                        \
        ext = q_ + TB;                                                                                                           \
        goto external;                                                                                                           \
    } while (0)
#define M32(a) (*(u32 *)(m + (u32)(a)))
#define M16(a) (*(u16 *)(m + (u32)(a)))
#define M8(a) (*(u8 *)(m + (u32)(a)))
#define HERE (TB + (u32)(o - ops))
#define ZF (z == 0)
#define SF (z >> 31)
#define OF (ov >> 31)
#define PF (pfs >= 0 ? pfs : parity(z & 0xff))
    JMPOFF(pc - TB);
external:
    if (ext == STOP)
        return;
    if (ext >= THUNK && ext < THUNK + 4 * (u32)nthunk) {
        int id = (ext - THUNK) >> 2;
        cpu_pc_now = M32(r[ESP]);
        int np = thunks[id]();
        u32 ra = M32(r[ESP]);
        r[ESP] += 4 + 4 * np;
        JMPOFF(ra - TB);
    }
    cpu_pc_now = ext;
    cpu_backtrace();
    die("jump outside code: %x", ext);
L_DEC: {
    u32 q = HERE;
    o = decode(q);
    goto * o->h;
}
L_HOOK: {
    u32 q = HERE;
    int id = hookid(q);
    cpu_pc_now = q;
    int np = hooks[id]();
    if (np < 0) {
        goto * o->rh;
    }
    u32 ra = M32(r[ESP]);
    r[ESP] += 4 + 4 * np;
    JMPOFF(ra - TB);
}
L_BAD:
    cpu_pc_now = HERE;
    cpu_backtrace();
    die("bad instruction at %x: %02x %02x %02x", HERE, M8(HERE), M8(HERE + 1), M8(HERE + 2));
#define F_ADD(a, b, v)                                                                                                           \
    do {                                                                                                                         \
        z = v;                                                                                                                   \
        cf = v < a;                                                                                                              \
        ov = ~(a ^ b) & (a ^ v);                                                                                                 \
    } while (0)
#define F_SUB(a, b, v)                                                                                                           \
    do {                                                                                                                         \
        z = v;                                                                                                                   \
        cf = a < b;                                                                                                              \
        ov = (a ^ b) & (a ^ v);                                                                                                  \
    } while (0)
#define F_LOG(v)                                                                                                                 \
    do {                                                                                                                         \
        z = v;                                                                                                                   \
        cf = 0;                                                                                                                  \
        ov = 0;                                                                                                                  \
    } while (0)
#define ALU(N, EXPR, FL)                                                                                                         \
    L_##N##rr : {                                                                                                                \
        u32 a = r[o->a], b = r[o->b], v = EXPR;                                                                                  \
        FL;                                                                                                                      \
        r[o->a] = v;                                                                                                             \
        NEXT;                                                                                                                    \
    }                                                                                                                            \
    L_##N##rm : {                                                                                                                \
        u32 a = r[o->a], b = M32(EA), v = EXPR;                                                                                  \
        FL;                                                                                                                      \
        r[o->a] = v;                                                                                                             \
        NEXT;                                                                                                                    \
    }                                                                                                                            \
    L_##N##mr : {                                                                                                                \
        u32 e = EA, a = M32(e), b = r[o->a], v = EXPR;                                                                           \
        FL;                                                                                                                      \
        M32(e) = v;                                                                                                              \
        NEXT;                                                                                                                    \
    }                                                                                                                            \
    L_##N##ri : {                                                                                                                \
        u32 a = r[o->a], b = o->imm, v = EXPR;                                                                                   \
        FL;                                                                                                                      \
        r[o->a] = v;                                                                                                             \
        NEXT;                                                                                                                    \
    }                                                                                                                            \
    L_##N##mi : {                                                                                                                \
        u32 e = EA, a = M32(e), b = o->imm, v = EXPR;                                                                            \
        FL;                                                                                                                      \
        M32(e) = v;                                                                                                              \
        NEXT;                                                                                                                    \
    }
    ALU(ADD, a + b, F_ADD(a, b, v))
    ALU(SUB, a - b, F_SUB(a, b, v)) ALU(AND, a & b, F_LOG(v)) ALU(OR, a | b, F_LOG(v)) ALU(XOR, a ^ b, F_LOG(v)) L_CMPrr : {
        u32 a = r[o->a], b = r[o->b], v = a - b;
        F_SUB(a, b, v);
        NEXT;
    }
L_CMPrm: {
    u32 a = r[o->a], b = M32(EA), v = a - b;
    F_SUB(a, b, v);
    NEXT;
}
L_CMPmr: {
    u32 a = M32(EA), b = r[o->a], v = a - b;
    F_SUB(a, b, v);
    NEXT;
}
L_CMPri: {
    u32 a = r[o->a], b = o->imm, v = a - b;
    F_SUB(a, b, v);
    NEXT;
}
L_CMPmi: {
    u32 a = M32(EA), b = o->imm, v = a - b;
    F_SUB(a, b, v);
    NEXT;
}
L_ZERO:
    r[o->a] = 0;
    z = 0;
    cf = 0;
    ov = 0;
    NEXT;
L_MOVrr:
    r[o->a] = r[o->b];
    NEXT;
L_MOVrm:
    r[o->a] = M32(EA);
    NEXT;
L_MOVmr:
    M32(EA) = r[o->a];
    NEXT;
L_MOVri:
    r[o->a] = o->imm;
    NEXT;
L_MOVmi:
    M32(EA) = o->imm;
    NEXT;
#define B(i) (((u8 *)r)[i])
#define W(i) (*(u16 *)&r[i])
L_MOV8rr:
    B(o->a) = B(o->b);
    NEXT;
L_MOV8rm:
    B(o->a) = M8(EA);
    NEXT;
L_MOV8mr:
    M8(EA) = B(o->a);
    NEXT;
L_MOV8ri:
    B(o->a) = o->imm;
    NEXT;
L_MOV8mi:
    M8(EA) = o->imm;
    NEXT;
L_MOV16rr:
    W(o->a) = W(o->b);
    NEXT;
L_MOV16rm:
    W(o->a) = M16(EA);
    NEXT;
L_MOV16mr:
    M16(EA) = W(o->a);
    NEXT;
L_MOV16mi:
    if (o->k)
        W(o->b) = o->imm;
    else
        M16(EA) = o->imm;
    NEXT;
L_LEA:
    r[o->a] = EA;
    NEXT;
L_PUSHr:
    t = r[o->a];
    r[ESP] -= 4;
    M32(r[ESP]) = t;
    NEXT;
L_PUSHi:
    r[ESP] -= 4;
    M32(r[ESP]) = o->imm;
    NEXT;
L_PUSHm:
    t = M32(EA);
    r[ESP] -= 4;
    M32(r[ESP]) = t;
    NEXT;
L_POPr:
    t = M32(r[ESP]);
    r[ESP] += 4;
    r[o->a] = t;
    NEXT;
L_POPm:
    t = M32(r[ESP]);
    r[ESP] += 4;
    M32(EA) = t;
    NEXT;
L_PUSH16:
    t = r[o->a];
    r[ESP] -= 2;
    M16(r[ESP]) = t;
    NEXT;
L_POP16:
    t = M16(r[ESP]);
    r[ESP] += 2;
    W(o->a) = t;
    NEXT;
L_CALL:
    r[ESP] -= 4;
    M32(r[ESP]) = HERE + o->len;
    JMPOFF(o->imm);
L_CALLr:
    t = r[o->a];
    r[ESP] -= 4;
    M32(r[ESP]) = HERE + o->len;
    JMPOFF(t - TB);
L_CALLm:
    t = M32(EA);
    r[ESP] -= 4;
    M32(r[ESP]) = HERE + o->len;
    JMPOFF(t - TB);
L_JMP:
    JMPOFF(o->imm);
L_JMPr:
    JMPOFF(r[o->a] - TB);
L_JMPm:
    JMPOFF(M32(EA) - TB);
L_RET:
    t = M32(r[ESP]);
    r[ESP] += 4;
    JMPOFF(t - TB);
L_RETn:
    t = M32(r[ESP]);
    r[ESP] += 4 + o->imm;
    JMPOFF(t - TB);
#define JCC(N, C)                                                                                                                \
    L_##N : if (C) JMPOFF(o->imm);                                                                                               \
    NEXT;
    JCC(JO, OF)
    JCC(JNO, !OF)
    JCC(JB, cf)
    JCC(JAE, !cf) JCC(JE, ZF) JCC(JNE, !ZF) JCC(JBE, cf || ZF) JCC(JA, !cf && !ZF) JCC(JS, SF) JCC(JNS, !SF) JCC(JP, PF)
        JCC(JNP, !PF) JCC(JL, SF != OF) JCC(JGE, SF == OF) JCC(JLE, ZF || SF != OF) JCC(JG, !ZF && SF == OF) L_TESTrr
        : t = r[o->a] & r[o->b];
    F_LOG(t);
    NEXT;
L_TESTmr:
    t = M32(EA) & r[o->a];
    F_LOG(t);
    NEXT;
L_TESTri:
    t = r[o->b] & o->imm;
    F_LOG(t);
    NEXT;
L_TESTmi:
    t = M32(EA) & o->imm;
    F_LOG(t);
    NEXT;
L_INCr:
    t = r[o->a] + 1;
    r[o->a] = t;
    z = t;
    ov = t == 0x80000000u ? ~0u : 0;
    NEXT;
L_DECr:
    t = r[o->a] - 1;
    r[o->a] = t;
    z = t;
    ov = t == 0x7fffffffu ? ~0u : 0;
    NEXT;
L_INCm: {
    u32 e = EA;
    if (o->sub) {
        t = M32(e) - 1;
        ov = t == 0x7fffffffu ? ~0u : 0;
    } else {
        t = M32(e) + 1;
        ov = t == 0x80000000u ? ~0u : 0;
    }
    M32(e) = t;
    z = t;
    NEXT;
}
#define ALUG(N, T, ST, SH, RG)                                                                                                   \
    L_##N : {                                                                                                                    \
        T *p = o->k ? (T *)&RG(o->b) : (T *)(m + EA);                                                                            \
        T *q = (T *)&RG(o->a);                                                                                                   \
        int op = o->sub & 7;                                                                                                     \
        T a, b;                                                                                                                  \
        if (o->sub & 32) {                                                                                                       \
            a = *p;                                                                                                              \
            b = (T)o->imm;                                                                                                       \
        } else if (o->sub & 16) {                                                                                                \
            T *w = p;                                                                                                            \
            p = q;                                                                                                               \
            q = w;                                                                                                               \
            a = *p;                                                                                                              \
            b = *q;                                                                                                              \
        } else {                                                                                                                 \
            a = *p;                                                                                                              \
            b = *q;                                                                                                              \
        }                                                                                                                        \
        T v;                                                                                                                     \
        switch (op) {                                                                                                            \
        case 0:                                                                                                                  \
            v = a + b;                                                                                                           \
            cf = v < a;                                                                                                          \
            ov = (u32)(T)(~(a ^ b) & (a ^ v)) << SH;                                                                             \
            break;                                                                                                               \
        case 1:                                                                                                                  \
            v = a | b;                                                                                                           \
            cf = 0;                                                                                                              \
            ov = 0;                                                                                                              \
            break;                                                                                                               \
        case 2: {                                                                                                                \
            T c = cf;                                                                                                            \
            v = a + b + c;                                                                                                       \
            cf = c ? v <= a : v < a;                                                                                             \
            ov = (u32)(T)(~(a ^ b) & (a ^ v)) << SH;                                                                             \
            break;                                                                                                               \
        }                                                                                                                        \
        case 3: {                                                                                                                \
            T c = cf;                                                                                                            \
            v = a - b - c;                                                                                                       \
            cf = c ? a <= b : a < b;                                                                                             \
            ov = (u32)(T)((a ^ b) & (a ^ v)) << SH;                                                                              \
            break;                                                                                                               \
        }                                                                                                                        \
        case 4:                                                                                                                  \
            v = a & b;                                                                                                           \
            cf = 0;                                                                                                              \
            ov = 0;                                                                                                              \
            break;                                                                                                               \
        case 6:                                                                                                                  \
            v = a ^ b;                                                                                                           \
            cf = 0;                                                                                                              \
            ov = 0;                                                                                                              \
            break;                                                                                                               \
        default:                                                                                                                 \
            v = a - b;                                                                                                           \
            cf = a < b;                                                                                                          \
            ov = (u32)(T)((a ^ b) & (a ^ v)) << SH;                                                                              \
        }                                                                                                                        \
        z = (u32)(s32)(ST)v;                                                                                                     \
        if (op != 7)                                                                                                             \
            *p = v;                                                                                                              \
        NEXT;                                                                                                                    \
    }
#define D(i) r[i]
    ALUG(ALU8, u8, s8, 24, B) ALUG(ALU16, u16, s16, 16, W) ALUG(ALU32, u32, s32, 0, D) L_TEST8 : {
        u8 a = o->k ? B(o->b) : M8(EA), v = a & (o->sub ? (u8)o->imm : B(o->a));
        z = (u32)(s32)(s8)v;
        cf = ov = 0;
        NEXT;
    }
L_TEST16: {
    u16 a = o->k ? W(o->b) : M16(EA), v = a & (o->sub ? (u16)o->imm : W(o->a));
    z = (u32)(s32)(s16)v;
    cf = ov = 0;
    NEXT;
}
L_INC8: {
    u8 *p = o->k ? &B(o->b) : &M8(EA);
    u8 v = o->sub ? *p - 1 : *p + 1;
    *p = v;
    z = (u32)(s32)(s8)v;
    ov = v == (o->sub ? 0x7f : 0x80) ? ~0u : 0;
    NEXT;
}
L_INC16: {
    u16 *p = o->k ? &W(o->b) : &M16(EA);
    u16 v = o->sub ? *p - 1 : *p + 1;
    *p = v;
    z = (u32)(s32)(s16)v;
    ov = v == (o->sub ? 0x7fff : 0x8000) ? ~0u : 0;
    NEXT;
}
L_NOT:
    if (o->sz == 1) {
        u8 *p = o->k ? &B(o->b) : &M8(EA);
        *p = ~*p;
    } else if (o->sz == 2) {
        u16 *p = o->k ? &W(o->b) : &M16(EA);
        *p = ~*p;
    } else {
        u32 *p = o->k ? &r[o->b] : &M32(EA);
        *p = ~*p;
    }
    NEXT;
L_NEG:
    if (o->sz == 1) {
        u8 *p = o->k ? &B(o->b) : &M8(EA);
        u8 a = *p;
        *p = -a;
        z = (u32)(s32)(s8)*p;
        cf = a != 0;
        ov = a == 0x80 ? ~0u : 0;
    } else if (o->sz == 2) {
        u16 *p = o->k ? &W(o->b) : &M16(EA);
        u16 a = *p;
        *p = -a;
        z = (u32)(s32)(s16)*p;
        cf = a != 0;
        ov = a == 0x8000 ? ~0u : 0;
    } else {
        u32 *p = o->k ? &r[o->b] : &M32(EA);
        u32 a = *p;
        *p = -a;
        z = *p;
        cf = a != 0;
        ov = a == 0x80000000u ? ~0u : 0;
    }
    NEXT;
L_MUL:
    if (o->sz == 4) {
        u64 v = (u64)r[EAX] * (o->k ? r[o->b] : M32(EA));
        r[EAX] = (u32)v;
        r[EDX] = v >> 32;
        cf = r[EDX] != 0;
        ov = cf ? ~0u : 0;
    } else if (o->sz == 1) {
        u16 v = (u16)B(0) * (o->k ? B(o->b) : M8(EA));
        W(EAX) = v;
        cf = v > 255;
        ov = cf ? ~0u : 0;
    } else {
        u32 v = (u32)W(EAX) * (o->k ? W(o->b) : M16(EA));
        W(EAX) = v;
        W(EDX) = v >> 16;
        cf = v > 65535;
        ov = cf ? ~0u : 0;
    }
    NEXT;
L_IMUL1:
    if (o->sz == 4) {
        s64 v = (s64)(s32)r[EAX] * (s32)(o->k ? r[o->b] : M32(EA));
        r[EAX] = (u32)v;
        r[EDX] = (u32)(v >> 32);
        cf = v != (s32)v;
        ov = cf ? ~0u : 0;
    } else if (o->sz == 1) {
        s16 v = (s16)(s8)B(0) * (s8)(o->k ? B(o->b) : M8(EA));
        W(EAX) = v;
        cf = v != (s8)v;
        ov = cf ? ~0u : 0;
    } else {
        s32 v = (s32)(s16)W(EAX) * (s16)(o->k ? W(o->b) : M16(EA));
        W(EAX) = v;
        W(EDX) = v >> 16;
        cf = v != (s16)v;
        ov = cf ? ~0u : 0;
    }
    NEXT;
L_DIV:
    if (o->sz == 4) {
        u32 d = o->k ? r[o->b] : M32(EA);
        u64 v = ((u64)r[EDX] << 32) | r[EAX];
        if (!d || v / d > 0xffffffffull) {
            cpu_pc_now = HERE;
            cpu_backtrace();
            die("division error at %x", HERE);
        }
        r[EAX] = v / d;
        r[EDX] = v % d;
    } else if (o->sz == 2) {
        u16 d = o->k ? W(o->b) : M16(EA);
        u32 v = ((u32)W(EDX) << 16) | W(EAX);
        if (!d)
            die("div16 0 at %x", HERE);
        W(EAX) = v / d;
        W(EDX) = v % d;
    } else {
        u8 d = o->k ? B(o->b) : M8(EA);
        u16 v = W(EAX);
        if (!d)
            die("div8 0 at %x", HERE);
        B(0) = v / d;
        B(1) = v % d;
    }
    NEXT;
L_IDIV:
    if (o->sz == 4) {
        s32 d = o->k ? r[o->b] : M32(EA);
        s64 v = (s64)(((u64)r[EDX] << 32) | r[EAX]);
        if (!d) {
            cpu_pc_now = HERE;
            cpu_backtrace();
            die("division by zero at %x", HERE);
        }
        s64 q = v / d;
        r[EAX] = (u32)(s32)q;
        r[EDX] = (u32)(s32)(v % d);
    } else if (o->sz == 2) {
        s16 d = o->k ? W(o->b) : M16(EA);
        s32 v = (s32)(((u32)W(EDX) << 16) | W(EAX));
        if (!d)
            die("idiv16 0 at %x", HERE);
        W(EAX) = v / d;
        W(EDX) = v % d;
    } else {
        s8 d = o->k ? B(o->b) : M8(EA);
        s16 v = W(EAX);
        if (!d)
            die("idiv8 0 at %x", HERE);
        B(0) = v / d;
        B(1) = v % d;
    }
    NEXT;
L_IMULr:
    t = r[o->b];
    goto imul;
L_IMULm:
    t = o->sz == 2 ? M16(EA) : M32(EA);
imul:
    if (o->sz == 2) {
        s32 v = (s32)(s16)t * (s16)(o->sub ? o->imm : W(o->a));
        W(o->a) = v;
        cf = v != (s16)v;
        ov = cf ? ~0u : 0;
    } else {
        s64 v = (s64)(s32)t * (s32)(o->sub ? o->imm : r[o->a]);
        r[o->a] = (u32)v;
        cf = v != (s32)v;
        ov = cf ? ~0u : 0;
    }
    NEXT;
L_SHLr: {
    u32 a = r[o->b];
    int c = o->imm;
    cf = (a >> (32 - c)) & 1;
    t = a << c;
    r[o->b] = t;
    z = t;
    ov = (t >> 31) ^ cf ? ~0u : 0;
    NEXT;
}
L_SHRr: {
    u32 a = r[o->b];
    int c = o->imm;
    cf = (a >> (c - 1)) & 1;
    t = a >> c;
    r[o->b] = t;
    z = t;
    ov = a;
    NEXT;
}
L_SARr: {
    u32 a = r[o->b];
    int c = o->imm;
    cf = (a >> (c - 1)) & 1;
    t = (u32)((s32)a >> c);
    r[o->b] = t;
    z = t;
    ov = 0;
    NEXT;
}
L_SHIFT: {
    int c = o->imm == 0xff ? (r[ECX] & 31) : (int)o->imm, bits = o->sz * 8;
    if (!c)
        NEXT;
    u32 e = 0, a;
    u32 mask = bits == 32 ? ~0u : (1u << bits) - 1;
    if (o->k)
        a = o->sz == 1 ? B(o->b) : o->sz == 2 ? W(o->b) : r[o->b];
    else {
        e = EA;
        a = o->sz == 1 ? M8(e) : o->sz == 2 ? M16(e) : M32(e);
    }
    u32 v = a;
    switch (o->sub) {
    case 0: {
        int q = c % bits;
        v = q ? ((a << q) | (a >> (bits - q))) & mask : a;
        cf = v & 1;
        ov = ((v >> (bits - 1)) ^ cf) & 1 ? ~0u : 0;
        break;
    }
    case 1: {
        int q = c % bits;
        v = q ? ((a >> q) | (a << (bits - q))) & mask : a;
        cf = (v >> (bits - 1)) & 1;
        ov = ((v >> (bits - 1)) ^ (v >> (bits - 2))) & 1 ? ~0u : 0;
        break;
    }
    case 2:
        for (int i = 0; i < c; i++) {
            u32 n = (v >> (bits - 1)) & 1;
            v = ((v << 1) | cf) & mask;
            cf = n;
        }
        ov = ((v >> (bits - 1)) ^ cf) & 1 ? ~0u : 0;
        break;
    case 3:
        ov = ((v >> (bits - 1)) ^ cf) & 1 ? ~0u : 0;
        for (int i = 0; i < c; i++) {
            u32 n = v & 1;
            v = (v >> 1) | (cf << (bits - 1));
            cf = n;
        }
        break;
    case 5:
        cf = c <= bits ? (a >> (c - 1)) & 1 : 0;
        v = c < 32 ? a >> c : 0;
        ov = (a >> (bits - 1)) & 1 ? ~0u : 0;
        break;
    case 7: {
        s32 q = bits == 8 ? (s8)a : bits == 16 ? (s16)a : (s32)a;
        cf = (q >> (c - 1)) & 1;
        v = (u32)(q >> c) & mask;
        ov = 0;
        break;
    }
    default: {
        u64 q = (u64)a << c;
        cf = (q >> bits) & 1;
        v = (u32)q & mask;
        ov = ((v >> (bits - 1)) ^ cf) & 1 ? ~0u : 0;
    }
    }
    if (o->sub >= 4)
        z = bits == 8 ? (u32)(s32)(s8)v : bits == 16 ? (u32)(s32)(s16)v : v;
    if (o->k) {
        if (o->sz == 1)
            B(o->b) = v;
        else if (o->sz == 2)
            W(o->b) = v;
        else
            r[o->b] = v;
    } else {
        if (o->sz == 1)
            M8(e) = v;
        else if (o->sz == 2)
            M16(e) = v;
        else
            M32(e) = v;
    }
    NEXT;
}
L_SHXD: {
    int c = o->imm == 0xff ? (r[ECX] & 31) : (int)o->imm;
    if (!c)
        NEXT;
    if (o->sz != 4)
        die("shld16 at %x", HERE);
    u32 *p = o->k ? &r[o->b] : &M32(EA);
    u32 a = *p, b = r[o->a], v;
    if (o->sub) {
        v = (a >> c) | (b << (32 - c));
        cf = (a >> (c - 1)) & 1;
    } else {
        v = (a << c) | (b >> (32 - c));
        cf = (a >> (32 - c)) & 1;
    }
    ov = a ^ v;
    *p = v;
    z = v;
    NEXT;
}
L_BT: {
    u32 bit = (o->sub & 16) ? o->imm : r[o->a], *p;
    if (o->k)
        p = &r[o->b];
    else
        p = &M32(EA + ((o->sub & 16) ? 0 : ((s32)bit >> 5) * 4));
    bit &= 31;
    cf = (*p >> bit) & 1;
    int q = o->sub & 3;
    if (q == 1)
        *p |= 1u << bit;
    else if (q == 2)
        *p &= ~(1u << bit);
    else if (q == 3)
        *p ^= 1u << bit;
    NEXT;
}
L_BSF: {
    u32 a = o->k ? r[o->b] : M32(EA);
    z = a;
    if (a)
        r[o->a] = o->sub ? 31 - __builtin_clz(a) : __builtin_ctz(a);
    NEXT;
}
L_BSWAP:
    r[o->a] = __builtin_bswap32(r[o->a]);
    NEXT;
L_MOVZX8:
    t = o->k ? B(o->b) : M8(EA);
    if (o->sz == 2)
        W(o->a) = t;
    else
        r[o->a] = t;
    NEXT;
L_MOVZX16:
    r[o->a] = o->k ? W(o->b) : M16(EA);
    NEXT;
L_MOVSX8:
    t = (u32)(s32)(s8)(o->k ? B(o->b) : M8(EA));
    if (o->sz == 2)
        W(o->a) = t;
    else
        r[o->a] = t;
    NEXT;
L_MOVSX16:
    r[o->a] = (u32)(s32)(s16)(o->k ? W(o->b) : M16(EA));
    NEXT;
L_CDQ:
    r[EDX] = (u32)((s32)r[EAX] >> 31);
    NEXT;
L_CWDE:
    r[EAX] = (u32)(s32)(s16)r[EAX];
    NEXT;
L_CBW:
    W(EAX) = (u16)(s16)(s8)B(0);
    NEXT;
L_CWD:
    W(EDX) = (s16)W(EAX) < 0 ? 0xffff : 0;
    NEXT;
L_XCHG:
    if (o->sz == 2) {
        u16 *p = o->k ? &W(o->b) : &M16(EA);
        u16 a = *p;
        *p = W(o->a);
        W(o->a) = a;
    } else {
        u32 *p = o->k ? &r[o->b] : &M32(EA);
        u32 a = *p;
        *p = r[o->a];
        r[o->a] = a;
    }
    NEXT;
L_XCHG8: {
    u8 *p = o->k ? &B(o->b) : &M8(EA);
    u8 a = *p;
    *p = B(o->a);
    B(o->a) = a;
    NEXT;
}
L_ENTER:
    r[ESP] -= 4;
    M32(r[ESP]) = r[EBP];
    r[EBP] = r[ESP];
    r[ESP] -= o->imm;
    NEXT;
L_XLAT:
    B(0) = M8(r[EBX] + B(0));
    NEXT;
L_LEAVE:
    r[ESP] = r[EBP];
    r[EBP] = M32(r[ESP]);
    r[ESP] += 4;
    NEXT;
L_NOP:
    NEXT;
L_FWAIT:
    NEXT;
L_MOVS: {
    u32 s = r[ESI], d = r[EDI], c = o->sub ? r[ECX] : 1;
    int k = o->sz * df;
    if (df > 0 && (d <= s || d >= s + c * o->sz)) {
        memmove(m + d, m + s, (u64)c * o->sz);
        s += c * o->sz;
        d += c * o->sz;
    } else if (o->sz == 4) {
        for (; c; c--, s += k, d += k)
            M32(d) = M32(s);
    } else if (o->sz == 1) {
        for (; c; c--, s += k, d += k)
            M8(d) = M8(s);
    } else
        for (; c; c--, s += k, d += k)
            M16(d) = M16(s);
    r[ESI] = s;
    r[EDI] = d;
    if (o->sub)
        r[ECX] = 0;
    NEXT;
}
L_STOS: {
    u32 d = r[EDI], c = o->sub ? r[ECX] : 1;
    int k = o->sz * df;
    u32 v = r[EAX];
    if (o->sz == 4) {
        for (; c; c--, d += k)
            M32(d) = v;
    } else if (o->sz == 1) {
        for (; c; c--, d += k)
            M8(d) = v;
    } else
        for (; c; c--, d += k)
            M16(d) = v;
    r[EDI] = d;
    if (o->sub)
        r[ECX] = 0;
    NEXT;
}
L_LODS: {
    u32 s = r[ESI], c = o->sub ? r[ECX] : 1;
    int k = o->sz * df;
    for (; c; c--, s += k) {
        if (o->sz == 4)
            r[EAX] = M32(s);
        else if (o->sz == 1)
            B(0) = M8(s);
        else
            W(EAX) = M16(s);
    }
    r[ESI] = s;
    if (o->sub)
        r[ECX] = 0;
    NEXT;
}
L_SCAS: {
    u32 d = r[EDI], c = o->sub ? r[ECX] : 1;
    int k = o->sz * df;
    while (c) {
        u32 a, b, v;
        if (o->sz == 1) {
            a = B(0);
            b = M8(d);
            v = (u8)(a - b);
            z = (u32)(s32)(s8)v;
            ov = ((a ^ b) & (a ^ v)) << 24;
        } else if (o->sz == 4) {
            a = r[EAX];
            b = M32(d);
            v = a - b;
            z = v;
            ov = (a ^ b) & (a ^ v);
        } else {
            a = W(EAX);
            b = M16(d);
            v = (u16)(a - b);
            z = (u32)(s32)(s16)v;
            ov = ((a ^ b) & (a ^ v)) << 16;
        }
        cf = a < b;
        d += k;
        c--;
        if (o->sub == 0xf2 && z == 0)
            break;
        if (o->sub == 0xf3 && z != 0)
            break;
    }
    r[EDI] = d;
    if (o->sub)
        r[ECX] = c;
    NEXT;
}
L_CMPS: {
    u32 s = r[ESI], d = r[EDI], c = o->sub ? r[ECX] : 1;
    int k = o->sz * df;
    while (c) {
        u32 a, b, v;
        if (o->sz == 1) {
            a = M8(s);
            b = M8(d);
            v = (u8)(a - b);
            z = (u32)(s32)(s8)v;
            ov = ((a ^ b) & (a ^ v)) << 24;
        } else if (o->sz == 4) {
            a = M32(s);
            b = M32(d);
            v = a - b;
            z = v;
            ov = (a ^ b) & (a ^ v);
        } else {
            a = M16(s);
            b = M16(d);
            v = (u16)(a - b);
            z = (u32)(s32)(s16)v;
            ov = ((a ^ b) & (a ^ v)) << 16;
        }
        cf = a < b;
        s += k;
        d += k;
        c--;
        if (o->sub == 0xf2 && z == 0)
            break;
        if (o->sub == 0xf3 && z != 0)
            break;
    }
    r[ESI] = s;
    r[EDI] = d;
    if (o->sub)
        r[ECX] = c;
    NEXT;
}
L_CLD:
    df = 1;
    NEXT;
L_STD:
    df = -1;
    NEXT;
L_CLC:
    cf = 0;
    NEXT;
L_STC:
    cf = 1;
    NEXT;
L_CMC:
    cf ^= 1;
    NEXT;
#define FLAGS (cf | 2 | (PF << 2) | (ZF << 6) | (SF << 7) | (OF << 11))
L_LAHF:
    B(1) = (u8)FLAGS;
    NEXT;
#define SETF(v)                                                                                                                  \
    do {                                                                                                                         \
        u32 f_ = v;                                                                                                              \
        cf = f_ & 1;                                                                                                             \
        pfs = (f_ >> 2) & 1;                                                                                                     \
        if (f_ & 0x40)                                                                                                           \
            z = 0;                                                                                                               \
        else                                                                                                                     \
            z = (f_ & 0x80) ? 0x80000001u : 1;                                                                                   \
    } while (0)
L_SAHF:
    SETF(B(1));
    NEXT;
L_PUSHF:
    r[ESP] -= 4;
    M32(r[ESP]) = FLAGS | 0x202 | (df < 0 ? 0x400 : 0);
    NEXT;
L_POPF:
    t = M32(r[ESP]);
    r[ESP] += 4;
    SETF(t);
    ov = (t & 0x800) ? ~0u : 0;
    df = (t & 0x400) ? -1 : 1;
    NEXT;
L_PUSHA: {
    u32 sp = r[ESP];
    for (int i = 0; i < 8; i++)
        M32(sp - 4 - 4 * i) = i == 4 ? sp : r[i];
    r[ESP] = sp - 32;
    NEXT;
}
L_POPA: {
    u32 sp = r[ESP];
    for (int i = 0; i < 8; i++)
        if (i != 4)
            r[i] = M32(sp + 28 - 4 * i);
    r[ESP] = sp + 32;
    NEXT;
}
L_SETCC: {
    int c;
    switch (o->sub >> 1) {
    case 0:
        c = OF;
        break;
    case 1:
        c = cf;
        break;
    case 2:
        c = ZF;
        break;
    case 3:
        c = cf || ZF;
        break;
    case 4:
        c = SF;
        break;
    case 5:
        c = PF;
        break;
    case 6:
        c = SF != OF;
        break;
    default:
        c = ZF || SF != OF;
    }
    if (o->sub & 1)
        c = !c;
    if (o->k)
        B(o->b) = c;
    else
        M8(EA) = c;
    NEXT;
}
L_JECXZ:
    if (!r[ECX])
        JMPOFF(o->imm);
    NEXT;
L_LOOP:
    r[ECX]--;
    if (r[ECX] && (o->sub == 2 || (o->sub == 1 ? ZF : !ZF)))
        JMPOFF(o->imm);
    NEXT;
L_FPU:
    fpu(o);
    NEXT;
L_INT3:
    cpu_pc_now = HERE;
    cpu_backtrace();
    die("int3 at %x", HERE);
}
