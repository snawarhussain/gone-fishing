/*
 * gone-fishing: the engine. A quiet fishing game for the terminal.
 *
 * This file has no I/O of its own. A host (lib/host.mjs, running it as
 * WebAssembly) feeds it the terminal size, key presses and elapsed time, and
 * gets back the bytes to write to the terminal. Saving, the clock, windows
 * and agent status all live in the host.
 *
 * How it draws: the scene is painted into an RGB framebuffer at 2x4 pixels
 * per character cell, then one of five converters turns it into cells:
 *
 *   pixel   half blocks, two square pixels per cell, 24-bit colour
 *   quad    quadrant blocks, 2x2 sub-pixels per cell, best two colours per cell
 *   dither  ordered (Bayer) dither to a small palette
 *   dots    braille, one dot per framebuffer pixel, blue-noise stipple
 *   ascii   glyphs chosen by where their ink sits inside the cell
 *
 * The pixel scale (U, pixels per scene unit) is fixed when the game starts.
 * Resizing the terminal never rescales the picture: a bigger window shows
 * more of the lake, a smaller one shows less and the camera follows the lure.
 *
 * Only cells that changed since the last frame are emitted. Sky, land and
 * lake bed are cached and repainted four times a second or when the camera
 * moves; water, fish and the boat every frame.
 */
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __wasm__
#define EXPORT(name) __attribute__((export_name(#name))) name
#else
#define EXPORT(name) name
#endif

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;

#define RGB(r, g, b) ((u32)(((u32)(r) << 16) | ((u32)(g) << 8) | (u32)(b)))
#define CR(c) ((int)(((c) >> 16) & 255))
#define CG(c) ((int)(((c) >> 8) & 255))
#define CB(c) ((int)((c)&255))
#define PI 3.14159265f

/* ------------------------------------------------------------------ math */

static inline float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
static inline int clampi(int x, int a, int b) { return x < a ? a : (x > b ? b : x); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float minf(float a, float b) { return a < b ? a : b; }
static inline float maxf(float a, float b) { return a > b ? a : b; }
static inline float sstep(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0, 1);
    return t * t * (3 - 2 * t);
}
static inline float fractf(float x) { return x - floorf(x); }

/* blend a toward b, t in 0..256 */
static inline u32 mixi(u32 a, u32 b, int t) {
    u32 rb = (((a & 0xFF00FF) * (u32)(256 - t) + (b & 0xFF00FF) * (u32)t) >> 8) & 0xFF00FF;
    u32 g = (((a & 0x00FF00) * (u32)(256 - t) + (b & 0x00FF00) * (u32)t) >> 8) & 0x00FF00;
    return rb | g;
}
static inline u32 mixf(u32 a, u32 b, float t) { return mixi(a, b, (int)(clampf(t, 0, 1) * 256)); }
static inline u32 mulc(u32 a, u32 b) {
    return RGB((CR(a) * (CR(b) + 1)) >> 8, (CG(a) * (CG(b) + 1)) >> 8, (CB(a) * (CB(b) + 1)) >> 8);
}
static inline u32 scalec(u32 a, float s) {
    int r = (int)(CR(a) * s), g = (int)(CG(a) * s), b = (int)(CB(a) * s);
    return RGB(r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b);
}
static inline u32 addc(u32 a, u32 b) {
    int r = CR(a) + CR(b), g = CG(a) + CG(b), bl = CB(a) + CB(b);
    return RGB(r > 255 ? 255 : r, g > 255 ? 255 : g, bl > 255 ? 255 : bl);
}
static inline int luma(u32 c) { return (CR(c) * 77 + CG(c) * 150 + CB(c) * 29) >> 8; }
static inline u32 avg2(u32 a, u32 b) {
    return ((((a & 0xFF00FF) + (b & 0xFF00FF)) >> 1) & 0xFF00FF) | ((((a & 0xFF00) + (b & 0xFF00)) >> 1) & 0xFF00);
}
static inline u32 avg4(u32 a, u32 b, u32 c, u32 d) {
    u32 rb = (((a & 0xFF00FF) + (b & 0xFF00FF) + (c & 0xFF00FF) + (d & 0xFF00FF) + 0x020002) >> 2) & 0xFF00FF;
    u32 g = (((a & 0xFF00) + (b & 0xFF00) + (c & 0xFF00) + (d & 0xFF00) + 0x0200) >> 2) & 0xFF00;
    return rb | g;
}

/* ----------------------------------------------------------- hash, noise */

static inline u32 hash32(u32 x) {
    x ^= x >> 16; x *= 0x7feb352dU;
    x ^= x >> 15; x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}
static inline u32 hash2(int x, int y, u32 s) { return hash32((u32)x * 0x9E3779B1U + hash32((u32)y * 0x85EBCA6BU + s)); }
static inline float h01(u32 h) { return (float)(h >> 8) * (1.0f / 16777216.0f); }

static float vn1(float x, u32 s) {
    int i = (int)floorf(x);
    float f = x - i;
    f = f * f * (3 - 2 * f);
    return lerpf(h01(hash2(i, 0, s)), h01(hash2(i + 1, 0, s)), f);
}
static float vn2(float x, float y, u32 s) {
    int ix = (int)floorf(x), iy = (int)floorf(y);
    float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    float a = h01(hash2(ix, iy, s)), b = h01(hash2(ix + 1, iy, s));
    float c = h01(hash2(ix, iy + 1, s)), d = h01(hash2(ix + 1, iy + 1, s));
    return lerpf(lerpf(a, b, fx), lerpf(c, d, fx), fy);
}
static float fbm1(float x, u32 s, int oct) {
    float a = 0.5f, v = 0, n = 0;
    for (int i = 0; i < oct; i++) { v += a * vn1(x, s + i * 131); n += a; x *= 2.03f; a *= 0.5f; }
    return v / n;
}
static float fbm2(float x, float y, u32 s, int oct) {
    float a = 0.5f, v = 0, n = 0;
    for (int i = 0; i < oct; i++) { v += a * vn2(x, y, s + i * 131); n += a; x *= 2.03f; y *= 2.03f; a *= 0.5f; }
    return v / n;
}
/* ridged noise: sharp crests, good for mountain skylines */
static float ridge1(float x, u32 s, int oct) {
    float a = 0.5f, v = 0, n = 0;
    for (int i = 0; i < oct; i++) {
        float r = 1 - fabsf(2 * vn1(x, s + i * 131) - 1);
        v += a * r * r; n += a; x *= 2.07f; a *= 0.5f;
    }
    return v / n;
}

static u32 rng_s = 0x2545F491U;
static inline u32 rnd(void) { rng_s ^= rng_s << 13; rng_s ^= rng_s >> 17; rng_s ^= rng_s << 5; return rng_s; }
static inline float frand(void) { return (float)(rnd() >> 8) * (1.0f / 16777216.0f); }
static inline float frange(float a, float b) { return a + (b - a) * frand(); }

/* ---------------------------------------------------------------- globals */

static int COLS, ROWS;       /* terminal size in cells */
static int W, H;             /* framebuffer size: 2 x 4 pixels per cell */
static float U;              /* scene unit in pixels; fixed once chosen (the design view is 100 U tall) */
static u32 *fb, *stl;        /* frame, and the cached static layer */
static u32 *T;               /* current draw target */

static int g_tc = 1;         /* 24-bit colour (else 256 colours) */
static int g_style = 0, g_ramp = 0;
static int g_fps = 30;
static double g_time;        /* animation clock, seconds */
static float g_hour = 8.5f;  /* in-game time of day, 0..24 */
static int g_timemode = 0;   /* 0 flowing, 1 wall clock, 2 frozen */
static float g_wall_hour = 12; /* the host's local time, for the wall clock mode */
static int g_quit = 0, g_save_dirty = 0, g_hint_connect = 0;
static int g_perf = 0;
static int g_force = 1;      /* repaint everything on the next frame */
static int g_static_dirty = 1;

