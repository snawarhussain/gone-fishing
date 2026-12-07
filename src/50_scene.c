
/* ================================================================== scene */

/* the design view is 100 U tall: 36 U of sky, an 8 U mirror band, a 56 U water column */
#define SKY_U 36.0f
#define BAND_U 8.0f
#define UWU 56.0f
#define WORLD_U 520.0f
static int yh, yw;            /* horizon row and waterline row on screen (pixels); either can be off screen */
static int base_yh, band_px, camyi;
static float camy, camy_max;  /* vertical camera in pixels: follows the lure when the window is short */
static u32 att_surf, w_surf;  /* light and water colour right at the surface */
static float cam;             /* camera x in world pixels */
static int cami;
static u32 *wrow, *attrow;    /* per row: water colour, light attenuation */
static float *gnd0, *gnd1, *rayb;
static float lm_x, lm_y;      /* landmark anchor on screen */

static float boat_x, boat_vx;
static int boat_dir = 1;

enum { WX_CLEAR, WX_CLOUDY, WX_RAIN, WX_MIST, WX_N };
static const char *WX_NAME[WX_N] = { "clear", "cloudy", "rain", "mist" };
static struct { int kind, lock; float cov, rain, fog, tcov, train, tfog, timer; } wx = { 0, 0, .25f, 0, 0, .25f, 0, 0, 120 };

static void wx_set(int k) {
    wx.kind = k;
    wx.tcov = k == WX_CLEAR ? .24f : k == WX_CLOUDY ? .62f : k == WX_RAIN ? .95f : .38f;
    wx.train = k == WX_RAIN ? 1.0f : 0;
    wx.tfog = k == WX_MIST ? 1.0f : 0;
}
static void wx_update(float dt) {
    float r = minf(1, dt * 0.12f);
    wx.cov += (wx.tcov - wx.cov) * r;
    wx.rain += (wx.train - wx.rain) * r;
    wx.fog += (wx.tfog - wx.fog) * r;
    if (wx.lock) return;
    wx.timer -= dt;
    if (wx.timer <= 0) {
        float p = frand();
        wx_set(p < .45f ? WX_CLEAR : p < .70f ? WX_CLOUDY : p < .85f ? WX_RAIN : WX_MIST);
        wx.timer = frange(90, 240);
    }
}

typedef struct { float h; u32 zen, hor, glow, amb, cloud; float star; } SkyKey;
static const SkyKey SKY[] = {
    { 0.0f, 0x070a1c, 0x101a3a, 0x202848, 0x3c4670, 0x232a4a, 1.0f },
    { 4.3f, 0x0a0e26, 0x1c2248, 0x402848, 0x444c78, 0x2a3054, 1.0f },
    { 5.4f, 0x1c2456, 0x7a4a6e, 0xff7a4a, 0x7a6a8c, 0x8a5a78, 0.35f },
    { 6.3f, 0x34549c, 0xffa070, 0xffb060, 0xd0a090, 0xffb89a, 0.0f },
    { 7.6f, 0x3f7fc8, 0xc4dcee, 0xfff0c0, 0xf0e8dc, 0xfff4e6, 0.0f },
    { 12.0f, 0x2a72d0, 0xa4d4f4, 0xffffe8, 0xffffff, 0xffffff, 0.0f },
    { 16.5f, 0x3470c4, 0xbcd6e6, 0xfff0c8, 0xfff4e0, 0xfff6e8, 0.0f },
    { 18.3f, 0x34509c, 0xffb070, 0xffa050, 0xe8b090, 0xffc09a, 0.0f },
    { 19.2f, 0x2a2f72, 0xff7848, 0xff6030, 0xb07a80, 0xff8a70, 0.1f },
    { 20.2f, 0x161a4a, 0x8a4470, 0xc04a50, 0x6a5a88, 0x7a4a74, 0.6f },
    { 21.5f, 0x070a1c, 0x101a3a, 0x202848, 0x3c4670, 0x232a4a, 1.0f },
    { 24.0f, 0x070a1c, 0x101a3a, 0x202848, 0x3c4670, 0x232a4a, 1.0f },
};

static struct {
    u32 zen, hor, glow, amb, cloud, fogc;
    float star, day, low, lx;
    float sun_e, sun_x, sun_y, moon_e, moon_x, moon_y;
} S;

static inline u32 grayc(u32 c) { int l = luma(c); return RGB(l, l, l); }
static inline u32 litc(u32 c) { return mulc(c, S.amb); }

static void sky_update(void) {
    float h = g_hour;
    int i = 0;
    while (SKY[i + 1].h <= h && SKY[i + 1].h < 24.0f) i++;
    float t = (h - SKY[i].h) / (SKY[i + 1].h - SKY[i].h);
    S.zen = mixf(SKY[i].zen, SKY[i + 1].zen, t);
    S.hor = mixf(SKY[i].hor, SKY[i + 1].hor, t);
    S.glow = mixf(SKY[i].glow, SKY[i + 1].glow, t);
    S.amb = mixf(SKY[i].amb, SKY[i + 1].amb, t);
    S.cloud = mixf(SKY[i].cloud, SKY[i + 1].cloud, t);
    S.star = lerpf(SKY[i].star, SKY[i + 1].star, t);

    float sp = (h - 5.8f) / 13.6f;
    S.sun_e = sinf(PI * clampf(sp, -0.15f, 1.15f));
    S.sun_x = W * (0.12f + 0.76f * sp);
    S.sun_y = yh - S.sun_e * yh * 0.84f + 1.5f * U;
    S.day = sstep(-0.12f, 0.22f, S.sun_e);
    float mp = fmodf(h - 19.4f + 24.0f, 24.0f) / 10.8f;
    S.moon_e = mp < 1 ? sinf(PI * mp) : -1;
    S.moon_x = W * (0.2f + 0.6f * mp);
    S.moon_y = yh - S.moon_e * yh * 0.78f + 1.5f * U;
    S.low = S.sun_e > -0.4f ? powf(1 - clampf(fabsf(S.sun_e), 0, 1), 3) : 0;

    float oc = sstep(0.45f, 0.95f, wx.cov);
    S.zen = mixf(S.zen, scalec(mixi(grayc(S.zen), S.zen, 60), 0.9f), oc * 0.8f);
    S.hor = mixf(S.hor, scalec(mixi(grayc(S.hor), S.hor, 50), 0.82f), oc * 0.8f);
    S.amb = mixf(S.amb, scalec(mixi(grayc(S.amb), S.amb, 80), 0.78f), oc * 0.7f);
    S.cloud = mixf(S.cloud, scalec(grayc(S.cloud), 0.62f), oc * 0.75f);
    S.low *= 1 - oc * 0.8f;
    S.star *= 1 - oc * 0.9f;
    S.fogc = mixf(S.hor, mulc(0xe8eef4, S.amb), 0.55f);
    S.lx = (S.day > 0.1f ? S.sun_x : S.moon_x) < W * 0.5f ? -1.0f : 1.0f;
}

/* water depth in U at world position xu (U) */
static float depth_u(float xu) {
    const Loc *L = &LOCS[PL.loc];
    float s = sstep(0, 60, xu) * sstep(0, 60, WORLD_U - xu);
    float n = fbm1(xu * 0.011f, L->seed + 7, 3);
    float r = fbm1(xu * 0.09f, L->seed + 19, 2);
    float hole = expf(-((xu - WORLD_U * 0.62f) / 38) * ((xu - WORLD_U * 0.62f) / 38));
    float d = L->dbase + L->dvar * (n - 0.5f) * 2 + 0.07f * (r - 0.5f) + 0.16f * hole;
    d = clampf(d, 0.18f, 0.955f);
    return (0.05f + (d - 0.05f) * s) * UWU;
}

/* how a colour looks at screen row y under water: attenuated, then veiled by the water's own colour */
static inline u32 uw(u32 c, int y) {
    y = clampi(y, 0, H - 1);
    return mixi(mulc(c, attrow[y]), wrow[y], 56);
}

/* the same for fish, weeds and the bed: full physical attenuation would hide them, so they keep
   part of the surface light (a stylisation, not optics) */
static inline u32 uwf(u32 c, int y) {
    y = clampi(y, 0, H - 1);
    return mixi(mulc(c, mixi(att_surf, attrow[y], 150)), wrow[y], 34);
}

/* ---------------------------------------------------------- static layer */

static void paint_sky(void) {
    const Loc *L = &LOCS[PL.loc];
    if (yh <= 0) return;
    float gx = S.sun_x, gy = S.sun_y;
    float ga = S.low * 0.95f + S.day * 0.10f;
    float irx = 1 / (W * 0.46f), iry = 1 / (yh * 0.62f);
    for (int y = 0; y < yh; y++) {
        float f = (float)y / yh;
        u32 base = mixf(S.zen, S.hor, powf(f, 1.5f));
        float dy = (y - gy) * iry, dy2 = dy * dy;
        u32 *row = stl + y * W;
        if (ga < 0.01f || dy2 >= 1) { for (int x = 0; x < W; x++) row[x] = base; continue; }
        for (int x = 0; x < W; x++) {
            float dx = (x - gx) * irx, d2 = dx * dx + dy2;
            if (d2 < 1) { float k = 1 - d2; row[x] = mixi(base, S.glow, (int)(k * k * ga * 230)); }
            else row[x] = base;
        }
    }
    /* stars: 2x2 pixel blocks on even coordinates, so each is one clean pixel in every style */
    if (S.star > 0.02f) {
        int n = W * yh / 70;
        for (int i = 0; i < n; i++) {
            u32 h = hash2(i, 17, 4242);
            int sx = (int)(h % (u32)W) & ~1, sy = (int)((h >> 12) % (u32)(yh > 4 ? yh - 3 : 1)) & ~1;
            float b = h01(hash32(h));
            float tw = 0.72f + 0.28f * sinf((float)g_time * (0.8f + b * 2.5f) + (float)i);
            float a = S.star * b * sqrtf(b) * tw * (0.35f + 0.65f * (1 - (float)sy / yh));
            u32 c = (h & 0x300) == 0 ? 0xffe8c0 : (h & 0x300) == 0x100 ? 0xc8dcff : 0xffffff;
            int ia = (int)(a * 300);
            if (ia > 256) ia = 256;
            for (int k = 0; k < 4; k++) PA(sx + (k & 1), sy + (k >> 1), c, ia);
            if (b > 0.94f) { PA(sx - 1, sy, c, ia / 3); PA(sx + 2, sy, c, ia / 3); PA(sx, sy - 1, c, ia / 3); PA(sx, sy + 2, c, ia / 3); }
        }
    }
    /* aurora: curtains with a sharp lower edge and a long fade upward */
    if (L->fx == FX_AURORA && S.star > 0.15f) {
        float t = (float)g_time, sig = yh * 0.15f;
        for (int x = 0; x < W; x += 2) {
            float xu = x / U;
            float c0 = yh * (0.30f + 0.10f * sinf(xu * 0.035f + t * 0.05f) + 0.12f * vn1(xu * 0.02f + t * 0.03f, 71));
            float rays = 0.35f + 0.65f * vn1(xu * 0.33f + t * 0.16f, 72);
            float band = sstep(0.15f, 0.5f, vn1(xu * 0.012f - t * 0.02f, 73));
            float k = rays * band * S.star * 1.25f;
            if (k < 0.02f) continue;
            int y0 = (int)(c0 - sig * 3.2f), y1 = (int)(c0 + sig * 0.8f);
            for (int y = y0 < 0 ? 0 : y0; y < y1 && y < yh; y++) {
                float d = y - c0;
                float v = d > 0 ? expf(-(d * d) / (sig * sig * 0.09f)) : expf(d / (sig * 1.3f));
                u32 col = mixf(0x30ff98, 0x9050ff, clampf(-d / (sig * 2.6f), 0, 1));
                float a = v * k;
                if (a > 1) a = 1;
                u32 add = RGB((int)(CR(col) * a), (int)(CG(col) * a), (int)(CB(col) * a));
                PADD(x, y, add); PADD(x + 1, y, add);
            }
        }
    }
    /* moon and sun */
    if (S.moon_e > -0.1f && S.day < 0.8f) {
        float a = 1 - S.day;
        glow(S.moon_x, S.moon_y, 11 * U, 0x30406a, 0.6f * a);
        disc(S.moon_x, S.moon_y, 2.5f * U, 0xecead6, (int)(256 * a));
        disc(S.moon_x - 0.8f * U, S.moon_y - 0.5f * U, 0.6f * U, 0xcfcdb8, (int)(200 * a));
        disc(S.moon_x + 0.7f * U, S.moon_y + 0.7f * U, 0.45f * U, 0xcfcdb8, (int)(200 * a));
    }
    if (S.sun_e > -0.12f) {
        u32 sc = mixf(0xfffbe8, mixf(S.glow, 0xffffff, 0.25f), S.low);
        glow(S.sun_x, S.sun_y, 9 * U, sc, 0.45f * (1 - S.low * 0.5f));
        disc(S.sun_x, S.sun_y, 2.7f * U, sc, 256);
    }
}

/* clouds: thresholded fbm, shaded by comparing with a sample toward the light */
static void paint_clouds(void) {
    float th = 0.70f - wx.cov * 0.40f;
    float wind = (float)g_time * 0.7f + cam * 0.04f / U;
    u32 lit = S.cloud, shade = scalec(mixf(S.cloud, S.zen, 0.5f), 0.82f);
    u32 seed = LOCS[PL.loc].seed + 500;
    for (int y = 0; y < yh; y += 2) {
        float yu = y / U;
        float hf = 0.55f + 0.45f * sstep(0, yh * 0.5f, (float)y);        /* flatter and thinner near the top */
        for (int x = 0; x < W; x += 2) {
            float xu = x / U + wind;
            float n = fbm2(xu * 0.034f, yu * 0.115f, seed, 4);
            float d = sstep(th, th + 0.17f, n * hf + (1 - hf) * 0.35f);
            if (d < 0.02f) continue;
            float n2 = fbm2(xu * 0.034f + S.lx * 0.5f, yu * 0.115f - 0.4f, seed, 3);
            float l = clampf(0.55f + (n - n2) * 3.6f, 0, 1);
            u32 c = mixf(shade, lit, l);
            int a = (int)(d * 236);
            u32 *p = stl + y * W + x;
            p[0] = mixi(p[0], c, a);
            if (x + 1 < W) p[1] = mixi(p[1], c, a);
            if (y + 1 < yh) { p[W] = mixi(p[W], c, a); if (x + 1 < W) p[W + 1] = mixi(p[W + 1], c, a); }
        }
    }
}

static void paint_mountains(void) {
    const Loc *L = &LOCS[PL.loc];
    for (int l = 0; l < L->nl; l++) {
        float par = 0.05f + 0.09f * l, off = cam * par;
        float haze = 0.40f - 0.15f * l + wx.fog * 0.25f;
        u32 base = mixf(litc(L->mcol[l]), S.hor, haze);
        u32 hi = mixf(base, mixf(S.glow, 0xffffff, 0.5f), 0.22f + 0.2f * S.low), lo = mixf(base, S.zen, 0.30f);
        u32 snow_l = mixf(litc(0xf6f8fc), S.hor, haze * 0.55f), snow_d = mixf(litc(0xaab8d6), S.hor, haze * 0.55f);
        float hp = 0;
        for (int x = -1; x < W; x++) {
            float xu = (x + off) / U;
            float n = L->snow > 0 ? ridge1(xu * L->mfreq[l] + l * 37.7f, L->seed + (u32)l * 101, 5)
                                  : fbm1(xu * L->mfreq[l] * 1.6f + l * 37.7f, L->seed + (u32)l * 101, 4);
            float h = (L->mbase[l] + L->mamp[l] * n) * U;
            if (x >= 0) {
                float sh = clampf((h - hp) * S.lx * -1.4f, -1, 1);
                u32 c = sh > 0 ? mixf(base, hi, sh) : mixf(base, lo, -sh);
                u32 sc = sh > 0 ? snow_l : mixf(snow_l, snow_d, -sh * 0.9f + 0.25f);
                float snowline = (L->snow && l < 2) ? (L->snow + 3 * l) * U * (0.9f + 0.28f * vn1(xu * 0.21f, L->seed + 55)) - sh * 1.6f * U : 1e9f;
                int yt = yh - (int)h;
                for (int y = yt < 0 ? 0 : yt; y < yh; y++) {
                    float hh = (float)(yh - y);
                    u32 cc = hh > snowline ? sc : c;
                    float b = 1 - hh / h;
                    stl[y * W + x] = mixi(cc, S.hor, (int)(b * b * (100 - 22 * l)));
                }
            }
            hp = h;
        }
    }
}

static void hill_band(float par, float base, float amp, float freq, u32 col, u32 seed, float *out) {
    u32 top = mixf(col, 0xffffff, 0.10f);
    for (int x = 0; x < W; x++) {
        float xu = (x + cam * par) / U;
        float h = (base + amp * fbm1(xu * freq, seed, 3)) * U;
        int yt = yh - (int)h;
        out[x] = (float)yt;
        for (int y = yt < 0 ? 0 : yt; y < yh; y++) stl[y * W + x] = y - yt < 1 ? top : col;
    }
}

static void draw_pine(float x, float yb, float h, u32 c) {
    u32 cl = scalec(c, S.lx < 0 ? 1.22f : 0.84f), cr = scalec(c, S.lx < 0 ? 0.84f : 1.22f);
    rect(x - h * 0.035f, yb - h * 0.14f, x + h * 0.035f, yb, scalec(c, 0.6f), 256);
    for (int i = 3; i >= 0; i--) {
        float ytop = yb - h + h * 0.22f * i, ybot = yb - h + h * (0.36f + 0.21f * i), hw = h * (0.10f + 0.075f * i);
        tri(x, ytop, x - hw, ybot, x, ybot, cl, 256);
        tri(x, ytop, x, ybot, x + hw, ybot, cr, 256);
    }
}

static void draw_blossom(float x, float yb, float h, u32 c0, u32 c1, u32 seed) {
    float r = h * 0.30f;
    rect(x - h * 0.03f, yb - h * 0.55f, x + h * 0.03f, yb, litc(0x4a3428), 256);
    disc(x - r * 0.6f, yb - h * 0.56f, r * 0.72f, c1, 256);
    disc(x + r * 0.62f, yb - h * 0.58f, r * 0.68f, c1, 256);
    disc(x, yb - h * 0.72f, r * 0.9f, c0, 256);
    disc(x + S.lx * r * 0.3f, yb - h * 0.80f, r * 0.45f, mixf(c0, litc(0xffffff), 0.42f), 256);
    for (int k = 0; k < 7; k++) {
        u32 hh = hash2(k, 5, seed);
        float a = h01(hh) * 6.28f, d = sqrtf(h01(hash32(hh))) * r * 1.2f;
        int px = (int)(x + cosf(a) * d) & ~1, py = (int)(yb - h * 0.66f + sinf(a) * d * 0.7f) & ~1;
        u32 c = (hh & 1) ? mixf(c0, litc(0xffffff), 0.6f) : scalec(c1, 0.86f);
        P(px, py, c); P(px + 1, py, c); P(px, py + 1, c); P(px + 1, py + 1, c);
    }
}

static void draw_dead_tree(float x, float yb, float h, u32 c, u32 seed) {
    float w = maxf(1, h * 0.05f);
    seg(x, yb, x + h * 0.04f, yb - h, w, c, 256);
    for (int k = 0; k < 4; k++) {
        float f = 0.4f + 0.15f * k, s = (k & 1) ? 1.0f : -1.0f, l = h * (0.34f - 0.05f * k) * (0.7f + 0.6f * h01(hash2(k, 1, seed)));
        seg(x + h * 0.04f * f, yb - h * f, x + s * l, yb - h * f - l * 0.75f, maxf(1, w * 0.6f), c, 256);
    }
}

static void tree_row(float par, float sp, float hmin, float hmax, float haze, const float *gnd, u32 seed, float dens) {
    const Loc *L = &LOCS[PL.loc];
    float off = cam * par / U;
    int i0 = (int)floorf(off / sp) - 3, i1 = (int)ceilf((off + W / U) / sp) + 3;
    for (int i = i0; i <= i1; i++) {
        u32 h = hash2(i, 7, seed);
        if (h01(h) > dens * (0.30f + 1.0f * vn1(i * 0.13f, seed + 3))) continue;
        float xu = (i + h01(hash32(h)) * 0.8f) * sp, sx = xu * U - cam * par;
        if (par > 0.4f && fabsf(sx - lm_x) < 9 * U) continue;          /* a clearing around the landmark */
        float yb = gnd[clampi((int)sx, 0, W - 1)] + 0.7f * U;
        float th = lerpf(hmin, hmax, h01(hash32(h + 1))) * U;
        float v = h01(hash32(h + 2));
        u32 c = mixf(litc(mixf(L->tcol[0], L->tcol[1], v)), S.hor, haze);
        switch (L->tree) {
            case TR_PINE: case TR_SPARSE: draw_pine(sx, yb, th, c); break;
            case TR_BLOSSOM:
                if (v < 0.22f) draw_blossom(sx, yb, th * 0.9f, mixf(litc(0x6aa862), S.hor, haze), mixf(litc(0x4a8a4e), S.hor, haze), h);
                else draw_blossom(sx, yb, th, mixf(litc(L->tcol[0]), S.hor, haze), mixf(litc(L->tcol[1]), S.hor, haze), h);
                break;
            case TR_REED:
                if (v < 0.45f) draw_dead_tree(sx, yb, th * 1.25f, mixf(litc(0x3a3428), S.hor, haze), h);
                else draw_blossom(sx, yb, th, mixf(litc(0x6a7a3e), S.hor, haze), mixf(litc(0x4c5c30), S.hor, haze), h);
                break;
        }
    }
}

static void reed_band(float par, const float *gnd) {
    const Loc *L = &LOCS[PL.loc];
    for (int x = 0; x < W; x++) {
        int wxp = (int)(x + cam * par);
        u32 h = hash2(wxp, 11, L->seed + 77);
        float clump = vn1(wxp * 0.045f / U, L->seed + 78);
        float rh = (0.8f + 3.6f * h01(h) * h01(h)) * (0.4f + 1.1f * clump) * U;
        if ((wxp & 1) && rh > 1.2f * U) rh *= 0.55f;
        int yb = (int)gnd[x] + 1, yt = yb - (int)rh;
        u32 c = mixf(litc(mixf(L->tcol[0], L->tcol[1], h01(hash32(h)))), S.hor, 0.10f);
        for (int y = yt < 0 ? 0 : yt; y < yh; y++) stl[y * W + x] = c;
        if ((h & 31) == 0 && rh > 2.4f * U) rect((float)x - 0.4f * U, (float)yt - 0.2f * U, (float)x + 0.5f * U, (float)yt + 1.5f * U, litc(0x4a3018), 256);
    }
}

static void paint_landmark(float x, float yb) {
    const Loc *L = &LOCS[PL.loc];
    float s = U, nt = sstep(0.75f, 0.25f, S.day);
    u32 win = mixf(litc(0x8aa4b8), 0xffd070, nt);
    lm_x = x; lm_y = yb;
    if (x < -20 * U || x > W + 20 * U) return;
    switch (L->landmark) {
        case LM_CABIN: {
            u32 wall = litc(0x7a5238), roof = litc(0x3a2c2a), dark = litc(0x2a1e1a);
            rect(x + 1.8f * s, yb - 7.2f * s, x + 2.9f * s, yb - 4.6f * s, dark, 256);
            rect(x - 4 * s, yb - 3.6f * s, x + 4 * s, yb, wall, 256);
            tri(x - 5 * s, yb - 3.6f * s, x + 5 * s, yb - 3.6f * s, x, yb - 6.8f * s, roof, 256);
            rect(x - 0.6f * s, yb - 2.2f * s, x + 0.6f * s, yb, dark, 256);
            rect(x - 3.0f * s, yb - 2.7f * s, x - 1.5f * s, yb - 1.3f * s, win, 256);
            rect(x + 1.6f * s, yb - 2.7f * s, x + 3.1f * s, yb - 1.3f * s, win, 256);
            rect(x + 5 * s, yh - 0.9f * s, x + 13 * s, yh - 0.3f * s, litc(0x6a5038), 256);   /* jetty */
            rect(x + 8 * s, yh - 0.9f * s, x + 8.5f * s, (float)yh, dark, 256);
            rect(x + 12.4f * s, yh - 0.9f * s, x + 12.9f * s, (float)yh, dark, 256);
            if (nt > 0.1f) { glow(x - 2.2f * s, yb - 2 * s, 6 * s, 0xff9a40, 0.4f * nt); glow(x + 2.3f * s, yb - 2 * s, 6 * s, 0xff9a40, 0.4f * nt); }
        } break;
        case LM_PAGODA: {
            u32 body = litc(0x7a2e2a), roof = litc(0x2e3a40), trim = litc(0xd0a850);
            float top = yb;
            for (int k = 0; k < 3; k++) {
                float w = (4.6f - 1.1f * k) * s, y0 = yb - (0.2f + 3.1f * k) * s;
                rect(x - w * 0.55f, y0 - 1.9f * s, x + w * 0.55f, y0, body, 256);
                rect(x - w * 0.2f, y0 - 1.4f * s, x + w * 0.2f, y0 - 0.5f * s, win, 256);
                tri(x - w - 1.2f * s, y0 - 1.7f * s, x + w + 1.2f * s, y0 - 1.7f * s, x, y0 - 3.4f * s, roof, 256);
                rect(x - w - 1.2f * s, y0 - 2.0f * s, x + w + 1.2f * s, y0 - 1.7f * s, roof, 256);
                top = y0 - 3.4f * s;
            }
            rect(x - 0.2f * s, top - 2.2f * s, x + 0.25f * s, top + 0.4f * s, trim, 256);
            if (nt > 0.1f) glow(x, yb - 2 * s, 7 * s, 0xff8a40, 0.35f * nt);
        } break;
        case LM_HUT: {
            u32 wood = litc(0x5a4630), thatch = litc(0x8a7a48), dark = litc(0x2a2218);
            float fy = yh - 3.2f * s;
            rect(x - 3.6f * s, fy, x - 3.1f * s, (float)yh, dark, 256);
            rect(x + 3.1f * s, fy, x + 3.6f * s, (float)yh, dark, 256);
            rect(x - 0.2f * s, fy, x + 0.2f * s, (float)yh, dark, 256);
            rect(x - 5 * s, fy - 0.5f * s, x + 8 * s, fy, wood, 256);
            rect(x - 3.4f * s, fy - 3.6f * s, x + 3.4f * s, fy - 0.5f * s, wood, 256);
            tri(x - 4.6f * s, fy - 3.5f * s, x + 4.6f * s, fy - 3.5f * s, x, fy - 6.4f * s, thatch, 256);
            rect(x - 1.0f * s, fy - 2.8f * s, x + 0.8f * s, fy - 1.4f * s, win, 256);
            if (nt > 0.1f) glow(x, fy - 2 * s, 6 * s, 0xffb050, 0.4f * nt);
        } break;
        case LM_LIGHTHOUSE: {
            u32 white = litc(0xe8e4dc), red = litc(0xb8382e), dark = litc(0x20242c);
            ellipse(x, yb + 0.5f * s, 7 * s, 2.2f * s, litc(0x2a3038), 256);
            for (int k = 0; k < 6; k++) {
                float y1 = yb - k * 2.0f * s, w = (1.9f - 0.13f * k) * s;
                rect(x - w, y1 - 2.0f * s, x + w, y1, (k & 1) ? red : white, 256);
            }
            float ty = yb - 12.0f * s;
            rect(x - 1.7f * s, ty - 0.4f * s, x + 1.7f * s, ty, dark, 256);
            rect(x - 1.0f * s, ty - 2.0f * s, x + 1.0f * s, ty - 0.4f * s, mixf(litc(0xc8d8e0), 0xfff4b0, nt), 256);
            tri(x - 1.5f * s, ty - 2.0f * s, x + 1.5f * s, ty - 2.0f * s, x, ty - 3.4f * s, dark, 256);
            lm_y = ty - 1.2f * s;
            if (nt > 0.1f) glow(x, lm_y, 5 * s, 0xfff0a0, 0.6f * nt);
        } break;
    }
}

static void paint_land(void) {
    const Loc *L = &LOCS[PL.loc];
    float hz = wx.fog * 0.2f;
    u32 h0 = mixf(litc(L->hill[0]), S.hor, 0.30f + hz), h1 = mixf(litc(L->hill[1]), S.hor, 0.10f + hz);
    hill_band(0.30f, 2.6f, 3.4f, 0.021f, h0, L->seed + 300, gnd0);
    switch (L->tree) {
        case TR_PINE: tree_row(0.30f, 2.3f, 3.6f, 6.4f, 0.34f + hz, gnd0, L->seed + 310, 1.15f); break;
        case TR_BLOSSOM: tree_row(0.30f, 4.0f, 4.0f, 6.5f, 0.30f + hz, gnd0, L->seed + 310, 0.75f); break;
        case TR_REED: tree_row(0.30f, 6.0f, 4.0f, 7.0f, 0.34f + hz, gnd0, L->seed + 310, 0.45f); break;
        case TR_SPARSE: tree_row(0.30f, 3.0f, 2.6f, 4.6f, 0.34f + hz, gnd0, L->seed + 310, 0.45f); break;
    }
    hill_band(0.42f, 0.9f, 2.4f, 0.034f, h1, L->seed + 320, gnd1);
    float lx = ((WORLD_U * U - W) * 0.42f + W) * 0.5f + 0.20f * W - cam * 0.42f;
    paint_landmark(lx, gnd1[clampi((int)lx, 0, W - 1)] + 0.6f * U);
    switch (L->tree) {
        case TR_PINE: tree_row(0.42f, 3.3f, 6.0f, 10.5f, 0.10f + hz, gnd1, L->seed + 330, 1.0f); break;
        case TR_BLOSSOM: tree_row(0.42f, 5.6f, 6.0f, 9.5f, 0.08f + hz, gnd1, L->seed + 330, 0.8f); break;
        case TR_REED: tree_row(0.42f, 9.0f, 5.5f, 9.5f, 0.10f + hz, gnd1, L->seed + 330, 0.5f); reed_band(0.42f, gnd1); break;
        case TR_SPARSE: tree_row(0.42f, 4.5f, 3.6f, 6.5f, 0.10f + hz, gnd1, L->seed + 330, 0.4f); break;
    }
    /* shoreline */
    u32 sh = mixf(litc(L->shore), S.hor, 0.12f);
    int y0 = yh - (int)maxf(1, 0.7f * U);
    for (int y = y0 < 0 ? 0 : y0; y < yh; y++)
        for (int x = 0; x < W; x++) stl[y * W + x] = mixi(stl[y * W + x], sh, 200);
    /* mist lying on the water: stronger at dawn and when the weather says so */
    float dawn = sstep(4.5f, 5.8f, g_hour) * sstep(9.0f, 7.0f, g_hour);
    float fog = clampf(wx.fog + dawn * L->mist * 0.7f, 0, 1.2f);
    if (fog > 0.03f) {
        int band = (int)(15 * U), ytop = yh - band;
        float t = (float)g_time;
        for (int y = ytop < 0 ? 0 : ytop; y < yh; y++) {
            float f = (float)(y - ytop) / band;
            f = f * f;
            for (int x = 0; x < W; x += 2) {
                float n = vn1((x + cam * 0.5f) / U * 0.045f + t * 0.015f + y * 0.21f, 333);
                int a = (int)(fog * f * (0.45f + 0.75f * n) * 230);
                if (a > 235) a = 235;
                u32 *p = stl + y * W + x;
                p[0] = mixi(p[0], S.fogc, a);
                if (x + 1 < W) p[1] = mixi(p[1], S.fogc, a);
            }
        }
    }
}

static void paint_water(void) {
    const Loc *L = &LOCS[PL.loc];
    /* Beer-Lambert: I(z) = I0 exp(-k z), with a separate k for red, green, blue */
    float light = (0.52f + 0.48f * S.day) * (1 - 0.22f * sstep(0.5f, 0.95f, wx.cov));
    u32 lc = mixf(0x7a98e8, 0xffffff, S.day);
    float uwpx = UWU * U;
    att_surf = RGB((int)(CR(lc) * light), (int)(CG(lc) * light), (int)(CB(lc) * light));
    w_surf = addc(mulc(L->scat, att_surf), RGB(3, 5, 9));
    for (int y = 0; y < H; y++) {
        float z = y > yw ? (float)(y - yw) / uwpx : 0;      /* depth as a fraction of the full column */
        int ar = (int)(CR(lc) * light * expf(-L->k[0] * z)), ag = (int)(CG(lc) * light * expf(-L->k[1] * z)), ab = (int)(CB(lc) * light * expf(-L->k[2] * z));
        attrow[y] = RGB(ar, ag, ab);
        wrow[y] = addc(mulc(L->scat, attrow[y]), RGB(3, 5, 9));
        if (y < yw) continue;
        u32 *row = stl + y * W;
        for (int x = 0; x < W; x++) row[x] = wrow[y];
    }
    /* lake bed */
    for (int x = 0; x < W; x++) {
        float xu = (x + cami) / U;
        int by = yw + (int)(depth_u(xu) * U);
        float tone = fbm1(xu * 0.06f, L->seed + 40, 2);
        for (int y = by < 0 ? 0 : by; y < H; y++) {
            int d = y - by;
            u32 c = mixf(L->bed0, L->bed1, clampf(d / (7 * U), 0, 1) * 0.8f + tone * 0.3f);
            u32 h = hash2((x + cami) >> 1, y >> 1, L->seed + 41) & 15;
            if (h == 0) c = scalec(c, 0.72f);
            else if (h == 1) c = scalec(c, 1.18f);
            if (d < (int)maxf(1, 0.5f * U)) c = scalec(c, 1.30f);
            stl[y * W + x] = uwf(c, y);
        }
    }
}

static void render_static(void) {
    T = stl;
    sky_update();
    paint_sky();
    paint_clouds();
    paint_mountains();
    paint_land();
    paint_water();
    T = fb;
}

/* --------------------------------------------------------- dynamic layer */

/* the strip between far shore and boat: a compressed, rippling mirror of everything above */
static void reflect_band(void) {
    int B = yw - yh;
    if (B <= 0) return;
    const Loc *L = &LOCS[PL.loc];
    float k = clampf(yh * 0.80f / B, 1.0f, 5.0f), t = (float)g_time;
    u32 tint = mixf(mulc(L->scat, S.amb), S.zen, 0.5f);
    int ya = yh < 0 ? 0 : yh, yb = yw > H ? H : yw;
    if (yh < 2) {                       /* the sky has scrolled off: nothing to mirror */
        for (int y = ya; y < yb; y++) for (int x = 0; x < W; x++) fb[y * W + x] = tint;
        return;
    }
    for (int y = ya; y < yb; y++) {
        float d = (y - yh + 0.5f) / B;
        int sy = yh - 1 - (int)((y - yh) * k);
        if (sy < 0) sy = 0;
        const u32 *src = fb + sy * W;
        u32 *dst = fb + y * W;
        float amp = (0.4f + 2.4f * d) * U * 0.55f;
        float rs = sinf(t * 1.5f + y * 1.9f) * amp;
        int ta = 58 + (int)(74 * d), sp = (int)(t * 5 * (0.5f + d * 2));
        for (int x = 0; x < W; x++) {
            int sx = x + (int)(rs + sinf(x * 0.08f / U + t * 0.9f + y * 0.7f) * amp * 0.6f);
            u32 c = mixi(src[clampi(sx, 0, W - 1)], tint, ta);
            if ((hash2((x + sp) >> 3, y >> 1, 5) & 7) == 0) c = mixi(c, 0, 26);
            dst[x] = c;
        }
    }
    /* glitter path under the sun or the moon */
    int day = S.day > 0.3f;
    float gx = day ? S.sun_x : S.moon_x, ge = day ? S.sun_e : S.moon_e;
    float str = (day ? 0.5f + 0.5f * S.low : 0.55f * (1 - S.day)) * (1 - 0.8f * sstep(0.5f, 0.95f, wx.cov));
    if (ge > 0.0f && str > 0.05f) {
        u32 gc = day ? mixf(0xffffff, S.glow, S.low * 0.7f) : 0xb8c4f0;
        int tq = (int)(t * 5), ga = (int)((day ? 150 : 95) * str);
        for (int y = ya; y < yb; y++) {
            float d = (y - yh + 0.5f) / B, wdt = (2.0f + 7 * d) * U;
            int x0 = clampi((int)(gx - wdt * 2.2f), 0, W - 1), x1 = clampi((int)(gx + wdt * 2.2f), 0, W - 1);
            u32 *dst = fb + y * W;
            for (int x = x0; x <= x1; x++) {
                float dx = (x - gx) / wdt;
                if (h01(hash2(x >> 2, y * 57 + tq, 9)) < expf(-dx * dx) * 0.42f) dst[x] = mixi(dst[x], gc, ga);
            }
        }
    }
}

static void light_rays(void) {
    float str = S.day * (1 - 0.65f * sstep(0.5f, 0.95f, wx.cov));
    if (str < 0.05f) return;
    int depth = (int)(UWU * U * 0.66f), n = W + depth;
    float tq = floorf((float)g_time * 8) / 8;
    for (int i = 0; i < n; i++) {
        float xu = (i + cami) / U;
        float v = vn1(xu * 0.085f + tq * 0.10f, 91) * 0.6f + vn1(xu * 0.23f - tq * 0.07f, 92) * 0.4f;
        rayb[i] = sstep(0.50f, 0.78f, v);
    }
    u32 rc = mixf(w_surf, 0xffffff, 0.5f);
    for (int y = yw + 1; y < yw + depth && y < H; y++) {
        if (y < 0) continue;
        float f = 1 - (float)(y - yw) / depth;
        f = f * f * str * 0.34f;
        int sh = (int)((y - yw) * 0.45f);
        u32 *row = fb + y * W;
        for (int x = 0; x < W; x++) {
            float r = rayb[x + sh] * f;
            if (r > 0.012f) row[x] = mixi(row[x], rc, (int)(r * 256));
        }
    }
}

static void draw_weeds(void) {
    const Loc *L = &LOCS[PL.loc];
    float sp = 2.4f, t = (float)g_time;
    int i0 = (int)floorf(cam / U / sp) - 3, i1 = (int)ceilf((cam + W) / U / sp) + 3;
    for (int i = i0; i <= i1; i++) {
        u32 h = hash2(i, 3, L->seed + 900);
        float patch = vn1(i * 0.085f, L->seed + 901);
        if (h01(h) > L->weed * sstep(0.30f, 0.72f, patch) + 0.03f) continue;
        float xu = (i + h01(hash32(h)) * 0.9f) * sp;
        if (xu < 4 || xu > WORLD_U - 4) continue;
        float dep = depth_u(xu);
        float hgt = minf((2.5f + h01(hash32(h + 2)) * 9 * (0.5f + L->weed)), dep * 0.6f);
        float x0 = xu * U - cam, y0 = yw + dep * U, phs = h01(hash32(h + 3)) * 6.28f;
        float px = x0, py = y0;
        for (int s = 1; s <= 5; s++) {
            float f = s / 5.0f;
            float sx = x0 + sinf(t * 0.9f + phs + f * 2.2f) * f * hgt * 0.17f * U, sy = y0 - f * hgt * U;
            u32 c = uwf(mixf(L->weed0, L->weed1, f), (int)sy);
            seg(px, py, sx, sy, maxf(1.0f, (1.3f - 0.7f * f) * U * 0.62f), c, 256);
            px = sx; py = sy;
        }
    }
}

static void surface_line(void) {
    u32 hl = mixf(litc(0xe4f6ff), S.hor, 0.30f);
    float t = (float)g_time;
    int th = (int)maxf(1, 0.45f * U);
    for (int x = 0; x < W; x++) {
        float wv = 0.5f + 0.5f * sinf((x + cami) * 0.11f / U + t * 1.4f);
        for (int j = 0; j < th; j++) PA(x, yw + j, hl, (int)((120 + 90 * wv) / (j + 1)));
    }
}

/* pass 0 is drawn before the water mirrors the sky, pass 1 after */
static void precipitation(int pass) {
    const Loc *L = &LOCS[PL.loc];
    float t = (float)g_time;
    if (wx.rain > 0.04f && pass == (L->snowfall ? 0 : 1)) {
        int n = (int)(W * 0.5f * wx.rain);
        if (L->snowfall) {
            for (int i = 0; i < n; i++) {
                u32 h = hash2(i, 1, 600);
                float sp = 5 + 5 * h01(hash32(h));
                float y = fractf(h01(h) + t * sp / 60.0f) * yw;
                float x = fractf(h01(hash32(h + 1)) + sinf(t * 0.6f + i) * 0.006f + t * 0.004f) * W;
                int ix = (int)x & ~1, iy = (int)y & ~1;
                for (int k = 0; k < 4; k++) PA(ix + (k & 1), iy + (k >> 1), 0xf4f8ff, 190);
            }
        } else {
            u32 rc = mixf(S.hor, 0xdfe8f4, 0.5f);
            for (int i = 0; i < n; i++) {
                u32 h = hash2(i, 1, 600);
                float sp = 1.6f + 0.9f * h01(hash32(h));
                float y = fractf(h01(h) + t * sp) * (yw + 6 * U) - 6 * U;
                float x = fractf(h01(hash32(h + 1)) - y * 0.0006f) * W;
                int len = (int)(3 * U) + 2;
                for (int k = 0; k < len; k++) PA((int)(x - k * 0.25f), (int)y + k, rc, 110);
            }
            int m = (int)(W * 0.08f * wx.rain), tq = (int)(t * 9);
            for (int i = 0; i < m; i++) {                        /* rings where drops land */
                u32 h = hash2(i, tq, 610);
                int x = (int)(h % (u32)W), y = yh + (int)((h >> 12) % (u32)(band_px > 0 ? band_px : 1));
                for (int k = -2; k <= 2; k++) PA(x + k, y, 0xe8f0ff, 120);
            }
        }
    }
    if (pass) return;
    if (L->fx == FX_PETALS && S.day > 0.2f) {
        int n = W / 9;
        for (int i = 0; i < n; i++) {
            u32 h = hash2(i, 2, 620);
            float sp = 0.035f + 0.03f * h01(hash32(h));
            float y = fractf(h01(h) + t * sp) * yw;
            float x = fractf(h01(hash32(h + 1)) + sinf(t * 0.5f + i * 1.7f) * 0.012f + t * 0.006f) * W;
            int ix = (int)x & ~1, iy = (int)y & ~1;
            u32 c = litc((h & 1) ? 0xffc4dc : 0xf89ac0);
            for (int k = 0; k < 4; k++) PA(ix + (k & 1), iy + (k >> 1), c, 230);
        }
    }
    if (L->fx == FX_FIREFLY && S.day < 0.5f) {
        int n = 10 + W / 40;
        for (int i = 0; i < n; i++) {
            u32 h = hash2(i, 3, 630);
            float bx = h01(h) * W, by = yh - (1.5f + 9 * h01(hash32(h))) * U;
            float x = bx + sinf(t * 0.31f + i * 2.1f) * 6 * U + sinf(t * 0.13f + i) * 9 * U;
            float y = by + sinf(t * 0.47f + i * 1.3f) * 2.4f * U;
            float bl = sstep(0.1f, 0.8f, sinf(t * (0.9f + 0.6f * h01(hash32(h + 5))) + i * 3.3f)) * (1 - S.day * 2);
            if (bl < 0.05f) continue;
            glow(x, y, 2.6f * U, 0xc8ff50, 0.5f * bl);
            int ix = (int)x & ~1, iy = (int)y & ~1;
            for (int k = 0; k < 4; k++) PA(ix + (k & 1), iy + (k >> 1), 0xf0ff90, (int)(256 * bl));
        }
    }
}

static void sky_life(void) {
    const Loc *L = &LOCS[PL.loc];
    float t = (float)g_time;
    /* a few birds crossing now and then, by day */
    if (S.day > 0.6f && wx.rain < 0.3f) {
        for (int f = 0; f < 2; f++) {
            float period = 47 + 31 * f, ph = fmodf(t + f * 19, period) / period;
            if (ph > 0.55f) continue;
            float dirx = f ? -1.0f : 1.0f;
            float fx = (dirx > 0 ? ph / 0.55f : 1 - ph / 0.55f) * (W + 40 * U) - 20 * U;
            float fy = yh * (0.22f + 0.2f * f) + sinf(t * 0.3f + f) * 3 * U;
            u32 c = mixf(litc(0x20242c), S.hor, 0.25f);
            for (int b = 0; b < 4 + f; b++) {
                float bx = fx - dirx * b * 3.2f * U + ((b & 1) ? 1.0f : -0.5f) * U, by = fy + ((b * 7) % 5 - 2) * 0.9f * U;
                float flap = sinf(t * 7 + b * 1.7f) * 0.9f * U, w = 1.4f * U;
                seg(bx - w, by - flap, bx, by, maxf(1, 0.45f * U), c, 256);
                seg(bx, by, bx + w, by - flap, maxf(1, 0.45f * U), c, 256);
            }
        }
    }
    /* chimney smoke, lighthouse beam */
    if (L->landmark == LM_CABIN && lm_x > -30 * U && lm_x < W + 30 * U) {
        u32 sc = mixf(litc(0xd8dce4), S.hor, 0.4f);
        for (int i = 0; i < 6; i++) {
            float a = fractf(t * 0.11f + i / 6.0f);
            disc(lm_x + 2.35f * U + a * a * 7 * U + sinf(a * 7 + i) * 0.7f * U, lm_y - 7.6f * U - a * 9 * U, (0.6f + a * 1.8f) * U, sc, (int)(150 * (1 - a)));
        }
    }
    if (L->landmark == LM_LIGHTHOUSE && yh > 2 && S.day < 0.5f && lm_x > -60 * U && lm_x < W + 60 * U) {
        float ang = t * 0.7f, R = 46 * U, cw = cosf(0.13f), nt = 1 - S.day * 2;
        for (int s = 0; s < 2; s++) {
            float bx = cosf(ang + s * PI), by = sinf(ang + s * PI) * 0.22f - 0.05f;
            float bn = 1 / sqrtf(bx * bx + by * by);
            bx *= bn; by *= bn;
            float vis = 0.35f + 0.65f * fabsf(cosf(ang));
            int x0 = clampi((int)(lm_x - R), 0, W - 1), x1 = clampi((int)(lm_x + R), 0, W - 1);
            int y0 = clampi((int)(lm_y - R * 0.5f), 0, yh - 1), y1 = clampi((int)(lm_y + R * 0.5f), 0, yh - 1);
            for (int y = y0; y <= y1; y++)
                for (int x = x0; x <= x1; x++) {
                    float dx = x - lm_x, dy = y - lm_y, d = sqrtf(dx * dx + dy * dy) + 0.01f;
                    float c = (dx * bx + dy * by) / d;
                    if (c < cw || d > R) continue;
                    float a = (c - cw) / (1 - cw) * (1 - d / R) * 0.5f * nt * vis;
                    fb[y * W + x] = addc(fb[y * W + x], RGB((int)(255 * a), (int)(240 * a), (int)(170 * a)));
                }
        }
    }
}
