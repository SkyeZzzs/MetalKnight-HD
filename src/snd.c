// 声音：音效缓冲混音、CD 音乐（ogg 音轨）、影片伴音、MCI 命令
#include "cpu.h"
#include "sys.h"
#include "host.h"
#include "dx.h"
#include "sdlmin.h"
#include "snd.h"
#include "film.h"
#include "os.h"
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_NO_STDIO
#include "../third_party/stb/stb_vorbis.c"
#undef R
#undef L
#undef C
extern u32 R[16];
extern int mix_vol[2], mix_mute[2], test_mode;
static uint32_t dev;
enum { RATE = 44100 };
static stb_vorbis *mus;
static const s16 *wav;  // WAV 音轨（从光盘映像导入的），直接读文件内容
static long wav_n, wav_p;
static int wav_ch;
static u8 *mus_d;  // 当前音轨的文件内容
static long mus_dn;
static int mus_tr, mus_last, mus_on, paused;
static float mus_frac;
static s16 mbuf[4096 * 2];
static int mb_n, mb_p, mus_rate = 44100;
#define FQ 262144
static float fq[FQ][2];
static volatile u32 fq_r, fq_w;
static int film_on, film_rate;
static double fpos;
static void track_close(void) {
    if (mus)
        stb_vorbis_close(mus);
    if (mus_d)
        os_unmap(mus_d, mus_dn);
    mus = NULL;
    wav = NULL;
    mus_d = NULL;
}
static int wav_open(const u8 *d, long n) {
    if (n < 44 || memcmp(d, "RIFF", 4) || memcmp(d + 8, "WAVE", 4))
        return 0;
    wav_ch = 0;
    for (long p = 12; p + 8 <= n;) {
        u32 k;
        memcpy(&k, d + p + 4, 4);
        if (!memcmp(d + p, "fmt ", 4) && p + 24 <= n) {
            u16 f[8];
            memcpy(f, d + p + 8, 16);
            memcpy(&mus_rate, f + 2, 4);
            if (f[0] != 1 || f[7] != 16 || f[1] < 1 || f[1] > 2 || mus_rate < 8000 || mus_rate > 96000)
                return 0;
            wav_ch = f[1];
        } else if (!memcmp(d + p, "data", 4) && wav_ch) {
            if (k > n - p - 8)
                k = n - p - 8;
            wav = (const s16 *)(d + p + 8);
            wav_n = k / 2 / wav_ch;
            wav_p = 0;
            return 1;
        }
        if (k > n)
            break;
        p += 8 + k + (k & 1);
    }
    return 0;
}
static int track_open(int t) {
    char n[64];
    track_close();
    for (int i = 0; i < 2 && !mus_d; i++) {
        snprintf(n, 64, "music/Track%02d.%s", t, i ? "wav" : "ogg");
        mus_d = host_res(n, &mus_dn);
        if (!mus_d)
            continue;
        int e, ok = i ? wav_open(mus_d, mus_dn) : (mus = stb_vorbis_open_memory(mus_d, mus_dn, &e, NULL)) != NULL;
        if (!ok)
            track_close();
    }
    if (!mus_d)
        return 0;
    if (mus)
        mus_rate = stb_vorbis_get_info(mus).sample_rate;
    mus_tr = t;
    mb_n = mb_p = 0;
    return 1;
}
static int mus_fill(void) {  // 再取一段音乐放进 mbuf，返回帧数
    if (mus)
        return stb_vorbis_get_samples_short_interleaved(mus, 2, mbuf, 8192);
    if (!wav)
        return 0;
    int n = wav_n - wav_p < 4096 ? (int)(wav_n - wav_p) : 4096;
    for (int i = 0; i < n; i++, wav_p++) {
        mbuf[2 * i] = wav[wav_p * wav_ch];
        mbuf[2 * i + 1] = wav[wav_p * wav_ch + wav_ch - 1];
    }
    return n;
}
static int mus_get(float *l, float *r) {
    while (mb_p >= mb_n) {
        mb_n = mus_fill();
        mb_p = 0;
        if (mb_n <= 0) {
            if (mus_tr < mus_last && track_open(mus_tr + 1))
                continue;
            mus_on = 0;
            track_close();
            return 0;
        }
    }
    *l = mbuf[2 * mb_p] / 32768.f;
    *r = mbuf[2 * mb_p + 1] / 32768.f;
    return 1;
}
static float volf(s32 v) {
    return v <= -10000 ? 0 : powf(10.f, v / 2000.f);
}
static void cb(void *u, uint8_t *out, int bytes) {
    int n = bytes / 8;
    float *o = (float *)out;
    memset(o, 0, bytes);
    if (paused)
        return;
    float vs = mix_mute[1] ? 0 : mix_vol[1] / 65535.f, vm = mix_mute[0] ? 0 : mix_vol[0] / 65535.f;
    for (int i = 1; i < 2048; i++) {
        SBuf *b = &sb[i];
        if (!b->used || !b->play || !b->ch || !b->bits)
            continue;
        float v = volf(b->vol) * vs * .8f, l = v, r = v;
        if (b->pan < 0)
            r *= volf(b->pan);
        else if (b->pan > 0)
            l *= volf(-b->pan);
        int fr = b->n / (b->ch * b->bits / 8);
        double st = b->freq / (double)RATE;
        for (int k = 0; k < n; k++) {
            int p = (int)b->pos;
            if (p >= fr) {
                if (b->loop && fr) {
                    b->pos -= fr;
                    p = (int)b->pos;
                    if (p >= fr) {
                        b->pos = 0;
                        p = 0;
                    }
                } else {
                    b->play = 0;
                    b->pos = 0;
                    break;
                }
            }
            float f = b->pos - p, s[2];
            int q = p + 1 < fr ? p + 1 : b->loop ? 0 : p;
            for (int c = 0; c < 2; c++) {
                int cc = b->ch == 2 ? c : 0;
                float x, y;
                if (b->bits == 16) {
                    s16 *d = PTR(b->mem);
                    x = d[p * b->ch + cc] / 32768.f;
                    y = d[q * b->ch + cc] / 32768.f;
                } else {
                    u8 *d = PTR(b->mem);
                    x = (d[p * b->ch + cc] - 128) / 128.f;
                    y = (d[q * b->ch + cc] - 128) / 128.f;
                }
                s[c] = x + (y - x) * f;
            }
            o[2 * k] += s[0] * l;
            o[2 * k + 1] += s[1] * r;
            b->pos += st;
        }
    }
    if (mus_on && !film_on)
        for (int k = 0; k < n; k++) {
            float l, r;
            if (!mus_get(&l, &r))
                break;
            o[2 * k] += l * vm * .8f;
            o[2 * k + 1] += r * vm * .8f;
            mus_frac += mus_rate / (float)RATE;
            while (mus_frac >= 1) {
                mus_frac -= 1;
                mb_p++;
            }
        }
    if (film_on)
        for (int k = 0; k < n; k++) {
            if (fq_w - fq_r < 2)
                break;
            u32 p = fq_r % FQ;
            o[2 * k] += fq[p][0];
            o[2 * k + 1] += fq[p][1];
            fpos += film_rate / (double)RATE;
            while (fpos >= 1) {
                fpos -= 1;
                if (fq_w != fq_r)
                    fq_r++;
            }
        }
    for (int k = 0; k < 2 * n; k++) {
        float x = o[k];
        o[k] = x > 1 ? 1 : x < -1 ? -1 : x;
    }
}
void snd_init(void) {
    if (test_mode)
        return;
    SDL_AudioSpec w = { 0 }, g;
    w.freq = RATE;
    w.format = 0x8120;
    w.channels = 2;
    w.samples = 1024;
    w.callback = cb;
    dev = SDL_OpenAudioDevice(NULL, 0, &w, &g, 0);
    h_log("audio device %u %s\n", dev, dev ? "" : SDL_GetError());
    if (dev)
        SDL_PauseAudioDevice(dev, 0);
}
void snd_stop(void) {
    if (dev)
        SDL_CloseAudioDevice(dev);
    dev = 0;
}
void snd_pause(int p) {
    paused = p;
}
void snd_film(Film *f) {
    if (dev)
        SDL_LockAudioDevice(dev);
    film_on = f != NULL;
    film_rate = f && f->rate ? f->rate : RATE;
    fq_r = fq_w = 0;
    fpos = 0;
    if (dev)
        SDL_UnlockAudioDevice(dev);
    if (f)
        snd_film_pump(f);
}
void snd_film_pump(Film *f) {
    static float b[2304][2];
    while (fq_w - fq_r < (u32)film_rate / 2 + 2304 && fq_w - fq_r < FQ - 2400) {
        int n = film_sound(f, b, 2304);
        if (n < 1)
            break;
        for (int i = 0; i < n; i++) {
            fq[fq_w % FQ][0] = b[i][0];
            fq[fq_w % FQ][1] = b[i][1];
            fq_w++;
        }
    }
}
int snd_mciSendString(void) {
    char *c = S(ARG(0)), b[260];
    int i;
    for (i = 0; c[i] && i < 259; i++)
        b[i] = c[i] >= 'A' && c[i] <= 'Z' ? c[i] + 32 : c[i];
    b[i] = 0;
    u32 ret = ARG(1), rn = ARG(2);
    if (ret && rn)
        R8(ret) = 0;
    static char film[64];
    u32 rv = 0;
    if (log_on && !strstr(b, "status"))
        h_log("MCI %s\n", c);
    if (dev)
        SDL_LockAudioDevice(dev);
    if (!strncmp(b, "open", 4) && strstr(b, ".avi")) {
        char *e = strstr(b, ".avi"), *p = e;
        while (p > b && p[-1] != '\\' && p[-1] != '/' && p[-1] != ' ')
            p--;
        snprintf(film, 64, "%.*s", (int)(e - p + 4), p);
    } else if (!strncmp(b, "play movie", 10)) {
        mus_on = 0;
        if (dev)
            SDL_UnlockAudioDevice(dev);
        film_play(film);
        if (dev)
            SDL_LockAudioDevice(dev);
    } else if (!strncmp(b, "play cdaudio", 12)) {
        int f = 0, t = 0;
        char *p = strstr(b, "from");
        if (p)
            f = atoi(p + 5);
        p = strstr(b, " to ");
        if (p)
            t = atoi(p + 4);
        mus_last = t ? t - 1 : 99;
        if (mus_last < f)
            mus_last = f;
        mus_on = track_open(f);
        if (log_on)
            h_log("music track %d..%d %s\n", f, mus_last, mus_on ? "ok" : "missing");
    } else if (!strncmp(b, "stop cdaudio", 12) || !strncmp(b, "close cdaudio", 13))
        mus_on = 0;
    else if (strstr(b, "status") && ret) {
        strcpy(S(ret), mus_on ? "playing" : "stopped");
    }
    if (dev)
        SDL_UnlockAudioDevice(dev);
    R[EAX] = rv;
    return 4;
}
