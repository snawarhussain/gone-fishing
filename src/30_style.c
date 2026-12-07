
/* ================================================================= styles */

enum { ST_PIXEL, ST_QUAD, ST_DITHER, ST_DOTS, ST_ASCII, ST_N };
static const char *STYLE_NAME[ST_N] = { "pixel", "quad", "dither", "dots", "ascii" };

/* A ramp maps luminance to a colour: a duotone / n-tone grade applied to the whole picture. */
typedef struct { const char *name; int n; u32 c[6]; } Ramp;
static const Ramp RAMPS[] = {
    { "natural", 0, { 0 } },
    { "dusk", 6, { 0x0d0b1e, 0x2b1b4f, 0x6b2d6e, 0xc0456b, 0xf08a4b, 0xffe6a8 } },
    { "ice", 5, { 0x06101c, 0x0f2f4a, 0x1f6f8b, 0x6fc3c7, 0xe6fbff } },
    { "moss", 4, { 0x0f380f, 0x306230, 0x8bac0f, 0xc4dc4a } },
    { "ink", 2, { 0x1b1e2b, 0xe8e0c8 } },
    { "amber", 3, { 0x140a00, 0x8a4f00, 0xffb000 } },
    { "phosphor", 3, { 0x001000, 0x008a3a, 0x4dff8a } },
};
#define NRAMP ((int)(sizeof RAMPS / sizeof RAMPS[0]))

static const u8 B4[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
/* braille dot bits by [row][col] */
static const u8 DOTBIT[4][2] = { { 0x01, 0x08 }, { 0x02, 0x10 }, { 0x04, 0x20 }, { 0x40, 0x80 } };

static u8 toneD[256], toneA[256], toneR[256], toneQ[256], boostL[256];
static u32 rampLUT[256];
static u32 dotbg;
static u8 alut[65536];

/* 32x32 blue-noise threshold map, built once by void-and-cluster (Ulichney 1993).
   Thresholding against it gives an even stipple with no visible grid, unlike a Bayer matrix. */
#define BN 32
static u8 BNOISE[BN * BN];
static float bn_en[BN * BN], bn_ker[BN * BN];
static u8 bn_on[BN * BN];
static void bn_add(int p, float s) {
    int px = p % BN, py = p / BN;
    for (int y = 0; y < BN; y++)
        for (int x = 0; x < BN; x++) bn_en[((py + y) % BN) * BN + (px + x) % BN] += s * bn_ker[y * BN + x];
}
static int bn_find(int want_on, int want_max) {
    int best = -1;
    float m = want_max ? -1e9f : 1e9f;
    for (int i = 0; i < BN * BN; i++)
        if (bn_on[i] == want_on && (want_max ? bn_en[i] > m : bn_en[i] < m)) { m = bn_en[i]; best = i; }
    return best;
}
static void bn_init(void) {
    enum { NN = BN * BN, ONES = NN / 10 };
    static u8 on0[NN];
    static float en0[NN];
    static int rank[NN];
    for (int y = 0; y < BN; y++)
        for (int x = 0; x < BN; x++) {
            int dx = x > BN / 2 ? BN - x : x, dy = y > BN / 2 ? BN - y : y;
            bn_ker[y * BN + x] = expf(-(float)(dx * dx + dy * dy) / (2 * 1.5f * 1.5f));
        }
    u32 s = 12345;
    for (int k = 0; k < ONES;) {
        s = hash32(s + (u32)k + 1);
        int p = (int)(s % NN);
        if (!bn_on[p]) { bn_on[p] = 1; bn_add(p, 1); k++; }
    }
    for (int it = 0; it < 2000; it++) {              /* relax: move the tightest cluster into the largest void */
        int c = bn_find(1, 1);
        bn_on[c] = 0; bn_add(c, -1);
        int v = bn_find(0, 0);
        bn_on[v] = 1; bn_add(v, 1);
        if (v == c) break;
    }
    memcpy(on0, bn_on, NN); memcpy(en0, bn_en, sizeof en0);
    for (int r = ONES - 1; r >= 0; r--) { int c = bn_find(1, 1); bn_on[c] = 0; bn_add(c, -1); rank[c] = r; }
    memcpy(bn_on, on0, NN); memcpy(bn_en, en0, sizeof en0);
    for (int r = ONES; r < NN; r++) { int v = bn_find(0, 0); bn_on[v] = 1; bn_add(v, 1); rank[v] = r; }
    for (int i = 0; i < NN; i++) BNOISE[i] = (u8)(rank[i] * 254 / (NN - 1));
}

/* Auto exposure for the two one-bit styles: the darkest few percent of the picture
   map to no ink and the brightest to full ink, so night scenes keep their structure. */
static float ex_lo = 0.02f, ex_hi = 0.85f, ex_ulo = -1, ex_uhi = -1;
static void tone_build(void) {
    float span = maxf(0.12f, ex_hi - ex_lo);
    for (int i = 0; i < 256; i++) {
        float l = clampf((i / 255.0f - ex_lo) / span, 0, 1);
        toneD[i] = (u8)(255 * powf(l, 1.2f));
        toneA[i] = (u8)(255 * powf(l, 1.5f));
        toneQ[i] = (u8)(255 * (l * l * (3 - 2 * l)));           /* S-curve: few-tone dithers need solid areas */
    }
    ex_ulo = ex_lo; ex_uhi = ex_hi;
}
static void exposure_update(void) {
    if (g_style < ST_DOTS && !(g_style == ST_DITHER && g_ramp)) return;
    int hist[64] = { 0 }, n = 0, c = 0, lo = 0, hi = 63;
    for (int y = 2; y < H; y += 4) {
        const u32 *r = fb + y * W;
        for (int x = 1; x < W; x += 4) { hist[luma(r[x]) >> 2]++; n++; }
    }
    for (int i = 0; i < 64; i++) { c += hist[i]; if (c * 25 >= n) { lo = i; break; } }
    c = 0;
    for (int i = 63; i >= 0; i--) { c += hist[i]; if (c * 50 >= n) { hi = i; break; } }
    float tlo = lo / 63.0f * 0.7f, thi = maxf(hi / 63.0f, 0.30f);
    if (ex_ulo < 0) { ex_lo = tlo; ex_hi = thi; }
    else { ex_lo += (tlo - ex_lo) * 0.06f; ex_hi += (thi - ex_hi) * 0.06f; }
    if (ex_ulo < 0 || fabsf(ex_lo - ex_ulo) > 0.012f || fabsf(ex_hi - ex_uhi) > 0.012f) tone_build();
}

static void ascii_init(void);
static void style_setup(void) {
    const Ramp *r = &RAMPS[g_ramp];
    for (int i = 0; i < 256; i++) {
        float l = i / 255.0f;
        toneR[i] = (u8)(255 * powf(l, 0.72f));                      /* ramp position */
        boostL[i] = (u8)(255 * clampf(0.30f + 0.76f * powf(l, 0.45f), 0, 1));
        if (r->n) {
            float t = toneR[i] / 255.0f * (r->n - 1);
            int k = (int)t;
            if (k > r->n - 2) k = r->n - 2;
            rampLUT[i] = mixf(r->c[k], r->c[k + 1], t - k);
        }
    }
    dotbg = r->n ? r->c[0] : RGB(5, 7, 12);
    memset(alut, 0xFF, sizeof alut);
    ascii_init();
    ex_ulo = -1;
    tone_build();
    g_force = 1;
}

static int to256(int r, int g, int b) {
    static const int lv[6] = { 0, 95, 135, 175, 215, 255 };
    int ri = r < 48 ? 0 : r < 115 ? 1 : (r - 35) / 40;
    int gi = g < 48 ? 0 : g < 115 ? 1 : (g - 35) / 40;
    int bi = b < 48 ? 0 : b < 115 ? 1 : (b - 35) / 40;
    int dr = r - lv[ri], dg = g - lv[gi], db = b - lv[bi];
    int dc = dr * dr + dg * dg + db * db;
    int gray = (r + g + b) / 3;
    int gx = gray < 8 ? 0 : gray > 238 ? 23 : (gray - 8) / 10;
    int gv = 8 + gx * 10;
    int d2 = (r - gv) * (r - gv) + (g - gv) * (g - gv) + (b - gv) * (b - gv);
    return d2 < dc ? 232 + gx : 16 + 36 * ri + 6 * gi + bi;
}

static inline u32 grade(u32 c) { return g_ramp ? rampLUT[luma(c)] : c; }

/* final colour for smooth styles: a 2-bit ordered dither hides banding, then
   the low bits are dropped so slow gradients do not churn the cell diff */
static inline u32 fin(u32 c, int ox, int oy) {
    int d = B4[((oy & 3) << 2) | (ox & 3)];
    if (g_tc) {
        d >>= 2;
        int r = CR(c) + d, g = CG(c) + d, b = CB(c) + d;
        return RGB((r > 255 ? 255 : r) & 0xFC, (g > 255 ? 255 : g) & 0xFC, (b > 255 ? 255 : b) & 0xFC);
    }
    d = d - 8;
    return (u32)to256(clampi(CR(c) + d, 0, 255), clampi(CG(c) + d, 0, 255), clampi(CB(c) + d, 0, 255));
}
static inline u32 finq(u32 c) { return g_tc ? c : (u32)to256(CR(c), CG(c), CB(c)); }

/* ordered dither to a small palette: ramp tones, or 5 levels per channel (125 colours) */
static inline u32 qdither(u32 c, int ox, int oy) {
    int th = B4[((oy & 3) << 2) | (ox & 3)] * 16 + 8;
    const Ramp *r = &RAMPS[g_ramp];
    if (r->n) {
        int v = toneR[luma(c)] * (r->n - 1);
        int k = v / 255;
        if (v - k * 255 > th) k++;
        if (k > r->n - 1) k = r->n - 1;
        return finq(r->c[k]);
    }
    int rr = ((CR(c) * 4 + th) / 255) * 255 / 4, gg = ((CG(c) * 4 + th) / 255) * 255 / 4, bb = ((CB(c) * 4 + th) / 255) * 255 / 4;
    return finq(RGB(rr, gg, bb));
}

static inline void cell_block(Cell *c, int pat, u32 fg, u32 bg) {
    if (fg == bg) pat = 0;
    if (pat == 15) { pat = 0; bg = fg; }
    c->kind = CK_BLOCK;
    if (pat == 0) { c->fg = 0; c->bg = bg; c->pat = 0; c->ch = ' '; return; }
    if (pat & 1) { pat = 15 - pat; u32 t = fg; fg = bg; bg = t; }
    c->fg = fg; c->bg = bg; c->pat = (u8)pat; c->ch = QUAD[pat];
}

/* pixel / dither: two square pixels per cell */
static void conv_half(int dith) {
    for (int cy = 0; cy < ROWS; cy++) {
        const u32 *r0 = fb + (cy * 4) * W, *r1 = r0 + W, *r2 = r1 + W, *r3 = r2 + W;
        Cell *c = cells + cy * COLS;
        for (int cx = 0; cx < COLS; cx++) {
            int x = cx * 2;
            u32 a = avg4(r0[x], r0[x + 1], r1[x], r1[x + 1]), b = avg4(r2[x], r2[x + 1], r3[x], r3[x + 1]);
            if (dith) { a = qdither(a, cx, cy * 2); b = qdither(b, cx, cy * 2 + 1); }
            else { a = fin(grade(a), cx, cy * 2); b = fin(grade(b), cx, cy * 2 + 1); }
            cell_block(c + cx, 12, b, a);
        }
    }
}

/* quad: 2x2 sub-pixels per cell, the best two colours chosen per cell */
static void conv_quad(void) {
    for (int cy = 0; cy < ROWS; cy++) {
        const u32 *r0 = fb + (cy * 4) * W, *r1 = r0 + W, *r2 = r1 + W, *r3 = r2 + W;
        Cell *c = cells + cy * COLS;
        for (int cx = 0; cx < COLS; cx++) {
            int x = cx * 2;
            u32 s[4] = { avg2(r0[x], r1[x]), avg2(r0[x + 1], r1[x + 1]), avg2(r2[x], r3[x]), avg2(r2[x + 1], r3[x + 1]) };
            int l[4], mn = 255, mx = 0;
            for (int i = 0; i < 4; i++) { l[i] = luma(s[i]); if (l[i] < mn) mn = l[i]; if (l[i] > mx) mx = l[i]; }
            if (mx - mn < 9) { cell_block(c + cx, 0, 0, fin(grade(avg4(s[0], s[1], s[2], s[3])), cx, cy)); continue; }
            int th = (mn + mx + 1) >> 1, pat = 0, nh = 0, nl = 0;
            int hr = 0, hg = 0, hb = 0, lr = 0, lg = 0, lb = 0;
            for (int i = 0; i < 4; i++) {
                if (l[i] >= th) { pat |= 1 << i; hr += CR(s[i]); hg += CG(s[i]); hb += CB(s[i]); nh++; }
                else { lr += CR(s[i]); lg += CG(s[i]); lb += CB(s[i]); nl++; }
            }
            u32 hi = RGB(hr / nh, hg / nh, hb / nh), lo = nl ? RGB(lr / nl, lg / nl, lb / nl) : hi;
            cell_block(c + cx, pat, fin(grade(hi), cx, cy), fin(grade(lo), cx, cy));
        }
    }
}

static inline u32 boost(int r, int g, int b) {
    int l = (r * 77 + g * 150 + b * 29) >> 8;
    if (g_ramp) return rampLUT[boostL[l]];
    int t = boostL[l], d = l < 1 ? 1 : l;
    r = r * t / d; g = g * t / d; b = b * t / d;
    return RGB(r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b);
}

/* dots: every framebuffer pixel is one braille dot, lit by thresholding against blue noise */
static void conv_dots(void) {
    u32 bg = finq(dotbg);
    for (int cy = 0; cy < ROWS; cy++) {
        Cell *c = cells + cy * COLS;
        for (int cx = 0; cx < COLS; cx++) {
            int bits = 0, sr = 0, sg = 0, sb = 0, n = 0;
            for (int j = 0; j < 4; j++) {
                const u32 *row = fb + (cy * 4 + j) * W + cx * 2;
                const u8 *bt = BNOISE + (((cy * 4 + j) & (BN - 1)) * BN);
                for (int i = 0; i < 2; i++) {
                    u32 p = row[i];
                    if (toneD[luma(p)] > bt[(cx * 2 + i) & (BN - 1)]) {
                        bits |= DOTBIT[j][i];
                        sr += CR(p); sg += CG(p); sb += CB(p); n++;
                    }
                }
            }
            c[cx].kind = CK_GLYPH; c[cx].pat = 0; c[cx].bg = bg;
            if (!bits) { c[cx].ch = ' '; c[cx].fg = 0; continue; }
            u32 f = boost(sr / n, sg / n, sb / n);
            c[cx].fg = g_tc ? (f & 0xF8F8F8) : finq(f);
            c[cx].ch = (u16)(0x2800 + bits);
        }
    }
}

/* Flat cells take a glyph from a plain density ramp; cells with structure take
   whichever glyph has its ink in the same places (nearest in the 8-zone space). */
static const char ARAMP[] = " .,:;-~=+*x#%@";
static const char ASHAPE[] = " .'`^\",:;-_~=+*!|/\\()[]{}<>TYLJVXox#%&@$";   /* glyphs allowed on edges */
static int aramp_g[16], aramp_m[16], aramp_n;
static u8 ashape_ok[NGLY];
static void ascii_init(void) {
    aramp_n = 0;
    for (int g = 0; g < NGLY; g++) ashape_ok[g] = strchr(ASHAPE, GLYCH[g]) != 0;
    for (const char *r = ARAMP; *r; r++)
        for (int g = 0; g < NGLY; g++)
            if (GLYCH[g] == *r) {
                int m = 0;
                for (int i = 0; i < 8; i++) m += GLY[g][i];
                aramp_g[aramp_n] = g; aramp_m[aramp_n++] = m;
            }
    int top = aramp_m[aramp_n - 1];
    for (int i = 0; i < aramp_n; i++) aramp_m[i] = aramp_m[i] * 255 * 8 / top;
}
static int ascii_match(int key) {
    int t[8], sum = 0, mn = 255, mx = 0, best = 0, bd = INT_MAX;
    for (int i = 0; i < 8; i++) {
        t[i] = ((key >> (14 - 2 * i)) & 3) * 85;
        sum += t[i];
        if (t[i] < mn) mn = t[i];
        if (t[i] > mx) mx = t[i];
    }
    if (mx - mn <= 85) {
        for (int k = 0; k < aramp_n; k++) { int d = abs(sum - aramp_m[k]); if (d < bd) { bd = d; best = aramp_g[k]; } }
        return best;
    }
    for (int g = 0; g < NGLY; g++) {
        if (!ashape_ok[g]) continue;
        int d = 0;
        for (int i = 0; i < 8; i++) { int e = t[i] - GLY[g][i]; d += e * e; }
        if (d < bd) { bd = d; best = g; }
    }
    return best;
}

/* ascii: the 2x4 luminance pattern of a cell picks the glyph whose ink sits in the same places */
static void conv_ascii(void) {
    for (int cy = 0; cy < ROWS; cy++) {
        Cell *c = cells + cy * COLS;
        for (int cx = 0; cx < COLS; cx++) {
            int key = 0, sr = 0, sg = 0, sb = 0, v[8], m = 1;
            for (int j = 0; j < 4; j++) {
                const u32 *row = fb + (cy * 4 + j) * W + cx * 2;
                for (int i = 0; i < 2; i++) {
                    u32 p = row[i];
                    int t = toneA[luma(p)];
                    v[j * 2 + i] = t;
                    if (t > m) m = t;
                    sr += CR(p); sg += CG(p); sb += CB(p);
                }
            }
            /* sharpen the pattern inside the cell (s -> s^2 / max) so edges pick edge-shaped glyphs */
            for (int i = 0; i < 8; i++) {
                int th = BNOISE[(((cy * 4 + (i >> 1)) & (BN - 1)) * BN) + ((cx * 2 + (i & 1)) & (BN - 1))];
                key = (key << 2) | ((v[i] * v[i] / m * 3 + th) / 255);
            }
            int g = alut[key];
            if (g == 0xFF) g = alut[key] = (u8)ascii_match(key);
            /* the cell keeps a dark tint of its own colour behind the glyph, so regions read as regions */
            u32 av = RGB(sr >> 3, sg >> 3, sb >> 3);
            u32 tb = g_ramp ? rampLUT[luma(av) * 3 / 8] : mixi(dotbg, av, 104);
            c[cx].kind = CK_GLYPH; c[cx].pat = 0; c[cx].bg = g_tc ? (tb & 0xF8F8F8) : finq(tb);
            c[cx].ch = (u16)GLYCH[g];
            if (c[cx].ch == ' ') { c[cx].fg = 0; continue; }
            u32 f = boost(sr >> 3, sg >> 3, sb >> 3);
            c[cx].fg = g_tc ? (f & 0xF8F8F8) : finq(f);
        }
    }
}

/* --------------------------------------------------------------- overlay */
/* Real text drawn on top of the picture. mode 1: background is the picture
   under the cell, dimmed (a glass panel); mode 2: solid background. */

typedef struct { u16 ch; u8 mode, dim; u32 fg, bg; } Ov;
static Ov *ov;

#define UI_FG 0xf2e8d0
#define UI_DIM 0x9aa6b4
#define UI_GOLD 0xffcf5a
#define UI_GREEN 0x8fe08a
#define UI_RED 0xff7a6a
#define UI_CYAN 0x7fd8e8

static void ov_clear(void) { memset(ov, 0, sizeof(Ov) * (size_t)(COLS * ROWS)); }

static inline void oput(int x, int y, u32 ch, u32 fg, int mode, int dim, u32 bg) {
    if ((unsigned)x >= (unsigned)COLS || (unsigned)y >= (unsigned)ROWS) return;
    Ov *o = &ov[y * COLS + x];
    o->ch = (u16)ch; o->fg = fg; o->mode = (u8)mode; o->dim = (u8)dim; o->bg = bg;
}

/* returns the number of cells written */
static int otext(int x, int y, u32 fg, int mode, int dim, u32 bg, const char *s) {
    int n = 0;
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        u32 c = *p++;
        if (c >= 0xE0) { c = (c & 15) << 12; c |= (u32)(*p++ & 63) << 6; c |= (u32)(*p++ & 63); }
        else if (c >= 0xC0) { c = (c & 31) << 6; c |= (u32)(*p++ & 63); }
        oput(x + n, y, c, fg, mode, dim, bg);
        n++;
    }
    return n;
}
static int ulen(const char *s) {
    int n = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) if ((*p & 0xC0) != 0x80) n++;
    return n;
}
static int otextf(int x, int y, u32 fg, int mode, int dim, const char *fmt, ...) {
    char b[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    return otext(x, y, fg, mode, dim, 0, b);
}

#define PANEL_DIM 58
static void opanel(int x, int y, int w, int h, const char *title) {
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            u32 ch = ' ';
            if (j == 0) ch = i == 0 ? 0x256D : i == w - 1 ? 0x256E : 0x2500;
            else if (j == h - 1) ch = i == 0 ? 0x2570 : i == w - 1 ? 0x256F : 0x2500;
            else if (i == 0 || i == w - 1) ch = 0x2502;
            oput(x + i, y + j, ch, 0x6f7f92, 1, PANEL_DIM, 0);
        }
    if (title) {
        int n = ulen(title);
        otext(x + (w - n - 2) / 2, y, UI_GOLD, 1, PANEL_DIM, 0, " ");
        otext(x + (w - n - 2) / 2 + 1, y, UI_GOLD, 1, PANEL_DIM, 0, title);
        otext(x + (w - n - 2) / 2 + 1 + n, y, UI_GOLD, 1, PANEL_DIM, 0, " ");
    }
}

/* punch a window in a panel so the picture (dimmed) shows through at full detail */
static void ohole(int x, int y, int w, int h) {
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            if ((unsigned)(x + i) < (unsigned)COLS && (unsigned)(y + j) < (unsigned)ROWS) ov[(y + j) * COLS + x + i].mode = 0;
    int x0 = clampi(x * 2, 0, W), x1 = clampi((x + w) * 2, 0, W), y0 = clampi(y * 4, 0, H), y1 = clampi((y + h) * 4, 0, H);
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) fb[yy * W + xx] = mixi(mixi(fb[yy * W + xx], 0x0a1018, 200), 0, 30);
}

static void apply_overlay(void) {
    for (int cy = 0; cy < ROWS; cy++)
        for (int cx = 0; cx < COLS; cx++) {
            const Ov *o = &ov[cy * COLS + cx];
            if (!o->mode) continue;
            u32 bg;
            if (o->mode == 2) bg = o->bg;
            else if (g_style >= ST_DOTS) bg = mixi(dotbg, 0x202834, g_ramp ? 0 : 60);
            else {
                const u32 *r = fb + cy * 4 * W + cx * 2;
                bg = avg2(avg4(r[0], r[1], r[W], r[W + 1]), avg4(r[2 * W], r[2 * W + 1], r[3 * W], r[3 * W + 1]));
                bg = mixi(mixi(0x0a1018, bg, o->dim), 0x0a1018, 40);
            }
            u32 fg = o->fg;
            if (g_ramp) { fg = rampLUT[luma(fg)]; if (!(o->mode != 2 && g_style >= ST_DOTS)) bg = rampLUT[luma(bg) * 2 / 3]; }
            Cell *c = &cells[cy * COLS + cx];
            c->kind = CK_GLYPH; c->pat = 0; c->ch = o->ch;
            c->bg = g_tc ? (bg & 0xFCFCFC) : finq(bg);
            c->fg = o->ch == ' ' ? 0 : (g_tc ? fg : finq(fg));
        }
}

/* dither with a ramp palette: ordered dither at 2x2 sub-pixels per cell. Neighbouring
   sub-pixels land on at most two adjacent tones, which is exactly what a quadrant glyph can show. */
static void conv_dither_ramp(void) {
    static const u8 D42[2][4] = { { 0, 4, 1, 5 }, { 6, 2, 7, 3 } };
    const Ramp *r = &RAMPS[g_ramp];
    for (int cy = 0; cy < ROWS; cy++) {
        const u32 *r0 = fb + (cy * 4) * W, *r1 = r0 + W, *r2 = r1 + W, *r3 = r2 + W;
        Cell *c = cells + cy * COLS;
        for (int cx = 0; cx < COLS; cx++) {
            int x = cx * 2, k[4], lo = 99, hi = 0, pat = 0;
            u32 s[4] = { avg2(r0[x], r1[x]), avg2(r0[x + 1], r1[x + 1]), avg2(r2[x], r3[x]), avg2(r2[x + 1], r3[x + 1]) };
            for (int i = 0; i < 4; i++) {
                int v = toneQ[luma(s[i])] * (r->n - 1), q = v / 255;
                if (v - q * 255 > D42[(cy * 2 + (i >> 1)) & 1][(x + (i & 1)) & 3] * 32 + 16) q++;
                if (q > r->n - 1) q = r->n - 1;
                k[i] = q;
                if (q < lo) lo = q;
                if (q > hi) hi = q;
            }
            for (int i = 0; i < 4; i++) if (k[i] * 2 > lo + hi) pat |= 1 << i;
            cell_block(c + cx, pat, finq(r->c[hi]), finq(r->c[lo]));
        }
    }
}

static void to_cells(void) {
    switch (g_style) {
        case ST_PIXEL: conv_half(0); break;
        case ST_QUAD: conv_quad(); break;
        case ST_DITHER: if (g_ramp) conv_dither_ramp(); else conv_half(1); break;
        case ST_DOTS: conv_dots(); break;
        default: conv_ascii(); break;
    }
    apply_overlay();
}
