// 机器的实时三维绘制：部件网格 + 程序化步态（逆向运动学）+ 平面投影阴影
#include "cpu.h"
#include "sys.h"
#include "host.h"
#include "gfx.h"
#include "pak.h"
typedef struct {
    float p[3];
    s8 n[4];
    u8 c[4], m[4];
} Vx;
enum { MAXP = 32 };
typedef struct {
    float h[3], k[3], a[3], ph;
} Leg;  // 静止姿态的髋、膝、踝；相位
typedef struct {
    int ok, ni, np, nl, kind;
    GLuint vao, vbo, ebo;
    float info[8];
    Leg lg[8];
    float piv[MAXP][4];
} Mesh;  // kind 0 静止 1 步行 2 轮 3 履带 4 飞行
static struct {
    int id;
    Mesh m;
} ms[96];
static int nms;
static GLuint pr, spr;
static GLint u[16], su[8];
extern const u8 team_ramp[8][8][3];
typedef float M4[16];
static void m_id(float *m) {
    memset(m, 0, 64);
    m[0] = m[5] = m[10] = m[15] = 1;
}
static void m_mul(float *o, const float *a, const float *b) {
    float r[16];
    for (int c = 0; c < 4; c++)
        for (int i = 0; i < 4; i++)
            r[c * 4 + i] = a[i] * b[c * 4] + a[4 + i] * b[c * 4 + 1] + a[8 + i] * b[c * 4 + 2] + a[12 + i] * b[c * 4 + 3];
    memcpy(o, r, 64);
}
static void m_rot(float *m, const float *ax, float a) {
    float x = ax[0], y = ax[1], z = ax[2], c = cosf(a), s = sinf(a), t = 1 - c;
    m_id(m);
    m[0] = t * x * x + c;
    m[1] = t * x * y + s * z;
    m[2] = t * x * z - s * y;
    m[4] = t * x * y - s * z;
    m[5] = t * y * y + c;
    m[6] = t * y * z + s * x;
    m[8] = t * x * z + s * y;
    m[9] = t * y * z - s * x;
    m[10] = t * z * z + c;
}
static void m_tr(float *m, float x, float y, float z) {
    m_id(m);
    m[12] = x;
    m[13] = y;
    m[14] = z;
}
static float v_len(const float *a) {
    return sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
}
static void m_arc(float *m, const float *a, const float *b) {
    float la = v_len(a), lb = v_len(b), d = (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / (la * lb + 1e-9f);
    float x[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
    float l = v_len(x);
    if (l < 1e-6f) {
        m_id(m);
        return;
    }
    for (int i = 0; i < 3; i++)
        x[i] /= l;
    m_rot(m, x, acosf(d > 1 ? 1 : d < -1 ? -1 : d));
}
static void place(float *o, const float *rot, const float *from, const float *to) {
    float t[16], q[16];
    m_tr(t, -from[0], -from[1], -from[2]);
    m_mul(q, rot, t);
    m_tr(t, to[0], to[1], to[2]);
    m_mul(o, t, q);
}
static void upload(Mesh *m, const Vx *v, int nv, const u32 *ix, int ni) {
    glGenVertexArrays(1, &m->vao);
    glBindVertexArray(m->vao);
    glGenBuffers(1, &m->vbo);
    glBindBuffer(GL_ARRAY_BUFFER, m->vbo);
    glBufferData(GL_ARRAY_BUFFER, nv * sizeof(Vx), v, GL_STATIC_DRAW);
    glGenBuffers(1, &m->ebo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m->ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, ni * 4, ix, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, 0, sizeof(Vx), 0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, 0x1400, 1, sizeof(Vx), (void *)12);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, 1, sizeof(Vx), (void *)16);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, 0, sizeof(Vx), (void *)20);
    glBindVertexArray(0);
    m->ni = ni;
    m->ok = 1;
}
static void box(Vx *v, u32 *ix, int *nv, int *ni, float x0, float y0, float z0, float x1, float y1, float z1, int r, int g, int b,
                int team, int piece) {
    static const s8 N[6][3] = { { 127, 0, 0 }, { -127, 0, 0 }, { 0, 127, 0 }, { 0, -127, 0 }, { 0, 0, 127 }, { 0, 0, -127 } };
    for (int f = 0; f < 6; f++) {
        int a = f / 2, s = !(f & 1), b0 = *nv;
        for (int k = 0; k < 4; k++) {
            float p[3], lo[3] = { x0, y0, z0 }, hi[3] = { x1, y1, z1 };
            int i1 = (a + 1) % 3, i2 = (a + 2) % 3;
            p[a] = s ? hi[a] : lo[a];
            p[i1] = (k == 1 || k == 2) ? hi[i1] : lo[i1];
            p[i2] = k >= 2 ? hi[i2] : lo[i2];
            Vx *q = &v[(*nv)++];
            memcpy(q->p, p, 12);
            q->n[0] = N[f][0];
            q->n[1] = N[f][1];
            q->n[2] = N[f][2];
            q->n[3] = 0;
            q->c[0] = r;
            q->c[1] = g;
            q->c[2] = b;
            q->c[3] = team;
            q->m[0] = 120;
            q->m[1] = 110;
            q->m[2] = 220;
            q->m[3] = piece;
        }
        static const int T[2][6] = { { 0, 1, 2, 0, 2, 3 }, { 0, 2, 1, 0, 3, 2 } };
        for (int k = 0; k < 6; k++)
            ix[(*ni)++] = b0 + T[!s][k];
    }
}
static Mesh *mesh(int id) {
    for (int i = 0; i < nms; i++)
        if (ms[i].id == id)
            return &ms[i].m;
    if (nms == 96)
        return &ms[0].m;
    ms[nms].id = id;
    Mesh *m = &ms[nms++].m;
    memset(m, 0, sizeof *m);
    char n[32];
    snprintf(n, 32, "m/%d", id);
    long l;
    u8 *z = NULL;
    if (getenv("MESHDIR")) {
        char fn[300];
        snprintf(fn, 300, "%s/%d", getenv("MESHDIR"), id);
        z = host_res(fn, &l);
    }
    if (!z)
        z = pak_get(n, &l);
    if (z) {
        u32 *h = (u32 *)z;
        int nv = h[1], ni = h[2];
        m->np = h[3];
        m->nl = h[4];
        m->kind = h[5];
        float *f = (float *)(z + 32);
        memcpy(m->info, f, 32);
        f += 8;
        memcpy(m->piv, f, m->np * 16);
        f += m->np * 4;
        memcpy(m->lg, f, m->nl * sizeof(Leg));
        f += m->nl * 10;
        upload(m, (Vx *)f, nv, (u32 *)((u8 *)f + nv * sizeof(Vx)), ni);
        return m;
    }
    static Vx v[2048];
    static u32 ix[4096];
    int nv = 0, ni = 0;
    m->np = 1;
    if (id < 7000) {
        box(v, ix, &nv, &ni, -8, -9, 0, 8, -4, 12, 120, 110, 90, 0, 0);
        box(v, ix, &nv, &ni, -8, 4, 0, 8, 9, 12, 120, 110, 90, 0, 0);
        m->info[0] = 12;
    } else if (id < 8000) {
        box(v, ix, &nv, &ni, -9, -7, -4, 9, 7, 5, 110, 110, 110, 255, 0);
        m->info[0] = 5;
    } else {
        box(v, ix, &nv, &ni, -4, -10, 0, 14, -7, 3, 90, 90, 95, 0, 0);
        box(v, ix, &nv, &ni, -4, 7, 0, 14, 10, 3, 90, 90, 95, 0, 0);
    }
    upload(m, v, nv, ix, ni);
    h_log("placeholder mesh %d\n", id);
    return m;
}
#define VSH                                                                                                                      \
    "uniform mat4 pc[32]; uniform mat4 mw; uniform vec4 vw; uniform vec4 mp; in vec3 a0; in vec4 a1; in vec4 a2; in vec4 a3;\n"
// 太阳方向（指向太阳）；世界坐标：X 东，Y 北，Z 上；屏幕 y = -(Y+Z)*0.70711
static const float SUN[3] = { -.5735f, -.3885f, .7215f };
static GLuint sm_t, sm_f, zpr;
static GLint zu[6];
int sm_n = 3072;
static float lm[16], wc[3];
void mech_init(void) {
    pr = gl_prog(
        "mech",
        VSH
        "uniform vec2 ds; uniform vec3 wp; uniform mat4 lm; out vec3 wn; out vec3 lp; out vec4 c; out vec4 mt; out vec3 rel; out "
        "vec3 sc; void main(){ int p=int(a3.w); mat4 m=mw*pc[p]; vec4 w=m*vec4(a0,1); rel=w.xyz; wn=mat3(m)*a1.xyz; "
        "lp=a0+vec3(float(p)*7.3); c=a2; mt=a3/255.; float sx=mp.x+w.x, sy=mp.y-(w.y+w.z+mp.z)*.70711; float "
        "d=w.y*.70711-w.z*.70711; gl_Position=vec4((sx-vw.x)/vw.z*2.-1.,1.-(sy-vw.y)/vw.w*2.,ds.x+clamp(d/140.,-1.,1.)*ds.y,1); "
        "sc=(lm*vec4(wp+w.xyz+normalize(wn)*.45,1)).xyz*.5+.5; }",
        "uniform vec3 tr[8]; uniform sampler2D dt; uniform sampler2DShadow sm; uniform vec4 fx; uniform float si; in vec3 wn; in "
        "vec3 lp; in vec4 c; in vec4 mt; in vec3 rel; in vec3 sc; out vec4 o;\n"
        "vec3 ramp(float t){ t=clamp(t,0.,6.99); int i=int(t); return mix(tr[i],tr[i+1],t-float(i)); }\n"
        "vec3 lin(vec3 x){ return x*x*(x*.31+.69); }\n"
        "float shd(){ float s=0.; for(int y=-1;y<=1;y++) for(int x=-1;x<=1;x++) "
        "s+=texture(sm,vec3(sc.xy+vec2(x,y)*si*1.2,sc.z-.0012)); return s/9.; }\n"
        "void main(){ vec3 N=normalize(wn); vec3 V=vec3(0,-.70711,.70711); vec3 S=vec3(-.5735,-.3885,.7215); float ao=mt.z; bool "
        "em=mt.x>.99&&mt.y<.002; float metal=min(mt.x,1.), rough=clamp(mt.y,.08,1.);\n"
        " vec3 an=abs(N); vec4 n1=an.z>.6?texture(dt,lp.xy/23.):an.y>an.x?texture(dt,lp.xz/23.):texture(dt,lp.yz/23.); vec4 "
        "n2=an.z>.6?texture(dt,lp.xy/7.1):an.y>an.x?texture(dt,lp.xz/7.1):texture(dt,lp.yz/7.1);\n"
        " vec3 base=lin(c.rgb); float gv=dot(c.rgb,vec3(.33)); vec3 tm=lin(ramp(3.95-(gv-.4)*5.4)); "
        "tm=mix(tm,vec3(dot(tm,vec3(.33))),.14); base=mix(base,tm*1.10,c.a); float "
        "grime=smoothstep(.50,.80,n1.a*.55+n2.r*.35+(1.-ao)*.42); base*=mix(1.,.55,grime*.8); "
        "base=mix(base,vec3(.115,.075,.048),grime*.20+smoothstep(6.,0.,rel.z)*.28); base*=.88+.24*n2.r; "
        "rough=clamp(rough+(n1.r-.5)*.30+grime*.2,.10,1.);\n"
        " float nl=max(dot(N,S),0.); vec3 H=normalize(S+V); float nh=max(dot(N,H),0.), nv=max(dot(N,V),.05), "
        "vh=max(dot(V,H),0.); float a=rough*rough; float D=a*a/(3.14159*pow(nh*nh*(a*a-1.)+1.,2.)); float "
        "k=(rough+1.)*(rough+1.)/8.; float G=(nl/(nl*(1.-k)+k))*(nv/(nv*(1.-k)+k)); vec3 F0=mix(vec3(.04),base,metal); vec3 "
        "F=F0+(1.-F0)*pow(1.-vh,5.);\n"
        " float sha=nl>0.?shd():0.; sha*=smoothstep(.0,.35,ao); vec3 sun=vec3(1.0,.93,.80)*4.1*sha; vec3 "
        "dif=base*(1.-metal*.62); vec3 col=(dif/3.14159*(1.-F)+F*min(D*G/(4.*nl*nv+.02),7.))*nl*sun;\n"
        " float up=N.z*.5+.5; vec3 sky=mix(vec3(.24,.18,.13),vec3(.56,.64,.76),up); col+=dif*sky*ao*.60; vec3 R=reflect(-V,N); "
        "float rz=R.z*.5+.5; vec3 "
        "env=mix(vec3(.12,.09,.065),vec3(.66,.74,.86),smoothstep(.35,.95,rz))+vec3(1.4,1.25,1.)*pow(max(dot(R,S),0.),mix(40.,6.,"
        "rough))*(.25+.75*sha); vec3 Fr=F0+(max(vec3(1.-rough),F0)-F0)*pow(1.-nv,5.); col+=env*Fr*ao*(1.-rough*.45);\n"
        " col+=vec3(.9,.95,1.)*pow(1.-nv,3.)*.10*ao; if(em) col=c.rgb*c.rgb*2.6; col+=fx.rgb*fx.a; col=col*1.06; "
        "col=col*(col*2.51+.03)/(col*(col*2.43+.59)+.14); o=vec4(pow(clamp(col,0.,1.),vec3(1./2.2)),1); }");
    const char *nm[] = { "pc", "mw", "vw", "mp", "ds", "tr", "dt", "fx", "sm", "si", "wp", "lm" };
    for (int i = 0; i < 12; i++)
        u[i] = glGetUniformLocation(pr, nm[i]);
    spr = gl_prog(
        "mechshadow",
        VSH
        "void main(){ int p=int(a3.w); vec4 w=mw*pc[p]*vec4(a0,1); float z=max(w.z+mp.z,0.); float gx=w.x+z*.795, gy=w.y+z*.538; "
        "float sx=mp.x+gx, sy=mp.y-gy*.70711; gl_Position=vec4((sx-vw.x)/vw.z*2.-1.,1.-(sy-vw.y)/vw.w*2.,0,1); }",
        "out vec4 o; void main(){ o=vec4(1); }");
    for (int i = 0; i < 4; i++)
        su[i] = glGetUniformLocation(spr, nm[i]);
    zpr = gl_prog("mechdepth",
                  VSH "uniform vec3 wp; uniform mat4 lm; void main(){ int p=int(a3.w); vec4 w=mw*pc[p]*vec4(a0,1); "
                      "gl_Position=lm*vec4(wp+w.xyz,1); }",
                  "void main(){}");
    for (int i = 0; i < 2; i++)
        zu[i] = glGetUniformLocation(zpr, nm[i]);
    zu[2] = glGetUniformLocation(zpr, "wp");
    zu[3] = glGetUniformLocation(zpr, "lm");
    glGenTextures(1, &sm_t);
    glBindTexture(GL_TEXTURE_2D, sm_t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, sm_n, sm_n, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, 0x884C, 0x884E);
    glTexParameteri(GL_TEXTURE_2D, 0x884D, 0x0203);
    glGenFramebuffers(1, &sm_f);
    glBindFramebuffer(GL_FRAMEBUFFER, sm_f);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, sm_t, 0);
    glDrawBuffer(0);
    glReadBuffer(0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        die("shadow framebuffer");
}
static M4 pcs[MAXP];
static void pose_leg(Mesh *m, const Mech *q, float *bob, float *roll) {
    for (int i = 0; i < m->np; i++)
        m_id(pcs[i]);
    *bob = 0;
    *roll = 0;
    float amp = q->flash;
    if (m->kind == 1 && m->nl) {
        float stride = m->info[1] > 1 ? m->info[1] : 22, lift = m->info[2] > 0 ? m->info[2] : 4, ph = q->phase / stride;
        *bob = fabsf(sinf(ph * 6.2831853f)) * amp * m->info[3] - amp * m->info[3] * .5f;
        *roll = sinf(ph * 6.2831853f) * amp * .035f;
        float bz[3] = { 0, 0, *bob };
        m_tr(pcs[0], 0, 0, *bob);
        for (int i = 0; i < m->nl; i++) {
            Leg *g = &m->lg[i];
            float t = ph + g->ph;
            t -= floorf(t);
            float duty = m->nl > 2 ? .62f : .56f, fx, fz;
            if (t < duty) {
                fx = .5f - t / duty;
                fz = 0;
            } else {
                float s = (t - duty) / (1 - duty);
                float e = s * s * (3 - 2 * s);
                fx = -.5f + e;
                fz = sinf(s * 3.14159265f);
            }
            fx *= stride * duty * amp;
            fz *= lift * amp;
            float T[3] = { g->a[0] + fx, g->a[1], g->a[2] + fz }, H[3] = { g->h[0], g->h[1], g->h[2] + bz[2] };
            float r1[3], r2[3], d[3];
            for (int k = 0; k < 3; k++) {
                r1[k] = g->k[k] - g->h[k];
                r2[k] = g->a[k] - g->k[k];
                d[k] = T[k] - H[k];
            }
            float l1 = v_len(r1), l2 = v_len(r2), D = v_len(d);
            if (D > (l1 + l2) * .999f) {
                float s = (l1 + l2) * .999f / D;
                for (int k = 0; k < 3; k++) {
                    d[k] *= s;
                    T[k] = H[k] + d[k];
                }
                D = (l1 + l2) * .999f;
            }
            for (int k = 0; k < 3; k++)
                d[k] /= D;
            float x = (l1 * l1 - l2 * l2 + D * D) / (2 * D), y = sqrtf(l1 * l1 - x * x > 0 ? l1 * l1 - x * x : 0);
            float pd = r1[0] * d[0] + r1[1] * d[1] + r1[2] * d[2], P[3];
            for (int k = 0; k < 3; k++)
                P[k] = r1[k] - pd * d[k];
            float pl = v_len(P);
            if (pl < 1e-4f) {
                P[0] = 1;
                P[1] = P[2] = 0;
                pl = 1;
            }
            float K[3], n1[3], n2[3];
            for (int k = 0; k < 3; k++) {
                K[k] = H[k] + d[k] * x + P[k] / pl * y;
                n1[k] = K[k] - H[k];
                n2[k] = T[k] - K[k];
            }
            float R[16];
            m_arc(R, r1, n1);
            place(pcs[1 + 3 * i], R, g->h, H);
            m_arc(R, r2, n2);
            place(pcs[2 + 3 * i], R, g->k, K);
            float tilt = t >= duty ? sinf((t - duty) / (1 - duty) * 6.2831853f) * .35f * amp : 0;
            float ay[3] = { 0, 1, 0 };
            m_rot(R, ay, tilt);
            place(pcs[3 + 3 * i], R, g->a, T);
        }
    } else if (m->kind == 3) {
        float ay[3] = { 0, 1, 0 };
        float f = q->phase / 2.4f;
        f -= floorf(f);
        int on = (int)(f * 4) & 3;
        for (int i = 1; i < m->np; i++) {
            if (i <= 4) {
                if (i - 1 != on) {
                    memset(pcs[i], 0, 64);
                    pcs[i][15] = 1;
                    pcs[i][14] = -500;
                }
                continue;
            }
            float R[16];
            if (m->piv[i][3] > 0) {
                m_rot(R, ay, q->phase / m->piv[i][3]);
                place(pcs[i], R, m->piv[i], m->piv[i]);
            }
        }
        *bob = sinf(q->phase * .9f) * .15f * amp;
    } else if (m->kind == 2 || m->kind == 4) {
        float ay[3] = { 0, 1, 0 }, az[3] = { 0, 0, 1 };
        for (int i = 1; i < m->np; i++) {
            float R[16];
            if (m->piv[i][3] == 0)
                continue;
            if (m->piv[i][3] > 0)
                m_rot(R, ay, q->phase / m->piv[i][3]);
            else
                m_rot(R, az, (float)now_s * -m->piv[i][3]);
            place(pcs[i], R, m->piv[i], m->piv[i]);
        }
        if (m->kind == 2)
            *bob = sinf(q->phase * .7f) * .25f * amp;
        else
            *bob = sinf((float)now_s * 2.1f + q->x * .1f) * .8f;
        for (int i = 0; i < m->np && m->kind == 4; i++)
            pcs[i][14] += *bob;
    }
}
static void draw_mesh(Mesh *m, GLint up, GLint um, const float *mw) {
    glUniformMatrix4fv(um, 1, 0, mw);
    glUniformMatrix4fv(up, m->np, 0, pcs[0]);
    glBindVertexArray(m->vao);
    glDrawElements(GL_TRIANGLES, m->ni, GL_UNSIGNED_INT, 0);
}
static void spin_parts(Mesh *m, float spin) {
    float az[3] = { 0, 0, 1 }, bx[3] = { 1, 0, 0 };
    for (int i = 0; i < m->np; i++) {
        m_id(pcs[i]);
        if (!i || m->piv[i][3] == 0)
            continue;
        float R[16];
        if (m->piv[i][3] < 0)
            m_rot(R, az, (float)now_s * -m->piv[i][3]);
        else
            m_rot(R, bx, spin);
        place(pcs[i], R, m->piv[i], m->piv[i]);
    }
}
static float leg_h(int leg) {
    return leg ? mesh(leg)->info[0] : 0;
}
static void draw_parts(const Mech *q, GLint up, GLint um,
                       void (*set)(int)) {  // 腿 → 身 → 武器；缺哪个部件就跳过（肖像图单独画部件时用）
    float bob = 0, roll = 0, az[3] = { 0, 0, 1 }, mw[16], t[16], r[16], a[16];
    Mesh *L = q->leg ? mesh(q->leg) : NULL;
    if (L) {
        pose_leg(L, q, &bob, &roll);
        m_rot(mw, az, q->yaw);
        draw_mesh(L, up, um, mw);
    }
    float ax[3] = { cosf(q->yaw), sinf(q->yaw), 0 }, ox = L ? L->info[4] : 0, h = L ? L->info[0] + bob : 0, X = ox * ax[0],
          Y = ox * ax[1];
    m_rot(r, ax, roll);
    Mesh *B = q->body ? mesh(q->body) : NULL;
    if (B) {
        m_rot(a, az, q->byaw);
        m_mul(a, r, a);
        m_tr(t, X, Y, h);
        m_mul(mw, t, a);
        spin_parts(B, 0);
        draw_mesh(B, up, um, mw);
    }
    if (!q->weap)
        return;
    Mesh *Wm = mesh(q->weap);
    float upz = B ? B->info[q->mount ? 2 : 0] : 0, fw = B ? B->info[q->mount ? 3 : 1] : 0;
    m_rot(a, az, q->wyaw);
    m_mul(a, r, a);
    m_tr(t, X + fw * cosf(q->byaw), Y + fw * sinf(q->byaw), h + upz);
    m_mul(mw, t, a);
    spin_parts(Wm, q->spin);
    draw_mesh(Wm, up, um, mw);
}
static float v4[4];
float mech_height(int leg) {
    return leg_h(leg);
}
static void wpos(const Mech *q, GLint loc) {
    float gy = q->y + leg_h(q->leg) * .70711f;
    glUniform3f(loc, q->x - wc[0], -gy / .70711f - wc[1], q->alt * 1.41421f);
}
static void mpos(const Mech *q, GLint loc) {
    glUniform4f(loc, q->x, q->y + leg_h(q->leg) * .70711f, q->alt * 1.41421f, 0);
}
// 阴影深度图：以太阳为相机，把视野内所有机器画进深度
void mech_depth(const Mech *me, int n, float sx, float sy, float vw, float vh) {
    if (!n)
        return;  // 视野里没有机甲就不用算阴影
    float cx = sx + vw / 2, cy = -(sy + vh / 2) / .70711f;
    float r[3] = { -SUN[1], SUN[0], 0 }, l = sqrtf(r[0] * r[0] + r[1] * r[1]);
    r[0] /= l;
    r[1] /= l;
    float uu[3] = { SUN[1] * r[2] - SUN[2] * r[1], SUN[2] * r[0] - SUN[0] * r[2], SUN[0] * r[1] - SUN[1] * r[0] };
    float hx = vw / 2 + 60, hy = vh / 2 / .70711f + 60, ex = 0, ey = 0;
    for (int i = 0; i < 8; i++) {
        float X = i & 1 ? hx : -hx, Y = i & 2 ? hy : -hy, Z = i & 4 ? 70 : 0;
        float a = fabsf(X * r[0] + Y * r[1] + Z * r[2]), b = fabsf(X * uu[0] + Y * uu[1] + Z * uu[2]);
        if (a > ex)
            ex = a;
        if (b > ey)
            ey = b;
    }
    float px = 2 * ex / sm_n, py = 2 * ey / sm_n;
    cx = cx;
    wc[0] = cx;
    wc[1] = cy;
    float ez = hx + hy + 80;
    m_id(lm);
    for (int k = 0; k < 3; k++) {
        lm[k * 4] = r[k] / ex;
        lm[k * 4 + 1] = uu[k] / ey;
        lm[k * 4 + 2] = -SUN[k] / ez;
    }
    // 对齐到贴图格，滚动时阴影边缘不闪烁
    float ox = cx * r[0] + cy * r[1], oy = cx * uu[0] + cy * uu[1];
    float fx = ox - floorf(ox / px) * px, fy = oy - floorf(oy / py) * py;
    lm[12] = fx / ex;
    lm[13] = fy / ey;
    glBindFramebuffer(GL_FRAMEBUFFER, sm_f);
    glViewport(0, 0, sm_n, sm_n);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(1);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_BLEND);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.6f, 3.f);
    glUseProgram(zpr);
    glUniformMatrix4fv(zu[3], 1, 0, lm);
    for (int i = 0; i < n; i++) {
        wpos(&me[i], zu[2]);
        draw_parts(&me[i], zu[0], zu[1], NULL);
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
}
void mech_sm(int n) {
    sm_n = n;
    glBindTexture(GL_TEXTURE_2D, sm_t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, n, n, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
}
void mech_begin(float sx, float sy, float vw, float vh) {
    v4[0] = sx;
    v4[1] = sy;
    v4[2] = vw;
    v4[3] = vh;
}
void mech_one(const Mech *q, int k, int n) {
    glUseProgram(pr);
    glUniform4f(u[2], v4[0], v4[1], v4[2], v4[3]);
    mpos(q, u[3]);
    wpos(q, u[10]);
    glUniformMatrix4fv(u[11], 1, 0, lm);
    float sl = 2.f / (n + 1);
    glUniform2f(u[4], 1 - sl * (k + 1), sl * .48f);
    float tr[24];
    for (int i = 0; i < 8; i++)
        for (int c = 0; c < 3; c++)
            tr[3 * i + c] = team_ramp[q->col & 7][i][c] / 255.f;
    glUniform3fv(u[5], 8, tr);
    extern GLuint scene_detail(void);
    glActiveTexture(GL_TEXTURE0 + 1);
    glBindTexture(GL_TEXTURE_2D, sm_t);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, scene_detail());
    glUniform1i(u[6], 0);
    glUniform1i(u[8], 1);
    glUniform1f(u[9], 1.f / sm_n);
    glUniform4f(u[7], q->tint[0], q->tint[1], q->tint[2], q->tint[3]);
    glDisable(GL_BLEND);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(1);
    draw_parts(q, u[0], u[1], NULL);
}
void mech_shadow(const Mech *m, int n, float sx, float sy, float vw, float vh, GLuint fbo, int w, int h) {
    if (!n)
        return;
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, w, h);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glUseProgram(spr);
    glUniform4f(su[2], sx, sy, vw, vh);
    for (int i = 0; i < n; i++) {
        mpos(&m[i], su[3]);
        draw_parts(&m[i], su[0], su[1], NULL);
    }
}
