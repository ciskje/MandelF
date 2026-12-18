/* MandelF linux-c v7.9.0 - native X11 viewer (C11, pthreads, no extra deps).
 *
 * Port of the generic-python math (SPEC root AGENTS.md + generic-python/spec.md):
 *  escape z=z*z+c, |z|^2>4; interior cardioid+bulb skip; smooth
 *  nu=it+1-log2(0.5*ln(mag)), t=clip(nu/mi)^0.35, idx=(t*255) truncated;
 *  256-entry LUT from 7x5 stops (np.interp equivalent); auto MI
 *  mi=clamp(2000*(1+log10(1.5/half)),50,50000).
 * View mapping identical to generic-python cpu.py:
 *  x=cx+half*(col-w/2)/(w/2), y=cy+half*(h/w)*(row-h/2)/(h/2).
 *
 * Controls: wheel up/down zoom at cursor (x1/1.43, x0.7); left x0.5 zoom in,
 *  right x2 zoom out; drag pan; +/- MI +-50; a auto toggle (also a visible
 *  Auto checkbox); p palette; 1/2/3/4 AA 1x/2x/4x/8x; s save dialog
 *  (size+AA+PNG/JPG/PPM, tiled render); b benchmark dialog; v zoom video
 *  (ffmpeg with timeout); t match screen aspect; r reset; q/Esc quit
 *  (Esc closes an open menu/popup first).
 * CLI: mandelf [--diag] [--bench [secs]] [--shot out.png|.jpg|.ppm [WxH]]
 *   [--video out.mp4 [frames] [fps] [aa] [WxH] [cx cy half]]
 *
 * Renders run on a worker thread (UI never blocks): progressive display,
 * generation counter, Esc cancels jobs. Zones/favorites are JSON files.
 * Linux-only, CPU only (no GPU backend by design).
 */
#define _POSIX_C_SOURCE 200809L
#include <dirent.h>
#include <dlfcn.h>
#include <stdarg.h>
#include <strings.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/cursorfont.h>
#ifdef __AVX__
#include <immintrin.h>
#include <limits.h>
#endif
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>

#define VERSION "7.9.1"
#ifndef BUILD
#define BUILD 0
#endif
/* Full lineage X.Y.Z.B (SPEC versioning): Display shows X.Y[.Z] (title),
 * About/log/diagnostics show the full number. First release of an X.Y.Z
 * line starts at build 0. */
#define XSTR2(x) #x
#define XSTR(x) XSTR2(x)
#define VERSION_FULL VERSION "." XSTR(BUILD)
#define INIT_W 1280
#define INIT_H 720
#define CX0 -0.5
#define CY0 0.0
#define HALF0 1.5
#define MI0 200
#define MI_AUTO_BASE 2000.0
#define MI_AUTO_MIN 50
#define MI_AUTO_MAX 50000
#define MIN_HALF 1e-12

/* Chrome geometry (menu bar + toolbar on top, status bar at bottom).
 * The fractal maps onto the visible area between them. */
#define MENU_H 28
#define MENU_LH 20
#define TOOL_H 64
#define STATUS_H 22
#define CHROME_TOP (MENU_H + TOOL_H)

/* Modern chrome palette (Adwaita-ish, zero deps): light surfaces, hairline
 * borders, one blue primary action, dark-readable text. */
#define COL_BG 0xFAFAFA
#define COL_BAR 0xEDEDED
#define COL_LINE 0xD5D5D5
#define COL_BTN 0xFFFFFF
#define COL_TXT 0x222222
#define COL_ACCENT 0x3584E4
#define COL_ON_ACCENT 0xFFFFFF
#define COL_DIS_BG 0xEDEDED
#define COL_DIS_TXT 0x8E8E8E

/* 7 palettes x 3 channels x 5 stops at t=0,.25,.5,.75,1 (SPEC 2.4). */
static const char *PAL_NAMES[7] = {"Fire","Ice","Thermal","Ocean","Violet","Desert","Forest"};
static const unsigned char PAL[7][3][5] = {
    {{0,170,255,255,255},{0,20,120,220,255},{0,0,0,90,225}},
    {{0,0,0,130,240},{0,35,130,215,255},{0,110,220,255,255}},
    {{0,75,195,250,252},{0,10,25,135,250},{0,105,85,30,180}},
    {{0,0,0,85,235},{0,40,120,200,250},{0,95,175,225,255}},
    {{60,210,120,0,210},{0,0,40,200,255},{80,190,220,230,255}},
    {{0,95,185,235,255},{0,50,110,190,245},{0,10,40,110,220}},
    {{55,115,95,60,205},{32,78,125,170,235},{12,32,45,70,175}},
};
static unsigned char LUT[7][256][3];
static int LUT_PAL = -1;

/* Palette-only cache: the color lookup normalizes smooth/maxIter upstream
 * (in color_f32/color_f64), so the LUT itself is independent of maxIter
 * (SPEC §2.4 caches by (palette,maxIter); here the pair reduces to palette). */
static void build_lut(int p) {
    if (p == LUT_PAL) return;
    for (int i = 0; i < 256; i++) {
        /* np.linspace(0,1,256)[i] = i/255; np.interp vs stops at 0,.25,.5,.75,1 */
        double t = (double)i / 255.0;
        double seg = t * 4.0;
        int s = (int)seg;
        if (s > 3) s = 3;
        double f = seg - s;
        if (s == 3 && f > 1.0) f = 1.0;
        for (int c = 0; c < 3; c++) {
            double v = PAL[p][c][s] + f * ((double)PAL[p][c][s+1] - (double)PAL[p][c][s]);
            if (v < 0) v = 0;
            if (v > 255) v = 255;
            LUT[p][i][c] = (unsigned char)v;
        }
    }
    LUT_PAL = p;
}

static int auto_mi(double half) {
    if (half < MIN_HALF) half = MIN_HALF;
    double v = MI_AUTO_BASE * (1.0 + log10(HALF0 / half));
    if (v < MI_AUTO_MIN) v = MI_AUTO_MIN;
    if (v > MI_AUTO_MAX) v = MI_AUTO_MAX;
    return (int)v;
}

/* View state */
static double CX = CX0, CY = CY0, HALF = HALF0;
static int MI_MAN = MI0, MI_AUTO_ON = 1, PAL_I = 0, AA = 1, PREC_F32 = 0;
static int JULIA = 0;
static double JCX = -0.7, JCY = 0.27015; /* SPEC default Julia constant */

/* View history (SPEC §5.8): back stack capped at 200, forward cleared
 * on every new navigation. */
typedef struct {
    double cx, cy, half, jcx, jcy;
    int mi_man, mi_auto, aa, pal, f32, jul;
} Zone;
static Zone HIST[200];
static int HN = 0, HP = -1;
static void hist_push(void); /* defined with the settings below */
static int eff_mi(void) { return MI_AUTO_ON ? auto_mi(HALF) : MI_MAN; }

/* Pixel buffer (RGB24) + XImage wrapper */
static int VW = INIT_W, VH = INIT_H;
static unsigned char *FRAME = NULL;

typedef double v4df __attribute__((vector_size(32)));
typedef long long v4di __attribute__((vector_size(32)));
typedef float v8sf __attribute__((vector_size(32)));
typedef int v8si __attribute__((vector_size(32)));

static inline int vec256_all_zero_pd(v4di v) {
#ifdef __AVX__
    return _mm256_testz_pd((__m256d)v, (__m256d)v);
#else
    return !(v[0] | v[1] | v[2] | v[3]);
#endif
}

static inline int vec256_all_zero_ps(v8si v) {
#ifdef __AVX__
    return _mm256_testz_ps((__m256)v, (__m256)v);
#else
    return !(v[0] | v[1] | v[2] | v[3] | v[4] | v[5] | v[6] | v[7]);
#endif
}

typedef struct {
    int y0, y1, next_y, pal, mi, mi_map, aa, f32, jul, scalar;
    double cx, cy, half, jcx, jcy;
    int vy0, vyh;
    int ox, fw; /* tile origin X + full-frame width (tiling §1.5: subsample
                 * positions stay on the global k-times grid) */
    unsigned char *fb;
    int w, h;
} Job;

static inline int is_interior(double px, double py) {
    double q = (px - 0.25) * (px - 0.25) + py * py;
    if (q * (q + (px - 0.25)) <= 0.25 * py * py) return 1;
    double dx = px + 1.0;
    return (dx * dx + py * py <= 0.0625);
}

/* t^0.35 without pow(): log2/exp2 pair is cheaper than pow's range
 * handling and agrees on the LUT index (diag checks max |didx| <= 1). */
static inline double pow035(double t) {
    if (t <= 0.0) return 0.0;
    if (t >= 1.0) return 1.0;
    return exp2(0.35 * log2(t));
}

static inline float pow035f(float t) {
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    return exp2f(0.35f * log2f(t));
}

static inline void color_f64(double mag, int it, double inv_mi,
                             unsigned char (*lut)[3],
                             unsigned char *r, unsigned char *g, unsigned char *bl) {
    if (mag > 0.0) {
        double nu = (double)it + 1.0 - log2(0.5 * log(mag));
        double t = nu * inv_mi;
        if (t < 0.0) t = 0.0;
        if (t > 1.0) t = 1.0;
        t = pow035(t);
        int idx = (int)(t * 255.0);
        if (idx < 0) idx = 0;
        if (idx > 255) idx = 255;
        *r = lut[idx][0]; *g = lut[idx][1]; *bl = lut[idx][2];
    } else {
        *r = *g = *bl = 0;
    }
}

static inline void color_f32(float mag, int it, float inv_mi,
                             unsigned char (*lut)[3],
                             unsigned char *r, unsigned char *g, unsigned char *bl) {
    if (mag > 0.0f) {
        float nu = (float)it + 1.0f - log2f(0.5f * logf(mag));
        float t = nu * inv_mi;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        t = pow035f(t);
        int idx = (int)(t * 255.0f);
        if (idx < 0) idx = 0;
        if (idx > 255) idx = 255;
        *r = lut[idx][0]; *g = lut[idx][1]; *bl = lut[idx][2];
    } else {
        *r = *g = *bl = 0;
    }
}

static inline void escape_block_f64(const double px[4], double py,
                                    int jul, double jcx, double jcy, int mi,
                                    int it_out[4], double mag_out[4]) {
    long long al_arr[4];
    int any = 0;
    for (int i = 0; i < 4; i++) {
        if (!jul && is_interior(px[i], py)) {
            al_arr[i] = 0;
        } else {
            al_arr[i] = -1;
            any = 1;
        }
        it_out[i] = 0;
        mag_out[i] = 0.0;
    }
    if (!any) return;
    v4df vpx = {px[0], px[1], px[2], px[3]};
    v4df vpy = {py, py, py, py};
    v4df fcx = jul ? (v4df){jcx, jcx, jcx, jcx} : vpx;
    v4df fcy = jul ? (v4df){jcy, jcy, jcy, jcy} : vpy;
    v4df zr = jul ? vpx : (v4df){0.0, 0.0, 0.0, 0.0};
    v4df zi = jul ? vpy : (v4df){0.0, 0.0, 0.0, 0.0};
    v4di alive = {al_arr[0], al_arr[1], al_arr[2], al_arr[3]};
    v4di vit = {0, 0, 0, 0};
    v4df vmag = {0.0, 0.0, 0.0, 0.0};
    v4df vfour = {4.0, 4.0, 4.0, 4.0};
    v4df vtwo = {2.0, 2.0, 2.0, 2.0};
    v4df zr2 = zr * zr;
    v4df zi2 = zi * zi;
    for (int k = 0; k < mi; k++) {
        v4df nzr = zr2 - zi2 + fcx;
        v4df nzi = vtwo * zr * zi + fcy;
        zr = nzr;
        zi = nzi;
        zr2 = zr * zr;
        zi2 = zi * zi;
        v4df m2 = zr2 + zi2;
        v4di esc = (m2 > vfour) & alive;
        if (!vec256_all_zero_pd(esc)) {
            long long k1 = k + 1;
            v4di vk1 = {k1, k1, k1, k1};
            vit |= (esc & vk1);
            vmag = (v4df)(((v4di)vmag & ~esc) | ((v4di)m2 & esc));
            alive &= ~esc;
            if (vec256_all_zero_pd(alive)) break;
        }
        if ((k & 15) == 15) {
            /* Mask out escaped lanes periodically so they never overflow to NaN */
            zr = (v4df)((v4di)zr & alive);
            zi = (v4df)((v4di)zi & alive);
            zr2 = (v4df)((v4di)zr2 & alive);
            zi2 = (v4df)((v4di)zi2 & alive);
        }
    }
    for (int i = 0; i < 4; i++) {
        it_out[i] = (int)vit[i];
        mag_out[i] = vmag[i];
    }
}

static inline void escape_block_f32(const double px[8], double py,
                                    int jul, double jcx, double jcy, int mi,
                                    int it_out[8], float mag_out[8]) {
    int al_arr[8];
    float fpx[8];
    int any = 0;
    for (int i = 0; i < 8; i++) {
        fpx[i] = (float)px[i];
        if (!jul && is_interior(px[i], py)) {
            al_arr[i] = 0;
        } else {
            al_arr[i] = -1;
            any = 1;
        }
        it_out[i] = 0;
        mag_out[i] = 0.0f;
    }
    if (!any) return;
    float fy = (float)py, fjx = (float)jcx, fjy = (float)jcy;
    v8sf vpx = {fpx[0], fpx[1], fpx[2], fpx[3], fpx[4], fpx[5], fpx[6], fpx[7]};
    v8sf vpy = {fy, fy, fy, fy, fy, fy, fy, fy};
    v8sf fcx = jul ? (v8sf){fjx, fjx, fjx, fjx, fjx, fjx, fjx, fjx} : vpx;
    v8sf fcy = jul ? (v8sf){fjy, fjy, fjy, fjy, fjy, fjy, fjy, fjy} : vpy;
    v8sf zr = jul ? vpx : (v8sf){0, 0, 0, 0, 0, 0, 0, 0};
    v8sf zi = jul ? vpy : (v8sf){0, 0, 0, 0, 0, 0, 0, 0};
    v8si alive = {al_arr[0], al_arr[1], al_arr[2], al_arr[3],
                  al_arr[4], al_arr[5], al_arr[6], al_arr[7]};
    v8si vit = {0, 0, 0, 0, 0, 0, 0, 0};
    v8sf vmag = {0, 0, 0, 0, 0, 0, 0, 0};
    v8sf vfour = {4.0f, 4.0f, 4.0f, 4.0f, 4.0f, 4.0f, 4.0f, 4.0f};
    v8sf vtwo = {2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f, 2.0f};
    v8sf zr2 = zr * zr;
    v8sf zi2 = zi * zi;
    for (int k = 0; k < mi; k++) {
        v8sf nzr = zr2 - zi2 + fcx;
        v8sf nzi = vtwo * zr * zi + fcy;
        zr = nzr;
        zi = nzi;
        zr2 = zr * zr;
        zi2 = zi * zi;
        v8sf m2 = zr2 + zi2;
        v8si esc = (m2 > vfour) & alive;
        if (!vec256_all_zero_ps(esc)) {
            int k1 = k + 1;
            v8si vk1 = {k1, k1, k1, k1, k1, k1, k1, k1};
            vit |= (esc & vk1);
            vmag = (v8sf)(((v8si)vmag & ~esc) | ((v8si)m2 & esc));
            alive &= ~esc;
            if (vec256_all_zero_ps(alive)) break;
        }
        if ((k & 15) == 15) {
            zr = (v8sf)((v8si)zr & alive);
            zi = (v8sf)((v8si)zi & alive);
            zr2 = (v8sf)((v8si)zr2 & alive);
            zi2 = (v8sf)((v8si)zi2 & alive);
        }
    }
    for (int i = 0; i < 8; i++) {
        it_out[i] = vit[i];
        mag_out[i] = vmag[i];
    }
}

static void render_rows(Job *j) {
    int w = j->w, mi = j->mi, mi_map = j->mi_map, aa = j->aa;
    double cx = j->cx, cy = j->cy, half = j->half;
    int vy0 = j->vy0, vyh = j->vyh;
    if (vyh < 1) vyh = 1;
    /* mapping on the VISIBLE area (chrome strips excluded): view center
     * lands on the visible center. fw/ox extend the same math to tiles:
     * the tile caller passes vy0 = -(global y origin), so buffer rows
     * land on the global grid (tiling invariance, §1.5). */
    double hwx = half, hwy = half * (double)vyh / (double)j->fw;
    double hw2 = (double)j->fw / 2.0;
    double vcy = (double)vy0 + (double)vyh / 2.0, vhh = (double)vyh / 2.0;
    double inv_mi = 1.0 / (double)mi_map;
    float finv_mi = 1.0f / (float)mi_map;
    unsigned char (*lut)[3] = LUT[j->pal];
    int n_aa = aa * aa;
    for (;;) {
        int r0 = __atomic_fetch_add(&j->next_y, 4, __ATOMIC_RELAXED);
        if (r0 >= j->y1) break;
        int r1 = r0 + 4;
        if (r1 > j->y1) r1 = j->y1;
        for (int row = r0; row < r1; row++) {
            int vis = (row >= vy0 && row < vy0 + vyh);
            if (!vis) {
                memset(j->fb + (size_t)row * w * 3, 0, (size_t)w * 3);
                continue;
            }
            int col = 0;
            if (!j->scalar && j->f32) {
                for (; col + 8 <= w; col += 8) {
                    long acc[8][3] = {{0}};
                    for (int sy = 0; sy < aa; sy++) {
                        double gy = (double)row + (aa == 1 ? 0.5 : ((double)sy + 0.5) / aa);
                        double py = cy + hwy * (gy - vcy) / vhh;
                        for (int sx = 0; sx < aa; sx++) {
                            double subx = (aa == 1 ? 0.5 : ((double)sx + 0.5) / aa);
                            double px[8];
                            for (int i = 0; i < 8; i++) {
                                double gx = (double)(j->ox + col + i) + subx;
                                px[i] = cx + hwx * (gx - hw2) / hw2;
                            }
                            int it[8];
                            float mag[8];
                            escape_block_f32(px, py, j->jul, j->jcx, j->jcy, mi, it, mag);
                            for (int i = 0; i < 8; i++) {
                                unsigned char r, g, bl;
                                color_f32(mag[i], it[i], finv_mi, lut, &r, &g, &bl);
                                acc[i][0] += r; acc[i][1] += g; acc[i][2] += bl;
                            }
                        }
                    }
                    unsigned char *dst = j->fb + ((size_t)row * w + col) * 3;
                    for (int i = 0; i < 8; i++) {
                        dst[3*i+0] = (unsigned char)(acc[i][0] / n_aa);
                        dst[3*i+1] = (unsigned char)(acc[i][1] / n_aa);
                        dst[3*i+2] = (unsigned char)(acc[i][2] / n_aa);
                    }
                }
            } else if (!j->scalar) {
                for (; col + 4 <= w; col += 4) {
                    long acc[4][3] = {{0}};
                    for (int sy = 0; sy < aa; sy++) {
                        double gy = (double)row + (aa == 1 ? 0.5 : ((double)sy + 0.5) / aa);
                        double py = cy + hwy * (gy - vcy) / vhh;
                        for (int sx = 0; sx < aa; sx++) {
                            double subx = (aa == 1 ? 0.5 : ((double)sx + 0.5) / aa);
                            double px[4];
                            for (int i = 0; i < 4; i++) {
                                double gx = (double)(j->ox + col + i) + subx;
                                px[i] = cx + hwx * (gx - hw2) / hw2;
                            }
                            int it[4];
                            double mag[4];
                            escape_block_f64(px, py, j->jul, j->jcx, j->jcy, mi, it, mag);
                            for (int i = 0; i < 4; i++) {
                                unsigned char r, g, bl;
                                color_f64(mag[i], it[i], inv_mi, lut, &r, &g, &bl);
                                acc[i][0] += r; acc[i][1] += g; acc[i][2] += bl;
                            }
                        }
                    }
                    unsigned char *dst = j->fb + ((size_t)row * w + col) * 3;
                    for (int i = 0; i < 4; i++) {
                        dst[3*i+0] = (unsigned char)(acc[i][0] / n_aa);
                        dst[3*i+1] = (unsigned char)(acc[i][1] / n_aa);
                        dst[3*i+2] = (unsigned char)(acc[i][2] / n_aa);
                    }
                }
            }
            /* Scalar tail for remaining columns */
            for (; col < w; col++) {
                unsigned char *dst = j->fb + ((size_t)row * w + col) * 3;
                long acc[3] = {0,0,0};
                for (int sy = 0; sy < aa; sy++) for (int sx = 0; sx < aa; sx++) {
                    double gx = (double)(j->ox + col) + (aa == 1 ? 0.5 : ((double)sx + 0.5) / aa);
                    double gy = (double)row + (aa == 1 ? 0.5 : ((double)sy + 0.5) / aa);
                    double px = cx + hwx * (gx - hw2) / hw2;
                    double py = cy + hwy * (gy - vcy) / vhh;
                    int inside = (!j->jul && is_interior(px, py));
                    unsigned char r = 0, g = 0, bl = 0;
                    if (!inside && j->f32) {
                        float fx = (float)px, fy = (float)py;
                        float fcx = j->jul ? (float)j->jcx : fx;
                        float fcy = j->jul ? (float)j->jcy : fy;
                        float zr = j->jul ? fx : 0.0f;
                        float zi = j->jul ? fy : 0.0f;
                        int it = 0;
                        float mag = 0.0f;
                        for (int k = 0; k < mi; k++) {
                            float nzr = zr * zr - zi * zi + fcx;
                            float nzi = 2.0f * zr * zi + fcy;
                            zr = nzr; zi = nzi;
                            float m2 = zr * zr + zi * zi;
                            if (m2 > 4.0f) { it = k + 1; mag = m2; break; }
                        }
                        color_f32(mag, it, finv_mi, lut, &r, &g, &bl);
                    } else if (!inside) {
                        double ccx = j->jul ? j->jcx : px;
                        double ccy = j->jul ? j->jcy : py;
                        double zr = j->jul ? px : 0, zi = j->jul ? py : 0;
                        int it = 0; double mag = 0;
                        for (int k = 0; k < mi; k++) {
                            double nzr = zr*zr - zi*zi + ccx;
                            double nzi = 2.0*zr*zi + ccy;
                            zr = nzr; zi = nzi;
                            double m2 = zr*zr + zi*zi;
                            if (m2 > 4.0) { it = k + 1; mag = m2; break; }
                        }
                        color_f64(mag, it, inv_mi, lut, &r, &g, &bl);
                    }
                    acc[0] += r; acc[1] += g; acc[2] += bl;
                }
                dst[0] = (unsigned char)(acc[0] / n_aa);
                dst[1] = (unsigned char)(acc[1] / n_aa);
                dst[2] = (unsigned char)(acc[2] / n_aa);
            }
        }
    }
}

static void *worker(void *a) { render_rows((Job*)a); return NULL; }

static int ncpu(void) {
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    if (n < 1) n = 1;
    if (n > 256) n = 256;
    return (int)n;
}

/* Render rows [y0,y1) with N threads sharing a dynamic atomic row counter
 * (work-stealing in 4-row chunks balances heavy interior rows across cores). */
static void render_slice(unsigned char *fb, int w, int h,
                         double cx, double cy, double half,
                         int mi, int mi_map, int pal, int aa, int f32,
                         int jul, double jcx, double jcy,
                         int vy0, int vyh, int y0, int y1,
                         int ox, int fw) {
    build_lut(pal);
    int rows = y1 - y0;
    if (rows < 1) return;
    int n = ncpu();
    if (n > rows) n = rows;
    Job shared = {
        .y0 = y0, .y1 = y1, .next_y = y0,
        .pal = pal, .mi = mi, .mi_map = mi_map, .aa = aa, .f32 = f32,
        .jul = jul, .cx = cx, .cy = cy, .half = half, .jcx = jcx, .jcy = jcy,
        .vy0 = vy0, .vyh = vyh < 1 ? 1 : vyh, .fb = fb, .w = w, .h = h,
        .ox = ox, .fw = fw < 1 ? w : fw
    };
    if (n <= 1) {
        render_rows(&shared);
        return;
    }
    pthread_t th[256];
    int spawned = 0;
    for (int i = 0; i < n; i++) {
        if (pthread_create(&th[spawned], NULL, worker, &shared) == 0)
            spawned++;
    }
    if (spawned == 0) render_rows(&shared);
    for (int i = 0; i < spawned; i++) pthread_join(th[i], NULL);
}

/* Whole-frame render (headless shots/diag + menu shot); defined after
 * render_job_slices. */
static double render_all(unsigned char *fb, int w, int h,
                         double cx, double cy, double half, int mi, int pal, int aa,
                         int mirror);
static int sym_view(double cy, int jul, double jcy);

/* Forward decls for the save-file helpers (write-then-rename, optional
 * O_EXCL no-overwrite) defined next to save_png. */
static FILE *wfopen_tmp(const char *path, char *tmp, size_t n, int no_overwrite);
static int wcommit(const char *tmp, const char *path);

static int save_ppm(const char *path, unsigned char *fb, int w, int h,
                    int no_overwrite) {
    char tm[1024];
    size_t pl = strlen(path);
    if (pl + 5 >= sizeof tm) return -1;
    FILE *f = wfopen_tmp(path, tm, sizeof tm, no_overwrite);
    if (!f) return -1;
    int rc = 0;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    size_t n = (size_t)w * h * 3;
    if (fwrite(fb, 1, n, f) != n) rc = -1;
    if (fflush(f) != 0 || ferror(f)) rc = -1;
    fclose(f);
    if (no_overwrite) return rc;
    if (rc == 0) rc = wcommit(tm, path);
    else remove(tm);
    return rc;
}

/* --- minimal PNG writer (no zlib/libpng needed): 8-bit RGB, filter 0,
 * stored (uncompressed) deflate blocks, one IDAT chunk per block. --- */
static unsigned crc_tab[256];
static int crc_ready = 0;

static void crc_init(void) {
    unsigned n, c;
    int k;
    for (n = 0; n < 256; n++) {
        c = n;
        for (k = 0; k < 8; k++)
            c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        crc_tab[n] = c;
    }
    crc_ready = 1;
}

static unsigned crc_update(unsigned c, const unsigned char *buf, size_t len) {
    size_t i;
    if (!crc_ready) crc_init();
    for (i = 0; i < len; i++)
        c = crc_tab[(c ^ buf[i]) & 0xFF] ^ (c >> 8);
    return c;
}

static void w32be(FILE *f, unsigned v) {
    fputc((v >> 24) & 255, f);
    fputc((v >> 16) & 255, f);
    fputc((v >> 8) & 255, f);
    fputc(v & 255, f);
}

static void wchunk(FILE *f, const char *type, const unsigned char *data,
                   size_t len) {
    unsigned c = 0xFFFFFFFFu;
    w32be(f, (unsigned)len);
    fwrite(type, 1, 4, f);
    if (len) fwrite(data, 1, len, f);
    c = crc_update(c, (const unsigned char *)type, 4);
    if (len) c = crc_update(c, data, len);
    w32be(f, c ^ 0xFFFFFFFFu);
}

static unsigned adler32(const unsigned char *buf, size_t len) {
    unsigned s1 = 1, s2 = 0;
    size_t i;
    for (i = 0; i < len; i++) {
        s1 = (s1 + buf[i]) % 65521u;
        s2 = (s2 + s1) % 65521u;
    }
    return (s2 << 16) | s1;
}

/* Write-then-rename so a crash never leaves a corrupt file behind.
 * no_overwrite=1 (headless --shot, one-shot CLI) refuses an existing
 * file with O_EXCL; interactive saves overwrite on user confirmation. */
static FILE *wfopen_tmp(const char *path, char *tmp, size_t n, int no_overwrite) {
    if (no_overwrite) {
        int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0644);
        if (fd < 0) return NULL;
        return fdopen(fd, "wb");
    }
    snprintf(tmp, n, "%s.tmp", path);
    return fopen(tmp, "wb");
}

static int wcommit(const char *tmp, const char *path) {
    if (rename(tmp, path) != 0) { remove(tmp); return -1; }
    return 0;
}

static int save_png(const char *path, unsigned char *fb, int w, int h,
                    int no_overwrite) {
    size_t tml = strlen(path) + 5;
    char *tm = malloc(tml);
    FILE *f = NULL;
    unsigned char *raw = NULL;
    unsigned char pay[2 + 5 + 65535 + 4];
    size_t stride, rawlen, off;
    unsigned ad;
    int y, first, rc = -1;
    static const unsigned char sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    unsigned char ihdr[13];
    if (!tm) return -1;
    f = wfopen_tmp(path, tm, tml, no_overwrite);
    if (!f) { free(tm); return -1; }
    stride = (size_t)w * 3 + 1;
    raw = malloc(stride * (size_t)h);
    if (!raw) { fclose(f); remove(tm); free(tm); return -1; }
    for (y = 0; y < h; y++) {
        raw[(size_t)y * stride] = 0; /* filter type 0: none */
        memcpy(raw + (size_t)y * stride + 1, fb + (size_t)y * (size_t)w * 3,
               (size_t)w * 3);
    }
    rawlen = stride * (size_t)h;
    ad = adler32(raw, rawlen);
    if (fwrite(sig, 1, 8, f) != 8) goto done;
    ihdr[0] = (w >> 24) & 255; ihdr[1] = (w >> 16) & 255;
    ihdr[2] = (w >> 8) & 255; ihdr[3] = w & 255;
    ihdr[4] = (h >> 24) & 255; ihdr[5] = (h >> 16) & 255;
    ihdr[6] = (h >> 8) & 255; ihdr[7] = h & 255;
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = ihdr[11] = ihdr[12] = 0;
    wchunk(f, "IHDR", ihdr, 13);
    /* zlib stream split across IDATs: 0x78 0x01 + stored blocks + adler */
    off = 0;
    first = 1;
    while (off < rawlen) {
        size_t n = rawlen - off;
        size_t pl = 0;
        int last;
        if (n > 65535) n = 65535;
        last = (off + n == rawlen);
        if (first) { pay[pl++] = 0x78; pay[pl++] = 0x01; first = 0; }
        pay[pl++] = last ? 1 : 0; /* BFINAL, BTYPE=00 (stored) */
        pay[pl++] = n & 255; pay[pl++] = (n >> 8) & 255;
        pay[pl++] = (~n) & 255; pay[pl++] = ((~n) >> 8) & 255;
        memcpy(pay + pl, raw + off, n);
        pl += n;
        if (last) {
            pay[pl++] = (ad >> 24) & 255; pay[pl++] = (ad >> 16) & 255;
            pay[pl++] = (ad >> 8) & 255; pay[pl++] = ad & 255;
        }
        wchunk(f, "IDAT", pay, pl);
        off += n;
    }
    wchunk(f, "IEND", NULL, 0);
    rc = 0;
done:
    free(raw);
    if (f) {
        if (fflush(f) != 0) rc = -1;
        if (ferror(f)) rc = -1;
        fclose(f);
    }
    if (!no_overwrite) { if (rc == 0) rc = wcommit(tm, path); else remove(tm); }
    free(tm);
    return rc;
}

#ifdef HAVE_JPEG
#include <jpeglib.h>
#endif

/* JPEG via libjpeg (needs libjpeg-dev at build time; quality 90).
 * Returns -2 when built without it. */
static int save_jpg(const char *path, unsigned char *fb, int w, int h,
                    int no_overwrite) {
#ifdef HAVE_JPEG
    size_t tml = strlen(path) + 5;
    char *tm = malloc(tml);
    FILE *f = NULL;
    struct jpeg_compress_struct cinfo;
    struct jpeg_error_mgr jerr;
    JSAMPROW row[1];
    int rc = -1;
    if (!tm) return -1;
    f = wfopen_tmp(path, tm, tml, no_overwrite);
    if (!f) { free(tm); return -1; }
    cinfo.err = jpeg_std_error(&jerr);
    jpeg_create_compress(&cinfo);
    jpeg_stdio_dest(&cinfo, f);
    cinfo.image_width = (JDIMENSION)w;
    cinfo.image_height = (JDIMENSION)h;
    cinfo.input_components = 3;
    cinfo.in_color_space = JCS_RGB;
    jpeg_set_defaults(&cinfo);
    jpeg_set_quality(&cinfo, 90, TRUE);
    jpeg_start_compress(&cinfo, TRUE);
    while (cinfo.next_scanline < cinfo.image_height) {
        row[0] = fb + (size_t)cinfo.next_scanline * (size_t)w * 3;
        jpeg_write_scanlines(&cinfo, row, 1);
    }
    jpeg_finish_compress(&cinfo);
    jpeg_destroy_compress(&cinfo);
    rc = 0; /* encoded ok; I/O errors below still fail the save */
    if (fflush(f) != 0 || ferror(f)) rc = -1;
    fclose(f);
    f = NULL;
    if (!no_overwrite) { if (rc == 0) rc = wcommit(tm, path); else remove(tm); }
    free(tm);
    return rc;
#else
    (void)path; (void)fb; (void)w; (void)h;
    return -2; /* built without libjpeg: sudo apt install libjpeg-dev */
#endif
}

static double now_s(void) {
    struct timeval t; gettimeofday(&t, NULL);
    return t.tv_sec + t.tv_usec / 1e6;
}

/* --- status bar (bottom overlay, SPEC §5.2 status strip) --- */
static char STATUS_MSG[256] = "";
static pthread_mutex_t FMTX; /* full definition with initializer below */

/* Save dialog: asks WHICH resolution (wallpaper presets) then WHERE (native
 * file picker); the format follows the filter/extension the user picks:
 * .jpg/.jpeg = JPG, .ppm/.pgm = PPM, anything else = PNG (extension added
 * when missing). */
static int zenity_file(char *out, size_t n, int save, const char *title,
                       const char *defname, const char *filters);
static void abort_worker(void); /* parks the render worker, defined below */
static void busy_on(void);
static void busy_off(void);
static void request_view(void);
static void request_save(int sw, int sh, int saa, int sfmt,
                         const char *path);
static void do_save_video(void);
static void request_video(int frames, int fps, int saa,
                          const char *path);
static int MENU_OPEN;
static int POP_OPEN;
static void show_frame(int fresh);
/* save-dialog UI state (defined with the worker globals below) */
static int SAVE_RUN;
static Window SW;
static int SAVE_W, SAVE_H, SAVE_AA;
static int SAVE_CUSTOM_W, SAVE_CUSTOM_H; /* last custom export size (persisted; 0 = never used) */
static int FRAME_W, FRAME_H; /* screenshot frame guide size (0 = off) */
static char SAVE_MSG[256];
static char SAVE_PATH[1024];
static void open_save_dialog(void);
/* Wallpaper sizes offered by Save image (s): same view, freshly rendered
 * full-bleed at the chosen size (unlike the on-screen frame, no chrome
 * strips). First row is always the 4K display preset (SPEC §6.2). */
static const char *tr(const char *key); /* EFIGS lookup, defined below */
static const struct { const char *key; int w, h; } SAVE_SIZES[] = {
    {"d.pre0", 1366, 768},
    {"d.pre1", 1920, 1080},
    {"d.pre2", 2560, 1440},
    {"d.pre3", 3840, 2160},
    {"d.pre4", 7680, 2160},
    {"d.pre5", 1080, 2400},  /* Motorola Edge 50 Fusion (portrait) */
    {"d.pre6", 1272, 2772},  /* Motorola Edge 70 Pro (portrait) */
    {"d.pre7", 1440, 3168},  /* OnePlus 8 Pro (portrait) */
    {"d.pre8", 1080, 1920},  /* OnePlus 5 (portrait) */
};

/* Preset label: translated prefix + resolution (e.g. "Laptop 1366x768"). */
static void save_preset_label(char *out, size_t n, size_t i) {
    snprintf(out, n, "%s %dx%d", tr(SAVE_SIZES[i].key),
             SAVE_SIZES[i].w, SAVE_SIZES[i].h);
}

/* 4K display preset (parity with generic-python 7.8.0 / SPEC §6.2):
 * long side 3840 at the live screen aspect, wallpaper-ready.
 * Prototype here (used by save_open_opts below); the body lives after the
 * display globals (G_D/G_SCR) it reads. */
static void save_4k_display(int *w, int *h);

/* Short unique suffix for default save names (urandom hex, time/pid/counter
 * fallback) so repeated saves never overwrite each other. */
static void save_hash(char *out, size_t n) {
    static unsigned seq = 0;
    unsigned v = (unsigned)time(NULL) ^ ((unsigned)getpid() << 8) ^ ++seq;
    FILE *f = fopen("/dev/urandom", "rb");
    if (f) {
        unsigned r;
        if (fread(&r, 1, sizeof r, f) == sizeof r) v ^= r;
        fclose(f);
    }
    v ^= v >> 13; v *= 0x5bd1e995u; v ^= v >> 15; /* FNV mix, 8-hex look */
    snprintf(out, n, "%08x", v);
}

/* Save-file options state (single native dialog: size + AA + file name). */
static char SAVE_NAME[1024] = "";
static char SAVE_W_TXT[16] = "", SAVE_H_TXT[16] = ""; /* custom W/H boxes */
static int SAVE_NAME_EDITED = 0; /* user typed in the name box */
static int SAVE_FOCUS = 0; /* 0 none, 1 name box, 2 custom W, 3 custom H */
static int SAVE_POP = 0; /* open dropdown: 0 none, 1 size, 2 AA */

static void save_default_name(void) {
    char h[16];
    save_hash(h, sizeof h);
    snprintf(SAVE_NAME, sizeof SAVE_NAME, "mandelf-%dx%d-aa%dx-%s.png",
             SAVE_W, SAVE_H, SAVE_AA, h);
    SAVE_NAME_EDITED = 0;
}

static void save_custom_sync(void) {
    snprintf(SAVE_W_TXT, sizeof SAVE_W_TXT, "%d", SAVE_W);
    snprintf(SAVE_H_TXT, sizeof SAVE_H_TXT, "%d", SAVE_H);
}

/* Commit the W×H boxes: strict 320..16384 (SPEC §6.2); invalid input
 * reverts the boxes to the last valid size. */
static void save_custom_commit(void) {
    char *e1 = NULL, *e2 = NULL;
    long w = strtol(SAVE_W_TXT, &e1, 10), h = strtol(SAVE_H_TXT, &e2, 10);
    if (e1 && *e1 == 0 && e2 && *e2 == 0 && w >= 320 && w <= 16384 &&
        h >= 320 && h <= 16384) {
        if (w != SAVE_W || h != SAVE_H) {
            SAVE_W = (int)w; SAVE_H = (int)h;
            SAVE_CUSTOM_W = (int)w; SAVE_CUSTOM_H = (int)h; /* persisted in settings on exit */
            if (!SAVE_NAME_EDITED) save_default_name();
        }
    } else {
        save_custom_sync();
    }
}

static void save_open_opts(void) {
    if (SAVE_CUSTOM_W >= 320 && SAVE_CUSTOM_W <= 16384 &&
        SAVE_CUSTOM_H >= 320 && SAVE_CUSTOM_H <= 16384) {
        SAVE_W = SAVE_CUSTOM_W; SAVE_H = SAVE_CUSTOM_H; /* remembered custom size */
    } else {
        save_4k_display(&SAVE_W, &SAVE_H); /* dialog opens on the 4K display preset */
    }
    SAVE_AA = AA;
    save_custom_sync();
    SAVE_POP = 0; SAVE_FOCUS = 1; SAVE_MSG[0] = 0;
    save_default_name();
}

/* Format from the file extension (.jpg/.jpeg = JPG, .ppm/.pgm = PPM,
 * anything else = PNG). */
static int save_fmt_of(const char *path) {
    const char *ext = strrchr(path, '.');
    if (ext && (!strcmp(ext, ".jpg") || !strcmp(ext, ".jpeg") ||
                !strcmp(ext, ".JPG") || !strcmp(ext, ".JPEG")))
        return 1;
    if (ext && (!strcmp(ext, ".ppm") || !strcmp(ext, ".pgm") ||
                !strcmp(ext, ".PPM") || !strcmp(ext, ".PGM")))
        return 2;
    return 0;
}

/* Go: validate the name box, append .png when extensionless, start the
 * async worker render (the dialog turns into the progress window). */
static void do_save_go(void) {
    save_custom_commit(); /* typed-but-unconfirmed W×H wins */
    if (!SAVE_NAME[0]) {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, "%s", tr("s.saveEmpty"));
        return;
    }
    const char *ext = strrchr(SAVE_NAME, '.');
    if (!ext || (strcmp(ext, ".png") && strcmp(ext, ".PNG") &&
                 strcmp(ext, ".jpg") && strcmp(ext, ".jpeg") &&
                 strcmp(ext, ".JPG") && strcmp(ext, ".JPEG") &&
                 strcmp(ext, ".ppm") && strcmp(ext, ".pgm") &&
                 strcmp(ext, ".PPM") && strcmp(ext, ".PGM"))) {
        if (strlen(SAVE_NAME) + 4 < sizeof SAVE_NAME) strcat(SAVE_NAME, ".png");
        else {
            snprintf(STATUS_MSG, sizeof STATUS_MSG, "%s", tr("s.saveLong"));
            return;
        }
    }
    request_save(SAVE_W, SAVE_H, SAVE_AA, save_fmt_of(SAVE_NAME), SAVE_NAME);
}

static void do_save_image(void) {
    /* menu/popup already closed+repainted by the caller (menu_run/KeyPress). */
    save_open_opts();
    open_save_dialog();
}

/* Half-width so the whole set fits the visible area with margin:
 * re half-width 1.7 around -0.5 AND im +/-1.25, whichever is wider. */
static double fit_half_for(int vw, int vyh) {
    if (vyh < 16) vyh = 16;
    double need = 1.25 * (double)vw / (double)vyh;
    if (need < 1.7) need = 1.7;
    return need;
}

static double fit_half(void) {
    return fit_half_for(VW, VH - CHROME_TOP - STATUS_H);
}

static void apply_reset_view(void) {
    CX = CX0; CY = CY0; HALF = fit_half();
    AA = 1; /* back to the snappy default */
    if (JULIA) { JCX = -0.7; JCY = 0.27015; } /* SPEC: R resets c too */
}

static void do_reset(void) {
    apply_reset_view();
    hist_push();
}

/* Map window pixel to complex (pixel center). */
static void win2c(int px, int py, double *ox, double *oy) {
    double hw2 = VW / 2.0;
    int vyh = VH - CHROME_TOP - STATUS_H;
    if (vyh < 1) vyh = 1;
    double vcy = CHROME_TOP + vyh / 2.0, vhh = vyh / 2.0;
    *ox = CX + HALF * ((px + 0.5) - hw2) / hw2;
    *oy = CY + HALF * ((double)vyh / VW) * ((py + 0.5) - vcy) / vhh;
}

static void zoom_at(double px, double py, double f) {
    double old = HALF, nh = old * f;
    if (nh < MIN_HALF) nh = MIN_HALF;
    if (nh > 4.0) nh = 4.0;
    double k = nh / old;
    CX = px + (CX - px) * k;
    CY = py + (CY - py) * k;
    HALF = nh;
}

static void print_help(void) {
    printf("MandelF linux-c v%s - menu bar + toolbar on top, status bar below.\n"
           "  wheel up/down  zoom at cursor | left click zoom in 2x (Julia: set c) |\n"
           "  right click zoom out 2x | drag pan | arrows pan (Shift=fine)\n"
           "  +/- MI +-50 | a auto-MI | p palette | 1/2/3/4 AA | s save (size+AA+PNG/JPG/PPM) |\n"
           "  b benchmark dialog | v zoom video | t match screen aspect | r reset (Julia: resets c) | q/Esc quit (Esc cancels jobs)\n"
           "  Ctrl+O load zone / Ctrl+S save zone | Ctrl+D favorite | Ctrl+J Julia | Alt+Left/Right history\n"
           "  F1 about | v zoom video | r reset | s save (size+AA) | b bench | Esc cancel jobs\n"
           "  Home button = back-to-set animation (Esc stops it).\n",
           VERSION_FULL);
}

/* --- tiny JSON (flat objects only; tolerant reader, shortcut: no
 * full parser, strings limited to the fixed Engine value) --- */
static const char *jfind(const char *js, const char *key) {
    char pat[64];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    /* Skip over string values: a value that happens to contain a key name
     * (e.g. "Language": "Palette") must not be mistaken for that key. */
    const char *p = js;
    int in_str = 0;
    for (; *p; p++) {
        if (in_str) {
            if (*p == '\\' && p[1]) { p++; continue; }
            if (*p == '"') in_str = 0;
            continue;
        }
        if (*p == '"') {
            in_str = 1;
            if (!strncmp(p, pat, strlen(pat))) {
                /* Confirm this is a key: next non-space char is ':'. */
                const char *q = p + strlen(pat);
                while (*q == ' ' || *q == '\t') q++;
                if (*q == ':') {
                    in_str = 0;
                    p = strchr(q, ':');
                    return p ? p + 1 : NULL;
                }
            }
        }
    }
    return NULL;
}

static double jgetd(const char *js, const char *key, double d) {
    const char *p = jfind(js, key);
    if (!p) return d;
    while (*p == ' ' || *p == '\t') p++;
    if (!strncmp(p, "true", 4)) return 1;
    if (!strncmp(p, "false", 5)) return 0;
    if (*p == '"' || *p == '\0') return d;
    return strtod(p, NULL);
}

static int jgeti(const char *js, const char *key, int d) {
    double v = jgetd(js, key, (double)d);
    /* (int)1e30 and (int)NaN are UB: clamp in double first. */
    if (!isfinite(v)) return d;
    if (v > (double)INT_MAX) return INT_MAX;
    if (v < (double)INT_MIN) return INT_MIN;
    return (int)v;
}

static int jgetb(const char *js, const char *key, int d) {
    const char *p = jfind(js, key);
    if (!p) return d;
    while (*p == ' ' || *p == '\t') p++;
    if (!strncmp(p, "true", 4)) return 1;
    if (!strncmp(p, "false", 5)) return 0;
    return atoi(p) != 0;
}

static void jgets(const char *js, const char *key, char *out, size_t n,
                  const char *d) {
    const char *p = jfind(js, key);
    if (!p) { snprintf(out, n, "%s", d); return; }
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '"') { snprintf(out, n, "%s", d); return; }
    p++;
    size_t i = 0;
    while (*p && *p != '"' && i + 1 < n) out[i++] = *p++;
    out[i] = 0;
    if (!out[0]) snprintf(out, n, "%s", d);
}

static char *read_file(const char *path, size_t *len_out) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0 || n > (1 << 20)) { fclose(f); return NULL; }
    char *buf = malloc((size_t)n + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t rd = fread(buf, 1, (size_t)n, f);
    fclose(f);
    buf[rd] = 0;
    if (len_out) *len_out = rd;
    return buf;
}

/* --- EFIGS UI language (SPEC §5.13): every user-visible string exists in
 * five languages (tables below, English fallback for missing entries).
 * System file dialogs (zenity pickers) always use the OS language.
 * Language never affects file schemas, settings keys (stored as codes),
 * CLI flags or the benchmark CSV format. */
static const char *LANG_AUTON[5] = {"English","Français","Italiano","Deutsch","Español"};
static char LANG[8] = "auto";
static int LANG_IX = 0; /* 0=en 1=fr 2=it 3=de 4=es */

/* Pure helper (also used by --diag): map an env value like
 * "fr_FR.UTF-8" to a language index, -1 when unsupported. */
static int lang_ix_for_env(const char *e) {
    if (!e || !e[0]) return -1;
    char c[3] = {0, 0, 0};
    int n = 0;
    for (const char *p = e; *p && n < 2; p++) {
        if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z'))
            c[n++] = (char)(*p | 32);
        else if (n) break;
    }
    if (n < 2) return -1;
    static const char *want[5] = {"en", "fr", "it", "de", "es"};
    for (int i = 0; i < 5; i++)
        if (c[0] == want[i][0] && c[1] == want[i][1]) return i;
    return -1;
}

static int lang_ix_for_code(const char *code) {
    static const char *want[5] = {"en", "fr", "it", "de", "es"};
    if (!code) return -1;
    for (int i = 0; i < 5; i++)
        if (!strcmp(code, want[i])) return i;
    return -1;
}

static void lang_resolve(void) {
    int ix = lang_ix_for_code(LANG);
    if (ix < 0 && (!strcmp(LANG, "auto") || !LANG[0])) {
        const char *e = getenv("LC_ALL");
        if (!e || !*e) e = getenv("LC_MESSAGES");
        if (!e || !*e) e = getenv("LANG");
        ix = lang_ix_for_env(e);
    }
    LANG_IX = (ix >= 0) ? ix : 0;
    if (lang_ix_for_code(LANG) < 0 && strcmp(LANG, "auto"))
        snprintf(LANG, sizeof LANG, "auto");
}

typedef struct { const char *key; const char *s[5]; } LEntry;
#define LE(k, en, fr, it, de, es) {k, {en, fr, it, de, es}}
static const LEntry LTAB[] = {
    /* menus */
    LE("m.file", "File", "Fichier", "File", "Datei", "Archivo"),
    LE("m.load", "Load zone...  (Ctrl+O)", "Charger zone...  (Ctrl+O)", "Carica zona...  (Ctrl+O)", "Zone laden...  (Ctrl+O)", "Cargar zona...  (Ctrl+O)"),
    LE("m.save", "Save zone...  (Ctrl+S)", "Enregistrer zone...  (Ctrl+S)", "Salva zona...  (Ctrl+S)", "Zone speichern...  (Ctrl+S)", "Guardar zona...  (Ctrl+S)"),
    LE("m.bench", "Benchmark...  (Ctrl+B)", "Benchmark...  (Ctrl+B)", "Benchmark...  (Ctrl+B)", "Benchmark...  (Ctrl+B)", "Benchmark...  (Ctrl+B)"),
    LE("m.quit", "Quit  (q)", "Quitter  (q)", "Esci  (q)", "Beenden  (q)", "Salir  (q)"),
    LE("m.view", "View", "Affichage", "Visualizza", "Ansicht", "Ver"),
    LE("m.back", "Back  (Alt+Left)", "Précédent  (Alt+Left)", "Indietro  (Alt+Left)", "Zurück  (Alt+Left)", "Atrás  (Alt+Left)"),
    LE("m.fwd", "Forward  (Alt+Right)", "Suivant  (Alt+Right)", "Avanti  (Alt+Right)", "Weiter  (Alt+Right)", "Adelante  (Alt+Right)"),
    LE("m.julia", "Julia mode (%s)  (Ctrl+J)", "Mode Julia (%s)  (Ctrl+J)", "Modalità Julia (%s)  (Ctrl+J)", "Julia-Modus (%s)  (Ctrl+J)", "Modo Julia (%s)  (Ctrl+J)"),
    LE("m.on", "on", "oui", "sì", "an", "sí"),
    LE("m.off", "off", "non", "no", "aus", "no"),
    LE("m.match", "Match screen aspect  (t)", "Adapter à l'écran  (t)", "Adatta allo schermo  (t)", "An Bildschirm anpassen  (t)", "Ajustar a pantalla  (t)"),
    LE("m.frame", "Screenshot frame...", "Cadre de capture...", "Frame screenshot...", "Screenshot-Rahmen...", "Marco de captura..."),
    LE("m.frameoff", "Off", "Désactivé", "Disattivato", "Aus", "Desactivado"),
    LE("m.addfav", "Save favorite zone...  (Ctrl+D)", "Enregistrer zone favorite...  (Ctrl+D)", "Salva zona preferita...  (Ctrl+D)", "Favoritenzone speichern...  (Ctrl+D)", "Guardar zona favorita...  (Ctrl+D)"),
    LE("m.favs", "Favorite zones...", "Zones favorites...", "Zone preferite...", "Favoritenzonen...", "Zonas favoritas..."),
    LE("m.delfav", "Delete favorite...", "Supprimer favori...", "Elimina preferito...", "Favorit löschen...", "Eliminar favorita..."),
    LE("m.lang", "Language...", "Langue...", "Lingua...", "Sprache...", "Idioma..."),
    LE("m.gen", "Generate", "Générer", "Genera", "Erzeugen", "Generar"),
    LE("m.shot", "Screenshot...  (s)", "Capture...  (s)", "Istantanea...  (s)", "Screenshot...  (s)", "Captura...  (s)"),
    LE("m.video", "Zoom video...  (v)", "Vidéo zoom...  (v)", "Video zoom...  (v)", "Zoomvideo...  (v)", "Video del zoom...  (v)"),
    LE("m.backset", "Back to set (RealTime)", "Retour à l'ensemble (RealTime)", "Torna all'insieme (RealTime)", "Zurück zur Menge (RealTime)", "Volver al conjunto (RealTime)"),
    LE("m.help", "Help", "Aide", "Aiuto", "Hilfe", "Ayuda"),
    LE("m.about", "About  (F1)", "À propos  (F1)", "Informazioni  (F1)", "Über  (F1)", "Acerca de  (F1)"),
    LE("m.log", "Show log / diagnostics...", "Afficher journal / diagnostic...", "Mostra registro / diagnostica...", "Protokoll / Diagnose anzeigen...", "Mostrar registro / diagnóstico..."),
    LE("m.printkeys", "Print keys to terminal", "Afficher les touches au terminal", "Stampa i tasti nel terminale", "Tasten im Terminal ausgeben", "Imprimir teclas en la terminal"),
    /* toolbar */
    LE("t.home", "Home", "Accueil", "Home", "Start", "Inicio"),
    LE("t.reset", "Reset", "Réinitialiser", "Reimposta", "Zurücksetzen", "Restablecer"),
    LE("t.bench", "Benchmark", "Benchmark", "Benchmark", "Benchmark", "Benchmark"),
    LE("t.iter", "Iter:", "Iter :", "Iter:", "Iter:", "Iter:"),
    LE("t.auto", "Auto", "Auto", "Auto", "Auto", "Auto"),
    LE("t.pal", "Pal:", "Pal :", "Pal:", "Pal:", "Pal:"),
    LE("t.aa", "AA:", "AA :", "AA:", "AA:", "AA:"),
    LE("t.engine", "Engine:", "Moteur :", "Motore:", "Engine:", "Motor:"),
    LE("t.cpu", "CPU", "CPU", "CPU", "CPU", "CPU"),
    LE("t.gpu", "GPU (n/a)", "GPU (n/a)", "GPU (n/a)", "GPU (n/a)", "GPU (n/a)"),
    LE("t.prec", "Prec:", "Préc :", "Prec:", "Präz :", "Prec:"),
    LE("t.julia", "Julia: %s", "Julia : %s", "Julia: %s", "Julia: %s", "Julia: %s"),
    /* status bar + status messages */
    LE("s.hint", "Left/Right click: zoom | Wheel: zoom | Drag/arrows: pan | R: reset | S: save", "Clic gauche/droit : zoom | Molette : zoom | Glisser/flèches : déplacer | R : réinitialiser | S : enregistrer", "Click sinistro/destro: zoom | Rotella: zoom | Trascina/frecce: panoramica | R: reimposta | S: salva", "Links-/Rechtsklick: Zoom | Rad: Zoom | Ziehen/Pfeile: Schwenken | R: Zurücksetzen | S: Speichern", "Clic izq./der.: zoom | Rueda: zoom | Arrastrar/flechas: desplazar | R: restablecer | S: guardar"),
    LE("s.comp", "Computing %dx%d...", "Calcul %dx%d...", "Calcolo %dx%d...", "Berechne %dx%d...", "Calculando %dx%d..."),
    LE("s.compP", "Computing %dx%d... %d%%", "Calcul %dx%d... %d%%", "Calcolo %dx%d... %d%%", "Berechne %dx%d... %d%%", "Calculando %dx%d... %d%%"),
    LE("s.pan", "Panning...", "Déplacement...", "Spostamento...", "Schwenken...", "Desplazando..."),
    LE("s.center", "Center", "Centre", "Centro", "Mitte", "Centro"),
    LE("s.width", "width", "largeur", "larghezza", "Breite", "ancho"),
    LE("s.iter", "iter", "itér.", "iter.", "Iter.", "iter."),
    LE("s.auto", " (auto)", " (auto)", " (auto)", " (auto)", " (auto)"),
    LE("s.engineW", "engine", "moteur", "motore", "Engine", "motor"),
    LE("s.juliaC", " | Julia c=%+.6f %+.6fi", " | Julia c=%+.6f %+.6fi", " | Julia c=%+.6f %+.6fi", " | Julia c=%+.6f %+.6fi", " | Julia c=%+.6f %+.6fi"),
    LE("s.beyond", " [beyond float!]", " [au-delà de float !]", " [oltre float!]", " [jenseits von float!]", " [¡más allá de float!]"),
    LE("s.already", "Already at the full set: frame a zone first.", "Déjà sur l'ensemble complet : cadrez d'abord une zone.", "Già sull'insieme completo: inquadra prima una zona.", "Bereits auf der vollen Menge: erst einen Bereich wählen.", "Ya está en el conjunto completo: encuadre primero una zona."),
    LE("s.backProg", "Back to set %d/%d... (Esc to stop)", "Retour %d/%d... (Échap pour arrêter)", "Ritorno %d/%d... (Esc per fermare)", "Rückkehr %d/%d... (Esc zum Abbrechen)", "Vuelta %d/%d... (Esc para detener)"),
    LE("s.backDone", "Back to set done.", "Retour terminé.", "Ritorno completato.", "Rückkehr fertig.", "Vuelta completada."),
    LE("s.backInt", "Back to set interrupted (Esc).", "Retour interrompu (Échap).", "Ritorno interrotto (Esc).", "Rückkehr abgebrochen (Esc).", "Vuelta interrumpida (Esc)."),
    LE("s.video", "Video %d/%d...", "Vidéo %d/%d...", "Video %d/%d...", "Video %d/%d...", "Video %d/%d..."),
    LE("s.videoFrame", "Video frame %d/%d... (Esc to stop)", "Image vidéo %d/%d... (Échap pour arrêter)", "Fotogramma video %d/%d... (Esc per fermare)", "Videoframe %d/%d... (Esc zum Abbrechen)", "Fotograma de video %d/%d... (Esc para detener)"),
    LE("s.saving", "Saving %dx%d AA%dx...", "Enregistrement %dx%d AA%dx...", "Salvataggio %dx%d AA%dx...", "Speichere %dx%d AA%dx...", "Guardando %dx%d AA%dx..."),
    LE("s.savingP", "Saving %dx%d AA%dx... %d%%", "Enregistrement %dx%d AA%dx... %d%%", "Salvataggio %dx%d AA%dx... %d%%", "Speichere %dx%d AA%dx... %d%%", "Guardando %dx%d AA%dx... %d%%"),
    LE("s.benchProg", "bench 960x540 mi=%d: frame %d...", "bench 960x540 mi=%d : image %d...", "bench 960x540 mi=%d: fotogramma %d...", "Bench 960x540 mi=%d: Frame %d...", "bench 960x540 mi=%d: fotograma %d..."),
    LE("s.gpuNA", "GPU engine n/a in linux-c (CPU only).", "GPU indisponible sous linux-c (CPU uniquement).", "GPU non disponibile in linux-c (solo CPU).", "GPU unter linux-c n/a (nur CPU).", "GPU no disponible en linux-c (solo CPU)."),
    LE("s.benchRes", "bench: %d frames %dx%d mi=%d in %.1fs = %.3f Mpixel/s%s", "bench : %d images %dx%d mi=%d en %.1fs = %.3f Mpixel/s%s", "bench: %d fotogrammi %dx%d mi=%d in %.1fs = %.3f Mpixel/s%s", "Bench: %d Frames %dx%d mi=%d in %.1fs = %.3f Mpixel/s%s", "bench: %d fotogramas %dx%d mi=%d en %.1fs = %.3f Mpixel/s%s"),
    LE("s.cancelled", " (cancelled)", " (annulé)", " (annullato)", " (abgebrochen)", " (cancelado)"),
    LE("s.saved", "saved %s %dx%d AA%dx", "enregistré %s %dx%d AA%dx", "salvato %s %dx%d AA%dx", "gespeichert: %s %dx%d AA%dx", "guardado %s %dx%d AA%dx"),
    LE("s.saveCancel", "save %dx%d AA%dx cancelled", "enregistrement %dx%d AA%dx annulé", "salvataggio %dx%d AA%dx annullato", "Speichern %dx%d AA%dx abgebrochen", "guardado %dx%d AA%dx cancelado"),
    LE("s.saveFail", "save %dx%d AA%dx FAILED", "enregistrement %dx%d AA%dx ÉCHEC", "salvataggio %dx%d AA%dx FALLITO", "Speichern %dx%d AA%dx FEHLER", "guardado %dx%d AA%dx FALLO"),
    LE("s.saveOOM", "save: out of memory", "enregistrement : mémoire épuisée", "salvataggio: memoria esaurita", "Speichern: kein Speicher", "guardado: sin memoria"),
    LE("s.zoneSaved", "zone saved: %s", "zone enregistrée : %s", "zona salvata: %s", "Zone gespeichert: %s", "zona guardada: %s"),
    LE("s.zoneErr", "zone: %s", "zone : %s", "zona: %s", "Zone: %s", "zona: %s"),
    LE("s.cannotRead", "cannot read %s", "lecture impossible : %s", "lettura impossibile: %s", "Lesen unmöglich: %s", "lectura imposible: %s"),
    LE("s.cannotWrite", "cannot write %s", "écriture impossible : %s", "scrittura impossibile: %s", "Schreiben unmöglich: %s", "escritura imposible: %s"),
    LE("s.zoneOOM", "zone: out of memory", "zone : mémoire épuisée", "zona: memoria esaurita", "Zone: kein Speicher", "zona: sin memoria"),
    LE("s.favNone", "no favorites yet (Ctrl+D saves the current zone)", "aucun favori (Ctrl+D enregistre la vue)", "nessun preferito (Ctrl+D salva la vista)", "keine Favoriten (Ctrl+D speichert die Ansicht)", "ninguna favorita (Ctrl+D guarda la vista)"),
    LE("s.favOutside", "favorite must stay inside %s", "le favori doit rester dans %s", "il preferito deve restare in %s", "Favorit muss in %s bleiben", "la favorita debe quedar en %s"),
    LE("s.favOOM", "favorite: out of memory", "favori : mémoire épuisée", "preferito: memoria esaurita", "Favorit: kein Speicher", "favorita: sin memoria"),
    LE("s.favSaved", "favorite saved: %s", "favori enregistré : %s", "preferito salvato: %s", "Favorit gespeichert: %s", "favorita guardada: %s"),
    LE("s.favDeleted", "favorite deleted: %s", "favori supprimé : %s", "preferito eliminato: %s", "Favorit gelöscht: %s", "favorita eliminada: %s"),
    LE("s.favCannotDel", "cannot delete %s", "suppression impossible : %s", "eliminazione impossibile: %s", "Löschen unmöglich: %s", "imposible eliminar: %s"),
    LE("s.setErr", "settings: cannot save", "paramètres : enregistrement impossible", "impostazioni: salvataggio impossibile", "Einstellungen: Speichern unmöglich", "ajustes: imposible guardar"),
    LE("s.saveEmpty", "save: empty file name", "enregistrement : nom vide", "salvataggio: nome vuoto", "Speichern: leerer Name", "guardado: nombre vacío"),
    LE("s.saveLong", "save: name too long", "enregistrement : nom trop long", "salvataggio: nome troppo lungo", "Speichern: Name zu lang", "guardado: nombre demasiado largo"),
    LE("s.benchRow", "bench row saved: %s", "ligne bench enregistrée : %s", "riga bench salvata: %s", "Bench-Zeile gespeichert: %s", "fila de prueba guardada: %s"),
    LE("s.logErr", "log: cannot write %s", "journal : écriture impossible : %s", "registro: scrittura impossibile: %s", "Protokoll: Schreiben unmöglich: %s", "registro: escritura imposible: %s"),
    LE("s.jpgNeed", "save: JPG needs libjpeg (sudo apt install libjpeg-dev)", "enregistrement : JPG exige libjpeg (sudo apt install libjpeg-dev)", "salvataggio: JPG richiede libjpeg (sudo apt install libjpeg-dev)", "Speichern: JPG braucht libjpeg (sudo apt install libjpeg-dev)", "guardado: JPG necesita libjpeg (sudo apt install libjpeg-dev)"),
    LE("s.langSet", "language: %s", "langue : %s", "lingua: %s", "Sprache: %s", "idioma: %s"),
    LE("s.shot", "shot %s (%s)", "capture %s (%s)", "scatto %s (%s)", "Shot %s (%s)", "captura %s (%s)"),
    LE("s.videoNoFF", "video: ffmpeg missing, PNGs kept in %s", "vidéo : ffmpeg absent, PNG conservés dans %s", "video: ffmpeg assente, PNG tenuti in %s", "Video: ffmpeg fehlt, PNGs behalten in %s", "video: falta ffmpeg, PNG en %s"),
    LE("s.videoDone", "video: %d frames %dx%d AA%dx %dfps -> %s", "vidéo : %d images %dx%d AA%dx %dfps -> %s", "video: %d fotogrammi %dx%d AA%dx %dfps -> %s", "Video: %d Frames %dx%d AA%dx %dfps -> %s", "video: %d fotogramas %dx%d AA%dx %dfps -> %s"),
    LE("s.videoFail", "video FAILED (PNGs kept in %s): %s", "vidéo ÉCHEC (PNG conservés dans %s) : %s", "video FALLITO (PNG tenuti in %s): %s", "Video FEHLER (PNGs behalten in %s): %s", "video FALLO (PNG en %s): %s"),
    LE("s.videoTmp", "video: cannot make temp dir", "vidéo : dossier temporaire impossible", "video: cartella temporanea impossibile", "Video: Temp-Verzeichnis unmöglich", "video: carpeta temporal imposible"),
    LE("s.videoCancel", "video %dx%d %dfps cancelled", "vidéo %dx%d %dfps annulée", "video %dx%d %dfps annullato", "Video %dx%d %dfps abgebrochen", "video %dx%d %dfps cancelado"),
    /* benchmark dialog */
    LE("b.title", "Benchmark", "Benchmark", "Benchmark", "Benchmark", "Prueba"),
    LE("b.32", "32-bit", "32 bits", "32 bit", "32-Bit", "32 bits"),
    LE("b.64", "64-bit", "64 bits", "64 bit", "64-Bit", "64 bits"),
    LE("b.work1", "Standard workload: 960x540 1x AA = 518400 samples,", "Charge standard : 960x540 AA 1x = 518400 échantillons,", "Carico standard: 960x540 AA 1x = 518400 campioni,", "Standardlast: 960x540 1x AA = 518400 Samples,", "Carga estándar: 960x540 AA 1x = 518400 muestras,"),
    LE("b.work2", "10915 max iter, scale 1.0453474311811176e-04, CPU %s - min 8 s.", "10915 itér. max, échelle 1.0453474311811176e-04, CPU %s - min 8 s.", "10915 iter. max, scala 1.0453474311811176e-04, CPU %s - min 8 s.", "10915 max. Iter., Maßstab 1.0453474311811176e-04, CPU %s - mind. 8 s.", "10915 iter. máx., escala 1.0453474311811176e-04, CPU %s - mín. 8 s."),
    LE("b.rendering", "rendering preview...", "rendu de l'aperçu...", "rendering anteprima...", "Vorschau wird gerendert...", "generando vista previa..."),
    LE("b.measuring", "measuring...", "mesure...", "misurazione...", "Messung...", "midiendo..."),
    LE("b.doneW", "done.", "terminé.", "fatto.", "fertig.", "listo."),
    LE("b.ready", "ready.", "prêt.", "pronto.", "bereit.", "listo."),
    LE("b.chart", "Performance comparison (MPixel/s)", "Comparaison des performances (MPixel/s)", "Confronto prestazioni (MPixel/s)", "Leistungsvergleich (MPixel/s)", "Comparación de rendimiento (MPixel/s)"),
    LE("b.cur", "Result (CPU %s)", "Résultat (CPU %s)", "Risultato (CPU %s)", "Ergebnis (CPU %s)", "Resultado (CPU %s)"),
    LE("b.start", "Start", "Démarrer", "Avvia", "Start", "Iniciar"),
    LE("b.cancel", "Cancel", "Annuler", "Annulla", "Abbrechen", "Cancelar"),
    LE("b.csv", "Save CSV", "Enregistrer CSV", "Salva CSV", "CSV speichern", "Guardar CSV"),
    LE("b.close", "Close", "Fermer", "Chiudi", "Schließen", "Cerrar"),
    /* save dialog */
    LE("d.title", "Save image", "Enregistrer image", "Salva immagine", "Bild speichern", "Guardar imagen"),
    LE("d.size", "Size:", "Taille :", "Dimensione:", "Größe:", "Tamaño:"),
    LE("d.aa", "AA:", "AA :", "AA:", "AA:", "AA:"),
    LE("d.file", "File:", "Fichier :", "File:", "Datei:", "Archivo:"),
    LE("d.browse", "Browse", "Parcourir", "Sfoglia", "Suchen", "Examinar"),
    LE("d.save", "Save", "Enregistrer", "Salva", "Speichern", "Guardar"),
    LE("d.rendering", "Rendering %dx%d AA%dx -> %s", "Rendu %dx%d AA%dx -> %s", "Rendering %dx%d AA%dx -> %s", "Rendere %dx%d AA%dx -> %s", "Generando %dx%d AA%dx -> %s"),
    LE("d.pct", "%d%% (Esc cancels)", "%d%% (Échap annule)", "%d%% (Esc annulla)", "%d%% (Esc bricht ab)", "%d%% (Esc cancela)"),
    LE("d.info", "%dx%d AA%dx = %.1f MPixel samples - fmt by extension", "%dx%d AA%dx = %.1f MPixel d'échantillons - fmt selon extension", "%dx%d AA%dx = %.1f MPixel di campioni - fmt da estensione", "%dx%d AA%dx = %.1f MPixel Samples - Format nach Endung", "%dx%d AA%dx = %.1f MPixel de muestras - fmt por extensión"),
    LE("d.hint", "Return = Save, Esc = Cancel", "Entrée = Enregistrer, Échap = Annuler", "Invio = Salva, Esc = Annulla", "Eingabe = Speichern, Esc = Abbrechen", "Intro = Guardar, Esc = Cancelar"),
    LE("d.asview", "As view (AA%dx)", "Comme la vue (AA%dx)", "Come vista (AA%dx)", "Wie Ansicht (AA%dx)", "Como la vista (AA%dx)"),
    LE("d.off", "AA 1x (off)", "AA 1x (inactif)", "AA 1x (off)", "AA 1x (aus)", "AA 1x (off)"),
    LE("d.curview", "Current view %dx%d", "Vue actuelle %dx%d", "Vista corrente %dx%d", "Aktuelle Ansicht %dx%d", "Vista actual %dx%d"),
    LE("d.disp4k", "Screen Proportions %dx%d", "Proportions écran %dx%d", "Proporzioni schermo %dx%d", "Bildschirmproportionen %dx%d", "Proporciones pantalla %dx%d"),
    LE("d.custom", "Custom %dx%d", "Personnalisé %dx%d", "Personalizzato %dx%d", "Eigene %dx%d", "Personalizado %dx%d"),
    LE("d.customrow", "Custom…", "Personnalisé…", "Personalizzato…", "Benutzerdefiniert…", "Personalizado…"),
    LE("d.wxh", "Width × height:", "Largeur × hauteur :", "Larghezza × altezza:", "Breite × Höhe:", "Ancho × alto:"),
    LE("d.pre0", "Laptop", "Portable", "Portatile", "Laptop", "Portátil"),
    LE("d.pre1", "Full HD", "Full HD", "Full HD", "Full HD", "Full HD"),
    LE("d.pre2", "2K QHD", "2K QHD", "2K QHD", "2K QHD", "2K QHD"),
    LE("d.pre3", "4K UHD", "4K UHD", "4K UHD", "4K UHD", "4K UHD"),
    LE("d.pre4", "Double 4K", "Double 4K", "Doppio 4K", "Doppel-4K", "Doble 4K"),
    LE("d.pre5", "Motorola Edge 50 Fusion", "Motorola Edge 50 Fusion", "Motorola Edge 50 Fusion", "Motorola Edge 50 Fusion", "Motorola Edge 50 Fusion"),
    LE("d.pre6", "Motorola Edge 70 Pro", "Motorola Edge 70 Pro", "Motorola Edge 70 Pro", "Motorola Edge 70 Pro", "Motorola Edge 70 Pro"),
    LE("d.pre7", "OnePlus 8 Pro", "OnePlus 8 Pro", "OnePlus 8 Pro", "OnePlus 8 Pro", "OnePlus 8 Pro"),
    LE("d.pre8", "OnePlus 5", "OnePlus 5", "OnePlus 5", "OnePlus 5", "OnePlus 5"),
    /* about box */
    LE("a.l1", "MandelF linux-c v%s", "MandelF linux-c v%s", "MandelF linux-c v%s", "MandelF linux-c v%s", "MandelF linux-c v%s"),
    LE("a.l2", "Native X11 viewer - same math as generic-python.", "Visionneuse X11 native - même calcul que generic-python.", "Visore X11 nativo - stessa matematica di generic-python.", "Nativer X11-Betrachter - gleiche Mathematik wie generic-python.", "Visor X11 nativo - misma matemática que generic-python."),
    LE("a.l3", "Menu bar on top: File / View / Generate / Help.", "Barre de menus en haut : Fichier / Affichage / Générer / Aide.", "Barra dei menu in alto: File / Visualizza / Genera / Aiuto.", "Menüleiste oben: Datei / Ansicht / Erzeugen / Hilfe.", "Barra de menú arriba: Archivo / Ver / Generar / Ayuda."),
    LE("a.l4", "Wheel zoom | click 2x | drag pan | s save | b bench | q quit", "Molette zoom | clic 2x | glisser déplacer | s enregistrer | b bench | q quitter", "Rotella zoom | click 2x | trascina panoramica | s salva | b bench | q esci", "Rad Zoom | Klick 2x | Ziehen Schwenken | s speichern | b Bench | q Ende", "Rueda zoom | clic 2x | arrastrar desplazar | s guardar | b prueba | q salir"),
    LE("a.l5", "Click or press any key to close.", "Cliquez ou touchez une touche pour fermer.", "Click o premi un tasto per chiudere.", "Klicken oder Taste drücken zum Schließen.", "Clic o pulse una tecla para cerrar."),
    /* zenity dialog titles (the picker itself stays in OS language) */
    LE("z.saveZone", "Save zone", "Enregistrer zone", "Salva zona", "Zone speichern", "Guardar zona"),
    LE("z.loadZone", "Load zone", "Charger zone", "Carica zona", "Zone laden", "Cargar zona"),
    LE("z.saveFav", "Save favorite zone", "Enregistrer zone favorite", "Salva zona preferita", "Favoritenzone speichern", "Guardar zona favorita"),
    LE("z.pickOpen", "Favorite zones (pick one to open)", "Zones favorites (choisir)", "Zone preferite (scegline una)", "Favoritenzonen (eine wählen)", "Zonas favoritas (elegir una)"),
    LE("z.pickDel", "Delete favorite (pick one)", "Supprimer favori (choisir)", "Elimina preferito (scegline uno)", "Favorit löschen (wählen)", "Eliminar favorita (elegir una)"),
    LE("z.saveVideo", "Save zoom video", "Enregistrer vidéo du zoom", "Salva video zoom", "Zoomvideo speichern", "Guardar video del zoom"),
    LE("z.saveImage", "Save image", "Enregistrer image", "Salva immagine", "Bild speichern", "Guardar imagen"),
    LE("z.log", "Log / diagnostics", "Journal / diagnostic", "Registro / diagnostica", "Protokoll / Diagnose", "Registro / diagnóstico"),
    LE("z.lang", "Language", "Langue", "Lingua", "Sprache", "Idioma"),
    LE("z.frame", "Screenshot frame", "Cadre de capture", "Frame screenshot", "Screenshot-Rahmen", "Marco de captura"),
    LE("z.sys", "System default", "Système (défaut)", "Sistema (predefinito)", "System (Standard)", "Sistema (predeterminado)"),
};

static const char *tr(const char *key) {
    for (size_t i = 0; i < sizeof LTAB / sizeof LTAB[0]; i++)
        if (!strcmp(LTAB[i].key, key)) {
            const char *s = LTAB[i].s[LANG_IX];
            return (s && *s) ? s : LTAB[i].s[0];
        }
    return key;
}

static void settings_path(char *out, size_t n) {
    const char *h = getenv("HOME");
    if (!h || !*h) h = ".";
    snprintf(out, n, "%s/.config/MandelF/settings.json", h);
}

/* mkdir -p without a shell (no quoting pitfalls with odd $HOME). */
static void mkpath(const char *path) {
    char tmp[512];
    snprintf(tmp, sizeof tmp, "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') { *p = 0; mkdir(tmp, 0755); *p = '/'; }
    }
    mkdir(tmp, 0755);
}

static void save_settings(int wx, int wy) {
    char path[512];
    settings_path(path, sizeof path);
    size_t tml = strlen(path) + 5;
    char *tm = malloc(tml);
    FILE *f;
    int aai;
    if (!tm) return;
    snprintf(tm, tml, "%s.tmp", path);
    f = fopen(tm, "w");
    if (!f) { /* try creating the dir once */
        const char *h = getenv("HOME");
        if (h && *h) {
            char dir[512];
            snprintf(dir, sizeof dir, "%s/.config/MandelF", h);
            mkpath(dir);
            f = fopen(tm, "w");
        }
        if (!f) { free(tm); return; }
    }
    aai = (AA == 1) ? 0 : (AA == 2) ? 1 : (AA == 4) ? 2 : 3;
    if (SAVE_CUSTOM_W < 320 || SAVE_CUSTOM_W > 16384 ||
        SAVE_CUSTOM_H < 320 || SAVE_CUSTOM_H > 16384) {
        SAVE_CUSTOM_W = 0; SAVE_CUSTOM_H = 0;
    }
    fprintf(f, "{\n  \"IterAuto\": %s,\n  \"MaxIter\": %d,\n"
               "  \"Palette\": %d,\n  \"AaIndex\": %d,\n"
               "  \"Engine\": \"Cpu\",\n  \"Gpu\": \"\",\n"
               "  \"Single\": %s,\n  \"Julia\": %s,\n"
               "  \"Jcx\": %.17g,\n  \"Jcy\": %.17g,\n"
               "  \"WinX\": %d,\n  \"WinY\": %d,\n"
               "  \"WinW\": %d,\n  \"WinH\": %d,\n"
               "  \"CustomW\": %d,\n  \"CustomH\": %d,\n"
               "  \"Language\": \"%s\"\n}\n",
            MI_AUTO_ON ? "true" : "false", MI_MAN,
            PAL_I, aai,
            PREC_F32 ? "true" : "false",
            JULIA ? "true" : "false", JCX, JCY, wx, wy, VW, VH,
            SAVE_CUSTOM_W, SAVE_CUSTOM_H,
            (lang_ix_for_code(LANG) >= 0 || !strcmp(LANG, "auto")) ? LANG : "auto");
    if (fflush(f) != 0 || ferror(f)) {
        fclose(f);
        remove(tm);
        free(tm);
        return;
    }
    fclose(f);
    /* crash-safe replace (a missing file falls back to defaults) */
    /* crash-safe replace (a missing file falls back to defaults) */
    if (wcommit(tm, path) != 0)
        snprintf(STATUS_MSG, sizeof STATUS_MSG, "%s", tr("s.setErr"));
    free(tm);
}

static void load_settings(int *wx, int *wy) {
    char path[512];
    settings_path(path, sizeof path);
    char *js = read_file(path, NULL);
    if (!js) return; /* missing -> defaults, no error */
    int mi = jgeti(js, "MaxIter", MI_MAN);
    if (mi < MI_AUTO_MIN) mi = MI_AUTO_MIN;
    if (mi > MI_AUTO_MAX) mi = MI_AUTO_MAX;
    MI_MAN = mi;
    MI_AUTO_ON = jgetb(js, "IterAuto", MI_AUTO_ON);
    int pal = jgeti(js, "Palette", PAL_I);
    if (pal < 0 || pal > 6) pal = 0;
    PAL_I = pal;
    int aai = jgeti(js, "AaIndex", 0);
    AA = (aai == 0) ? 1 : (aai == 1) ? 2 : (aai == 2) ? 4 : 8;
    PREC_F32 = jgetb(js, "Single", PREC_F32);
    JULIA = jgetb(js, "Julia", JULIA);
    double jcx = jgetd(js, "Jcx", JCX), jcy = jgetd(js, "Jcy", JCY);
    if (isfinite(jcx) && isfinite(jcy)) { JCX = jcx; JCY = jcy; }
    int x = jgeti(js, "WinX", *wx), y = jgeti(js, "WinY", *wy);
    int w = jgeti(js, "WinW", VW), h = jgeti(js, "WinH", VH);
    if (x < -4096) x = -4096;
    if (x > 4096) x = 4096;
    if (y < -4096) y = -4096;
    if (y > 4096) y = 4096;
    if (w < 64) w = 64;
    if (w > 4096) w = 4096;
    /* chrome (92) + status (22) need 114; keep 16 visible rows */
    if (h < 130) h = 130;
    if (h > 4096) h = 4096;
    *wx = x; *wy = y; VW = w; VH = h;
    {
        int cw = jgeti(js, "CustomW", 0), ch = jgeti(js, "CustomH", 0);
        if (cw >= 320 && cw <= 16384 && ch >= 320 && ch <= 16384) {
            SAVE_CUSTOM_W = cw; SAVE_CUSTOM_H = ch;
        } else {
            SAVE_CUSTOM_W = 0; SAVE_CUSTOM_H = 0;
        }
    }
    jgets(js, "Language", LANG, sizeof LANG, "auto");
    lang_resolve();
    free(js);
}

static void zone_to_json(char *out, size_t n) {
    snprintf(out, n,
             "{\n  \"CenterX\": %.17g,\n  \"CenterY\": %.17g,\n"
             "  \"Scale\": %.17g,\n  \"MaxIter\": %d,\n"
             "  \"Julia\": %s,\n  \"Jcx\": %.17g,\n  \"Jcy\": %.17g\n}\n",
             CX, CY, HALF * 2.0, MI_AUTO_ON ? eff_mi() : MI_MAN,
             JULIA ? "true" : "false", JCX, JCY);
}

/* Apply a zone JSON; returns NULL on success or a static error string. */
static const char *zone_apply(const char *js) {
    double cx = jgetd(js, "CenterX", CX), cy = jgetd(js, "CenterY", CY);
    double sc = jgetd(js, "Scale", HALF * 2.0);
    if (!isfinite(cx) || !isfinite(cy) || !isfinite(sc) || sc <= 0)
        return "invalid zone: Center/Scale must be finite, Scale > 0";
    int mi = jgeti(js, "MaxIter", MI_MAN);
    if (mi < MI_AUTO_MIN) mi = MI_AUTO_MIN;
    if (mi > MI_AUTO_MAX) mi = MI_AUTO_MAX;
    int jul = jgetb(js, "Julia", 0);
    double jcx = jgetd(js, "Jcx", -0.7), jcy = jgetd(js, "Jcy", 0.27015);
    if (!isfinite(jcx) || !isfinite(jcy)) { jcx = -0.7; jcy = 0.27015; }
    CX = cx; CY = cy; HALF = sc / 2.0;
    if (HALF < MIN_HALF) HALF = MIN_HALF;
    MI_MAN = mi; MI_AUTO_ON = 0;
    JULIA = jul; JCX = jcx; JCY = jcy;
    return NULL;
}

static void hist_push(void) {
    if (HP < HN - 1) HN = HP + 1; /* drop forward */
    if (HN == 200) {
        memmove(HIST, HIST + 1, sizeof HIST - sizeof HIST[0]);
        HN--;
    }
    HIST[HN] = (Zone){CX, CY, HALF, JCX, JCY, MI_MAN, MI_AUTO_ON,
                      AA, PAL_I, PREC_F32, JULIA};
    HP = HN;
    HN++;
}

static int hist_go(int dir) {
    int n = HP + dir;
    if (n < 0 || n >= HN) return 0;
    HP = n;
    Zone *z = &HIST[HP];
    CX = z->cx; CY = z->cy; HALF = z->half;
    JCX = z->jcx; JCY = z->jcy;
    MI_MAN = z->mi_man; MI_AUTO_ON = z->mi_auto;
    AA = z->aa; PAL_I = z->pal; PREC_F32 = z->f32; JULIA = z->jul;
    return 1;
}

static Cursor BUSY_CUR = None;

/* Native file dialog via zenity (platform tool, no custom UI). defname/title
 * are shell-escaped: $HOME with an apostrophe must not break quoting. */
static void shell_escape(char *out, size_t n, const char *s) {
    /* ' -> '\'' inside single quotes */
    size_t o = 0;
    for (; *s && o + 4 < n; s++) {
        if (*s == '\'') {
            memcpy(out + o, "'\\''", 4);
            o += 4;
        } else {
            out[o++] = *s;
        }
    }
    out[o] = 0;
}
static int zenity_file(char *out, size_t n, int save, const char *title,
                       const char *defname, const char *filters) {
    char cmd[1400];
    char fb[128] = "";
    char esct[256];
    if (defname && *defname) {
        char esc[512];
        shell_escape(esc, sizeof esc, defname);
        snprintf(fb, sizeof fb, "--filename='%s'", esc);
    }
    shell_escape(esct, sizeof esct, title ? title : "");
    snprintf(cmd, sizeof cmd,
             "zenity --file-selection %s --title='%s' %s %s 2>/dev/null",
             save ? "--save --confirm-overwrite" : "", esct, fb,
             filters ? filters : "");
    FILE *p = popen(cmd, "r");
    if (!p) return 0;
    if (!fgets(out, (int)n, p)) { pclose(p); return 0; }
    pclose(p);
    size_t L = strlen(out);
    while (L && (out[L - 1] == '\n' || out[L - 1] == '\r')) out[--L] = 0;
    return L > 0;
}

/* Favorites: plain zone JSON files in ~/.config/MandelF/zone (SPEC §5.9).
 * Unlike the reference submenu UI, linux-c picks through native zenity
 * lists (same pattern as zone load/save); files stay inside the dir. */
static void fav_dir(char *out, size_t n) {
    const char *h = getenv("HOME");
    if (!h || !*h) h = ".";
    snprintf(out, n, "%s/.config/MandelF/zone", h);
}

/* Sorted *.json listing (case-insensitive). Names with apostrophes are
 * skipped: picker commands are shell-quoted.
 * shortcut: shell-quoted zenity lists; rename such files to open them. */
static int fav_name_cmp(const void *a, const void *b) {
    return strcasecmp((const char *)a, (const char *)b);
}

static int fav_list_in(const char *dir, char names[][256], int cap) {
    DIR *d = opendir(dir);
    if (!d) return 0;
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d)) && n < cap) {
        size_t L = strlen(e->d_name);
        if (L < 6 || L >= 256) continue;
        if (strchr(e->d_name, '\'')) continue;
        const char *ext = e->d_name + L - 5;
        if (strcmp(ext, ".json") && strcmp(ext, ".JSON")) continue;
        snprintf(names[n], 256, "%s", e->d_name);
        n++;
    }
    closedir(d);
    qsort(names, n, sizeof names[0], fav_name_cmp);
    return n;
}

static int fav_list(char names[][256], int cap) {
    char dir[512];
    fav_dir(dir, sizeof dir);
    return fav_list_in(dir, names, cap);
}

/* Radiolist picker over the favorites; returns 1 + name on pick. */
static int fav_pick(char *out, size_t n, const char *title) {
    char names[64][256];
    int nf = fav_list(names, 64);
    if (!nf) {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, "%s", tr("s.favNone"));
        printf("favorite: none yet\n");
        return 0;
    }
    char cmd[8192], line[256];
    size_t off = (size_t)snprintf(cmd, sizeof cmd,
        "zenity --list --radiolist --title='%s' "
        "--column='' --column='Favorite' ", title);
    for (int i = 0; i < nf; i++) {
        off += (size_t)snprintf(cmd + off, sizeof cmd - off,
            "%s '%s' ", i ? "FALSE" : "TRUE", names[i]);
        if (off >= sizeof cmd - 64) break;
    }
    strncat(cmd, "2>/dev/null", sizeof cmd - strlen(cmd) - 1);
    FILE *p = popen(cmd, "r");
    if (!p) return 0;
    if (!fgets(line, sizeof line, p)) { pclose(p); return 0; }
    pclose(p);
    /* Exact match on the picked row: zenity prints "TRUE|<name>", so take
       the text after the last '|' and compare exactly. The old strstr picked
       the first name that is a substring of the output (a.json won over
       ab.json), opening or even deleting the wrong favorite. A name with '|'
       in it matches nothing and the pick is ignored (fail closed). */
    char *sel = strrchr(line, '|');
    sel = sel ? sel + 1 : line;
    size_t L = strlen(sel);
    while (L && (sel[L - 1] == '\n' || sel[L - 1] == '\r')) sel[--L] = 0;
    for (int i = 0; i < nf; i++)
        if (!strcmp(sel, names[i])) {
            if (L >= n) L = n - 1;
            memcpy(out, names[i], L);
            out[L] = 0;
            return 1;
        }
    return 0;
}

static void do_fav_save(void) {
    char dir[512], path[1024], def[1120], js[512];
    fav_dir(dir, sizeof dir);
    mkpath(dir);
    snprintf(def, sizeof def, "%s/favorite.json", dir);
    if (!zenity_file(path, sizeof path, 1, tr("z.saveFav"), def,
                     "--file-filter='Mandelbrot zone | *.json'")) return;
    size_t dl = strlen(dir);
    if (strncmp(path, dir, dl) != 0 || (path[dl] != '/' && path[dl] != 0)) {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.favOutside"), dir);
        printf("favorite: outside %s\n", dir);
        return;
    }
    zone_to_json(js, sizeof js);
    size_t tml = strlen(path) + 5;
    char *tm = malloc(tml);
    FILE *f;
    int rc = -1;
    if (!tm) {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, "%s", tr("s.favOOM"));
        return;
    }
    snprintf(tm, tml, "%s.tmp", path);
    f = fopen(tm, "w");
    if (f) {
        if (fputs(js, f) >= 0 && fflush(f) == 0 && !ferror(f)) rc = 0;
        fclose(f);
    }
    if (rc == 0) rc = wcommit(tm, path);
    if (rc != 0) remove(tm);
    free(tm);
    if (rc == 0) {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.favSaved"),
                 path);
        printf("favorite saved: %s\n", path);
    } else {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.cannotWrite"), path);
        printf("favorite: cannot write %s\n", path);
    }
}

static int do_fav_open(void) {
    char name[256], dir[512], path[1024];
    if (!fav_pick(name, sizeof name, tr("z.pickOpen")))
        return 0;
    fav_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/%s", dir, name);
    char *js = read_file(path, NULL);
    if (!js) {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.cannotRead"), path);
        printf("favorite: cannot read %s\n", path);
        return 0;
    }
    const char *err = zone_apply(js);
    free(js);
    if (err) {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.zoneErr"), err);
        printf("favorite: %s (%s)\n", err, path);
        return 0;
    }
    hist_push();
    printf("favorite loaded: %s\n", path);
    return 1;
}

static void do_fav_delete(void) {
    char name[256], dir[512], path[1024];
    if (!fav_pick(name, sizeof name, tr("z.pickDel"))) return;
    fav_dir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/%s", dir, name);
    if (remove(path) == 0) {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.favDeleted"),
                 name);
        printf("favorite deleted: %s\n", path);
    } else {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.favCannotDel"),
                 name);
        printf("favorite: cannot delete %s\n", path);
    }
}

/* Language picker (SPEC §5.13 View → Language): native zenity radiolist
 * with a checkmark on the current choice (same pattern as favorites:
 * raw X11 has no submenus). The choice persists in settings.json and
 * applies live (menus/toolbar/status/dialogs repaint). */
static void do_language(void) {
    char sysrow[64], cmd[2048], line[256];
    snprintf(sysrow, sizeof sysrow, "%s", tr("z.sys"));
    const char *rows[6];
    rows[0] = sysrow;
    for (int i = 0; i < 5; i++) rows[i + 1] = LANG_AUTON[i];
    int cur = (!strcmp(LANG, "auto") || !LANG[0]) ? -1 : lang_ix_for_code(LANG);
    size_t off = (size_t)snprintf(cmd, sizeof cmd,
        "zenity --list --radiolist --title='%s' "
        "--column='' --column='%s' ", tr("z.lang"), tr("z.lang"));
    for (int i = 0; i < 6; i++) {
        off += (size_t)snprintf(cmd + off, sizeof cmd - off,
            "%s '%s' ", ((i == 0 && cur < 0) || (i - 1 == cur)) ? "TRUE" : "FALSE",
            rows[i]);
        if (off >= sizeof cmd - 64) break;
    }
    strncat(cmd, "2>/dev/null", sizeof cmd - strlen(cmd) - 1);
    FILE *p = popen(cmd, "r");
    if (!p) return;
    if (!fgets(line, sizeof line, p)) { pclose(p); return; }
    pclose(p);
    /* same "TRUE|<name>" shape as fav_pick: match after the last '|' */
    char *sel = strrchr(line, '|');
    sel = sel ? sel + 1 : line;
    size_t L = strlen(sel);
    while (L && (sel[L - 1] == '\n' || sel[L - 1] == '\r')) sel[--L] = 0;
    char code[8] = "";
    if (!strcmp(sel, sysrow)) snprintf(code, sizeof code, "auto");
    else {
        static const char *want[5] = {"en", "fr", "it", "de", "es"};
        for (int i = 0; i < 5; i++)
            if (!strcmp(sel, LANG_AUTON[i])) snprintf(code, sizeof code, "%s", want[i]);
    }
    if (!code[0]) return; /* no exact match: ignore */
    if (!strcmp(code, LANG)) return; /* unchanged */
    snprintf(LANG, sizeof LANG, "%s", code);
    lang_resolve();
    snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.langSet"), LANG_AUTON[LANG_IX]);
    printf("language: %s\n", LANG);
    show_frame(1);
}

/* Screenshot-frame picker (View menu): native zenity radiolist with the
 * same sizes/orientations as the save dialog (off, 4K display, the SAVE_SIZES
 * presets incl. portrait phones, Custom). The choice draws a dashed guide
 * over the fractal area (see draw_screenshot_frame). */
static void do_frame_picker(void) {
    char rows[12][64];
    int fw[12], fh[12];
    int n = 0;
    snprintf(rows[n], sizeof rows[n], "%s", tr("m.frameoff"));
    fw[n] = 0; fh[n] = 0; n++;
    {
        int dw, dh;
        save_4k_display(&dw, &dh);
        snprintf(rows[n], sizeof rows[n], tr("d.disp4k"), dw, dh);
        fw[n] = dw; fh[n] = dh; n++;
    }
    for (size_t i = 0; i < sizeof SAVE_SIZES / sizeof SAVE_SIZES[0]; i++) {
        save_preset_label(rows[n], sizeof rows[n], i);
        fw[n] = SAVE_SIZES[i].w; fh[n] = SAVE_SIZES[i].h; n++;
    }
    {
        int cw, ch;
        if (SAVE_CUSTOM_W >= 320 && SAVE_CUSTOM_W <= 16384 &&
            SAVE_CUSTOM_H >= 320 && SAVE_CUSTOM_H <= 16384) {
            cw = SAVE_CUSTOM_W; ch = SAVE_CUSTOM_H;
        } else {
            int vw = VW, vh = VH - CHROME_TOP - STATUS_H;
            cw = vw < 320 ? 320 : vw;
            ch = vh < 240 ? 240 : vh;
        }
        snprintf(rows[n], sizeof rows[n], "%s", tr("d.customrow"));
        fw[n] = cw; fh[n] = ch; n++;
    }
    char cmd[4096], line[256], esctitle[256];
    char escrow[12][160];
    shell_escape(esctitle, sizeof esctitle, tr("z.frame"));
    int cur = 0;
    for (int i = 0; i < n; i++)
        if (fw[i] == FRAME_W && fh[i] == FRAME_H) cur = i;
    size_t off = (size_t)snprintf(cmd, sizeof cmd,
        "zenity --list --radiolist --title='%s' "
        "--column='' --column='%s' ", esctitle, esctitle);
    for (int i = 0; i < n; i++) {
        shell_escape(escrow[i], sizeof escrow[i], rows[i]);
        off += (size_t)snprintf(cmd + off, sizeof cmd - off,
            "%s '%s' ", i == cur ? "TRUE" : "FALSE", escrow[i]);
        if (off >= sizeof cmd - 64) break;
    }
    strncat(cmd, "2>/dev/null", sizeof cmd - strlen(cmd) - 1);
    FILE *p = popen(cmd, "r");
    if (!p) return;
    if (!fgets(line, sizeof line, p)) { pclose(p); return; }
    pclose(p);
    char *sel = strrchr(line, '|');
    sel = sel ? sel + 1 : line;
    size_t L = strlen(sel);
    while (L && (sel[L - 1] == '\n' || sel[L - 1] == '\r')) sel[--L] = 0;
    for (int i = 0; i < n; i++) {
        if (!strcmp(sel, rows[i]) && (fw[i] != FRAME_W || fh[i] != FRAME_H)) {
            FRAME_W = fw[i]; FRAME_H = fh[i];
            show_frame(1);
            break;
        }
    }
}

static int do_zone_load(void) {
    char path[1024];
    if (!zenity_file(path, sizeof path, 0, tr("z.loadZone"), NULL,
                     "--file-filter='Mandelbrot zone | *.json'")) return 0;
    char *js = read_file(path, NULL);
    if (!js) {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.cannotRead"), path);
        printf("zone: cannot read %s\n", path);
        return 0;
    }
    const char *err = zone_apply(js);
    free(js);
    if (err) {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.zoneErr"), err);
        printf("zone: %s (%s)\n", err, path);
        return 0;
    }
    hist_push();
    printf("zone loaded: %s\n", path);
    return 1;
}

static void do_zone_save(void) {
    char path[1024];
    if (!zenity_file(path, sizeof path, 1, tr("z.saveZone"), "zone.json",
                     "--file-filter='Mandelbrot zone | *.json'")) return;
    char js[512];
    size_t tml = strlen(path) + 5;
    char *tm = malloc(tml);
    FILE *f;
    int rc = -1;
    zone_to_json(js, sizeof js);
    if (!tm) {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, "%s", tr("s.zoneOOM"));
        return;
    }
    snprintf(tm, tml, "%s.tmp", path);
    f = fopen(tm, "w");
    if (!f) {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.cannotWrite"), path);
        printf("zone: cannot write %s\n", path);
        free(tm);
        return;
    }
    if (fputs(js, f) < 0 || fflush(f) != 0 || ferror(f)) rc = -1;
    fclose(f);
    if (rc == 0) rc = wcommit(tm, path);
    if (rc != 0) remove(tm);
    free(tm);
    if (rc == 0) {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.zoneSaved"), path);
        printf("zone saved: %s\n", path);
    } else {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.cannotWrite"), path);
        printf("zone: cannot write %s\n", path);
    }
}

/* --- minimal menu bar (raw X11, no toolkit) ---
 * SPEC §5.13: titles and items come from the language tables (English
 * fallback); the Language entry opens a native radiolist picker (same
 * pattern as favorites: raw X11 has no submenus). */
static const char *MKEY_FILE[] = {"m.load", "m.save",
    NULL, "m.bench", NULL, "m.quit"};
static const char *MKEY_VIEW[] = {"m.back", "m.fwd",
    NULL, "m.julia", "m.match", "m.frame", NULL, "m.addfav",
    "m.favs", "m.delfav", "m.lang"};
static const char *MKEY_GEN[] = {"m.shot", "m.video",
    "m.backset"};
static const char *MKEY_HELP[] = {"m.about", NULL, "m.log",
    "m.printkeys"};
static const char **MKEYS[4] = {MKEY_FILE, MKEY_VIEW, MKEY_GEN, MKEY_HELP};
static const int MENU_N[4] = {6, 11, 3, 4};
static const char *MKEY_TITLE[4] = {"m.file", "m.view", "m.gen", "m.help"};

static const char *title_text(int top) { return tr(MKEY_TITLE[top]); }

/* Text of a menu row (NULL = separator). The Julia row shows the live
 * on/off state; the static buffer is used immediately by the caller. */
static const char *menu_text(int top, int idx) {
    const char *k = MKEYS[top][idx];
    if (!k) return NULL;
    if (!strcmp(k, "m.julia")) {
        static char jb[96];
        snprintf(jb, sizeof jb, tr("m.julia"), tr(JULIA ? "m.on" : "m.off"));
        return jb;
    }
    return tr(k);
}
static int MENU_OPEN = -1;
static int SHOW_ABOUT = 0;
static int TITLE_X[4], TITLE_W[4];

/* --- toolbar (SPEC §5.2, raw X11) --- */
enum { T_HOME, T_RESET, T_BENCH, T_MIM, T_MIP, T_MIVAL, T_AUTO,
       T_PAL, T_AA, T_GPU, T_P32, T_P64, T_JULIA };
typedef struct { int x, y, w, h, id; } TRect;
static TRect TRECS[16];
static int TRE_N = 0;

/* Display handles shared with helpers (set once in main). */
static Display *G_D;
static Window G_WIN;
static GC G_GC;
static XFontStruct *G_FS;
static XFontStruct *G_FSB = NULL; /* bold UI font, may be NULL */
static XImage *G_IMG;
static int G_SCR;

/* Best-effort modern bitmap sans (schumacher-clean), graceful fallback to
 * misc-fixed then "fixed". Core X11 fonts only: no new dependencies. */
static XFontStruct *load_ui_font(Display *d, int bold) {
    static const char *reg[] = {
        "-adobe-helvetica-medium-r-normal--12-120-75-75-p-0-iso8859-1",
        "-schumacher-clean-medium-r-normal--12-120-75-75-c-60-iso8859-1",
        "-misc-fixed-medium-r-normal--13-120-75-75-c-70-iso8859-1",
        "fixed", NULL };
    static const char *bld[] = {
        "-adobe-helvetica-bold-r-normal--12-120-75-75-p-0-iso8859-1",
        "-schumacher-clean-bold-r-normal--12-120-75-75-c-60-iso646.1991-irv",
        NULL };
    const char **names = bold ? bld : reg;
    for (int i = 0; names[i]; i++) {
        XFontStruct *f = XLoadQueryFont(d, names[i]);
        if (f) return f;
    }
    return NULL;
}

/* Xft antialiased text via dlopen (no build dependency): when libXft.so.2
 * loads and DejaVu Sans opens, all UI text goes through Xft; otherwise the
 * bitmap core-font path below runs unchanged. ABI declarations below mirror
 * libXft 2.x (stable since 2003); only opaque pointers cross the boundary
 * except XftColor/XGlyphInfo (fixed 16/10-byte layouts). */
typedef unsigned char XFTC8;
typedef struct { unsigned short red, green, blue, alpha; } XRenderColor;
typedef struct { unsigned short width, height; short x, y, xOff, yOff; } XGlyphInfo;
typedef struct { int ascent, descent, height, max_advance_width; } XftFontMetrics;
typedef struct { unsigned long pixel; XRenderColor color; } XftColor;
typedef struct _XftFont XftFont;
typedef struct _XftDraw XftDraw;
static void *XFT_LIB = NULL;
static XftFont *(*pXftFontOpenName)(void *, int, const char *, ...) = NULL;
static void (*pXftFontClose)(void *, XftFont *) = NULL;
static XftDraw *(*pXftDrawCreate)(void *, unsigned long, void *, unsigned long) = NULL;
static void (*pXftDrawDestroy)(XftDraw *) = NULL;
static void (*pXftDrawStringUtf8)(XftDraw *, XftColor *, XftFont *, int, int,
                                  const XFTC8 *, int) = NULL;
static void (*pXftTextExtentsUtf8)(void *, XftFont *, const XFTC8 *, int,
                                   XGlyphInfo *) = NULL;
static int (*pXftColorAllocValue)(void *, void *, unsigned long,
                                  const XRenderColor *, XftColor *) = NULL;
static void (*pXftColorFree)(void *, void *, unsigned long, XftColor *) = NULL;
static XftFont *G_XFT = NULL, *G_XFTB = NULL;
static Visual *G_VIS = NULL;
static Colormap G_CMAP = None;
static int G_XFT_OK = 0;
/* one XftDraw per paint target (BACKING pixmap, bench/save pixmaps) */
static XftDraw *XD_MAIN = NULL, *XD_BENCH = NULL, *XD_SAVE = NULL;
static XftDraw *XD_CUR = NULL; /* target of the current paint function */

static void xft_sym(void **fp, const char *name, int *ok) {
    *fp = dlsym(XFT_LIB, name);
    if (!*fp) *ok = 0;
}

static void xft_init(Display *d, int scr) {
    XFT_LIB = dlopen("libXft.so.2", RTLD_NOW | RTLD_LOCAL);
    if (!XFT_LIB) XFT_LIB = dlopen("libXft.so", RTLD_NOW | RTLD_LOCAL);
    if (!XFT_LIB) return;
    int ok = 1;
    xft_sym((void **)&pXftFontOpenName, "XftFontOpenName", &ok);
    xft_sym((void **)&pXftFontClose, "XftFontClose", &ok);
    xft_sym((void **)&pXftDrawCreate, "XftDrawCreate", &ok);
    xft_sym((void **)&pXftDrawDestroy, "XftDrawDestroy", &ok);
    xft_sym((void **)&pXftDrawStringUtf8, "XftDrawStringUtf8", &ok);
    xft_sym((void **)&pXftTextExtentsUtf8, "XftTextExtentsUtf8", &ok);
    xft_sym((void **)&pXftColorAllocValue, "XftColorAllocValue", &ok);
    xft_sym((void **)&pXftColorFree, "XftColorFree", &ok);
    if (!ok) { dlclose(XFT_LIB); XFT_LIB = NULL; return; }
    G_VIS = DefaultVisual(d, scr);
    G_CMAP = DefaultColormap(d, scr);
    G_XFT = pXftFontOpenName(d, scr, "DejaVu Sans:size=10", (char *)0);
    G_XFTB = pXftFontOpenName(d, scr, "DejaVu Sans:bold:size=10", (char *)0);
    if (!G_XFT || !G_XFTB) {
        if (G_XFT) pXftFontClose(d, G_XFT);
        if (G_XFTB) pXftFontClose(d, G_XFTB);
        G_XFT = G_XFTB = NULL;
        dlclose(XFT_LIB); XFT_LIB = NULL;
        return;
    }
    G_XFT_OK = 1;
}

static XftDraw *xft_draw_new(Drawable dr) {
    if (!G_XFT_OK) return NULL;
    return pXftDrawCreate(G_D, dr, G_VIS, G_CMAP);
}

static void xft_draw_free(XftDraw **p) {
    if (*p) { pXftDrawDestroy(*p); *p = NULL; }
}

/* Preallocated Xft colors for the palette entries used as text. */
#define XFTC_MAX 8
static struct { unsigned long px; XftColor c; } XFTC[XFTC_MAX];
static int NXFTC = 0;

static XftColor *xft_color(unsigned long px) {
    for (int i = 0; i < NXFTC; i++)
        if (XFTC[i].px == px) return &XFTC[i].c;
    if (NXFTC >= XFTC_MAX) return &XFTC[0].c; /* fallback: text color */
    XRenderColor xr = { (unsigned short)(((px >> 16) & 0xFF) * 257),
                        (unsigned short)(((px >> 8) & 0xFF) * 257),
                        (unsigned short)((px & 0xFF) * 257), 0xFFFF };
    if (!pXftColorAllocValue(G_D, G_VIS, G_CMAP, &xr, &XFTC[NXFTC].c))
        return &XFTC[0].c;
    XFTC[NXFTC].px = px;
    return &XFTC[NXFTC++].c;
}

/* Measure (layout) + draw (paint) through Xft, else bitmap core fonts.
 * The core path is exactly the old behavior (explicit fg + font). */
static int ui_text_width(const char *s, int len, int bold) {
    if (G_XFT_OK) {
        XGlyphInfo e;
        pXftTextExtentsUtf8(G_D, bold ? G_XFTB : G_XFT,
                            (const XFTC8 *)s, len, &e);
        return e.xOff;
    }
    XFontStruct *fs = (bold && G_FSB) ? G_FSB : G_FS;
    return fs ? XTextWidth(fs, s, len) : 6 * len;
}

static void ui_draw_text(Display *d, Drawable t, GC gc, int x, int y,
                         const char *s, int len, unsigned long color,
                         int bold) {
    if (G_XFT_OK && XD_CUR) {
        pXftDrawStringUtf8(XD_CUR, xft_color(color),
                           bold ? G_XFTB : G_XFT, x, y,
                           (const XFTC8 *)s, len);
        return;
    }
    XSetForeground(d, gc, color);
    if (bold && G_FSB) XSetFont(d, gc, G_FSB->fid);
    else if (G_FS) XSetFont(d, gc, G_FS->fid);
    XDrawString(d, t, gc, x, y, s, len);
}

static void ui_draw_centered(Display *d, Drawable t, GC gc, const char *s,
                             int y, int ww, unsigned long color, int bold) {
    if (!s) return;
    int tw = ui_text_width(s, (int)strlen(s), bold);
    int x = (ww - tw) / 2;
    if (x < 0) x = 0;
    ui_draw_text(d, t, gc, x, y, s, (int)strlen(s), color, bold);
}

/* Filled rounded rect (GNOME-like radius, raw X11 arcs). */
static void fill_round(Display *d, Drawable w, GC gc,
                       int x, int y, int ww, int hh, int r) {
    if (r * 2 > ww) r = ww / 2;
    if (r * 2 > hh) r = hh / 2;
    if (r < 1) { XFillRectangle(d, w, gc, x, y, ww, hh); return; }
    XFillRectangle(d, w, gc, x + r, y, ww - 2 * r, hh);
    XFillRectangle(d, w, gc, x, y + r, ww, hh - 2 * r);
    XFillArc(d, w, gc, x, y, 2 * r, 2 * r, 90 * 64, 90 * 64);
    XFillArc(d, w, gc, x + ww - 2 * r, y, 2 * r, 2 * r, 0, 90 * 64);
    XFillArc(d, w, gc, x, y + hh - 2 * r, 2 * r, 2 * r, 180 * 64, 90 * 64);
    XFillArc(d, w, gc, x + ww - 2 * r, y + hh - 2 * r,
             2 * r, 2 * r, 270 * 64, 90 * 64);
}

/* Modern button: 1px rounded border (outer fill) + inner face, radius 6. */
static void round_btn(Display *d, Drawable w, GC gc, int x, int y,
                      int ww, int hh, unsigned long fill,
                      unsigned long line) {
    XSetForeground(d, gc, line);
    fill_round(d, w, gc, x, y, ww, hh, 6);
    XSetForeground(d, gc, fill);
    fill_round(d, w, gc, x + 1, y + 1, ww - 2, hh - 2, 5);
}

/* Center a top-level window over the main window (transient dialog style),
 * clamped to the screen. Modern placement: dialogs never pop at 0,0. */
static void place_centered(Window w, int ww, int wh) {
    int sw = DisplayWidth(G_D, G_SCR), sh = DisplayHeight(G_D, G_SCR);
    int px = 0, py = 0, pw = sw, ph = sh;
    XWindowAttributes at;
    if (G_WIN && XGetWindowAttributes(G_D, G_WIN, &at)) {
        px = at.x; py = at.y; pw = at.width; ph = at.height;
    }
    int x = px + (pw - ww) / 2, y = py + (ph - wh) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x + ww > sw) x = sw - ww;
    if (y + wh > sh) y = sh - wh;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    XMoveWindow(G_D, w, x, y);
    XSetTransientForHint(G_D, w, G_WIN);
}

static void busy_on(void) {
    if (BUSY_CUR) { XDefineCursor(G_D, G_WIN, BUSY_CUR); XFlush(G_D); }
}

static void busy_off(void) {
    if (BUSY_CUR) { XUndefineCursor(G_D, G_WIN); XFlush(G_D); }
}

/* --- render worker: expensive renders run off the UI thread ---
 * UI owns: view state (CX/CY/...), FRAME front buffer reads (under FMTX),
 * STATUS_MSG, chrome. Worker owns: job snapshots, private buffers.
 * Supersede = bump W_GEN (worker aborts at slice granularity);
 * Esc-cancel = W_CANCEL (bench/anim only). Progress + completion travel
 * back via ClientMessage (NOTIFY_ATOM) so only the UI thread calls X. */
static pthread_mutex_t WMTX = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t WCOND = PTHREAD_COND_INITIALIZER;
static pthread_mutex_t FMTX = PTHREAD_MUTEX_INITIALIZER;

/* In-memory event log (SPEC AppLog spirit, last 200 lines "HH:MM:SS  msg").
 * Own mutex: written from UI + worker threads. Shown via Help menu. */
#define ALOG_N 200
static char ALOG[ALOG_N][256];
static int ALOG_AT = 0, ALOG_HAVE = 0;
static pthread_mutex_t ALMTX = PTHREAD_MUTEX_INITIALIZER;

static void alogf(const char *fmt, ...) {
    char tmp[256], ts[16];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    time_t tt = time(NULL);
    struct tm *lt = localtime(&tt);
    if (lt)
        strftime(ts, sizeof ts, "%H:%M:%S", lt);
    else
        snprintf(ts, sizeof ts, "??:??:??");
    pthread_mutex_lock(&ALMTX);
    snprintf(ALOG[ALOG_AT], sizeof ALOG[0], "%s  %.200s", ts, tmp);
    ALOG_AT = (ALOG_AT + 1) % ALOG_N;
    if (ALOG_HAVE < ALOG_N) ALOG_HAVE++;
    pthread_mutex_unlock(&ALMTX);
}
static int W_GEN = 0, W_KIND = 0, W_HAVE_JOB = 0, W_QUIT = 0, W_CANCEL = 0;
static int W_MI, W_PAL, W_AA, W_F32, W_W, W_H, W_AN, W_JUL;
static int W_SW, W_SH, W_SAA, W_SFMT; /* save-file job params (W_KIND=4) */
static char W_SPATH[1024]; /* save-file destination (worker snapshot) */
static int W_VFR, W_VFPS; /* zoom-video job params (W_KIND=5) */
static char W_VPATH[1024]; /* video destination (worker snapshot) */
static double W_CX, W_CY, W_HALF, W_SX, W_SY, W_SS, W_JCX, W_JCY;
static int W_PROG_D, W_PROG_T;
static char W_RES[256];
static int W_BFRAMES = 0, W_BF32 = 0;
static double W_BSECS = 0, W_BRPS = 0;
static Atom NOTIFY_ATOM;
static int JOB_ACTIVE = 0; /* UI-side: bench/anim outstanding (Esc cancels) */
static int BENCH_RUN = 0; /* UI-side: bench outstanding (dialog may show it) */
static int SAVE_RUN = 0; /* UI-side: save-file render outstanding (Esc cancels) */
static Window SW = None; /* save progress window (None = closed) */
static int SAVE_W = 0, SAVE_H = 0, SAVE_AA = 1;
static char SAVE_MSG[256] = ""; /* last save result, shown in the dialog */
static char SAVE_PATH[1024] = "";
static long BENCH_T0 = 0;
static int PREVIEW_HAVE = 0; /* worker wrote PREVIEW_BUF (dialog paints it) */
static Window BW = None; /* benchmark dialog window (None = closed) */
static int HAVE_RESULT = 0;
static int LR_FR = 0, LR_F32 = 0;
static double LR_SECS = 0, LR_RPS = 0;
static char LR_DEV[128] = "";
static unsigned char *PVIMG; /* cached 480x270x4 dialog preview */
static void paint_bench_dialog(void);
static void open_bench_dialog(void);
static void paint_save_dialog(void);
static void open_save_dialog(void);
static void close_save_dialog(void);
static int DRAGGING = 0, LDX = 0, LDY = 0; /* drag-pan state (no renders) */
static long LAST_PAINT = 0, LAST_MOTION = 0, LAST_PREV = 0;
static int FULL_SENT = 0; /* full render already requested for current view */

static long now_ms(void) {
    struct timeval t;
    gettimeofday(&t, NULL);
    return t.tv_sec * 1000L + t.tv_usec / 1000L;
}

/* Abort the in-flight worker job (it stops at the next slice boundary). */
static void abort_worker(void) {
    pthread_mutex_lock(&WMTX);
    W_GEN++;
    pthread_mutex_unlock(&WMTX);
    JOB_ACTIVE = 0;
}

/* Shift the displayed image by (dpx,dpy) px for drag-pan feedback
 * (SPEC §5.5 preview spirit: no re-render while dragging). */
static void shift_frame(int dpx, int dpy) {
    pthread_mutex_lock(&FMTX);
    if (dpx != 0) {
        if (abs(dpx) < VW) {
            int n = VW - abs(dpx);
            for (int y = 0; y < VH; y++) {
                unsigned char *row = FRAME + (size_t)y * VW * 3;
                if (dpx > 0) {
                    memmove(row + (size_t)dpx * 3, row, (size_t)n * 3);
                    memset(row, 0, (size_t)dpx * 3);
                } else {
                    memmove(row, row + (size_t)(-dpx) * 3, (size_t)n * 3);
                    memset(row + (size_t)n * 3, 0, (size_t)(-dpx) * 3);
                }
            }
        } else {
            memset(FRAME, 0, (size_t)VW * VH * 3);
        }
    }
    if (dpy != 0) {
        size_t rb = (size_t)VW * 3;
        if (abs(dpy) < VH) {
            int n = VH - abs(dpy);
            if (dpy > 0) {
                memmove(FRAME + (size_t)dpy * rb, FRAME, (size_t)n * rb);
                memset(FRAME, 0, (size_t)dpy * rb);
            } else {
                memmove(FRAME, FRAME + (size_t)(-dpy) * rb,
                        (size_t)n * rb);
                memset(FRAME + (size_t)n * rb, 0, (size_t)(-dpy) * rb);
            }
        } else {
            memset(FRAME, 0, (size_t)VW * VH * 3);
        }
    }
    pthread_mutex_unlock(&FMTX);
}

static int menu_dd_w(XFontStruct *fs, int top) {
    int w = 0;
    for (int i = 0; i < MENU_N[top]; i++) {
        const char *t = menu_text(top, i);
        if (!t) continue; /* separator row */
        int iw = fs ? ui_text_width(t, (int)strlen(t), 0) : 40;
        if (iw > w) w = iw;
    }
    return w + 20;
}

static void menu_dd_geom(XFontStruct *fs, int top, int *dx, int *dw) {
    int w = menu_dd_w(fs, top);
    int x = TITLE_X[top];
    if (x + w > VW) x = VW - w;
    if (x < 0) x = 0;
    *dx = x;
    *dw = w;
}

static void draw_menu(Display *d, Window win, GC gc, XFontStruct *fs) {
    XSetForeground(d, gc, COL_BAR);
    XFillRectangle(d, win, gc, 0, 0, (unsigned)VW, MENU_H);
    XSetForeground(d, gc, COL_TXT);
    int x = 8;
    for (int i = 0; i < 4; i++) {
        const char *t = title_text(i);
        int tw = fs ? ui_text_width(t, (int)strlen(t), 0) : 40;
        TITLE_X[i] = x;
        TITLE_W[i] = tw + 16;
        if (fs)
            ui_draw_text(d, win, gc, x + 8, 19,
                         t, (int)strlen(t), COL_TXT, 0);
        x += TITLE_W[i];
    }
    XDrawLine(d, win, gc, 0, MENU_H - 1, VW, MENU_H - 1);
}

/* Open menu dropdown, painted AFTER the toolbar so it stays on top. */
static void draw_menu_drop(Display *d, Window win, GC gc, XFontStruct *fs) {
    if (MENU_OPEN < 0 || !fs) return;
    int n = MENU_N[MENU_OPEN];
    int dx, dw;
    menu_dd_geom(fs, MENU_OPEN, &dx, &dw);
    XSetForeground(d, gc, COL_BTN);
    XFillRectangle(d, win, gc, dx, MENU_H,
                   (unsigned)dw, (unsigned)(n * MENU_LH + 4));
    XSetForeground(d, gc, COL_LINE);
    XDrawRectangle(d, win, gc, dx, MENU_H,
                   (unsigned)dw - 1, (unsigned)(n * MENU_LH + 3));
    XSetForeground(d, gc, COL_TXT);
    for (int i = 0; i < n; i++) {
        const char *t = menu_text(MENU_OPEN, i);
        if (!t) { /* separator rule */
            int yy = MENU_H + i * MENU_LH + MENU_LH / 2;
            ui_draw_text(d, win, gc, dx, yy, "", 0, COL_TXT, 0);
            XSetForeground(d, gc, COL_LINE);
            XDrawLine(d, win, gc, dx + 8, yy, dx + dw - 8, yy);
            XSetForeground(d, gc, COL_TXT);
            continue;
        }
        ui_draw_text(d, win, gc, dx + 10, MENU_H + i * MENU_LH + 16,
                     t,
                     (int)strlen(t), COL_TXT, 0);
    }
}

static void draw_about(Display *d, Window win, GC gc, XFontStruct *fs) {
    char l1[64];
    snprintf(l1, sizeof l1, tr("a.l1"), VERSION_FULL);
    const char *lines[] = {
        l1,
        tr("a.l2"),
        tr("a.l3"),
        tr("a.l4"),
        tr("a.l5"),
    };
    int n = 5, bw = 480, bh = n * 22 + 20;
    int bx = (VW - bw) / 2, by = (VH - bh) / 2;
    if (bx < 0) bx = 0;
    if (by < MENU_H) by = MENU_H;
    XSetForeground(d, gc, COL_BTN);
    XFillRectangle(d, win, gc, bx, by, (unsigned)bw, (unsigned)bh);
    XSetForeground(d, gc, COL_LINE);
    XDrawRectangle(d, win, gc, bx, by, (unsigned)bw - 1, (unsigned)bh - 1);
    XSetForeground(d, gc, COL_TXT);
    if (fs) {
        ui_draw_centered(d, win, gc, lines[0], by + 28, bw, COL_TXT, 1);
        for (int i = 1; i < n; i++)
            ui_draw_text(d, win, gc, bx + 16, by + 28 + i * 22,
                         lines[i], (int)strlen(lines[i]), COL_TXT, 0);
    }
}

static void draw_status(Display *d, Window win, GC gc, XFontStruct *fs) {
    XSetForeground(d, gc, COL_BG);
    XFillRectangle(d, win, gc, 0, VH - STATUS_H,
                   (unsigned)VW, STATUS_H);
    XSetForeground(d, gc, COL_LINE);
    XDrawLine(d, win, gc, 0, VH - STATUS_H, VW, VH - STATUS_H);
    XSetForeground(d, gc, COL_TXT);
    if (fs) {
        const char *msg = STATUS_MSG[0] ? STATUS_MSG : tr("s.hint");
        ui_draw_text(d, win, gc, 8, VH - 7, msg, (int)strlen(msg), COL_TXT, 0);
    }
}

/* Worker -> UI wake-up (XSendEvent is safe from any thread with
 * XInitThreads). Codes: 1 view progress, 2 view done, 3 bench progress,
 * 4 bench done, 5 anim frame, 6 anim done. */
static void notify(long a, long b, long c) {
    XClientMessageEvent ev;
    memset(&ev, 0, sizeof ev);
    ev.type = ClientMessage;
    ev.window = G_WIN;
    ev.message_type = NOTIFY_ATOM;
    ev.format = 32;
    ev.data.l[0] = a; ev.data.l[1] = b; ev.data.l[2] = c;
    XSendEvent(G_D, G_WIN, False, NoEventMask, (XEvent *)&ev);
    XFlush(G_D);
}

/* Job requests (UI thread). Every request bumps the generation so an
 * in-flight job aborts at the next slice boundary. */
static void request_view(void) {
    JOB_ACTIVE = 0;
    BENCH_RUN = 0;
    SAVE_RUN = 0;
    busy_on();
    snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.comp"),
             VW, VH);
    pthread_mutex_lock(&WMTX);
    W_GEN++;
    W_KIND = 0;
    W_CX = CX; W_CY = CY; W_HALF = HALF;
    W_MI = eff_mi(); W_PAL = PAL_I; W_AA = AA; W_F32 = PREC_F32;
    W_JUL = JULIA; W_JCX = JCX; W_JCY = JCY;
    W_W = VW; W_H = VH;
    W_CANCEL = 0;
    W_HAVE_JOB = 1;
    pthread_cond_signal(&WCOND);
    pthread_mutex_unlock(&WMTX);
    /* no black clear: the new render wipes progressively over the old
     * image, so rapid zooms never flash */
}

static void request_bench(void) {
    JOB_ACTIVE = 1;
    BENCH_RUN = 1;
    PREVIEW_HAVE = 0;
    BENCH_T0 = now_ms();
    busy_on();
    pthread_mutex_lock(&WMTX);
    W_GEN++;
    W_KIND = 1;
    W_PAL = PAL_I;
    W_F32 = PREC_F32;
    W_CANCEL = 0;
    W_HAVE_JOB = 1;
    pthread_cond_signal(&WCOND);
    pthread_mutex_unlock(&WMTX);
}

static void request_preview(void) {
    /* Quarter-res preview (SPEC §2.7 spirit): fast, whole-frame, no status. */
    pthread_mutex_lock(&WMTX);
    W_GEN++;
    W_KIND = 3;
    W_CX = CX; W_CY = CY; W_HALF = HALF;
    W_MI = eff_mi(); W_PAL = PAL_I; W_F32 = PREC_F32;
    W_JUL = JULIA; W_JCX = JCX; W_JCY = JCY;
    W_W = VW; W_H = VH;
    W_CANCEL = 0;
    W_HAVE_JOB = 1;
    pthread_cond_signal(&WCOND);
    pthread_mutex_unlock(&WMTX);
}

/* Save-file render (W_KIND=4): same view snapshot, fresh full-bleed render
 * at the chosen size/AA on the worker, progress via notify(9), file write
 * and notify(10) at the end. UI stays responsive, Esc cancels. */
static void request_save(int sw, int sh, int saa, int sfmt,
                         const char *path) {
    JOB_ACTIVE = 1;
    SAVE_RUN = 1;
    SAVE_W = sw; SAVE_H = sh; SAVE_AA = saa;
    snprintf(SAVE_PATH, sizeof SAVE_PATH, "%s", path);
    SAVE_MSG[0] = 0;
    busy_on();
    snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.saving"),
             sw, sh, saa);
    printf("save: rendering %dx%d AA%dx -> %s\n", sw, sh, saa, path);
    pthread_mutex_lock(&WMTX);
    W_GEN++;
    W_KIND = 4;
    W_CX = CX; W_CY = CY; W_HALF = HALF;
    W_MI = eff_mi(); W_PAL = PAL_I; W_F32 = PREC_F32;
    W_JUL = JULIA; W_JCX = JCX; W_JCY = JCY;
    W_SW = sw; W_SH = sh; W_SAA = saa; W_SFMT = sfmt;
    snprintf(W_SPATH, sizeof W_SPATH, "%s", path);
    W_PROG_D = 0; W_PROG_T = 0; /* bar starts at 0%, not stale 100% */
    W_CANCEL = 0;
    W_HAVE_JOB = 1;
    pthread_cond_signal(&WCOND);
    pthread_mutex_unlock(&WMTX);
    open_save_dialog();
}

/* Match Screen Aspect (parity with macos-swift 7.8.5 / windows-c 7.7.2,
 * menu View key 't'): one-shot WYSIWYG framing — resize the window so the
 * content aspect matches the screen aspect (ready for 4K-display export).
 * Clamped to 95%/90% of the screen, min 400x200 content. The ConfigureNotify
 * handler picks the new size up (buffer realloc + render). UNBUILT on this
 * machine: verify on Linux (gcc + X11) before release. */
static void do_match_aspect(void) {
    int sw = DisplayWidth(G_D, G_SCR), sh = DisplayHeight(G_D, G_SCR);
    if (sw <= 0 || sh <= 0 || !G_WIN) return;
    int cw, ch;
    if (sw >= sh) { cw = 3840; ch = (3840 * sh) / sw; }
    else { ch = 3840; cw = (3840 * sw) / sh; }
    int maxW = (sw * 95) / 100, maxH = (sh * 90) / 100;
    if (ch > maxH) { ch = maxH; cw = (ch * sw) / sh; }
    if (cw > maxW) { cw = maxW; ch = (cw * sh) / sw; }
    if (cw < 400) cw = 400;
    if (ch < 200) ch = 200;
    XResizeWindow(G_D, G_WIN, (unsigned)cw,
                  (unsigned)(ch + CHROME_TOP + STATUS_H));
    snprintf(STATUS_MSG, sizeof STATUS_MSG,
             "aspect %dx%d (screen %dx%d)", cw, ch, sw, sh);
    printf("match aspect: content %dx%d for screen %dx%d\n", cw, ch, sw, sh);
}

static void request_anim(void) {
    double scale = HALF * 2.0;
    double full = fit_half() * 2.0;
    if (full / scale < 2.0) {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, "%s", tr("s.already"));
        printf("home: already at full set\n");
        return;
    }
    JOB_ACTIVE = 1;
    BENCH_RUN = 0;
    busy_on();
    pthread_mutex_lock(&WMTX);
    W_GEN++;
    W_KIND = 2;
    W_SX = CX; W_SY = CY; W_SS = scale; W_AN = 120;
    W_PAL = PAL_I; W_F32 = PREC_F32; W_W = VW; W_H = VH;
    W_JUL = JULIA; W_JCX = JCX; W_JCY = JCY;
    W_CANCEL = 0;
    W_HAVE_JOB = 1;
    pthread_cond_signal(&WCOND);
    pthread_mutex_unlock(&WMTX);
}

/* Zoom-video render (W_KIND=5): ease-out frames from the current view to the
 * full set on the worker, progress via notify(11), MP4 via notify(12).
 * Fixed 120f/30fps/current-AA (CLI --video has the options). */
static void request_video(int frames, int fps, int saa, const char *path) {
    JOB_ACTIVE = 1;
    busy_on();
    snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.video"), frames);
    printf("video: rendering %d frames %dx%d AA%dx %dfps -> %s\n",
           frames, VW, VH, saa, fps, path);
    pthread_mutex_lock(&WMTX);
    W_GEN++;
    W_KIND = 5;
    W_CX = CX; W_CY = CY; W_HALF = HALF;
    W_MI = eff_mi(); W_PAL = PAL_I; W_AA = AA; W_F32 = PREC_F32;
    W_JUL = JULIA; W_JCX = JCX; W_JCY = JCY;
    W_W = VW; W_H = VH;
    W_VFR = frames; W_VFPS = fps;
    W_SAA = saa;
    snprintf(W_VPATH, sizeof W_VPATH, "%s", path);
    W_CANCEL = 0;
    W_HAVE_JOB = 1;
    pthread_cond_signal(&WCOND);
    pthread_mutex_unlock(&WMTX);
}

static void do_save_video(void) {
    double scale = HALF * 2.0;
    double full = fit_half() * 2.0;
    if (full / scale < 2.0) {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, "%s", tr("s.already"));
        printf("video: already at full set\n");
        return;
    }
    char path[1024];
    if (!zenity_file(path, sizeof path, 1, tr("z.saveVideo"),
                     "mandelf-zoom.mp4",
                     "--file-filter='MP4 video | *.mp4' "
                     "--file-filter='All files | *'")) return;
    const char *ext = strrchr(path, '.');
    if (!ext || strcmp(ext, ".mp4")) {
        if (strlen(path) + 4 < sizeof path) strcat(path, ".mp4");
        else return;
    }
    request_video(120, 30, AA, path); /* fixed reel: 120f/30fps/view AA */
}

static int do_fav_open(void);
static void do_fav_save(void);
static void do_fav_delete(void);
static void do_language(void);
static void do_show_log(void);

static void menu_run(int top, int idx, int *need, int *done) {
    /* The menu must be gone BEFORE the action runs: several actions open
     * blocking native dialogs (zenity) and the dropdown would stay painted
     * behind them until the next repaint. */
    MENU_OPEN = -1;
    POP_OPEN = 0;
    show_frame(1);
    if (top == 0) {
        if (idx == 0) { if (do_zone_load()) *need = 1; }
        else if (idx == 1) do_zone_save();
        else if (idx == 3) open_bench_dialog();
        else if (idx > 3) *done = 1;
    } else if (top == 1) {
        if (idx == 0) { if (hist_go(-1)) *need = 1; }
        else if (idx == 1) { if (hist_go(1)) *need = 1; }
        else if (idx == 3) { JULIA = !JULIA; hist_push(); *need = 1; }
        else if (idx == 4) { do_match_aspect(); *need = 1; }
        else if (idx == 5) { do_frame_picker(); *need = 1; }
        else if (idx == 7) do_fav_save();
        else if (idx == 8) { if (do_fav_open()) *need = 1; }
        else if (idx == 9) do_fav_delete();
        else if (idx == 10) { do_language(); *need = 1; }
    } else if (top == 2) {
        if (idx == 0) do_save_image();
        else if (idx == 1) do_save_video();
        else if (idx == 2) request_anim();
        else {
            int w = 960, h = 540;
            unsigned char *fb = malloc((size_t)w * h * 3);
            if (fb) {
                render_all(fb, w, h, CX, CY, HALF, eff_mi(), PAL_I, AA,
                         sym_view(CY, JULIA, JCY));
                int rc = save_ppm("mandelf-shot.ppm", fb, w, h, 0);
                printf("shot mandelf-shot.ppm (%s)\n", rc ? "FAILED" : "ok");
                snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.shot"),
                         "mandelf-shot.ppm", rc ? "FAILED" : "ok");
                free(fb);
            }
        }
    } else {
        if (idx == 0) SHOW_ABOUT = 1;
        else if (idx == 2) do_show_log();
        else if (idx == 3) print_help();
    }
}

static int tbtn(Display *d, Window win, GC gc, XFontStruct *fs,
                int x, int y, const char *label, int disabled, int id) {
    int tw = fs ? ui_text_width(label, (int)strlen(label), 0) : 40;
    int w = tw + 16;
    if (TRE_N < (int)(sizeof TRECS / sizeof TRECS[0]))
        TRECS[TRE_N++] = (TRect){x, y, w, 24, id};
    round_btn(d, win, gc, x, y, w, 24,
              disabled ? COL_DIS_BG : COL_BTN, COL_LINE);
    XSetForeground(d, gc, disabled ? COL_DIS_TXT : COL_TXT);
    if (fs)
        ui_draw_text(d, win, gc, x + 8, y + 17, label,
                     (int)strlen(label),
                     disabled ? COL_DIS_TXT : COL_TXT, 0);
    return w;
}

static int tradio(Display *d, Window win, GC gc, XFontStruct *fs,
                  int x, int y, const char *label, int on, int disabled,
                  int id) {
    int tw = fs ? ui_text_width(label, (int)strlen(label), 0) : 40;
    int w = 20 + tw + 8;
    if (TRE_N < (int)(sizeof TRECS / sizeof TRECS[0]))
        TRECS[TRE_N++] = (TRect){x, y + 4, w, 16, id};
    XSetForeground(d, gc, disabled ? COL_DIS_TXT : COL_TXT);
    {
        int asc;
        if (G_XFT_OK && G_XFT)
            asc = ((XftFontMetrics *)G_XFT)->ascent;
        else
            asc = fs ? fs->ascent : 10;
        int cy = y + 17 - asc / 2; /* ring center on the text middle */
        XDrawArc(d, win, gc, x, cy - 6, 12, 12, 0, 360 * 64);
        if (on) XFillArc(d, win, gc, x + 3, cy - 3, 6, 6, 0, 360 * 64);
    }
    if (fs)
        ui_draw_text(d, win, gc, x + 20, y + 17, label,
                     (int)strlen(label),
                     disabled ? COL_DIS_TXT : COL_TXT, 0);
    return w;
}

/* Checkbox (SPEC §5.2 Auto): square box + check + label, same hit
 * bookkeeping as tradio. */
static int tcheck(Display *d, Window win, GC gc, XFontStruct *fs,
                  int x, int y, const char *label, int on, int disabled,
                  int id) {
    int tw = fs ? ui_text_width(label, (int)strlen(label), 0) : 40;
    int w = 20 + tw + 8;
    if (TRE_N < (int)(sizeof TRECS / sizeof TRECS[0]))
        TRECS[TRE_N++] = (TRect){x, y + 4, w, 16, id};
    XSetForeground(d, gc, disabled ? COL_DIS_TXT : COL_TXT);
    {
        int asc;
        if (G_XFT_OK && G_XFT)
            asc = ((XftFontMetrics *)G_XFT)->ascent;
        else
            asc = fs ? fs->ascent : 10;
        int cy = y + 17 - asc / 2; /* box center on the text middle */
        XDrawRectangle(d, win, gc, x, cy - 6, 12, 12);
        if (on) {
            XDrawLine(d, win, gc, x + 2, cy, x + 5, cy + 4);
            XDrawLine(d, win, gc, x + 5, cy + 4, x + 10, cy - 5);
        }
    }
    if (fs)
        ui_draw_text(d, win, gc, x + 20, y + 17, label,
                     (int)strlen(label),
                     disabled ? COL_DIS_TXT : COL_TXT, 0);
    return w;
}

static int tlabel(Display *d, Window win, GC gc, XFontStruct *fs,
                  int x, int y, const char *label) {
    int tw = fs ? ui_text_width(label, (int)strlen(label), 0) : 40;
    XSetForeground(d, gc, 0x000000);
    if (fs)
        ui_draw_text(d, win, gc, x, y + 17, label, (int)strlen(label), 0x000000, 0);
    return tw + 6;
}

static void draw_toolbar(Display *d, Window win, GC gc, XFontStruct *fs) {
    TRE_N = 0;
    XSetForeground(d, gc, COL_BAR);
    XFillRectangle(d, win, gc, 0, MENU_H, (unsigned)VW, TOOL_H);
    XSetForeground(d, gc, COL_TXT);
    char itl[48], aal[8];
    snprintf(itl, sizeof itl, MI_AUTO_ON ? "%d (auto)" : "%d (man)",
             eff_mi());
    snprintf(aal, sizeof aal, "AA:%dx", AA);
    int y0 = MENU_H + 4, y1 = MENU_H + 34, x;
    /* row 0: actions + iterations + palette + AA */
    x = 8;
    x += tbtn(d, win, gc, fs, x, y0, tr("t.home"), 0, T_HOME) + 6;
    x += tbtn(d, win, gc, fs, x, y0, tr("t.reset"), 0, T_RESET) + 6;
    x += tbtn(d, win, gc, fs, x, y0, tr("t.bench"), 0, T_BENCH) + 12;
    x += tlabel(d, win, gc, fs, x, y0, tr("t.iter")) + 2;
    x += tbtn(d, win, gc, fs, x, y0, "-", 0, T_MIM) + 4;
    x += tbtn(d, win, gc, fs, x, y0, itl, 0, T_MIVAL) + 4;
    x += tbtn(d, win, gc, fs, x, y0, "+", 0, T_MIP) + 6;
    x += tcheck(d, win, gc, fs, x, y0, tr("t.auto"), MI_AUTO_ON, 0, T_AUTO) + 12;
    x += tlabel(d, win, gc, fs, x, y0, tr("t.pal")) + 2;
    x += tbtn(d, win, gc, fs, x, y0, PAL_NAMES[PAL_I], 0, T_PAL) + 12;
    x += tlabel(d, win, gc, fs, x, y0, tr("t.aa")) + 2;
    x += tbtn(d, win, gc, fs, x, y0, aal, 0, T_AA) + 6;
    /* row 1: engine + precision (CPU f64 only; rest shown disabled) */
    x = 8;
    x += tlabel(d, win, gc, fs, x, y1, tr("t.engine")) + 2;
    x += tradio(d, win, gc, fs, x, y1, tr("t.cpu"), 1, 0, -1) + 6;
    x += tradio(d, win, gc, fs, x, y1, tr("t.gpu"), 0, 1, T_GPU) + 12;
    x += tlabel(d, win, gc, fs, x, y1, tr("t.prec")) + 2;
    x += tradio(d, win, gc, fs, x, y1, "32", PREC_F32, 0, T_P32) + 6;
    x += tradio(d, win, gc, fs, x, y1, "64", !PREC_F32, 0, T_P64) + 12;
    {
        char jl[32];
        snprintf(jl, sizeof jl, tr("t.julia"), tr(JULIA ? "m.on" : "m.off"));
        x += tbtn(d, win, gc, fs, x, y1, jl, 0, T_JULIA) + 6;
    }
    XSetForeground(d, gc, COL_LINE);
    XDrawLine(d, win, gc, 0, MENU_H + TOOL_H - 1, VW, MENU_H + TOOL_H - 1);
}

static int tool_hit(int px, int py) {
    for (int i = 0; i < TRE_N; i++)
        if (px >= TRECS[i].x && px < TRECS[i].x + TRECS[i].w &&
            py >= TRECS[i].y && py < TRECS[i].y + TRECS[i].h)
            return TRECS[i].id;
    return -1;
}

static TRect *tool_rect(int id) {
    for (int i = 0; i < TRE_N; i++)
        if (TRECS[i].id == id) return &TRECS[i];
    return NULL;
}

/* Popup lists anchored to toolbar buttons (palette, AA). */
static int POP_OPEN = 0, POP_ACT = 0; /* 1=palette, 2=aa */
static const char **POP_ITEMS;
static int POP_N = 0, POP_X = 0, POP_Y = 0, POP_W = 0;
static const char *POP_AA[] = {"1x", "2x", "4x", "8x"};

static void pop_geom(XFontStruct *fs) {
    int w = 0;
    for (int i = 0; i < POP_N; i++) {
        int iw = fs ? ui_text_width(POP_ITEMS[i], (int)strlen(POP_ITEMS[i]), 0) : 40;
        if (iw > w) w = iw;
    }
    POP_W = w + 20;
    if (POP_X + POP_W > VW) POP_X = VW - POP_W;
    if (POP_X < 0) POP_X = 0;
}

static void pop_open(int act, int x, int y) {
    if (POP_OPEN && POP_ACT == act) { POP_OPEN = 0; return; } /* toggle */
    POP_ACT = act;
    POP_OPEN = 1;
    if (act == 1) { POP_ITEMS = PAL_NAMES; POP_N = 7; }
    else { POP_ITEMS = POP_AA; POP_N = 4; }
    POP_X = x; POP_Y = y;
}

static void draw_pop(Display *d, Window win, GC gc, XFontStruct *fs) {
    if (!POP_OPEN || !fs) return;
    pop_geom(fs);
    int n = POP_N;
    XSetForeground(d, gc, COL_BTN);
    XFillRectangle(d, win, gc, POP_X, POP_Y,
                   (unsigned)POP_W, (unsigned)(n * MENU_LH + 4));
    XSetForeground(d, gc, COL_LINE);
    XDrawRectangle(d, win, gc, POP_X, POP_Y,
                   (unsigned)POP_W - 1, (unsigned)(n * MENU_LH + 3));
    XSetForeground(d, gc, COL_TXT);
    for (int i = 0; i < n; i++)
        ui_draw_text(d, win, gc, POP_X + 10, POP_Y + i * MENU_LH + 16,
                     POP_ITEMS[i], (int)strlen(POP_ITEMS[i]), COL_TXT, 0);
}

/* Present FRAME without flicker: compose everything on an offscreen
 * pixmap, then a single XCopyArea to the window (double buffering).
 * UI thread only. fresh=1 rebuilds the image from FRAME, 0 just
 * re-presents (Expose). */
static Pixmap BACKING = None;
static unsigned char *XBUF;
static int BXW = 0, BXH = 0, COPY_ONLY = 0;

static void ensure_backing(void) {
    if (BACKING && BXW == VW && BXH == VH) return;
    if (BACKING) { XFreePixmap(G_D, BACKING); BACKING = None; }
    xft_draw_free(&XD_MAIN);
    if (G_IMG) { XDestroyImage(G_IMG); G_IMG = NULL; free(XBUF); XBUF = NULL; }
    XBUF = malloc((size_t)VW * VH * 4);
    if (!XBUF) return;
    G_IMG = XCreateImage(G_D, DefaultVisual(G_D, G_SCR), 24, ZPixmap, 0,
                         (char *)XBUF, VW, VH, 32, 0);
    if (!G_IMG) { free(XBUF); XBUF = NULL; return; }
    BACKING = XCreatePixmap(G_D, G_WIN, (unsigned)VW, (unsigned)VH,
                            (unsigned)DefaultDepth(G_D, G_SCR));
    if (!BACKING) {
        XDestroyImage(G_IMG); G_IMG = NULL; free(XBUF); XBUF = NULL; return;
    }
    XD_MAIN = xft_draw_new(BACKING);
    BXW = VW; BXH = VH;
}

/* Screenshot frame guide: largest centered rectangle with the chosen
 * export aspect inside the fractal area (below MENU/toolbar, above status). */
static void draw_screenshot_frame(void) {
    if (FRAME_W <= 0 || FRAME_H <= 0 || !BACKING) return;
    int vw = VW, vh = VH - CHROME_TOP - STATUS_H;
    if (vw <= 0 || vh <= 0) return;
    double aspect = (double)FRAME_H / (double)FRAME_W;
    int rw = vw, rh = (int)(rw * aspect + 0.5);
    if (rh > vh) { rh = vh; rw = (int)(rh / aspect + 0.5); }
    if (rw < 2 || rh < 2) return;
    int x = (vw - rw) / 2, y = CHROME_TOP + (vh - rh) / 2;
    static const char dash[] = {6, 4};
    XSetForeground(G_D, G_GC, 0xFFFFFF);
    XSetLineAttributes(G_D, G_GC, 1, LineOnOffDash, CapButt, JoinMiter);
    XSetDashes(G_D, G_GC, 0, (char *)dash, 2);
    XDrawRectangle(G_D, BACKING, G_GC, x, y,
                   (unsigned)(rw - 1), (unsigned)(rh - 1));
    XSetLineAttributes(G_D, G_GC, 1, LineSolid, CapButt, JoinMiter);
}

static void show_frame(int fresh) {
    pthread_mutex_lock(&FMTX);
    ensure_backing();
    XD_CUR = XD_MAIN;
    if (fresh && XBUF && G_IMG && BACKING) {
        for (int i = 0; i < VW * VH; i++) {
            XBUF[4*i+0] = FRAME[3*i+2]; /* B */
            XBUF[4*i+1] = FRAME[3*i+1]; /* G */
            XBUF[4*i+2] = FRAME[3*i+0]; /* R */
            XBUF[4*i+3] = 0;
        }
        XPutImage(G_D, BACKING, G_GC, G_IMG, 0, 0, 0, 0, VW, VH);
    }
    pthread_mutex_unlock(&FMTX);
    if (!BACKING) return;
    draw_menu(G_D, BACKING, G_GC, G_FS);
    draw_toolbar(G_D, BACKING, G_GC, G_FS);
    draw_screenshot_frame();
    draw_menu_drop(G_D, BACKING, G_GC, G_FS);
    draw_pop(G_D, BACKING, G_GC, G_FS);
    draw_status(G_D, BACKING, G_GC, G_FS);
    if (SHOW_ABOUT) draw_about(G_D, BACKING, G_GC, G_FS);
    XCopyArea(G_D, BACKING, G_WIN, G_GC, 0, 0, (unsigned)VW, (unsigned)VH, 0, 0);
    XFlush(G_D);
    LAST_PAINT = now_ms();
}

/* Back-to-set animation (SPEC §5.11, reduced: 60 frames, AA 1x during,
 * slice granularity; the worker never touches UI state, only snapshots. */
static void upscale_bilinear(unsigned char *dst, int dw, int dh,
                             unsigned char *src, int sw, int sh);
typedef void (*slice_cb)(int y0, int y1, void *ctx);

/* Horizontal-axis symmetry: the set is symmetric about the real axis, so
 * row H-1-r is the exact conjugate of row r when the view is centered on
 * it (Mandelbrot: cy==0; Julia: also needs real c). Then only the top
 * half renders and the bottom half is a memcpy. Verified bit-identical
 * by --diag (symmetric render == direct render); the copy itself cannot
 * differ, and the conjugacy is exact in reals. */
static int sym_view(double cy, int jul, double jcy) {
    return cy == 0.0 && (!jul || jcy == 0.0);
}

static int render_job_slices(unsigned char *priv, int w, int h,
                             double cx, double cy, double half,
                             int mi, int mi_map, int pal, int aa, int f32,
                             int jul, double jcx, double jcy,
                             int vy0, int vyh,
                             slice_cb cb, void *ctx, int gen, int s_tot,
                             int mirror, int ox, int fw) {
    /* Mirror only full-frame renders: with chrome strips the visible
     * center is not the image center, so row H-1-r is NOT the conjugate
     * of row r (mirroring would smear black chrome over the fractal). */
    int do_mirror = mirror && h > 1 && vy0 == 0 && vyh == h;
    int hh = h;
    if (do_mirror) hh = h - h / 2; /* ceil: top half renders */
    for (int s = 0; s < s_tot; s++) {
        pthread_mutex_lock(&WMTX);
        int live = (W_GEN == gen && !W_CANCEL);
        pthread_mutex_unlock(&WMTX);
        if (!live) return 0;
        render_slice(priv, w, h, cx, cy, half, mi, mi_map, pal, aa, f32,
                     jul, jcx, jcy, vy0, vyh, hh * s / s_tot, hh * (s + 1) / s_tot,
                     ox, fw);
        if (cb) cb(hh * s / s_tot, hh * (s + 1) / s_tot, ctx);
    }
    if (do_mirror) {
        /* bottom half = exact conjugate rows */
        for (int r = 0; r < h / 2; r++)
            memcpy(priv + (size_t)(h - 1 - r) * w * 3,
                   priv + (size_t)r * w * 3, (size_t)w * 3);
    }
    return 1;
}

typedef struct { int gen, done, tot; } VCtx;

/* Slice finished: progress only (no pixels to front yet — the full frame
 * swaps in at once when complete, so no row-by-row build-up). */
static void view_slice_done(int y0, int y1, void *ctx) {
    (void)y0; (void)y1;
    VCtx *c = (VCtx *)ctx;
    pthread_mutex_lock(&WMTX);
    if (W_GEN != c->gen) { pthread_mutex_unlock(&WMTX); return; }
    c->done++;
    W_PROG_D = c->done;
    W_PROG_T = c->tot;
    pthread_mutex_unlock(&WMTX);
    notify(1, 0, 0);
}

static void view_job(int gen, double cx, double cy, double half,
                     int mi, int pal, int aa, int f32,
                     int jul, double jcx, double jcy, int w, int h) {
    struct timeval t0;
    gettimeofday(&t0, NULL);
    /* Phase 0: instant preview (1/2 per side = 1 px in 4, AA 1x,
     * FULL mi) so every click/zoom shows something fast with honest
     * colors; the full off-screen render below then swaps in at once. */
    {
        int pw = w / 2, ph = h / 2;
        if (pw < 16) pw = 16;
        if (ph < 16) ph = 16;
        unsigned char *pp = malloc((size_t)pw * ph * 3);
        if (pp) {
            int pok = render_job_slices(pp, pw, ph, cx, cy, half,
                                        mi, mi, pal, 1, f32, jul, jcx, jcy,
                                        CHROME_TOP / 2,
                                        ph - CHROME_TOP / 2 - STATUS_H / 2,
                                        NULL, NULL, gen, 4,
                                        sym_view(cy, jul, jcy), 0, pw);
            pthread_mutex_lock(&WMTX);
            int cur = (W_GEN == gen);
            if (cur && pok) {
                pthread_mutex_lock(&FMTX);
                upscale_bilinear(FRAME, w, h, pp, pw, ph);
                pthread_mutex_unlock(&FMTX);
            }
            pthread_mutex_unlock(&WMTX);
            free(pp);
            if (!pok) return; /* superseded: newer job notifies */
            pthread_mutex_lock(&WMTX);
            cur = (W_GEN == gen);
            pthread_mutex_unlock(&WMTX);
            if (!cur) return;
            notify(7, 0, 0);
        }
    }
    unsigned char *priv = malloc((size_t)w * h * 3);
    if (!priv) return;
    int s_tot = mi / 500; /* Esc/supersede latency stays a fraction of
                             the frame even at deep zoom (was: fixed 16/8) */
    if (s_tot < 4) s_tot = 4;
    if (s_tot > 64) s_tot = 64;
    if (s_tot > h) s_tot = h;
    if (s_tot < 1) s_tot = 1;
    VCtx ctx = {gen, 0, s_tot};
    int ok = render_job_slices(priv, w, h, cx, cy, half, mi, mi, pal, aa, f32,
                               jul, jcx, jcy, CHROME_TOP, h - CHROME_TOP - STATUS_H,
                               view_slice_done, &ctx, gen, s_tot,
                               sym_view(cy, jul, jcy), 0, w);
    if (!ok) { free(priv); return; } /* superseded: the newer job notifies */
    pthread_mutex_lock(&WMTX);
    int cur = (W_GEN == gen);
    if (cur) {
        /* single off-screen present: whole frame at once */
        pthread_mutex_lock(&FMTX);
        memcpy(FRAME, priv, (size_t)w * h * 3);
        pthread_mutex_unlock(&FMTX);
    }
    pthread_mutex_unlock(&WMTX);
    free(priv);
    if (!cur) return; /* superseded between copy and here: newer job notifies */
    struct timeval t1;
    gettimeofday(&t1, NULL);
    long ms = (t1.tv_sec - t0.tv_sec) * 1000L +
              (t1.tv_usec - t0.tv_usec) / 1000L;
    notify(2, gen, ms);
}

#define BENCH_W 960
#define BENCH_H 540
/* Colored preview of the bench zone, shared with the dialog (UI paints
 * it; written once by the worker before measuring). */
static unsigned char *PREVIEW_BUF;

static void bench_job(int gen, int pal, int f32) {
    double bcx = -0.7499302568795561, bcy = -0.015139113925433963;
    double bhalf = 5.226737155905588e-05;
    int bmi = auto_mi(bhalf), bw = BENCH_W, bh = BENCH_H;
    /* phase 1: colored preview (Fire, AA 1x), like the dialog shows */
    if (PREVIEW_BUF)
        render_slice(PREVIEW_BUF, bw, bh, bcx, bcy, bhalf, bmi, bmi, 0, 1, f32,
                     0, 0.0, 0.0, 0, bh, 0, bh, 0, bw);
    pthread_mutex_lock(&WMTX);
    int pre = (W_GEN == gen);
    pthread_mutex_unlock(&WMTX);
    if (!pre) return;
    notify(8, 0, 0);
    unsigned char *tmp = malloc((size_t)bw * bh * 3);
    if (!tmp) {
        pthread_mutex_lock(&WMTX);
        snprintf(W_RES, sizeof W_RES, "%s", tr("s.saveOOM"));
        pthread_mutex_unlock(&WMTX);
        notify(4, 0, 0);
        return;
    }
    render_slice(tmp, bw, bh, bcx, bcy, bhalf, 64, 64, 0, 1, f32,
                 0, 0.0, 0.0, 0, bh, 0, bh, 0, bw);
    double t0 = now_s();
    int fr = 0;
    for (;;) {
        pthread_mutex_lock(&WMTX);
        int live = (W_GEN == gen && !W_CANCEL);
        pthread_mutex_unlock(&WMTX);
        if (!live || now_s() - t0 >= 8.0) break;
        if (!render_job_slices(tmp, bw, bh, bcx, bcy, bhalf, bmi, bmi, pal,
                               1, f32, 0, 0.0, 0.0, 0, bh, NULL, NULL, gen, 8, 0, 0, bw))
            break; /* superseded/cancelled */
        fr++;
        notify(3, fr, 0);
    }
    double el = now_s() - t0;
    double rps = fr * (bw * (double)bh / 1e6) / (el > 0 ? el : 1);
    pthread_mutex_lock(&WMTX);
    int cur = (W_GEN == gen);
    if (cur) {
        snprintf(W_RES, sizeof W_RES, tr("s.benchRes"),
                 fr, bw, bh, bmi, el, rps, W_CANCEL ? tr("s.cancelled") : "");
        W_BFRAMES = fr; W_BSECS = el; W_BRPS = rps; W_BF32 = f32;
    }
    pthread_mutex_unlock(&WMTX);
    printf("bench: %s\n", cur ? W_RES : "superseded");
    free(tmp);
    if (cur) notify(4, 0, 0);
}

/* Slice finished: per-slice progress (view/video paths stream slices;
 * the save path below reports per tile instead). */
static void save_slice_done(int y0, int y1, void *ctx) {
    (void)y0; (void)y1;
    VCtx *c = (VCtx *)ctx;
    pthread_mutex_lock(&WMTX);
    if (W_GEN != c->gen) { pthread_mutex_unlock(&WMTX); return; }
    c->done++;
    W_PROG_D = c->done;
    W_PROG_T = c->tot;
    pthread_mutex_unlock(&WMTX);
    notify(9, 0, 0);
}

/* Headless --shot progress (stderr percent, like the other envs). */
static void shot_slice_done(int y0, int y1, void *ctx) {
    (void)y0; (void)y1;
    VCtx *c = (VCtx *)ctx;
    pthread_mutex_lock(&WMTX);
    if (W_GEN != c->gen) { pthread_mutex_unlock(&WMTX); return; }
    c->done++;
    int pct = c->tot ? (100 * c->done) / c->tot : 100;
    pthread_mutex_unlock(&WMTX);
    fprintf(stderr, "shot %d%%\n", pct);
}

/* Tile finished: save-file progress (pixels stay in the private
 * buffer until the file write, so nothing flashes on screen). */
static void save_tile_done(int done, int tot, void *ctx) {
    VCtx *c = (VCtx *)ctx;
    pthread_mutex_lock(&WMTX);
    if (W_GEN != c->gen) { pthread_mutex_unlock(&WMTX); return; }
    W_PROG_D = done;
    W_PROG_T = tot;
    pthread_mutex_unlock(&WMTX);
    notify(9, 0, 0);
}

#define SAVE_TILE 512 /* SPEC §6.2 working tile */

/* Tiled save render (SPEC §6.2): 512x512 working tiles, row-major, copied
 * row-by-row into the result bitmap — pixel-identical to a whole-image
 * render (§1.5: ox and vy0 = -oy keep subsample positions on the global
 * k-times grid). Mirror (symmetric views) happens at tile level: tiles
 * fully below the middle are exact conjugate row copies (sources always
 * rendered already, order is row-major); the straddling tile renders
 * normally. progress(done, tot) runs per tile (NULL in headless use).
 * Returns 1 when every tile rendered, 0 if superseded/cancelled. */
static int render_save_tiles(unsigned char *priv, int sw, int sh,
                             double cx, double cy, double half,
                             int mi, int pal, int saa, int f32,
                             int jul, double jcx, double jcy,
                             int gen, int mirror,
                             void (*progress)(int done, int tot, void *ctx),
                             void *ctx) {
    int ntx = (sw + SAVE_TILE - 1) / SAVE_TILE;
    int nty = (sh + SAVE_TILE - 1) / SAVE_TILE;
    int ntiles = ntx * nty, done = 0;
    int mid = (sh + 1) / 2; /* rows >= mid mirror rows < mid */
    unsigned char *tile = malloc((size_t)SAVE_TILE * SAVE_TILE * 3);
    if (!tile) return 0;
    for (int ty = 0; ty < nty; ty++) {
        for (int tx = 0; tx < ntx; tx++) {
            int x0 = tx * SAVE_TILE, y0 = ty * SAVE_TILE;
            int tw = x0 + SAVE_TILE <= sw ? SAVE_TILE : sw - x0;
            int th = y0 + SAVE_TILE <= sh ? SAVE_TILE : sh - y0;
            pthread_mutex_lock(&WMTX);
            int live = (W_GEN == gen && !W_CANCEL);
            pthread_mutex_unlock(&WMTX);
            if (!live) { free(tile); return 0; }
            if (mirror && y0 >= mid) {
                for (int r = 0; r < th; r++) {
                    int src = sh - 1 - (y0 + r);
                    memcpy(priv + ((size_t)(y0 + r) * sw + x0) * 3,
                           priv + ((size_t)src * sw + x0) * 3,
                           (size_t)tw * 3);
                }
            } else {
                int ok = render_job_slices(tile, tw, th, cx, cy, half,
                                           mi, mi, pal, saa, f32,
                                           jul, jcx, jcy, -y0, sh,
                                           NULL, NULL, gen, 4, 0,
                                           x0, sw);
                if (!ok) { free(tile); return 0; }
                for (int r = 0; r < th; r++)
                    memcpy(priv + ((size_t)(y0 + r) * sw + x0) * 3,
                           tile + (size_t)r * tw * 3,
                           (size_t)tw * 3);
            }
            if (progress) progress(++done, ntiles, ctx);
        }
    }
    free(tile);
    return 1;
}

static void save_job(int gen, double cx, double cy, double half,
                     int mi, int pal, int saa, int f32,
                     int jul, double jcx, double jcy,
                     int sw, int sh, int sfmt, const char *spath) {
    unsigned char *priv = malloc((size_t)sw * sh * 3);
    if (!priv) {
        pthread_mutex_lock(&WMTX);
        int cur = (W_GEN == gen);
        if (cur) snprintf(W_RES, sizeof W_RES, "%s", tr("s.saveOOM"));
        pthread_mutex_unlock(&WMTX);
        if (cur) notify(10, 0, 0);
        return;
    }
    VCtx ctx = {gen, 0, 0};
    int ok = render_save_tiles(priv, sw, sh, cx, cy, half, mi, pal, saa, f32,
                               jul, jcx, jcy, gen, sym_view(cy, jul, jcy),
                               save_tile_done, &ctx);
    int cur, cancelled;
    pthread_mutex_lock(&WMTX);
    cur = (W_GEN == gen);
    cancelled = W_CANCEL && cur;
    pthread_mutex_unlock(&WMTX);
    int rc = -1;
    if (ok && cur && !cancelled) {
        rc = (sfmt == 1) ? save_jpg(spath, priv, sw, sh, 0) :
             (sfmt == 2) ? save_ppm(spath, priv, sw, sh, 0) :
                           save_png(spath, priv, sw, sh, 0);
    }
    free(priv);
    pthread_mutex_lock(&WMTX);
    cur = (W_GEN == gen);
    cancelled = W_CANCEL && cur;
    if (cur) {
        if (rc == 0)
            snprintf(W_RES, sizeof W_RES, tr("s.saved"),
                     spath, sw, sh, saa);
        else if (rc == -2) /* built without libjpeg: explain, not FAILED */
            snprintf(W_RES, sizeof W_RES, "%s", tr("s.jpgNeed"));
        else if (cancelled || !ok)
            snprintf(W_RES, sizeof W_RES, tr("s.saveCancel"),
                     sw, sh, saa);
        else
            snprintf(W_RES, sizeof W_RES, tr("s.saveFail"),
                     sw, sh, saa);
    }
    pthread_mutex_unlock(&WMTX);
    printf("save: %s\n", cur ? W_RES : "superseded");
    if (cur) notify(10, rc == 0 ? 1 : 0, 0);
}

/* ffmpeg present? runtime probe (cached); no output parsing beyond non-empty. */
static int HAVE_FFMPEG = -1;
static int have_ffmpeg(void) {
    if (HAVE_FFMPEG < 0) {
        FILE *p = popen("ffmpeg -version 2>/dev/null", "r");
        char b[64] = "";
        if (p) {
            if (!fgets(b, sizeof b, p)) b[0] = 0;
            pclose(p);
        }
        HAVE_FFMPEG = b[0] ? 1 : 0;
    }
    return HAVE_FFMPEG;
}

/* One zoom-video frame file (full-bleed, per-frame auto iterations). */
typedef int (*video_tick_cb)(int i, int n, void *ctx);

static int video_make_frames(const char *dir, double sx, double sy,
                             double ss, int n, int saa, int pal, int f32,
                             int jul, double jcx, double jcy,
                             int sw, int sh, int gen,
                             slice_cb cb, video_tick_cb tick, void *ctx) {
    char fp[1152];
    double full = fit_half_for(sw, sh) * 2.0;
    unsigned char *priv = malloc((size_t)sw * sh * 3);
    if (!priv) return -1;
    for (int i = 0; i < n; i++) {
        double t = (n > 1) ? (double)i / (n - 1) : 1.0;
        double te = 1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t);
        double sc = ss * pow(full / ss, te);
        double f = (full != ss) ? (sc - ss) / (full - ss) : 1.0;
        double ccx = sx + (CX0 - sx) * f, ccy = sy + (CY0 - sy) * f;
        int mi = auto_mi(sc / 2.0);
        int s_tot = mi / 500; /* cancel latency scales with iterations */
        if (s_tot < 4) s_tot = 4;
        if (s_tot > 64) s_tot = 64;
        if (s_tot > sh) s_tot = sh;
        if (s_tot < 1) s_tot = 1;
        if (tick && !tick(i, n, ctx)) { free(priv); return 1; }
        VCtx vctx = {gen, 0, s_tot};
        int ok = render_job_slices(priv, sw, sh, ccx, ccy, sc / 2.0,
                                   mi, mi, pal, saa, f32, jul, jcx, jcy,
                                   0, sh, cb, &vctx, gen, s_tot,
                                   sym_view(ccy, jul, jcy), 0, sw);
        if (!ok) { free(priv); return 1; } /* superseded/cancelled */
        snprintf(fp, sizeof fp, "%s/f%04d.png", dir, i);
        if (save_png(fp, priv, sw, sh, 0) != 0) { free(priv); return -1; }
        if (tick && !tick(i + 1, n, ctx)) { free(priv); return 1; }
    }
    free(priv);
    return 0;
}

/* Assemble dir/f%04d.png into an H.264 MP4 (even-size pad for yuv420p).
 * Returns 0 ok (dir removed), 1 cancelled n/a here, -1 failed (dir kept,
 * tail in err). */
/* Quote a user path for use inside double quotes in a shell command:
 * backslash-escape ", $, ` and \ so a hostile file name cannot break out
 * (single quotes cannot be used: $HOME itself may contain one). */
static void shell_dq_escape(const char *in, char *out, size_t n) {
    size_t o = 0;
    for (size_t i = 0; in[i] && o + 2 < n; i++) {
        if (in[i] == '"' || in[i] == '$' || in[i] == '`' || in[i] == '\\')
            out[o++] = '\\';
        out[o++] = in[i];
    }
    out[o] = 0;
}

static int video_assemble(const char *dir, int n, int fps,
                          const char *out, char *err, size_t errn) {
    char cmd[2304], eout[2048];
    /* Bound a hung encode (parity with windows-c 7.8.5: generous
     * per-frame budget, TERM then KILL). Needs coreutils `timeout`;
     * without it the old unbounded behavior stays. */
    static int have_timeout = -1;
    if (have_timeout < 0)
        have_timeout = system("command -v timeout >/dev/null 2>&1") == 0;
    int budget = 120 + 2 * n;
    if (budget < 120) budget = 120;
    shell_dq_escape(out, eout, sizeof eout);
    if (have_timeout)
        snprintf(cmd, sizeof cmd,
                 "timeout -k 10 -s TERM %d "
                 "ffmpeg -y -v error -framerate %d -i \"%s/f%%04d.png\" "
                 "-frames:v %d -vf \"pad=ceil(iw/2)*2:ceil(ih/2)*2\" "
                 "-c:v libx264 -pix_fmt yuv420p -crf 18 \"%s\" 2>&1",
                 budget, fps, dir, n, eout);
    else
        snprintf(cmd, sizeof cmd,
                 "ffmpeg -y -v error -framerate %d -i \"%s/f%%04d.png\" "
                 "-frames:v %d -vf \"pad=ceil(iw/2)*2:ceil(ih/2)*2\" "
                 "-c:v libx264 -pix_fmt yuv420p -crf 18 \"%s\" 2>&1",
                 fps, dir, n, eout);
    FILE *p = popen(cmd, "r");
    if (!p) {
        snprintf(err, errn, "cannot run ffmpeg");
        return -1;
    }
    char line[256], tail[4][256];
    int nl = 0;
    while (fgets(line, sizeof line, p)) {
        snprintf(tail[nl % 4], sizeof tail[0], "%s", line);
        nl++;
    }
    int st = pclose(p);
    if (have_timeout && WIFEXITED(st) && WEXITSTATUS(st) == 124) {
        snprintf(err, errn, "ffmpeg timed out after %d s", budget);
        return -1;
    }
    int rc = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
    if (rc != 0) {
        size_t o = 0;
        err[0] = 0;
        for (int i = 0; i < nl && i < 4; i++) {
            const char *s = tail[(nl - (nl < 4 ? nl : 4) + i) % 4];
            size_t L = strlen(s);
            if (o + L + 1 < errn) { memcpy(err + o, s, L); o += L; }
        }
        err[o] = 0;
        return -1;
    }
    /* success: drop the PNG sequence */
    for (int i = 0; i < n; i++) {
        snprintf(cmd, sizeof cmd, "%s/f%04d.png", dir, i);
        remove(cmd);
    }
    rmdir(dir);
    return 0;
}

/* Worker-side tick: abort on supersede/cancel, progress via notify(11). */
static int video_worker_tick(int i, int n, void *ctx) {
    int gen = *(int *)ctx;
    (void)n;
    pthread_mutex_lock(&WMTX);
    int live = (W_GEN == gen && !W_CANCEL);
    int dd = i;
    pthread_mutex_unlock(&WMTX);
    if (!live) return 0;
    pthread_mutex_lock(&WMTX);
    W_PROG_D = dd;
    pthread_mutex_unlock(&WMTX);
    notify(11, i, n);
    return 1;
}

static void video_job(int gen, double cx, double cy, double half,
                      int pal, int saa, int f32,
                      int jul, double jcx, double jcy,
                      int sw, int sh, int frames, int fps,
                      const char *spath) {
    char dir[] = "/tmp/mandelf-video-XXXXXX";
    if (!mkdtemp(dir)) {
        pthread_mutex_lock(&WMTX);
        int cur = (W_GEN == gen);
        if (cur) snprintf(W_RES, sizeof W_RES, "%s", tr("s.videoTmp"));
        pthread_mutex_unlock(&WMTX);
        if (cur) notify(12, 0, 0);
        return;
    }
    W_PROG_T = frames; /* dd counts completed frames via tick(i+1) */
    int rc = video_make_frames(dir, cx, cy, half * 2.0, frames, saa, pal,
                               f32, jul, jcx, jcy, sw, sh, gen,
                               save_slice_done, video_worker_tick, &gen);
    int cur, cancelled;
    pthread_mutex_lock(&WMTX);
    cur = (W_GEN == gen);
    cancelled = W_CANCEL && cur;
    pthread_mutex_unlock(&WMTX);
    if (rc == 0 && cur && !cancelled) {
        if (!have_ffmpeg()) {
            pthread_mutex_lock(&WMTX);
            if (W_GEN == gen)
                snprintf(W_RES, sizeof W_RES, tr("s.videoNoFF"), dir);
            pthread_mutex_unlock(&WMTX);
            printf("save: %s\n", cur ? W_RES : "superseded");
            if (cur) notify(12, 0, 0);
            return;
        }
        char err[512] = "";
        int arc = video_assemble(dir, frames, fps, spath, err, sizeof err);
        pthread_mutex_lock(&WMTX);
        cur = (W_GEN == gen);
        cancelled = W_CANCEL && cur;
        if (cur) {
            if (arc == 0)
                snprintf(W_RES, sizeof W_RES, tr("s.videoDone"),
                         frames, sw, sh, saa, fps, spath);
            else
                snprintf(W_RES, sizeof W_RES, tr("s.videoFail"), dir, err);
        }
        pthread_mutex_unlock(&WMTX);
        printf("save: %s\n", cur ? W_RES : "superseded");
        if (cur) notify(12, cancelled ? 1 : 0, 0);
        return;
    }
    /* cancelled / superseded / write error: drop partial frames */
    if (rc != 0 && cur) {
        for (int i = 0; i < frames; i++) {
            char fp[1152];
            snprintf(fp, sizeof fp, "%s/f%04d.png", dir, i);
            remove(fp);
        }
        rmdir(dir);
    }
    pthread_mutex_lock(&WMTX);
    cur = (W_GEN == gen);
    cancelled = W_CANCEL && cur;
    if (cur && rc != 0)
        snprintf(W_RES, sizeof W_RES, tr("s.videoCancel"),
                 sw, sh, fps);
    pthread_mutex_unlock(&WMTX);
    printf("save: %s\n", cur ? W_RES : "superseded");
    if (cur) notify(12, 1, 0);
}

/* W_KIND=4 snapshot copy (worker already owns WMTX discipline here via
 * the job snapshot): reads the save params and runs the file render. */
static void save_job_from_w(int gen, double cx, double cy, double half,
                            int mi, int pal, int f32,
                            int jul, double jcx, double jcy) {
    int sw, sh, saa, sfmt;
    char spath[1024];
    pthread_mutex_lock(&WMTX);
    sw = W_SW; sh = W_SH; saa = W_SAA; sfmt = W_SFMT;
    snprintf(spath, sizeof spath, "%s", W_SPATH);
    pthread_mutex_unlock(&WMTX);
    save_job(gen, cx, cy, half, mi, pal, saa, f32,
             jul, jcx, jcy, sw, sh, sfmt, spath);
}

static void anim_job(int gen, double sx, double sy, double ss, int n,
                     int pal, int f32,
                     int jul, double jcx, double jcy, int w, int h) {
    unsigned char *priv = malloc((size_t)w * h * 3);
    if (!priv) return;
    double full_sc = fit_half_for(w, h - CHROME_TOP - STATUS_H) * 2.0;
    int user_stop = 0, alive = 1;
    for (int i = 0; i < n && alive; i++) {
        pthread_mutex_lock(&WMTX);
        alive = (W_GEN == gen && !W_CANCEL);
        pthread_mutex_unlock(&WMTX);
        if (!alive) break;
        double t = (double)i / (n - 1);
        double te = 1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t);
        double sc = ss * pow(full_sc / ss, te);
        double hh = sc / 2.0;
        /* center follows the SCALE (parity with windows-c / SPEC §5.11):
         * linear in te would rush to the target while still deep. */
        double span = full_sc - ss;
        double u = span > 0 ? (sc - ss) / span : 1.0;
        double ccx = sx + (CX0 - sx) * u;
        double ccy = sy + (CY0 - sy) * u;
        int mi = auto_mi(hh);
        if (!render_job_slices(priv, w, h, ccx, ccy, hh, mi, mi, pal, 1, f32,
                               jul, jcx, jcy, CHROME_TOP, h - CHROME_TOP - STATUS_H,
                               NULL, NULL, gen, 4, sym_view(ccy, jul, jcy), 0, w))
            { alive = 0; break; }
        pthread_mutex_lock(&WMTX);
        if (W_GEN != gen) {
            pthread_mutex_unlock(&WMTX);
            alive = 0; break;
        }
        pthread_mutex_lock(&FMTX);
        memcpy(FRAME, priv, (size_t)w * h * 3);
        pthread_mutex_unlock(&FMTX);
        pthread_mutex_unlock(&WMTX);
        notify(5, i + 1, n);
    }
    pthread_mutex_lock(&WMTX);
    user_stop = W_CANCEL && (W_GEN == gen);
    int cur = (W_GEN == gen);
    pthread_mutex_unlock(&WMTX);
    free(priv);
    printf("home: %s\n", cur ? (user_stop ? "cancelled" : "done") :
                               "superseded");
    if (cur) notify(6, user_stop ? 1 : 0, 0);
}

/* Render whole frame with N threads; returns seconds. Mirror = top-half
 * render + memcpy (only when sym_view holds; never for benchmarks). */
static double render_all(unsigned char *fb, int w, int h,
                         double cx, double cy, double half, int mi, int pal, int aa,
                         int mirror) {
    struct timeval t0, t1;
    int gen;
    gettimeofday(&t0, NULL);
    pthread_mutex_lock(&WMTX);
    gen = W_GEN;
    pthread_mutex_unlock(&WMTX);
    render_job_slices(fb, w, h, cx, cy, half, mi, mi, pal, aa, PREC_F32,
                      JULIA, JCX, JCY, 0, h, NULL, NULL, gen, 1, mirror, 0, w);
    gettimeofday(&t1, NULL);
    return (t1.tv_sec - t0.tv_sec) + (t1.tv_usec - t0.tv_usec) / 1e6;
}

/* Bilinear upscale (SPEC §2.7 preview): src pw×ph -> dst dw×dh. */
static void upscale_bilinear(unsigned char *dst, int dw, int dh,
                             unsigned char *src, int sw, int sh) {
    for (int y = 0; y < dh; y++) {
        double sy = ((y + 0.5) * sh / dh) - 0.5;
        int y0 = (int)floor(sy);
        double fy = sy - y0;
        if (y0 < 0) { y0 = 0; fy = 0; }
        if (y0 > sh - 2) { y0 = sh - 2; fy = 1; }
        for (int x = 0; x < dw; x++) {
            double sx = ((x + 0.5) * sw / dw) - 0.5;
            int x0 = (int)floor(sx);
            double fx = sx - x0;
            if (x0 < 0) { x0 = 0; fx = 0; }
            if (x0 > sw - 2) { x0 = sw - 2; fx = 1; }
            for (int c = 0; c < 3; c++) {
                double a = src[(y0 * sw + x0) * 3 + c];
                double b = src[(y0 * sw + x0 + 1) * 3 + c];
                double cc = src[((y0 + 1) * sw + x0) * 3 + c];
                double dd = src[((y0 + 1) * sw + x0 + 1) * 3 + c];
                double v = (a * (1 - fx) + b * fx) * (1 - fy) +
                           (cc * (1 - fx) + dd * fx) * fy;
                dst[(y * dw + x) * 3 + c] = (unsigned char)(v + 0.5);
            }
        }
    }
}

static void preview_job(int gen, double cx, double cy, double half,
                        int mi, int pal, int f32,
                        int jul, double jcx, double jcy, int w, int h) {
    /* Preview trades pixels for speed: 1/2 per side (1 px in 4) with
     * the FULL iteration budget and mapping, so colors and interior
     * match the final and only sharpness fills in later. */
    int pw = w / 2, ph = h / 2;
    if (pw < 16) pw = 16;
    if (ph < 16) ph = 16;
    unsigned char *priv = malloc((size_t)pw * ph * 3);
    if (!priv) return;
    int ok = render_job_slices(priv, pw, ph, cx, cy, half, mi, mi, pal, 1, f32,
                               jul, jcx, jcy, CHROME_TOP / 2, ph - CHROME_TOP / 2 - STATUS_H / 2,
                               NULL, NULL, gen, 4, sym_view(cy, jul, jcy), 0, pw);
    if (ok) {
        pthread_mutex_lock(&WMTX);
        int cur = (W_GEN == gen);
        if (cur) {
            pthread_mutex_lock(&FMTX);
            upscale_bilinear(FRAME, w, h, priv, pw, ph);
            pthread_mutex_unlock(&FMTX);
        }
        pthread_mutex_unlock(&WMTX);
        if (cur) notify(7, 0, 0);
    }
    free(priv);
}

static void *worker_main(void *arg) {
    (void)arg;
    for (;;) {
        pthread_mutex_lock(&WMTX);
        while (!W_HAVE_JOB && !W_QUIT)
            pthread_cond_wait(&WCOND, &WMTX);
        if (W_QUIT) { pthread_mutex_unlock(&WMTX); return NULL; }
        W_HAVE_JOB = 0;
        int gen = W_GEN, kind = W_KIND;
        double cx = W_CX, cy = W_CY, half = W_HALF;
        int mi = W_MI, pal = W_PAL, aa = W_AA, f32 = W_F32, w = W_W, h = W_H;
        int jul = W_JUL;
        double jcx = W_JCX, jcy = W_JCY;
        double sx = W_SX, sy = W_SY, ss = W_SS;
        int an = W_AN;
        pthread_mutex_unlock(&WMTX);
        if (kind == 0) view_job(gen, cx, cy, half, mi, pal, aa, f32,
                                jul, jcx, jcy, w, h);
        else if (kind == 1) bench_job(gen, pal, f32);
        else if (kind == 4) save_job_from_w(gen, cx, cy, half, mi, pal, f32,
                                           jul, jcx, jcy);
        else if (kind == 5) {
            int vfr, vfps, vsaa;
            char vpath[1024];
            pthread_mutex_lock(&WMTX);
            vfr = W_VFR; vfps = W_VFPS; vsaa = W_SAA;
            snprintf(vpath, sizeof vpath, "%s", W_VPATH);
            pthread_mutex_unlock(&WMTX);
            video_job(gen, cx, cy, half, pal, vsaa, f32,
                      jul, jcx, jcy, w, h, vfr, vfps, vpath);
        }
        else if (kind == 2) anim_job(gen, sx, sy, ss, an, pal, f32,
                                     jul, jcx, jcy, w, h);
        else preview_job(gen, cx, cy, half, mi, pal, f32,
                         jul, jcx, jcy, w, h);
    }
}

/* Standard CPU name for results (Linux; best effort, never fails). */
static void cpu_name(char *out, size_t n) {
    snprintf(out, n, "CPU");
    FILE *f = fopen("/proc/cpuinfo", "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, "model name", 10)) {
            const char *p = strchr(line, ':');
            if (p) {
                p++;
                while (*p == ' ' || *p == '\t') p++;
                size_t L = strlen(p);
                while (L && (p[L-1] == '\n' || p[L-1] == '\r' ||
                             p[L-1] == ' ' || p[L-1] == '\t')) L--;
                if (L >= n) L = n - 1;
                memcpy(out, p, L);
                out[L] = 0;
                /* CSV is comma-split: no commas in the device name. */
                for (size_t i = 0; i < L; i++)
                    if (out[i] == ',') out[i] = ';';
            }
            break;
        }
    }
    fclose(f);
}

/* UI-side notify dispatch (runs on the UI thread). */
static void on_notify(long code, long p1, long p2) {
    if (code == 1) { /* view progress */
        int dd, tt;
        pthread_mutex_lock(&WMTX);
        dd = W_PROG_D; tt = W_PROG_T;
        pthread_mutex_unlock(&WMTX);
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.compP"),
                 VW, VH, tt ? 100 * dd / tt : 0);
        if (now_ms() - LAST_PAINT >= 80) show_frame(1);
    } else if (code == 2) { /* view done: gen in p1, render ms in p2 */
        int cur;
        pthread_mutex_lock(&WMTX);
        cur = (W_GEN == (int)p1);
        pthread_mutex_unlock(&WMTX);
        if (!cur) return;
        busy_off();
        int mi = eff_mi();
        char aas[16] = "";
        if (AA > 1) snprintf(aas, sizeof aas, " AA%dx", AA);
        char jul[64] = "";
        if (JULIA) snprintf(jul, sizeof jul, tr("s.juliaC"),
                            JCX, JCY);
        snprintf(STATUS_MSG, sizeof STATUS_MSG,
                 "%s %+.6f %+.6fi | %s %.2E | %s %d%s | %s%s | %s CPU-%s%s%s",
                 tr("s.center"), CX, CY, tr("s.width"), HALF * 2.0,
                 tr("s.iter"), mi,
                 MI_AUTO_ON ? tr("s.auto") : "",
                 PAL_NAMES[PAL_I], aas, tr("s.engineW"),
                 PREC_F32 ? "float" : "double",
                 (PREC_F32 && HALF * 2.0 < 1e-3) ? tr("s.beyond") : "",
                 jul);
        char title[256];
        snprintf(title, sizeof title, "MandelF linux-c v%s", VERSION);
        XStoreName(G_D, G_WIN, title);
        show_frame(1);
    } else if (code == 3) { /* bench progress: frames in p1 */
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.benchProg"),
                 auto_mi(5.226737155905588e-05), (int)p1);
        if (now_ms() - LAST_PAINT >= 80) show_frame(1);
        if (BW) paint_bench_dialog();
    } else if (code == 4) { /* bench done */
        pthread_mutex_lock(&WMTX);
        snprintf(STATUS_MSG, sizeof STATUS_MSG, "%s", W_RES);
        LR_FR = W_BFRAMES; LR_SECS = W_BSECS; LR_RPS = W_BRPS;
        LR_F32 = W_BF32;
        pthread_mutex_unlock(&WMTX);
        cpu_name(LR_DEV, sizeof LR_DEV);
        printf("%s\n", STATUS_MSG);
        alogf("%s", STATUS_MSG);
        JOB_ACTIVE = 0;
        BENCH_RUN = 0;
        HAVE_RESULT = 1;
        busy_off();
        show_frame(1);
        if (BW) paint_bench_dialog();
    } else if (code == 5) { /* anim frame i/N */
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.backProg"),
                 (int)p1, (int)p2);
        show_frame(1);
    } else if (code == 6) { /* anim done: p1 = user-cancelled */
        snprintf(STATUS_MSG, sizeof STATUS_MSG, "%s",
                 p1 ? tr("s.backInt") : tr("s.backDone"));
        printf("home: %s\n", p1 ? "cancelled" : "done");
        alogf("home: %s", p1 ? "cancelled" : "done");
        JOB_ACTIVE = 0;
        busy_off();
        show_frame(1);
    } else if (code == 7) { /* preview ready: front already swapped */
        show_frame(1);
    } else if (code == 9) { /* save-file progress */
        int dd, tt;
        pthread_mutex_lock(&WMTX);
        dd = W_PROG_D; tt = W_PROG_T;
        pthread_mutex_unlock(&WMTX);
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.savingP"),
                 SAVE_W, SAVE_H, SAVE_AA, tt ? 100 * dd / tt : 0);
        if (SW) paint_save_dialog();
    } else if (code == 10) { /* save-file done (or cancelled) */
        pthread_mutex_lock(&WMTX);
        snprintf(STATUS_MSG, sizeof STATUS_MSG, "%s", W_RES);
        snprintf(SAVE_MSG, sizeof SAVE_MSG, "%s", W_RES);
        pthread_mutex_unlock(&WMTX);
        printf("%s\n", STATUS_MSG);
        alogf("%s", STATUS_MSG);
        JOB_ACTIVE = 0;
        SAVE_RUN = 0;
        busy_off();
        /* success closes the sheet (parity with macos-swift 7.8.4);
         * failure/cancel stays open so settings can be retried. */
        if (SW) { if (p1) close_save_dialog(); else paint_save_dialog(); }
    } else if (code == 11) { /* video frame progress: p1=i, p2=n */
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.videoFrame"),
                 (int)p1, (int)p2);
        if (now_ms() - LAST_PAINT >= 80) show_frame(1);
    } else if (code == 12) { /* video done (p1 = user-cancelled) */
        pthread_mutex_lock(&WMTX);
        snprintf(STATUS_MSG, sizeof STATUS_MSG, "%s", W_RES);
        pthread_mutex_unlock(&WMTX);
        printf("%s\n", STATUS_MSG);
        alogf("%s", STATUS_MSG);
        JOB_ACTIVE = 0;
        busy_off();
        show_frame(1);
    } else if (code == 8) { /* bench colored preview ready */
        PREVIEW_HAVE = 1;
        if (PVIMG && PREVIEW_BUF) {
            unsigned char *t24 = malloc(480u * 270u * 3);
            if (t24) {
                upscale_bilinear(t24, 480, 270, PREVIEW_BUF,
                                 BENCH_W, BENCH_H);
                for (int i = 0; i < 480 * 270; i++) {
                    PVIMG[4*i+0] = t24[3*i+2];
                    PVIMG[4*i+1] = t24[3*i+1];
                    PVIMG[4*i+2] = t24[3*i+0];
                    PVIMG[4*i+3] = 0;
                }
                free(t24);
            }
        }
        if (BW) paint_bench_dialog();
    }
}

static void tool_run(int id, int *need) {
    switch (id) {
    case T_HOME: request_anim(); break;
    case T_RESET: do_reset(); *need = 1; break;
    case T_BENCH: open_bench_dialog(); break;
    case T_MIM:
        MI_MAN -= 50;
        if (MI_MAN < MI_AUTO_MIN) MI_MAN = MI_AUTO_MIN;
        MI_AUTO_ON = 0; *need = 1; break;
    case T_MIP:
        MI_MAN += 50;
        if (MI_MAN > MI_AUTO_MAX) MI_MAN = MI_AUTO_MAX;
        MI_AUTO_ON = 0; *need = 1; break;
    case T_MIVAL: MI_AUTO_ON = !MI_AUTO_ON; *need = 1; break;
    case T_AUTO: MI_AUTO_ON = !MI_AUTO_ON; *need = 1; break;
    case T_GPU:
        snprintf(STATUS_MSG, sizeof STATUS_MSG, "%s", tr("s.gpuNA"));
        printf("toolbar: GPU engine not available.\n");
        break;
    case T_P32: PREC_F32 = 1; *need = 1; break;
    case T_P64: PREC_F32 = 0; *need = 1; break;
    case T_JULIA: JULIA = !JULIA; hist_push(); *need = 1; break;
    default: break;
    }
}

/* --- benchmark dialog (SPEC §6.1): preview, progress, history chart,
 * CSV export. Separate top-level window; runs reuse the worker. --- */
#define BD_W 620
#define BD_H 700
static Pixmap BPIX = None;
static int BPW = 0, BPH = 0;
enum { BB_START = 101, BB_CSV, BB_CLOSE };
static TRect BB[3];

static void bench_csv_path(char *out, size_t n) {
    const char *h = getenv("HOME");
    if (!h || !*h) h = ".";
    snprintf(out, n, "%s/.config/MandelF/bench.csv", h);
}

static void bench_csv_append(void) {
    if (!HAVE_RESULT) return;
    char path[512];
    bench_csv_path(path, sizeof path);
    FILE *t = fopen(path, "r");
    int is_new = (t == NULL);
    if (t) fclose(t);
    FILE *f = fopen(path, "a");
    if (!f) {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.cannotWrite"), path);
        return;
    }
    if (is_new)
        fputs("timestamp,engine,device,precision,run,frames,seconds,mpixel_s\n", f);
    time_t tt = time(NULL);
    struct tm *gm = gmtime(&tt);
    char ts[32];
    strftime(ts, sizeof ts, "%Y-%m-%dT%H:%M:%SZ", gm);
    fprintf(f, "%s,CPU,%s,%s,1,%d,%.2f,%.1f\n", ts, LR_DEV,
            LR_F32 ? "32-bit" : "64-bit", LR_FR, LR_SECS, LR_RPS);
    fclose(f);
    snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.benchRow"), path);
}

typedef struct { char label[96]; double best; int n; } HBar;

static int bench_history(HBar *out, int cap) {
    char path[512];
    bench_csv_path(path, sizeof path);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[512];
    int n = 0;
    if (!fgets(line, sizeof line, f)) { fclose(f); return 0; } /* header */
    while (fgets(line, sizeof line, f)) {
        /* timestamp,engine,device,precision,run,frames,seconds,mpixel_s */
        strtok(line, ",");
        char *eng = strtok(NULL, ",");
        strtok(NULL, ","); /* device: quoted on write if needed */
        char *prec = strtok(NULL, ",");
        strtok(NULL, ",");
        strtok(NULL, ",");
        strtok(NULL, ",");
        char *mpx = strtok(NULL, ",\n");
        if (!eng || !prec || !mpx) continue;
        double v = atof(mpx);
        if (!(v > 0)) continue;
        char key[96];
        snprintf(key, sizeof key, "%s %s", eng, prec);
        int i;
        for (i = 0; i < n; i++)
            if (!strcmp(out[i].label, key)) break;
        if (i == n) {
            if (n >= cap) continue;
            snprintf(out[n].label, sizeof out[n].label, "%s", key);
            out[n].best = 0;
            out[n].n = 0;
            n++;
        }
        if (v > out[i].best) out[i].best = v;
        out[i].n++;
    }
    fclose(f);
    return n;
}

static int bbtn(Display *d, Window win, GC gc, XFontStruct *fs,
                int x, int y, const char *label, int disabled, int primary,
                int id) {
    int tw = fs ? ui_text_width(label, (int)strlen(label), 0) : 40;
    int w = tw + 16;
    BB[id - BB_START].x = x; BB[id - BB_START].y = y;
    BB[id - BB_START].w = w; BB[id - BB_START].h = 26;
    BB[id - BB_START].id = id;
    round_btn(d, win, gc, x, y, w, 26,
              disabled ? COL_DIS_BG :
                  (primary ? COL_ACCENT : COL_BTN),
              primary && !disabled ? COL_ACCENT : COL_LINE);
    XSetForeground(d, gc, disabled ? COL_DIS_TXT :
                      (primary ? COL_ON_ACCENT : COL_TXT));
    if (fs)
        ui_draw_text(d, win, gc, x + 8, y + 18, label,
                     (int)strlen(label),
                     disabled ? COL_DIS_TXT :
                         (primary ? COL_ON_ACCENT : COL_TXT), 0);
    return w;
}

static void paint_bench_dialog(void) {
    if (!BW) return;
    Display *d = G_D;
    GC gc = G_GC;
    XFontStruct *fs = G_FS;
    if (!BPIX || BPW != BD_W || BPH != BD_H) {
        if (BPIX) { XFreePixmap(d, BPIX); BPIX = None; }
        xft_draw_free(&XD_BENCH);
        BPIX = XCreatePixmap(d, BW, BD_W, BD_H,
                             (unsigned)DefaultDepth(d, G_SCR));
        BPW = BD_W; BPH = BD_H;
        XD_BENCH = xft_draw_new(BPIX);
    }
    XD_CUR = XD_BENCH;
    XSetForeground(d, gc, 0xFFFFFF);
    XFillRectangle(d, BPIX, gc, 0, 0, BD_W, BD_H);
    XSetForeground(d, gc, 0x000000);
    if (fs) {
        char l1[256], l2[256];
        snprintf(l1, sizeof l1, "%s", tr("b.work1"));
        snprintf(l2, sizeof l2, tr("b.work2"),
                 PREC_F32 ? tr("b.32") : tr("b.64"));
        ui_draw_centered(d, BPIX, gc, tr("b.title"), 22, BD_W, COL_TXT, 1);
        ui_draw_text(d, BPIX, gc, 12, 40, l1, (int)strlen(l1), 0x000000, 0);
        ui_draw_text(d, BPIX, gc, 12, 56, l2, (int)strlen(l2), 0x000000, 0);
    }
    /* preview box 480x270 (quarter pixels of 960x540) */
    XDrawRectangle(d, BPIX, gc, 70, 76, 480, 270);
    if (PVIMG && PREVIEW_HAVE) {
        XImage *pi = XCreateImage(d, DefaultVisual(d, G_SCR), 24, ZPixmap,
                                  0, (char *)PVIMG, 480, 270, 32, 0);
        if (pi) {
            XPutImage(d, BPIX, gc, pi, 0, 0, 70, 76, 480, 270);
            pi->data = NULL; /* owned by PVIMG cache: don't free pixels */
            XDestroyImage(pi);
        }
    } else {
        XSetForeground(d, gc, 0xD8D8D8);
        XFillRectangle(d, BPIX, gc, 71, 77, 479, 269);
        XSetForeground(d, gc, 0x000000);
        if (fs) {
            char rp[64];
            snprintf(rp, sizeof rp, "%s", tr("b.rendering"));
            const char *w = rp;
            int ww = ui_text_width(w, (int)strlen(w), 0);
            ui_draw_text(d, BPIX, gc, 71 + (479 - ww) / 2, 77 + 135, w,
                         (int)strlen(w), 0x000000, 0);
        }
    }
    if (fs) {
        char pg[160], rs[256];
        if (BENCH_RUN)
            snprintf(pg, sizeof pg, "%s", tr("b.measuring"));
        else if (HAVE_RESULT)
            snprintf(pg, sizeof pg, "%s", tr("b.doneW"));
        else
            snprintf(pg, sizeof pg, "%s", tr("b.ready"));
        ui_draw_text(d, BPIX, gc, 12, 368, pg, (int)strlen(pg), 0x000000, 0);
        if (HAVE_RESULT) {
            snprintf(rs, sizeof rs, "%.1f Mpixel/s - %d frames 960x540 AA1x in %.2f s on %.100s (%s)",
                     LR_RPS, LR_FR, LR_SECS, LR_DEV,
                     LR_F32 ? tr("b.32") : tr("b.64"));
            ui_draw_text(d, BPIX, gc, 12, 388, rs, (int)strlen(rs), 0x000000, 0);
        }
        {
            char ch[64];
            snprintf(ch, sizeof ch, "%s", tr("b.chart"));
            ui_draw_text(d, BPIX, gc, 12, 420, ch,
                         (int)strlen(ch), 0x000000, 0);
        }
    }
    /* history chart: windows-c reference bars + local bests + current */
    {
        static const struct { const char *label; double v; int gpu; } refs[] = {
            {"REF GPU 5070 Ti 32-bit", 310.7, 1},
            {"REF GPU 4070 SUPER 32-bit", 250.1, 1},
            {"REF GPU 5070 Ti 64-bit", 6.7, 1},
            {"REF GPU 4070 SUPER 64-bit", 5.3, 1},
            {"REF GPU 5070 Ti", 338.0, 1},
            {"REF GPU 4070 SUPER", 262.4, 1},
            {"REF GPU AMD Radeon", 5.2, 1},
            {"REF CPU 9900X", 9.7, 0},
            {"REF CPU 9900X float", 15.3, 0},
        };
        HBar bars[20];
        int is_gpu[20];
        int nb = 0;
        for (int i = 0; i < 9 && nb < 20; i++) {
            snprintf(bars[nb].label, sizeof bars[nb].label, "%s",
                     refs[i].label);
            bars[nb].best = refs[i].v;
            bars[nb].n = 1;
            is_gpu[nb] = refs[i].gpu;
            nb++;
        }
        {
            HBar loc[8];
            int nl = bench_history(loc, 8);
            for (int i = 0; i < nl && nb < 20; i++) {
                bars[nb] = loc[i];
                is_gpu[nb] = 0;
                nb++;
            }
        }
        if (HAVE_RESULT && nb < 20) {
            char curLab[96];
            snprintf(curLab, sizeof curLab, tr("b.cur"),
                     LR_F32 ? tr("b.32") : tr("b.64"));
            snprintf(bars[nb].label, sizeof bars[nb].label, "%s", curLab);
            bars[nb].best = LR_RPS;
            bars[nb].n = 1;
            is_gpu[nb] = 0;
            nb++;
        }
        double mx = 0;
        for (int i = 0; i < nb; i++)
            if (bars[i].best > mx) mx = bars[i].best;
        /* sort desc */
        for (int i = 0; i < nb; i++)
            for (int j = i + 1; j < nb; j++)
                if (bars[j].best > bars[i].best) {
                    HBar t = bars[i]; bars[i] = bars[j]; bars[j] = t;
                    int g = is_gpu[i]; is_gpu[i] = is_gpu[j]; is_gpu[j] = g;
                }
        if (mx <= 0) mx = 1;
        double sc = 360.0 / (mx * 1.15);
        int rows = nb < 8 ? nb : 8;
        if (HAVE_RESULT) {
            /* current result always visible, even scaled off */
            char curLab[96];
            snprintf(curLab, sizeof curLab, tr("b.cur"),
                     LR_F32 ? tr("b.32") : tr("b.64"));
            int k;
            for (k = 0; k < rows; k++)
                if (!strcmp(bars[k].label, curLab)) break;
            if (k == rows) {
                snprintf(bars[rows - 1].label, sizeof bars[rows - 1].label,
                         "%s", curLab);
                bars[rows - 1].best = LR_RPS;
                is_gpu[rows - 1] = 0;
            }
        }
        for (int i = 0; i < rows; i++) {
            int y = 434 + i * 24;
            int bw = (int)(bars[i].best * sc);
            if (bw < 2 && bars[i].best > 0) bw = 2; /* always visible */
            char curLab[96];
            snprintf(curLab, sizeof curLab, tr("b.cur"),
                     LR_F32 ? tr("b.32") : tr("b.64"));
            int is_cur = HAVE_RESULT && !strcmp(bars[i].label, curLab);
            XSetForeground(d, gc, is_cur ? COL_ACCENT :
                             (is_gpu[i] ? 0xE27E22 : 0x708090));
            XFillRectangle(d, BPIX, gc, 210, y, (unsigned)bw, 16);
            XSetForeground(d, gc, 0x000000);
            if (fs) {
                char lb[40], vb[32];
                snprintf(lb, sizeof lb, "%.28s", bars[i].label);
                ui_draw_text(d, BPIX, gc, 12, y + 13, lb, (int)strlen(lb), 0x000000, 0);
                snprintf(vb, sizeof vb, "%.1f", bars[i].best);
                ui_draw_text(d, BPIX, gc, 214 + bw, y + 13, vb,
                             (int)strlen(vb), 0x000000, 0);
            }
        }
        XSetForeground(d, gc, 0xC0C0C0);
        XDrawLine(d, BPIX, gc, 210, 430, 210, 430 + rows * 24);
        XDrawLine(d, BPIX, gc, 210 + 180, 430, 210 + 180, 430 + rows * 24);
        XSetForeground(d, gc, 0x000000);
    }
    {
        int x = 20;
        x += bbtn(d, BPIX, gc, fs, x, 648, BENCH_RUN ? tr("b.cancel") : tr("b.start"),
                  0, !BENCH_RUN, BB_START) + 10;
        x += bbtn(d, BPIX, gc, fs, x, 648, tr("b.csv"), !HAVE_RESULT, 0,
                  BB_CSV) + 10;
        bbtn(d, BPIX, gc, fs, 490, 648, tr("b.close"), 0, 0, BB_CLOSE);
    }
    XCopyArea(d, BPIX, BW, gc, 0, 0, BD_W, BD_H, 0, 0);
    XFlush(d);
}

static void open_bench_dialog(void) {
    if (BW) {
        XRaiseWindow(G_D, BW);
        request_bench();
        return;
    }
    BW = XCreateSimpleWindow(G_D, RootWindow(G_D, G_SCR), 0, 0,
                             BD_W, BD_H, 1,
                             BlackPixel(G_D, G_SCR), WhitePixel(G_D, G_SCR));
    XStoreName(G_D, BW, "Benchmark - MandelF linux-c");
    XSelectInput(G_D, BW, ExposureMask | ButtonPressMask | KeyPressMask |
                 StructureNotifyMask);
    Atom wm = XInternAtom(G_D, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(G_D, BW, &wm, 1);
    XSizeHints *sh = XAllocSizeHints();
    sh->flags = PMinSize | PMaxSize;
    sh->min_width = sh->max_width = BD_W;
    sh->min_height = sh->max_height = BD_H;
    XSetWMNormalHints(G_D, BW, sh);
    XFree(sh);
    place_centered(BW, BD_W, BD_H);
    XMapRaised(G_D, BW);
    if (!PREVIEW_BUF)
        PREVIEW_BUF = malloc((size_t)BENCH_W * BENCH_H * 3);
    if (!PVIMG)
        PVIMG = malloc(480u * 270u * 4);
    request_bench();
}

static void close_bench_dialog(void) {
    if (!BW) return;
    if (BENCH_RUN) {
        pthread_mutex_lock(&WMTX);
        W_CANCEL = 1;
        pthread_mutex_unlock(&WMTX);
    }
    XDestroyWindow(G_D, BW);
    BW = None;
    if (BPIX) { XFreePixmap(G_D, BPIX); BPIX = None; }
    xft_draw_free(&XD_BENCH);
}

static void bench_event(XEvent *e) {
    if (e->type == Expose) {
        paint_bench_dialog();
    } else if (e->type == ButtonPress) {
        int id = -1;
        for (int i = 0; i < 3; i++)
            if (e->xbutton.x >= BB[i].x && e->xbutton.x < BB[i].x + BB[i].w &&
                e->xbutton.y >= BB[i].y && e->xbutton.y < BB[i].y + BB[i].h)
                id = BB[i].id;
        if (id == BB_START) {
            if (BENCH_RUN) {
                pthread_mutex_lock(&WMTX);
                W_CANCEL = 1;
                pthread_mutex_unlock(&WMTX);
            } else {
                request_bench();
            }
        } else if (id == BB_CSV) {
            bench_csv_append();
            paint_bench_dialog();
        } else if (id == BB_CLOSE) {
            close_bench_dialog();
            return;
        }
        paint_bench_dialog();
    } else if (e->type == KeyPress) {
        KeySym k = XLookupKeysym(&e->xkey, 0);
        if (k == XK_Escape) {
            if (BENCH_RUN) {
                pthread_mutex_lock(&WMTX);
                W_CANCEL = 1;
                pthread_mutex_unlock(&WMTX);
            } else {
                close_bench_dialog();
            }
        }
    } else if (e->type == ClientMessage) {
        close_bench_dialog(); /* WM_DELETE_WINDOW */
    }
}

/* --- save-file dialog (ONE native screen: size + AA + file name), then the
 * same window turns into the progress window during the worker render
 * (W_KIND=4). ASCII-only text (core X11 fonts). Esc cancels. --- */
#define SD_W 460
#define SD_H 304
static Pixmap SPIX = None;
enum { SS_GO = 201, SS_BROWSE, SS_CLOSE };
static TRect SB[3];
/* option rows (set by paint, used for hit-testing) */
static TRect SBR = {90, 50, 250, 24, 0}; /* size button */
static TRect WXR = {90, 82, 70, 24, 0};  /* custom width box */
static TRect HXR = {172, 82, 70, 24, 0}; /* custom height box */
static TRect ABR = {90, 114, 250, 24, 0}; /* AA button */
static TRect ENR = {90, 146, 270, 24, 0}; /* name entry */
static int SPOP_X = 0, SPOP_Y = 0, SPOP_W = 0, SPOP_ROWH = 20, SPOP_N = 0;

/* 4K display preset body (prototype near SAVE_SIZES: used earlier by
 * save_open_opts). */
static void save_4k_display(int *w, int *h) {
    int sw = DisplayWidth(G_D, G_SCR), sh = DisplayHeight(G_D, G_SCR);
    if (sw <= 0 || sh <= 0) { *w = 3840; *h = 2160; return; }
    if (sw >= sh) { *w = 3840; *h = (3840 * sh) / sw; }
    else { *h = 3840; *w = (3840 * sw) / sh; }
    if (*w < 1) *w = 1;
    if (*h < 1) *h = 1;
}

static void save_size_label(char *out, size_t n) {
    int dw, dh;
    save_4k_display(&dw, &dh);
    if (SAVE_W == dw && SAVE_H == dh)
        snprintf(out, n, tr("d.disp4k"), dw, dh);
    else if (SAVE_W == VW && SAVE_H == VH)
        snprintf(out, n, tr("d.curview"), VW, VH);
    else {
        size_t i;
        for (i = 0; i < sizeof SAVE_SIZES / sizeof SAVE_SIZES[0]; i++)
            if (SAVE_SIZES[i].w == SAVE_W && SAVE_SIZES[i].h == SAVE_H) break;
        if (i < sizeof SAVE_SIZES / sizeof SAVE_SIZES[0])
            save_preset_label(out, n, i);
        else
            snprintf(out, n, tr("d.custom"), SAVE_W, SAVE_H);
    }
}

static void save_aa_label(char *out, size_t n) {
    if (SAVE_AA == AA)
        snprintf(out, n, tr("d.asview"), AA);
    else if (SAVE_AA == 1)
        snprintf(out, n, "%s", tr("d.off"));
    else
        snprintf(out, n, "AA %dx", SAVE_AA);
}

/* Draw the row button or the name entry box. */
static void save_button(Display *d, GC gc, XFontStruct *fs, TRect *r,
                        const char *txt) {
    round_btn(d, SPIX, gc, r->x, r->y, r->w, r->h, COL_BTN, COL_LINE);
    XSetForeground(d, gc, COL_TXT);
    if (fs && txt)
        ui_draw_text(d, SPIX, gc, r->x + 8, r->y + 17,
                 txt, (int)strlen(txt), COL_TXT, 0);
}

/* Draw the name entry text (tail clipped to the box) with a caret. */
static void save_entry_text(Display *d, GC gc, XFontStruct *fs) {
    if (!fs) return;
    const char *s = SAVE_NAME;
    int len = (int)strlen(s), start = 0;
    while (start < len &&
           ui_text_width(s + start, len - start, 0) > ENR.w - 10) start++;
    ui_draw_text(d, SPIX, gc, ENR.x + 5, ENR.y + 17,
               s + start, len - start, COL_TXT, 0);
    if (SAVE_FOCUS == 1) {
        int tw = ui_text_width(s + start, len - start, 0);
        XDrawLine(d, SPIX, gc, ENR.x + 5 + tw + 1, ENR.y + 5,
                  ENR.x + 5 + tw + 1, ENR.y + 19);
    }
}

/* Draw a small numeric box (custom W/H) with caret when focused. */
static void save_num_text(Display *d, GC gc, XFontStruct *fs, TRect *r,
                          const char *s, int focused) {
    if (!fs) return;
    ui_draw_text(d, SPIX, gc, r->x + 5, r->y + 17,
                 s, (int)strlen(s), COL_TXT, 0);
    if (focused) {
        int tw = ui_text_width(s, (int)strlen(s), 0);
        XDrawLine(d, SPIX, gc, r->x + 5 + tw + 1, r->y + 5,
                  r->x + 5 + tw + 1, r->y + 19);
    }
}

/* Open option dropdown under the size (which=1) or AA (which=2) button. */
static void save_pop_paint(Display *d, GC gc, XFontStruct *fs) {
    if (!SAVE_POP || !fs) return;
    int n = (SAVE_POP == 1) ? (2 + (int)(sizeof SAVE_SIZES / sizeof SAVE_SIZES[0])) : 5;
    int bx = (SAVE_POP == 1) ? SBR.x : ABR.x;
    int by = (SAVE_POP == 1) ? SBR.y + SBR.h : ABR.y + ABR.h;
    SPOP_X = bx; SPOP_Y = by; SPOP_W = SBR.w; SPOP_N = n;
    XSetForeground(d, gc, COL_BTN);
    XFillRectangle(d, SPIX, gc, bx, by,
                   (unsigned)SPOP_W, (unsigned)(n * SPOP_ROWH + 4));
    XSetForeground(d, gc, COL_LINE);
    XDrawRectangle(d, SPIX, gc, bx, by,
                   (unsigned)SPOP_W - 1, (unsigned)(n * SPOP_ROWH + 3));
    XSetForeground(d, gc, COL_TXT);
    for (int i = 0; i < n; i++) {
        char lb[64];
        if (SAVE_POP == 1) {
            if (i == 0) {
                int dw, dh;
                save_4k_display(&dw, &dh);
                snprintf(lb, sizeof lb, tr("d.disp4k"), dw, dh);
            }
            else if (i == n - 1) snprintf(lb, sizeof lb, "%s", tr("d.customrow"));
            else save_preset_label(lb, sizeof lb, (size_t)(i - 1));
        } else {
            if (i == 0) snprintf(lb, sizeof lb, tr("d.asview"), AA);
            else if (i == 1) snprintf(lb, sizeof lb, "%s", tr("d.off"));
            else snprintf(lb, sizeof lb, "AA %dx", 1 << i);
        }
        ui_draw_text(d, SPIX, gc, bx + 8, by + i * SPOP_ROWH + 16,
                     lb, (int)strlen(lb), COL_TXT, 0);
    }
}

/* Pick from the open dropdown; returns 1 when a row was hit. */
static int save_pop_pick(int px, int py) {
    if (!SAVE_POP) return 0;
    if (px < SPOP_X || px >= SPOP_X + SPOP_W || py < SPOP_Y ||
        py >= SPOP_Y + SPOP_N * SPOP_ROWH + 4) return 0;
    int i = (py - SPOP_Y) / SPOP_ROWH;
    if (i < 0 || i >= SPOP_N) return 0;
    if (SAVE_POP == 1) {
        int nrows = 2 + (int)(sizeof SAVE_SIZES / sizeof SAVE_SIZES[0]);
        if (i == nrows - 1) { /* Custom: focus the width box (values stay until edited) */
            save_custom_sync();
            SAVE_FOCUS = 2;
        } else {
            save_custom_commit();
            if (i == 0) { int dw, dh; save_4k_display(&dw, &dh); SAVE_W = dw; SAVE_H = dh; }
            else { SAVE_W = SAVE_SIZES[i - 1].w; SAVE_H = SAVE_SIZES[i - 1].h; }
            save_custom_sync(); /* boxes mirror the picked preset */
        }
    } else {
        SAVE_AA = (i == 0) ? AA : (i == 1) ? 1 : 1 << i;
    }
    if (!SAVE_NAME_EDITED) save_default_name();
    SAVE_POP = 0;
    return 1;
}

static void save_dlg_button(Display *d, GC gc, XFontStruct *fs, TRect *r,
                            const char *txt, int primary) {
    round_btn(d, SPIX, gc, r->x, r->y, r->w, r->h,
              primary ? COL_ACCENT : COL_BTN,
              primary ? COL_ACCENT : COL_LINE);
    XSetForeground(d, gc, primary ? COL_ON_ACCENT : COL_TXT);
    if (fs)
        ui_draw_text(d, SPIX, gc, r->x + 8, r->y + 18,
                     txt, (int)strlen(txt),
                     primary ? COL_ON_ACCENT : COL_TXT, 0);
}

static void paint_save_dialog(void) {
    if (!SW) return;
    Display *d = G_D;
    GC gc = G_GC;
    XFontStruct *fs = G_FS;
    if (!SPIX) {
        SPIX = XCreatePixmap(d, SW, SD_W, SD_H,
                             (unsigned)DefaultDepth(d, G_SCR));
        if (!SPIX) return;
        XD_SAVE = xft_draw_new(SPIX);
    }
    XD_CUR = XD_SAVE;
    XSetForeground(d, gc, 0xFFFFFF);
    XFillRectangle(d, SPIX, gc, 0, 0, SD_W, SD_H);
    XSetForeground(d, gc, 0x000000);
    if (SAVE_RUN) {
        /* progress phase: same window, bar + Cancel */
        if (fs) {
            char l1[160], l2[64];
            const char *base = strrchr(SAVE_PATH, '/');
            base = base ? base + 1 : SAVE_PATH;
            ui_draw_centered(d, SPIX, gc, tr("d.title"), 22, SD_W, COL_TXT, 1);
            snprintf(l1, sizeof l1, tr("d.rendering"),
                     SAVE_W, SAVE_H, SAVE_AA, base);
            ui_draw_text(d, SPIX, gc, 12, 52, l1, (int)strlen(l1), 0x000000, 0);
            int dd, tt, pct;
            pthread_mutex_lock(&WMTX);
            dd = W_PROG_D; tt = W_PROG_T;
            pthread_mutex_unlock(&WMTX);
            pct = tt ? 100 * dd / tt : 0;
            XSetForeground(d, gc, COL_LINE);
            XDrawRectangle(d, SPIX, gc, 20, 72, 400, 18);
            XSetForeground(d, gc, COL_DIS_BG);
            XFillRectangle(d, SPIX, gc, 21, 73, 398, 16);
            if (pct > 0) {
                XSetForeground(d, gc, COL_ACCENT);
                XFillRectangle(d, SPIX, gc, 21, 73,
                               (unsigned)(398 * pct / 100), 16);
            }
            XSetForeground(d, gc, COL_TXT);
            snprintf(l2, sizeof l2, tr("d.pct"), pct);
            ui_draw_text(d, SPIX, gc, 12, 114, l2, (int)strlen(l2), 0x000000, 0);
        }
        SB[0].x = SD_W / 2 - 30; SB[0].y = 248;
        SB[0].w = 60; SB[0].h = 26; SB[0].id = SS_CLOSE;
        SB[1].w = 0;
        SB[2].w = 0;
        save_dlg_button(d, gc, fs, &SB[0], tr("b.cancel"), 0);
    } else if (SAVE_MSG[0]) {
        /* done phase: result + Close */
        if (fs) {
            char l2[200];
            ui_draw_centered(d, SPIX, gc, tr("d.title"), 22, SD_W, COL_TXT, 1);
            snprintf(l2, sizeof l2, "%.110s", SAVE_MSG);
            ui_draw_text(d, SPIX, gc, 12, 84, l2, (int)strlen(l2), 0x000000, 0);
        }
        SB[0].x = SD_W / 2 - 30; SB[0].y = 248;
        SB[0].w = 60; SB[0].h = 26; SB[0].id = SS_CLOSE;
        SB[1].w = 0;
        SB[2].w = 0;
        save_dlg_button(d, gc, fs, &SB[0], tr("b.close"), 0);
    } else {
        /* options phase: size + AA + file name, Save/Cancel */
        if (fs) {
            char lb[64], info[160];
            double mp = (double)SAVE_W * SAVE_H *
                        SAVE_AA * SAVE_AA / 1e6;
            ui_draw_centered(d, SPIX, gc, tr("d.title"), 22, SD_W, COL_TXT, 1);
            {
                char tsize[32];
                snprintf(tsize, sizeof tsize, "%s", tr("d.size"));
                ui_draw_text(d, SPIX, gc, 12, 67, tsize, (int)strlen(tsize), 0x000000, 0);
            }
            save_size_label(lb, sizeof lb);
            save_button(d, gc, fs, &SBR, lb);
            {
                char twxh[40];
                snprintf(twxh, sizeof twxh, "%s", tr("d.wxh"));
                ui_draw_text(d, SPIX, gc, 12, 99, twxh, (int)strlen(twxh), 0x000000, 0);
            }
            save_button(d, gc, fs, &WXR, NULL);
            save_num_text(d, gc, fs, &WXR, SAVE_W_TXT, SAVE_FOCUS == 2);
            ui_draw_text(d, SPIX, gc, 164, 99, "x", 1, 0x000000, 0);
            save_button(d, gc, fs, &HXR, NULL);
            save_num_text(d, gc, fs, &HXR, SAVE_H_TXT, SAVE_FOCUS == 3);
            {
                char taa[32];
                snprintf(taa, sizeof taa, "%s", tr("d.aa"));
                ui_draw_text(d, SPIX, gc, 12, 131, taa, (int)strlen(taa), 0x000000, 0);
            }
            save_aa_label(lb, sizeof lb);
            save_button(d, gc, fs, &ABR, lb);
            {
                char tfile[32];
                snprintf(tfile, sizeof tfile, "%s", tr("d.file"));
                ui_draw_text(d, SPIX, gc, 12, 163, tfile, (int)strlen(tfile), 0x000000, 0);
            }
            save_button(d, gc, fs, &ENR, NULL);
            save_entry_text(d, gc, fs);
            SB[2].x = 368; SB[2].y = 146;
            SB[2].w = 80; SB[2].h = 24; SB[2].id = SS_BROWSE;
            save_dlg_button(d, gc, fs, &SB[2], tr("d.browse"), 0);
            snprintf(info, sizeof info, tr("d.info"),
                     SAVE_W, SAVE_H, SAVE_AA, mp);
            ui_draw_text(d, SPIX, gc, 12, 200, info, (int)strlen(info), 0x000000, 0);
            {
                char dh[64];
                snprintf(dh, sizeof dh, "%s", tr("d.hint"));
                ui_draw_text(d, SPIX, gc, 12, 220, dh, (int)strlen(dh), 0x000000, 0);
            }
        }
        save_pop_paint(d, gc, fs); /* dropdown on top */
        SB[0].x = 90; SB[0].y = 252;
        SB[0].w = 60; SB[0].h = 26; SB[0].id = SS_GO;
        SB[1].x = 370; SB[1].y = 252;
        SB[1].w = 66; SB[1].h = 26; SB[1].id = SS_CLOSE;
        save_dlg_button(d, gc, fs, &SB[0], tr("d.save"), 1);
        save_dlg_button(d, gc, fs, &SB[1], tr("b.cancel"), 0);
    }
    XCopyArea(d, SPIX, SW, gc, 0, 0, SD_W, SD_H, 0, 0);
    XFlush(d);
}

static void open_save_dialog(void) {
    if (SW) {
        XRaiseWindow(G_D, SW);
        paint_save_dialog();
        return;
    }
    SW = XCreateSimpleWindow(G_D, RootWindow(G_D, G_SCR), 0, 0,
                             SD_W, SD_H, 1,
                             BlackPixel(G_D, G_SCR), WhitePixel(G_D, G_SCR));
    XStoreName(G_D, SW, "Save image - MandelF linux-c");
    XSelectInput(G_D, SW, ExposureMask | ButtonPressMask | KeyPressMask |
                 StructureNotifyMask);
    Atom wm = XInternAtom(G_D, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(G_D, SW, &wm, 1);
    XSizeHints *sh = XAllocSizeHints();
    sh->flags = PMinSize | PMaxSize;
    sh->min_width = sh->max_width = SD_W;
    sh->min_height = sh->max_height = SD_H;
    XSetWMNormalHints(G_D, SW, sh);
    XFree(sh);
    place_centered(SW, SD_W, SD_H);
    XMapRaised(G_D, SW);
    paint_save_dialog();
}

static void close_save_dialog(void) {
    if (!SW) return;
    if (SAVE_RUN) {
        pthread_mutex_lock(&WMTX);
        W_CANCEL = 1;
        pthread_mutex_unlock(&WMTX);
    }
    XDestroyWindow(G_D, SW);
    SW = None;
    if (SPIX) { XFreePixmap(G_D, SPIX); SPIX = None; }
    xft_draw_free(&XD_SAVE);
}

static int save_btn_hit(TRect *r, int px, int py) {
    return r->w > 0 && px >= r->x && px < r->x + r->w &&
           py >= r->y && py < r->y + r->h;
}

/* Browse: native file picker for WHERE (folder + name); fills the box. */
static void save_browse(void) {
    char path[1024];
    if (!zenity_file(path, sizeof path, 1, tr("z.saveImage"),
                     SAVE_NAME[0] ? SAVE_NAME : "mandelf.png",
                     "--file-filter='PNG image | *.png' "
                     "--file-filter='JPEG image | *.jpg *.jpeg' "
                     "--file-filter='PPM image | *.ppm *.pgm'")) return;
    snprintf(SAVE_NAME, sizeof SAVE_NAME, "%s", path);
    SAVE_NAME_EDITED = 1;
    SAVE_FOCUS = 1;
}

static void do_show_log(void) {
    const char *path = "/tmp/mandelf-log.txt";
    FILE *f = fopen(path, "w");
    if (!f) {
        snprintf(STATUS_MSG, sizeof STATUS_MSG, tr("s.logErr"),
                 path);
        return;
    }
    time_t tt = time(NULL);
    struct tm *lt = localtime(&tt);
    char ts[32] = "?";
    if (lt) strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", lt);
    fprintf(f, "MandelF linux-c v%s  %s\n",
            VERSION_FULL, ts);
    fprintf(f, "threads=%d endian=%s\n", ncpu(),
            (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__) ? "little" : "big");
    fprintf(f, "saved settings: palette=%s AA=%dx iter=%s%d prec=%s julia=%s",
            PAL_NAMES[PAL_I], AA, MI_AUTO_ON ? "auto " : "", eff_mi(),
            PREC_F32 ? "32-bit" : "64-bit", JULIA ? "on" : "off");
    if (JULIA) fprintf(f, " c=%+.6f %+.6fi", JCX, JCY);
    fprintf(f, "\n--- Event log (last %d) ---\n", ALOG_HAVE);
    pthread_mutex_lock(&ALMTX);
    for (int i = 0; i < ALOG_HAVE; i++)
        fprintf(f, "%s\n", ALOG[(ALOG_AT - ALOG_HAVE + i + ALOG_N) % ALOG_N]);
    pthread_mutex_unlock(&ALMTX);
    fclose(f);
    char cmd[1120];
    char logtitle[64];
    snprintf(logtitle, sizeof logtitle, "%s", tr("z.log"));
    snprintf(cmd, sizeof cmd,
             "zenity --text-info --title='%s' "
             "--filename='%s' --width=720 --height=480 2>/dev/null",
             logtitle, path);
    int rc = system(cmd);
    (void)rc;
    remove(path);
}

static void save_event(XEvent *e) {
    if (e->type == Expose) {
        paint_save_dialog();
    } else if (e->type == ButtonPress) {
        int px = e->xbutton.x, py = e->xbutton.y;
        if (SAVE_RUN || SAVE_MSG[0]) {
            /* progress/done phase: single button */
            if (save_btn_hit(&SB[0], px, py)) {
                if (SAVE_RUN) {
                    pthread_mutex_lock(&WMTX);
                    W_CANCEL = 1;
                    pthread_mutex_unlock(&WMTX);
                    paint_save_dialog();
                } else {
                    close_save_dialog();
                }
            }
            return;
        }
        /* options phase */
        if (SAVE_POP && save_pop_pick(px, py)) { paint_save_dialog(); return; }
        SAVE_POP = 0;
        if (SAVE_FOCUS >= 2) save_custom_commit();
        if (save_btn_hit(&SBR, px, py)) { SAVE_POP = 1; SAVE_FOCUS = 0; }
        else if (save_btn_hit(&WXR, px, py)) { SAVE_FOCUS = 2; }
        else if (save_btn_hit(&HXR, px, py)) { SAVE_FOCUS = 3; }
        else if (save_btn_hit(&ABR, px, py)) { SAVE_POP = 2; SAVE_FOCUS = 0; }
        else if (save_btn_hit(&ENR, px, py)) { SAVE_FOCUS = 1; }
        else if (save_btn_hit(&SB[0], px, py)) { do_save_go(); return; }
        else if (save_btn_hit(&SB[2], px, py)) { save_browse(); paint_save_dialog(); return; }
        else if (save_btn_hit(&SB[1], px, py)) { close_save_dialog(); return; }
        else SAVE_FOCUS = 0;
        paint_save_dialog();
    } else if (e->type == KeyPress) {
        char buf[32];
        KeySym k;
        int n = XLookupString(&e->xkey, buf, (int)sizeof buf - 1, &k, NULL);
        if (k == XK_Escape) {
            if (SAVE_RUN) {
                pthread_mutex_lock(&WMTX);
                W_CANCEL = 1;
                pthread_mutex_unlock(&WMTX);
                paint_save_dialog();
            } else if (SAVE_POP) {
                SAVE_POP = 0;
                paint_save_dialog();
            } else {
                close_save_dialog();
            }
        } else if (!SAVE_RUN && !SAVE_MSG[0] && (SAVE_FOCUS == 2 || SAVE_FOCUS == 3)) {
            char *buf = (SAVE_FOCUS == 2) ? SAVE_W_TXT : SAVE_H_TXT;
            if (k == XK_Return || k == XK_KP_Enter || k == XK_Tab) {
                save_custom_commit();
                SAVE_FOCUS = (SAVE_FOCUS == 2) ? 3 : 1;
            } else if (k == XK_BackSpace) {
                size_t L = strlen(buf);
                if (L) buf[L - 1] = 0;
            } else if (n == 1 && buf[0] >= '0' && buf[0] <= '9') {
                size_t L = strlen(buf);
                if (L + 1 < sizeof SAVE_W_TXT) { buf[L] = buf[0]; buf[L + 1] = 0; }
            }
            paint_save_dialog();
        } else if (!SAVE_RUN && !SAVE_MSG[0] && SAVE_FOCUS == 1) {
            if (k == XK_Return || k == XK_KP_Enter) {
                do_save_go();
            } else if (k == XK_BackSpace) {
                size_t L = strlen(SAVE_NAME);
                if (L) SAVE_NAME[L - 1] = 0;
                SAVE_NAME_EDITED = 1;
                paint_save_dialog();
            } else if (n == 1 && buf[0] >= 32 && buf[0] < 127) {
                size_t L = strlen(SAVE_NAME);
                if (L + 1 < sizeof SAVE_NAME && G_FS &&
                    ui_text_width(SAVE_NAME, (int)L, 0) +
                    ui_text_width(buf, 1, 0) <= ENR.w - 10) {
                    SAVE_NAME[L] = buf[0];
                    SAVE_NAME[L + 1] = 0;
                    SAVE_NAME_EDITED = 1;
                }
                paint_save_dialog();
            }
        }
    } else if (e->type == ClientMessage) {
        close_save_dialog(); /* WM_DELETE_WINDOW */
    }
}

static int cli_video_tick(int i, int n, void *ctx) {
    (void)ctx;
    static int last = -1;
    int pct = n ? 100 * i / n : 100;
    if (pct != last) {
        last = pct;
        printf("\rvideo %d%% (%d/%d)", pct, i, n);
        fflush(stdout);
    }
    return 1;
}

int main(int argc, char **argv) {
    XInitThreads(); /* before any Xlib call: worker uses XSendEvent */
    /* Headless modes (no X needed) */
    if (argc >= 2 && !strcmp(argv[1], "--diag")) {
        printf("MandelF linux-c v%s\ndiag: cpu-threads=%d endian=%s\n",
               VERSION_FULL, ncpu(),
               (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__) ? "little" : "big");
        unsigned char *fb = malloc(96*54*3);
        if (!fb) { printf("diag: out of memory\n"); return 1; }
        double s = render_all(fb, 96, 54, CX0, CY0, HALF0, 64, 0, 1, 0);
        printf("diag: test render 96x54 mi=64 pal=Fire in %.3fs\n", s);
        /* spot check: Fire t=0.5 must be (255,120,0) */
        build_lut(0);
        printf("diag: LUT Fire[127]=(%d,%d,%d) (expect ~(254,119,0))\n",
               LUT[0][127][0], LUT[0][127][1], LUT[0][127][2]);
        printf("diag: auto_mi(1.5)=%d (expect 2000) auto_mi(5.226737155905588e-05)=%d (expect 10915)\n",
               auto_mi(1.5), auto_mi(5.226737155905588e-05));
        /* SIMD vs scalar bit-identity check (f64 and f32) */
        {
            unsigned char *sc64 = malloc(96*54*3), *sc32 = malloc(96*54*3), *v32 = malloc(96*54*3);
            if (!sc64 || !sc32 || !v32) { printf("diag: out of memory\n"); free(sc64); free(sc32); free(v32); free(fb); return 1; }
            Job j64 = {.y0=0,.y1=54,.next_y=0,.pal=0,.mi=64,.mi_map=64,.aa=1,.f32=0,.jul=0,.scalar=1,.cx=CX0,.cy=CY0,.half=HALF0,.vy0=0,.vyh=54,.fb=sc64,.w=96,.h=54,.ox=0,.fw=96};
            render_rows(&j64);
            PREC_F32 = 1;
            render_all(v32, 96, 54, CX0, CY0, HALF0, 64, 0, 1, 0);
            PREC_F32 = 0;
            Job j32 = {.y0=0,.y1=54,.next_y=0,.pal=0,.mi=64,.mi_map=64,.aa=1,.f32=1,.jul=0,.scalar=1,.cx=CX0,.cy=CY0,.half=HALF0,.vy0=0,.vyh=54,.fb=sc32,.w=96,.h=54,.ox=0,.fw=96};
            render_rows(&j32);
            int d64 = memcmp(fb, sc64, 96*54*3), d32 = memcmp(v32, sc32, 96*54*3);
            printf("diag: simd-vs-scalar bit-identity f64=%s f32=%s\n",
                   d64 == 0 ? "PASS" : "FAIL", d32 == 0 ? "PASS" : "FAIL");
            free(sc64); free(sc32); free(v32);
            if (d64 != 0 || d32 != 0) { free(fb); return 1; }
        }
        /* f32 path check: same zone must be near-identical (FMA-free build) */
        {
            unsigned char *f32 = malloc(96*54*3);
            if (!f32) { printf("diag: out of memory\n"); free(fb); return 1; }
            PREC_F32 = 1;
            render_all(f32, 96, 54, CX0, CY0, HALF0, 64, 0, 1, 0);
            PREC_F32 = 0;
            long ndiff = 0, maxd = 0;
            for (int i = 0; i < 96*54*3; i++) {
                long d = labs((long)fb[i] - (long)f32[i]);
                if (d) ndiff++;
                if (d > maxd) maxd = d;
            }
            printf("diag: f32-vs-f64 96x54: %ld/15552 bytes differ, max channel diff %ld\n",
                   ndiff, maxd);
            free(f32);
        }
        /* Julia smoke: default c must escape almost everywhere at 96x54 */
        {
            unsigned char *jz = malloc(96*54*3);
            if (!jz) { printf("diag: out of memory\n"); free(fb); return 1; }
            int save_j = JULIA;
            double save_cx = JCX, save_cy = JCY;
            JULIA = 1; JCX = -0.7; JCY = 0.27015;
            PREC_F32 = 0;
            render_all(jz, 96, 54, CX0, CY0, HALF0, 64, 0, 1, 0);
            long colored = 0;
            for (int i = 0; i < 96*54; i++)
                if (jz[3*i] || jz[3*i+1] || jz[3*i+2]) colored++;
            printf("diag: julia default-c 96x54 mi=64: %ld/5184 colored\n",
                   colored);
            /* same grid, f32 loop: must agree up to boundary noise */
            {
                unsigned char *jf = malloc(96*54*3);
                if (!jf) { printf("diag: out of memory\n"); free(fb); return 1; }
                PREC_F32 = 1;
                render_all(jf, 96, 54, CX0, CY0, HALF0, 64, 0, 1, 0);
                PREC_F32 = 0;
                long nd = 0, md = 0;
                for (int i = 0; i < 96*54*3; i++) {
                    long d = labs((long)jz[i] - (long)jf[i]);
                    if (d) nd++;
                    if (d > md) md = d;
                }
                printf("diag: julia f32-vs-f64: %ld/15552 bytes differ, max %ld\n",
                       nd, md);
                free(jf);
            }
            JULIA = save_j; JCX = save_cx; JCY = save_cy;
            free(jz);
        }
        {
            char td[] = "/tmp/mandelf-favtest-XXXXXX";
            char names[8][256];
            int ok = 0;
            if (mkdtemp(td)) {
                const char *files[] = {"b.json", "A.json", "c.JSON",
                                       "x.txt", "q'q.json"};
                for (size_t i = 0; i < 5; i++) {
                    char fp[1152];
                    snprintf(fp, sizeof fp, "%s/%s", td, files[i]);
                    FILE *ff = fopen(fp, "w");
                    if (ff) { fputs("{}", ff); fclose(ff); }
                }
                int n = fav_list_in(td, names, 8);
                ok = (n == 3 && !strcmp(names[0], "A.json") &&
                      !strcmp(names[1], "b.json") &&
                      !strcmp(names[2], "c.JSON"));
                for (size_t i = 0; i < 5; i++) {
                    char fp[1152];
                    snprintf(fp, sizeof fp, "%s/%s", td, files[i]);
                    remove(fp);
                }
                rmdir(td);
            }
            printf("diag: fav sort+filter: %s\n", ok ? "PASS" : "FAIL");
            if (!ok) return 1;
        }
        {
            int maxd = 0, maxdf = 0;
            for (int i = 0; i <= 10000; i++) {
                double t = (double)i / 10000.0;
                int a = (int)(pow(t, 0.35) * 255.0);
                int b = (int)(pow035(t) * 255.0);
                int d = abs(a - b);
                if (d > maxd) maxd = d;
                float tf = (float)t;
                int af = (int)(powf(tf, 0.35f) * 255.0f);
                int bf = (int)(pow035f(tf) * 255.0f);
                int df = abs(af - bf);
                if (df > maxdf) maxdf = df;
            }
            printf("diag: pow035 idx diff: f64 max=%d f32 max=%d (want <=1)\n",
                   maxd, maxdf);
            if (maxd > 1 || maxdf > 1) return 1;
        }
        /* symmetry: mirrored render must be bit-identical to direct render
         * (exact conjugate rows at cy==0; AA1x and AA4x cover both grids) */
        {
            unsigned char *a1 = malloc(96*54*3), *b1 = malloc(96*54*3);
            unsigned char *a4 = malloc(96*54*3), *b4 = malloc(96*54*3);
            int ok = 0;
            if (a1 && b1 && a4 && b4) {
                render_all(a1, 96, 54, CX0, CY0, HALF0, 64, 0, 1, 0);
                render_all(b1, 96, 54, CX0, CY0, HALF0, 64, 0, 1, 1);
                render_all(a4, 96, 54, CX0, CY0, HALF0, 64, 0, 4, 0);
                render_all(b4, 96, 54, CX0, CY0, HALF0, 64, 0, 4, 1);
                ok = !memcmp(a1, b1, 96*54*3) && !memcmp(a4, b4, 96*54*3);
            }
            free(a1); free(b1); free(a4); free(b4);
            printf("diag: symmetry bit-identity AA1x+AA4x: %s\n",
                   ok ? "PASS" : "FAIL");
            if (!ok) return 1;
        }
        /* Tiled (512x512) vs whole-image identity (SPEC §6.2 + §1.5):
         * 600x600 crosses tile edges on both axes; the symmetric zone
         * exercises the tile-level mirror copies, the asymmetric one
         * (AA2x) the global k-times subsample grid. */
        {
            int tw = 600, th = 600;
            unsigned char *whole = malloc((size_t)tw*th*3);
            unsigned char *tiled = malloc((size_t)tw*th*3);
            int ok = whole && tiled;
            int gen;
            pthread_mutex_lock(&WMTX);
            gen = W_GEN;
            pthread_mutex_unlock(&WMTX);
            if (ok) {
                render_all(whole, tw, th, -0.75, 0.1, 1.2, 64, 0, 2, 0);
                ok = render_save_tiles(tiled, tw, th, -0.75, 0.1, 1.2,
                                       64, 0, 2, 0, 0, 0.0, 0.0,
                                       gen, 0, NULL, NULL)
                    && !memcmp(whole, tiled, (size_t)tw*th*3);
            }
            if (ok) {
                render_all(whole, tw, th, -0.5, 0.0, 1.5, 64, 0, 1, 1);
                ok = render_save_tiles(tiled, tw, th, -0.5, 0.0, 1.5,
                                       64, 0, 1, 0, 0, 0.0, 0.0,
                                       gen, 1, NULL, NULL)
                    && !memcmp(whole, tiled, (size_t)tw*th*3);
            }
            free(whole); free(tiled);
            printf("diag: tiled-vs-direct pixel-identity: %s\n",
                   ok ? "PASS" : "FAIL");
            if (!ok) { free(fb); return 1; }
        }
        /* EFIGS (§5.13): every key has all 5 languages with a non-empty
         * English fallback; lookup falls back to English and to the key. */
        {
            int ok = 1, nkeys = (int)(sizeof LTAB / sizeof LTAB[0]);
            for (size_t i = 0; i < sizeof LTAB / sizeof LTAB[0]; i++) {
                if (!LTAB[i].key || !LTAB[i].key[0] ||
                    !LTAB[i].s[0] || !LTAB[i].s[0][0]) ok = 0;
                for (int L = 0; L < 5; L++)
                    if (!LTAB[i].s[L]) ok = 0;
            }
            if (nkeys < 100) ok = 0;
            int save_ix = LANG_IX;
            LANG_IX = 4;
            if (strcmp(tr("m.file"), "Archivo") ||
                strcmp(tr("no.such.key"), "no.such.key")) ok = 0;
            LANG_IX = save_ix;
            ok = ok && lang_ix_for_env("fr_FR.UTF-8") == 1 &&
                 lang_ix_for_env("de_DE") == 3 &&
                 lang_ix_for_env("en_US.UTF-8") == 0 &&
                 lang_ix_for_env("it_IT") == 2 &&
                 lang_ix_for_env("es_ES@euro") == 4 &&
                 lang_ix_for_env("C") < 0;
            printf("diag: EFIGS %d keys x5 langs, fallback+env: %s\n",
                   nkeys, ok ? "PASS" : "FAIL");
            if (!ok) { free(fb); return 1; }
        }
        free(fb);
        return 0;
    }
    if (argc >= 2 && !strcmp(argv[1], "--diag-xft")) {
        Display *d = XOpenDisplay(NULL);
        if (!d) { printf("diag-xft: no X display\n"); return 1; }
        int scr = DefaultScreen(d);
        xft_init(d, scr);
        printf("diag-xft: xft %s\n",
               G_XFT_OK ? "OK (DejaVu Sans)" : "unavailable (core fallback)");
        if (G_XFT_OK) {
            const char *s = "Save image 123 (AA8x)";
            XGlyphInfo e;
            pXftTextExtentsUtf8(d, G_XFT, (const XFTC8 *)s,
                                (int)strlen(s), &e);
            printf("diag-xft: width('%s')=%d xOff=%d\n", s, e.width, e.xOff);
            Pixmap pm = XCreatePixmap(d, RootWindow(d, scr), 220, 30,
                                      (unsigned)DefaultDepth(d, scr));
            XftDraw *xd = pXftDrawCreate(d, pm, G_VIS, G_CMAP);
            if (xd) {
                XRenderColor xr = { 0x2222, 0x2222, 0x2222, 0xFFFF };
                XftColor c;
                if (pXftColorAllocValue(d, G_VIS, G_CMAP, &xr, &c)) {
                    pXftDrawStringUtf8(xd, &c, G_XFTB, 4, 20,
                                       (const XFTC8 *)s, (int)strlen(s));
                    XSync(d, False);
                    printf("diag-xft: draw OK\n");
                    pXftColorFree(d, G_VIS, G_CMAP, &c);
                } else {
                    printf("diag-xft: color alloc FAILED\n");
                }
                pXftDrawDestroy(xd);
            } else {
                printf("diag-xft: XftDrawCreate FAILED\n");
            }
            XFreePixmap(d, pm);
        }
        XCloseDisplay(d);
        return 0;
    }
    if (argc >= 2 && !strcmp(argv[1], "--bench")) {
        double budget = argc >= 3 ? atof(argv[2]) : 8.0;
        if (!(budget >= 1 && budget <= 60)) budget = 8.0; /* typo-proof, no day-long runs */
        /* Standard zone (SPEC 6.1): 960x540, auto MI at bench half */
        double bcx = -0.7499302568795561, bcy = -0.015139113925433963;
        double bhalf = 5.226737155905588e-05;
        int bmi = auto_mi(bhalf), bw = 960, bh = 540;
        unsigned char *fb = malloc((size_t)bw*bh*3);
        if (!fb) { printf("bench: out of memory\n"); return 1; }
        render_all(fb, bw, bh, bcx, bcy, bhalf, 64, 0, 1, 0); /* warmup */
        double t0 = now_s(); int frames = 0;
        while (now_s() - t0 < budget) {
            render_all(fb, bw, bh, bcx, bcy, bhalf, bmi, 0, 1, 0);
            frames++;
        }
        double el = now_s() - t0;
        printf("bench: %d frames %dx%d mi=%d in %.2fs = %.3f Mpixel/s (CPU %d threads, f64)\n",
               frames, bw, bh, bmi, el, frames * (bw*(double)bh/1e6) / el, ncpu());
        free(fb);
        return 0;
    }
    if (argc >= 3 && !strcmp(argv[1], "--video")) {
        int frames = argc >= 4 ? atoi(argv[3]) : 120;
        int fps = argc >= 5 ? atoi(argv[4]) : 30;
        int vaa = argc >= 6 ? atoi(argv[5]) : 1;
        int w = 640, h = 360;
        double scx = -0.7499302568795561, scy = -0.015139113925433963;
        double shalf = 5.226737155905588e-05;
        if (argc >= 7) sscanf(argv[6], "%dx%d", &w, &h);
        if (argc >= 10) {
            double tx = atof(argv[7]), ty = atof(argv[8]), th = atof(argv[9]);
            if (isfinite(tx) && isfinite(ty) && isfinite(th) && th > 0) {
                scx = tx; scy = ty; shalf = th;
            }
        }
        if (frames < 2) frames = 2;
        if (frames > 480) frames = 480;
        if (fps < 1) fps = 1;
        if (fps > 60) fps = 60;
        if (vaa != 1 && vaa != 2 && vaa != 4 && vaa != 8) vaa = 1;
        if (w < 16) w = 16;
        if (h < 16) h = 16;
        if (w > 7680) w = 7680;
        if (h > 4320) h = 4320;
        double scale = shalf * 2.0, full = fit_half_for(w, h) * 2.0;
        if (!(scale > 0) || full / scale < 2.0) {
            printf("video: already at the full set "
                   "(give cx cy half of a zoomed zone)\n");
            return 1;
        }
        char dir[] = "/tmp/mandelf-video-XXXXXX";
        if (!mkdtemp(dir)) {
            printf("video: cannot make temp dir\n");
            return 1;
        }
        int rc = video_make_frames(dir, scx, scy, shalf, frames, vaa,
                                   PAL_I, PREC_F32, JULIA, JCX, JCY,
                                   w, h, 0, NULL, cli_video_tick, NULL);
        printf("\n");
        if (rc != 0) {
            printf("video: render failed (rc=%d)\n", rc);
            return 1;
        }
        if (!have_ffmpeg()) {
            printf("video: ffmpeg missing, PNG sequence kept in %s\n", dir);
            return 0;
        }
        char err[512] = "";
        int arc = video_assemble(dir, frames, fps, argv[2], err, sizeof err);
        if (arc == 0)
            printf("video: %d frames %dx%d AA%dx %dfps -> %s\n",
                   frames, w, h, vaa, fps, argv[2]);
        else
            printf("video FAILED (PNGs kept in %s): %s\n", dir, err);
        return arc ? 1 : 0;
    }
    if (argc >= 3 && !strcmp(argv[1], "--shot")) {
        int w = INIT_W, h = INIT_H;
        if (argc >= 4) sscanf(argv[3], "%dx%d", &w, &h);
        if (w < 16) w = 16;
        if (h < 16) h = 16;
        if (w > 7680) w = 7680;
        if (h > 4320) h = 4320;
        if ((int64_t)w * h > 16LL * 1024 * 1024) {
            fprintf(stderr, "shot: too big (%dx%d > 16 MPixel)\n", w, h);
            return 1;
        }
        FILE *ex = fopen(argv[2], "r");
        if (ex) {
            fclose(ex);
            fprintf(stderr, "shot: %s exists (not overwritten)\n", argv[2]);
            return 1;
        }
        /* Refuse to overwrite: the open(O_EXCL) inside the writers is the
         * race-free guard; this pre-check only gives the nicer message. */
        unsigned char *fb = malloc((size_t)w*h*3);
        if (!fb) { fprintf(stderr, "shot: out of memory\n"); return 1; }
        int mi = eff_mi();
        int s_tot = 8;
        int gen;
        pthread_mutex_lock(&WMTX);
        gen = W_GEN;
        pthread_mutex_unlock(&WMTX);
        VCtx ctx = {gen, 0, s_tot};
        double t0 = now_s();
        int ok = render_job_slices(fb, w, h, CX, CY, HALF, mi, mi, PAL_I, AA,
                          PREC_F32, JULIA, JCX, JCY, 0, h,
                          shot_slice_done, &ctx, gen, s_tot,
                          sym_view(CY, JULIA, JCY), 0, w);
        double s = now_s() - t0;
        if (!ok) { fprintf(stderr, "shot: cancelled\n"); free(fb); return 1; }
        const char *ext = strrchr(argv[2], '.');
        int rc;
        if (ext && (!strcmp(ext, ".png") || !strcmp(ext, ".PNG")))
            rc = save_png(argv[2], fb, w, h, 1);
        else if (ext && (!strcmp(ext, ".jpg") || !strcmp(ext, ".jpeg") ||
                         !strcmp(ext, ".JPG")))
            rc = save_jpg(argv[2], fb, w, h, 1);
        else
            rc = save_ppm(argv[2], fb, w, h, 1);
        if (rc == -2)
            printf("shot: JPG needs libjpeg-dev (rebuild with JPG)\n");
        printf("shot: %dx%d mi=%d pal=%s aa=%dx in %.2fs -> %s (%s)\n",
               w, h, mi, PAL_NAMES[PAL_I], AA, s, argv[2],
               rc ? "WRITE FAILED" : "ok");
        free(fb);
        return rc ? 1 : 0;
    }

    Display *d = XOpenDisplay(NULL);
    if (!d) { fprintf(stderr, "Cannot open X display (need X11).\n"); return 1; }
    int scr = DefaultScreen(d);
    int winx = 0, winy = 0;
    {
        char sp[512];
        settings_path(sp, sizeof sp);
        FILE *sf = fopen(sp, "r");
        int have = (sf != NULL);
        if (sf) fclose(sf);
        load_settings(&winx, &winy); /* before creating the window */
        if (!have) { /* fresh start: center on screen, not 0,0 */
            winx = (DisplayWidth(d, scr) - VW) / 2;
            winy = (DisplayHeight(d, scr) - VH) / 2;
            if (winx < 0) winx = 0;
            if (winy < 0) winy = 0;
        }
    }
    Window win = XCreateSimpleWindow(d, RootWindow(d, scr), winx, winy, VW, VH, 1,
                                     BlackPixel(d, scr), BlackPixel(d, scr));
    XSetWindowBackground(d, win, BlackPixel(d, scr)); /* no white flash */
    XStoreName(d, win, "MandelF linux-c v" VERSION_FULL);
    XSelectInput(d, win, ExposureMask | KeyPressMask | ButtonPressMask |
                 ButtonReleaseMask | PointerMotionMask | StructureNotifyMask);
    Atom wm_del = XInternAtom(d, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(d, win, &wm_del, 1);
    XMapWindow(d, win);
    GC gc = DefaultGC(d, scr);
    XFontStruct *mfont = load_ui_font(d, 0);
    if (!mfont) mfont = XLoadQueryFont(d, "fixed");
    G_FSB = load_ui_font(d, 1);
    xft_init(d, scr); /* AA text when libXft loads, else core fallback */
    printf("text: %s\n", G_XFT_OK ? "Xft antialiased (DejaVu Sans)" :
                                     "core bitmap fonts");
    if (mfont) XSetFont(d, gc, mfont->fid);
    BUSY_CUR = XCreateFontCursor(d, XC_watch);
    FRAME = malloc((size_t)VW*VH*3);
    if (FRAME) memset(FRAME, 0, (size_t)VW*VH*3);
    G_D = d; G_WIN = win; G_GC = gc; G_FS = mfont; G_IMG = NULL; G_SCR = scr;
    NOTIFY_ATOM = XInternAtom(d, "MANDELF_NOTIFY", False);
    pthread_t wthread;
    if (pthread_create(&wthread, NULL, worker_main, NULL)) {
        fprintf(stderr, "Cannot start render thread.\n");
        return 1;
    }

    int down = 0, dragged = 0, dx0 = 0, dy0 = 0;
    double pcx0 = CX, pcy0 = CY;
    int need = 1, need_deco = 0, done = 0;
    HALF = fit_half(); /* frame the whole set in this window (fresh starts) */
    hist_push(); /* initial view starts the history */

    alogf("MandelF linux-c v%s, %d threads", VERSION_FULL, ncpu());
    print_help();
    while (!done) {
        while (XPending(d) == 0 &&
               (need || need_deco ||
                (DRAGGING && !FULL_SENT && now_ms() - LAST_MOTION >= 300))) {
            if (need) { need = 0; request_view(); }
            /* still holding the button after 300 ms: full render now */
            if (DRAGGING && !FULL_SENT && now_ms() - LAST_MOTION >= 300) {
                FULL_SENT = 1;
                request_view();
            }
            show_frame(COPY_ONLY ? 0 : 1);
            COPY_ONLY = 0;
            need_deco = 0;
        }
        XEvent e;
        XNextEvent(d, &e);
        if (SW && e.xany.window == SW) save_event(&e);
        else if (BW && e.xany.window == BW) bench_event(&e);
        else if (e.type == Expose) { need_deco = 1; COPY_ONLY = 1; }
        else if (e.type == ConfigureNotify) {
            int nw = e.xconfigure.width, nh = e.xconfigure.height;
            if (nw != VW || nh != VH) {
                if (nw < 64) nw = 64;
                /* chrome (92) + status (22) need 114; keep 16 visible rows */
                if (nh < 130) nh = 130;
                if (nw > 7680) nw = 7680; /* same cap as headless --shot */
                if (nh > 4320) nh = 4320;
                int oldw = VW, oldh = VH;
                VW = nw; VH = nh;
                /* Bump the generation and swap the buffer atomically w.r.t.
                 * worker copies (lock order WMTX -> FMTX everywhere): a copy
                 * either happens before (matching sizes) or sees the new
                 * generation and skips. */
                int ok = 1;
                pthread_mutex_lock(&WMTX);
                W_GEN++;
                pthread_mutex_lock(&FMTX);
                {
                    unsigned char *nf = realloc(FRAME, (size_t)VW * VH * 3);
                    if (nf) FRAME = nf;
                    else { VW = oldw; VH = oldh; ok = 0; }
                }
                pthread_mutex_unlock(&FMTX);
                pthread_mutex_unlock(&WMTX);
                request_view(); /* snapshots the (possibly restored) size */
                FULL_SENT = 1;
                if (!ok) {
                    snprintf(STATUS_MSG, sizeof STATUS_MSG,
                             "resize failed: out of memory");
                    printf("resize: out of memory, kept %dx%d\n",
                           oldw, oldh);
                }
            } else {
                need_deco = 1;
            }
        }
        else if (e.type == ButtonPress) {
            if (SHOW_ABOUT) {
                SHOW_ABOUT = 0;
                need = 1;
            } else if (MENU_OPEN >= 0) {
                int dx, dw, n = MENU_N[MENU_OPEN];
                int top = MENU_OPEN;
                MENU_OPEN = -1;
                menu_dd_geom(mfont, top, &dx, &dw);
                if (e.xbutton.y >= MENU_H &&
                    e.xbutton.y < MENU_H + n * MENU_LH + 4 &&
                    e.xbutton.x >= dx && e.xbutton.x < dx + dw) {
                    int idx = (e.xbutton.y - MENU_H) / MENU_LH;
                    if (idx >= 0 && idx < n && menu_text(top, idx))
                        menu_run(top, idx, &need, &done);
                }
                need_deco = 1;
            } else if (e.xbutton.y < MENU_H) {
                int t = -1;
                for (int i = 0; i < 4; i++)
                    if (e.xbutton.x >= TITLE_X[i] &&
                        e.xbutton.x < TITLE_X[i] + TITLE_W[i]) t = i;
                MENU_OPEN = (t >= 0 && t != MENU_OPEN) ? t : -1;
                POP_OPEN = 0;
                need_deco = 1;
            } else if (POP_OPEN) {
                pop_geom(mfont);
                int n = POP_N;
                if (e.xbutton.y >= POP_Y &&
                    e.xbutton.y < POP_Y + n * MENU_LH + 4 &&
                    e.xbutton.x >= POP_X && e.xbutton.x < POP_X + POP_W) {
                    int idx = (e.xbutton.y - POP_Y) / MENU_LH;
                    if (idx >= 0 && idx < n) {
                        if (POP_ACT == 1) PAL_I = idx;
                        else AA = 1 << idx;
                        need = 1;
                    }
                }
                POP_OPEN = 0;
                need_deco = 1;
            } else if (e.xbutton.y < MENU_H + TOOL_H) {
                POP_OPEN = 0;
                int id = tool_hit(e.xbutton.x, e.xbutton.y);
                if (id == T_PAL || id == T_AA) {
                    MENU_OPEN = -1;
                    TRect *r = tool_rect(id);
                    if (r) pop_open(id == T_PAL ? 1 : 2, r->x, r->y + r->h);
                }
                else if (id >= 0) tool_run(id, &need);
                need_deco = 1;
            } else if (e.xbutton.y >= VH - STATUS_H) {
                /* status bar: ignore */
            } else if (e.xbutton.button == Button4 || e.xbutton.button == Button5) {
                if (down) { /* zoom mid-drag: rebase pan origin, no jump */
                    dx0 = e.xbutton.x; dy0 = e.xbutton.y;
                    pcx0 = CX; pcy0 = CY;
                }
                double px, py; win2c(e.xbutton.x, e.xbutton.y, &px, &py);
                zoom_at(px, py, e.xbutton.button == Button4 ? 0.7 : 1.43);
                hist_push();
                need = 1;
            } else if (e.xbutton.button == Button1 || e.xbutton.button == Button3) {
                down = e.xbutton.button; dragged = 0;
                dx0 = e.xbutton.x; dy0 = e.xbutton.y; pcx0 = CX; pcy0 = CY;
                LDX = 0; LDY = 0; FULL_SENT = 0;
            }
        }
        else if (e.type == MotionNotify && down) {
            int dx = e.xmotion.x - dx0, dy = e.xmotion.y - dy0;
            if (!dragged && dx*dx + dy*dy > 25) dragged = 1;
            if (dragged) {
                CX = pcx0 - dx * (HALF * 2.0 / VW);
                CY = pcy0 - dy * (HALF * 2.0 * VH / VW / VH);
                long now = now_ms();
                LAST_MOTION = now;
                FULL_SENT = 0;
                if (!DRAGGING) {
                    DRAGGING = 1;
                    abort_worker();
                    snprintf(STATUS_MSG, sizeof STATUS_MSG, "%s", tr("s.pan"));
                }
                shift_frame(dx - LDX, dy - LDY);
                LDX = dx; LDY = dy;
                /* quarter-res preview, throttled (SPEC §2.7/§5.5: 80 ms) */
                if (now - LAST_PREV >= 80) {
                    LAST_PREV = now;
                    request_preview();
                }
                if (now - LAST_PAINT >= 80) show_frame(1);
            }
        }
        else if (e.type == ButtonRelease) {
            if ((e.xbutton.button == Button1 || e.xbutton.button == Button3) && (int)e.xbutton.button == down) {
                if (!dragged) {
                    double px, py; win2c(e.xbutton.x, e.xbutton.y, &px, &py);
                    if (JULIA && e.xbutton.button == Button1) {
                        JCX = px; JCY = py; /* SPEC: click sets c */
                    } else {
                        zoom_at(px, py, e.xbutton.button == Button1 ? 0.5 : 2.0);
                    }
                    hist_push();
                } else {
                    hist_push(); /* committed pan */
                }
                down = 0; DRAGGING = 0;
                if (!FULL_SENT) need = 1;
                else need_deco = 1;
            }
        }
        else if (e.type == KeyPress) {
            KeySym k = XLookupKeysym(&e.xkey, 0);
            int was_open = SHOW_ABOUT || MENU_OPEN >= 0 || POP_OPEN;
            if (SHOW_ABOUT) SHOW_ABOUT = 0;
            if (MENU_OPEN >= 0) {
                MENU_OPEN = -1;
                need_deco = 1;
            }
            if (POP_OPEN) {
                POP_OPEN = 0;
                need_deco = 1;
            }
            /* same rule as menu items: chrome repaints BEFORE any action
             * below (several open blocking zenity dialogs). */
            if (was_open) show_frame(1);
            if (k == XK_q || k == XK_Escape) {
                if (was_open) need_deco = 1; /* dismiss only: the menu /
                    popup / About box is already closed above, the app
                    stays open */
                else {
                    int busy;
                    pthread_mutex_lock(&WMTX);
                    busy = JOB_ACTIVE;
                    if (busy) W_CANCEL = 1;
                    pthread_mutex_unlock(&WMTX);
                    if (!busy) break; /* quit */
                }
            }
            else if ((e.xkey.state & ControlMask) && (k == XK_o || k == XK_O)) {
                if (do_zone_load()) need = 1; else need_deco = 1;
            }
            else if ((e.xkey.state & ControlMask) && (k == XK_s || k == XK_S)) {
                do_zone_save(); need_deco = 1;
            }
            else if ((e.xkey.state & ControlMask) && (k == XK_j || k == XK_J)) {
                JULIA = !JULIA; hist_push(); need = 1;
            }
            else if ((e.xkey.state & ControlMask) && (k == XK_d || k == XK_D)) {
                do_fav_save(); need_deco = 1;
            }
            else if ((e.xkey.state & ControlMask) && (k == XK_b || k == XK_B)) {
                /* The menu labels Ctrl+B: match it explicitly (do not rely on
                   the keysym surviving the Control modifier on all layouts). */
                open_bench_dialog(); need_deco = 1;
            }
            else if (k == XK_F1) {
                SHOW_ABOUT = 1; need_deco = 1;
            }
            else if ((e.xkey.state & Mod1Mask) && k == XK_Left) {
                if (hist_go(-1)) need = 1;
            }
            else if ((e.xkey.state & Mod1Mask) && k == XK_Right) {
                if (hist_go(1)) need = 1;
            }
            else if (k == XK_r || k == XK_R) { do_reset(); need = 1; }
            else if (k == XK_plus || k == XK_equal || k == XK_KP_Add) {
                MI_MAN += 50; if (MI_MAN > MI_AUTO_MAX) MI_MAN = MI_AUTO_MAX;
                MI_AUTO_ON = 0; need = 1;
            }
            else if (k == XK_minus || k == XK_KP_Subtract) {
                MI_MAN -= 50; if (MI_MAN < MI_AUTO_MIN) MI_MAN = MI_AUTO_MIN;
                MI_AUTO_ON = 0; need = 1;
            }
            else if (k == XK_a || k == XK_A) { MI_AUTO_ON = !MI_AUTO_ON; need = 1; }
            else if (k == XK_p || k == XK_P) { PAL_I = (PAL_I + 1) % 7; need = 1; }
            else if (k == XK_1) { AA = 1; need = 1; }
            else if (k == XK_2) { AA = 2; need = 1; }
            else if (k == XK_3) { AA = 4; need = 1; }
            else if (k == XK_4) { AA = 8; need = 1; }
            else if (k == XK_s || k == XK_S) {
                do_save_image();
                need_deco = 1;
            }
            else if (k == XK_b || k == XK_B) {
                open_bench_dialog();
                need_deco = 1;
            }
            else if (k == XK_v || k == XK_V) {
                do_save_video();
                need_deco = 1;
            }
            else if (k == XK_t || k == XK_T) {
                do_match_aspect();
                need = 1;
            }
            else if (k == XK_Left || k == XK_Right || k == XK_Up || k == XK_Down) {
                double step = (e.xkey.state & ShiftMask) ? 0.01 : 0.1;
                double w2 = HALF * 2.0;
                if (k == XK_Left) CX -= w2 * step;
                if (k == XK_Right) CX += w2 * step;
                if (k == XK_Up) CY -= w2 * step * VH / VW;
                if (k == XK_Down) CY += w2 * step * VH / VW;
                hist_push();
                need = 1;
            }
        }
        else if (e.type == ClientMessage) {
            if (e.xclient.message_type == NOTIFY_ATOM)
                on_notify(e.xclient.data.l[0],
                          e.xclient.data.l[1], e.xclient.data.l[2]);
            else break; /* WM_DELETE_WINDOW */
        }
    }
    pthread_mutex_lock(&WMTX);
    W_QUIT = 1;
    W_CANCEL = 1;
    pthread_cond_signal(&WCOND);
    pthread_mutex_unlock(&WMTX);
    pthread_join(wthread, NULL);
    {
        int rx = 0, ry = 0;
        Window child;
        XTranslateCoordinates(d, win, DefaultRootWindow(d), 0, 0,
                              &rx, &ry, &child);
        save_settings(rx, ry);
    }
    if (G_IMG) XDestroyImage(G_IMG);
    if (BACKING) XFreePixmap(d, BACKING);
    free(FRAME);
    if (mfont) XFreeFont(d, mfont);
    if (BUSY_CUR) XFreeCursor(d, BUSY_CUR);
    XDestroyWindow(d, win);
    XCloseDisplay(d);
    return 0;
}
