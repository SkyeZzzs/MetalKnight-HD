// 放大网络的核心计算（Winograd F(4,3)），由 up.c 按不同的处理器指令集各编译一份
// KT = 函数属性，KN = 名字后缀，KR = 一次处理的图块数，KV = 一次处理的 8 宽向量数
#define CAT2(a, b) a##b
#define CAT(a, b) CAT2(a, b)
// Y[t][0..64) = Σ_i V[t][i] · W[i][0..64)，W 已按 KV×8 列打包
KT static void CAT(gemm, KN)(const float *restrict v, const float *restrict w, float *restrict y, int nt) {
    for (int t = 0; t < nt; t += KR) {
        int r = nt - t < KR ? nt - t : KR;
        for (int j = 0; j < 64; j += KV * 8) {
            const float *q = w + j * 64;
            v8 a[KR][KV];
            for (int k = 0; k < KR; k++)
                for (int n = 0; n < KV; n++)
                    a[k][n] = (v8){ 0 };
            if (r == KR)
                for (int i = 0; i < 64; i++, q += KV * 8) {
                    v8 b[KV];
                    for (int n = 0; n < KV; n++)
                        b[n] = *(const v8 *)(q + n * 8);
#pragma GCC unroll 8
                    for (int k = 0; k < KR; k++)
#pragma GCC unroll 4
                        for (int n = 0; n < KV; n++)
                            a[k][n] += b[n] * v[(t + k) * 64 + i];
                }
            else
                for (int i = 0; i < 64; i++, q += KV * 8)
                    for (int k = 0; k < r; k++)
                        for (int n = 0; n < KV; n++)
                            a[k][n] += *(const v8 *)(q + n * 8) * v[(t + k) * 64 + i];
            for (int k = 0; k < r; k++)
                for (int n = 0; n < KV; n++)
                    *(v8 *)(y + (t + k) * 64 + j + n * 8) = a[k][n];
        }
    }
}
// 一层卷积 + PReLU：in、out 都是 (H+2)×(W+2)×64，四周一圈为零；W、H 是 4 的倍数
KT static void CAT(layer, KN)(const float *restrict in, float *restrict out, int W, int H, const float *wt, const float *bias,
                              const float *slope, float *restrict vb, float *restrict yb) {
    long st = (W + 2) * 64;
    int tw = W / 4;
    for (int ty = 0; ty < H / 4; ty++)
        for (int t0 = 0; t0 < tw; t0 += UPT) {
            int nt = tw - t0 < UPT ? tw - t0 : UPT;
            for (int t = 0; t < nt; t++) {  // 输入变换 Bᵀ d B
                const float *s = in + ty * 4 * st + (t0 + t) * 4 * 64;
                for (int c = 0; c < 64; c += 8) {
                    v8 m[6][6];
                    for (int y = 0; y < 6; y++) {
                        const float *p = s + y * st + c;
                        v8 a = *(v8 *)p, b = *(v8 *)(p + 64), d = *(v8 *)(p + 128), e = *(v8 *)(p + 192), f = *(v8 *)(p + 256),
                           g = *(v8 *)(p + 320);
                        v8 k0 = f - d * 4.f, k1 = e - b * 4.f, k2 = f - d, k3 = (e - b) * 2.f;
                        m[y][0] = a * 4.f - d * 5.f + f;
                        m[y][1] = k0 + k1;
                        m[y][2] = k0 - k1;
                        m[y][3] = k2 + k3;
                        m[y][4] = k2 - k3;
                        m[y][5] = b * 4.f - e * 5.f + g;
                    }
                    for (int x = 0; x < 6; x++) {
                        v8 a = m[0][x], b = m[1][x], d = m[2][x], e = m[3][x], f = m[4][x], g = m[5][x];
                        v8 k0 = f - d * 4.f, k1 = e - b * 4.f, k2 = f - d, k3 = (e - b) * 2.f;
                        float *o = vb + (x * UPT + t) * 64 + c;
                        long z = 6 * UPT * 64;
                        *(v8 *)o = a * 4.f - d * 5.f + f;
                        *(v8 *)(o + z) = k0 + k1;
                        *(v8 *)(o + 2 * z) = k0 - k1;
                        *(v8 *)(o + 3 * z) = k2 + k3;
                        *(v8 *)(o + 4 * z) = k2 - k3;
                        *(v8 *)(o + 5 * z) = b * 4.f - e * 5.f + g;
                    }
                }
            }
            for (int f = 0; f < 36; f++)
                CAT(gemm, KN)(vb + f * UPT * 64, wt + f * 4096, yb + f * UPT * 64, nt);
            for (int t = 0; t < nt; t++) {  // 输出变换 Aᵀ y A，加偏置，PReLU
                float *d = out + (ty * 4 + 1) * st + ((t0 + t) * 4 + 1) * 64;
                for (int c = 0; c < 64; c += 8) {
                    v8 m[4][6], bi = *(v8 *)(bias + c), sl = slope ? *(v8 *)(slope + c) : (v8){ 0 };
                    for (int x = 0; x < 6; x++) {
                        const float *o = yb + (x * UPT + t) * 64 + c;
                        long z = 6 * UPT * 64;
                        v8 a = *(v8 *)o, p = *(v8 *)(o + z), q = *(v8 *)(o + 2 * z), r = *(v8 *)(o + 3 * z),
                           s = *(v8 *)(o + 4 * z), g = *(v8 *)(o + 5 * z), s0 = p + q, s1 = p - q, r0 = r + s, r1 = r - s;
                        m[0][x] = a + s0 + r0;
                        m[1][x] = s1 + r1 * 2.f;
                        m[2][x] = s0 + r0 * 4.f;
                        m[3][x] = s1 + r1 * 8.f + g;
                    }
                    for (int y = 0; y < 4; y++) {
                        v8 a = m[y][0], p = m[y][1], q = m[y][2], r = m[y][3], s = m[y][4], g = m[y][5], s0 = p + q, s1 = p - q,
                           r0 = r + s, r1 = r - s, e[4];
                        e[0] = a + s0 + r0 + bi;
                        e[1] = s1 + r1 * 2.f + bi;
                        e[2] = s0 + r0 * 4.f + bi;
                        e[3] = s1 + r1 * 8.f + g + bi;
                        for (int x = 0; x < 4; x++) {
                            if (slope) {
                                v8i k = e[x] > 0.f;
                                e[x] = (v8)((k & (v8i)e[x]) | (~k & (v8i)(e[x] * sl)));
                            }
                            *(v8 *)(d + y * st + x * 64 + c) = e[x];
                        }
                    }
                }
            }
        }
}
#undef KT
#undef KN
#undef KR
#undef KV
