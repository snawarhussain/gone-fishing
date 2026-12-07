
/* ================================================================= actors */

enum { GS_READY, GS_AIM, GS_FLY, GS_WET, GS_BITE, GS_FIGHT, GS_CARD };
enum { F_SWIM, F_SEEK, F_NIB, F_BITE, F_HOOK, F_FLEE };

typedef struct {
    int sp, st, dir, nib, grp;
    float x, y, vx, vy, tx, ty;   /* world U; y = depth below the waterline */
    float len, ph, timer, pat, ox, oy;
    u32 seed;
} Fish;
#define MAXF 44
static Fish fish[MAXF];
static int nfish;

static struct {
    int st, idle, retrieve;
    float aim_t, power, ai_goal, ai_t, ai_lag;
    float lx, ly, lvx, lvy;       /* lure in world U; y = depth, negative while in the air */
    float reel_t, twitch, wait_t, int_t;
    int hooked;
    float bite_t, tension, stamina, stam0, surge_t, snap_t, slack_t, f_str;
    int surge, surge_seen;
    float cast_anim, bark_t;
    int c_sp, c_val, c_new, c_rec;
    float c_len, c_wt, card_t;
    u32 c_seed;
    char toast[160];
    float toast_t;
    u32 toast_col;
    int session_n, session_coins;
    float mvl, mvr, pop_t;
} G;

static struct { u8 sp, isnew; float len; } g_log[24];
static int g_logn;

#define BS 1.25f /* boat scale */

/* rod hand and tip in world U (y negative = above the water) */
static void rod_geom(float *hx, float *hy, float *tx, float *ty) {
    float th;
    if (G.st == GS_AIM) th = 1.15f + 0.80f * G.power;
    else if (G.cast_anim > 0) th = lerpf(0.55f, 1.95f, G.cast_anim * G.cast_anim);
    else if (G.st == GS_FIGHT || G.st == GS_BITE) th = 1.18f;
    else th = 0.95f;
    float bob = sinf((float)g_time * 1.3f) * 0.3f, L = 15 * BS;
    *hx = boat_x + boat_dir * 5.4f * BS;
    *hy = -5.0f * BS + bob;
    *tx = *hx + boat_dir * cosf(th) * L;
    *ty = *hy - sinf(th) * L;
    if (G.st == GS_FIGHT || G.st == GS_BITE) {
        float dx = G.lx - *tx, dy = G.ly - *ty, n = sqrtf(dx * dx + dy * dy) + 0.01f;
        float b = (G.st == GS_FIGHT ? 0.6f + G.tension * 4.4f : 1.6f) * BS;
        *tx += dx / n * b; *ty += dy / n * b;
    }
}

/* ------------------------------------------------------------------ fish */

static void draw_fish(float cx, float cy, float len, const Sp *sp, int dir, float ph, float tilt, u32 seed, int silhouette, int wy) {
    const float *sh = SHAPE[sp->shape];
    float hl = len * 0.5f, hh = len * sp->asp * 0.5f;
    float pa = sh[0], pb = sh[1], ped = sh[2], wamp = sh[3] * len;
    float norm = powf(pa / (pa + pb), pa) * powf(pb / (pa + pb), pb);
    u32 cb = sp->back, cl = sp->belly, cf = sp->fin, cm = sp->mark;
    if (silhouette) cb = cl = cf = cm = RGB(58, 74, 96);
    else if (wy >= 0) { cb = uwf(cb, wy); cl = uwf(cl, wy); cf = uwf(cf, wy); cm = uwf(cm, wy); }
    u32 edge = mixi(cb, 0, 90);
    int x0 = (int)floorf(cx - hl), x1 = (int)ceilf(cx + hl);
    int detail = len >= 30 && !silhouette, pat = sp->pat;
    float fink = len >= 30 ? 1.0f : 0.55f;
    if (!detail && (pat == PT_MOTTLE || pat == PT_WAVY)) pat = PT_NONE;
    float fd = (float)dir;
    float eye_y = cy, eye_h = 1;
    for (int x = x0; x <= x1; x++) {
        float u = ((x + 0.5f) - cx) / hl * fd;
        if (u < -1 || u > 1) continue;
        float yc = cy + sinf(ph - u * 2.4f) * (1 - u) * 0.5f * wamp - tilt * u * hl;
        if (u > -0.58f) {
            float s = (1 - u) / 1.58f;
            float pr = powf(s, pa) * powf(1 - s, pb) / norm;
            float hb = hh * (pr + ped * s * (1 - pr));
            if (hb < 0.5f) hb = 0.5f;
            if (u > 0.68f && u < 0.76f) { eye_y = yc; eye_h = hb; }
            /* fins sit behind the body */
            if (u > sh[4] && u < sh[5]) {
                float f = (u - sh[4]) / (sh[5] - sh[4]);
                float fh = hh * sh[6] * fink * sinf(PI * f) * (0.55f + 0.45f * (1 - f));
                for (int y = (int)floorf(yc - hb - fh); y < (int)(yc - hb) + 1; y++) PA(x, y, cf, 215);
            }
            if (u > sh[7] && u < sh[8]) {
                float f = (u - sh[7]) / (sh[8] - sh[7]);
                float fh = hh * sh[9] * fink * sinf(PI * f);
                for (int y = (int)(yc + hb) - 1; y <= (int)(yc + hb + fh); y++) PA(x, y, cf, 215);
            }
            if (len >= 26 && sp->shape != SH_EEL && sp->shape != SH_FLAT && u > 0.15f && u < 0.42f) {      /* pectoral fin */
                float f = (u - 0.15f) / 0.27f;
                for (int y = (int)(yc + hb * 0.35f); y <= (int)(yc + hb * (0.45f + 0.75f * (1 - f))); y++) PA(x, y, cf, 150);
            }
            float yt = yc - hb, ym = yc + hb;
            for (int y = (int)floorf(yt); y <= (int)floorf(ym); y++) {
                float cov = minf(1, minf(y + 1 - yt, ym - y));
                if (cov <= 0.05f) continue;
                float v = ((y + 0.5f) - yc) / hb;
                u32 c = v < -0.25f ? cb : mixf(cb, cl, sstep(-0.25f, 0.45f, v));
                if (pat && !silhouette) {
                    switch (pat) {
                        case PT_BARS: if (v < 0.35f && sinf(u * 12 + 0.6f) > 0.25f) c = mixi(c, cm, 150); break;
                        case PT_STRIPE: if (fabsf(v - 0.02f) < 0.24f && u < 0.6f) c = mixi(c, cm, 185); break;
                        case PT_WAVY: if (v < -0.05f && sinf(u * 24 + v * 5) > 0.1f) c = mixi(c, cm, 170); break;
                        case PT_PATCH: if (vn2(u * 2.1f + (seed & 255), v * 1.3f + ((seed >> 8) & 255), 7) > 0.52f) c = cm; break;
                        case PT_MOTTLE: c = mixi(c, cm, (int)(vn2(u * 7 + (seed & 63), v * 2.6f, 9) * 150)); break;
                        case PT_SPOTS:
                            if (detail && v < 0.45f && u < 0.62f) {
                                int iu = (int)floorf((u + 1) * 13), iv = (int)floorf((v + 1) * 3.2f);
                                if ((hash2(iu, iv, seed) & 7) < 3) c = mixi(c, cm, 190);
                            }
                            break;
                    }
                }
                if (y + 1 - yt < 1.6f && !silhouette) c = mixi(c, edge, 150);      /* a darker line along the back */
                if (detail) {
                    if (v > 0.72f) c = mixi(c, 0, 34);
                    if (u > 0.50f && u < 0.50f + 2.2f / len && fabsf(v) < 0.8f) c = mixi(c, 0, 50);   /* gill cover */
                }
                PA(x, y, c, (int)(cov * 256));
            }
        } else {
            float q = (-0.58f - u) / 0.42f, pedh = hh * ped, th, notch = 0;
            switch (sp->tail) {
                case TL_FORK: th = pedh + (hh * 0.98f - pedh) * powf(q, 0.8f); if (q > 0.38f) notch = (q - 0.38f) / 0.62f * th * 0.82f; break;
                case TL_FAN: th = pedh + (hh * 0.85f - pedh) * sinf(q * PI * 0.5f); if (q > 0.86f) th *= sqrtf(1 - (q - 0.86f) / 0.15f * 0.8f); break;
                case TL_POINT: th = pedh * (1 - q * 0.9f) + hh * 0.25f * sinf(q * PI); break;
                default: th = pedh * (1 - q) + hh * 1.2f * q; if (q > 0.2f) notch = (q - 0.2f) / 0.8f * th * 0.93f; break;
            }
            for (int y = (int)floorf(yc - th); y <= (int)floorf(yc + th); y++) {
                float dy = fabsf(y + 0.5f - yc);
                if (dy > th || dy < notch) continue;
                PA(x, y, cf, 235);
            }
        }
    }
    if (!silhouette) {
        float ex = cx + 0.72f * hl * fd, ey = eye_y - eye_h * 0.28f, r = hh * 0.17f;
        if (r >= 1.5f) {
            disc(ex, ey, r, wy >= 0 ? uwf(0xf4f0e0, wy) : 0xf4f0e0, 256);
            disc(ex + 0.2f * r * fd, ey, r * 0.55f, 0x0a0a10, 256);
        } else if (len > 7) { P((int)ex, (int)ey, 0x0a0c12); if (r > 0.8f) P((int)ex, (int)ey + 1, 0x0a0c12); }
        if (sp->shape == SH_CAT && len > 16) {                 /* whiskers */
            u32 wc = wy >= 0 ? uwf(cf, wy) : cf;
            seg(cx + 0.9f * hl * fd, eye_y + eye_h * 0.4f, cx + 1.08f * hl * fd, eye_y + eye_h * 1.9f, maxf(1, len * 0.012f), wc, 220);
            seg(cx + 0.86f * hl * fd, eye_y + eye_h * 0.5f, cx + 0.84f * hl * fd, eye_y + eye_h * 2.2f, maxf(1, len * 0.012f), wc, 220);
        }
    }
}

/* on-screen length in U from length in cm: compressive, so minnows stay visible and giants fit */
static inline float fish_u(float cm) { return 2.4f * powf(cm, 0.44f); }

static void draw_fishes(void) {
    for (int i = 0; i < nfish; i++) {
        Fish *f = &fish[i];
        const Sp *sp = &SPECIES[f->sp];
        float len = fish_u(f->len) * U, sx = f->x * U - cam, sy = yw + f->y * U;
        if (sx < -len || sx > W + len || sy < -len || sy > H + len) continue;
        float tilt = clampf(f->vy / (fabsf(f->vx) + 2.0f), -0.5f, 0.5f) * 0.6f;
        draw_fish(sx, sy, len, sp, f->dir, f->ph, tilt, f->seed, 0, sy < 0 ? 0 : (int)sy);
    }
}

/* ------------------------------------------------------------- particles */

enum { PA_DROP, PA_BUBBLE, PA_SPARK, PA_RING };
typedef struct { u8 type, on; float x, y, vx, vy, life, max; u32 col; } Part;
#define MAXP 160
static Part parts[MAXP];

static void spawn(int type, float x, float y, float vx, float vy, float life, u32 col) {
    for (int i = 0; i < MAXP; i++)
        if (!parts[i].on) { parts[i] = (Part){ (u8)type, 1, x, y, vx, vy, life, life, col }; return; }
}
static void splash(float x, float power) {
    for (int i = 0; i < (int)(6 + 8 * power); i++) spawn(PA_DROP, x, -0.2f, frange(-5, 5) * power, -frange(5, 16) * power, 1.2f, 0xe8f6ff);
    spawn(PA_RING, x, 0, 0, 0, 1.6f, 0xe8f6ff);
    for (int i = 0; i < 4; i++) spawn(PA_BUBBLE, x + frange(-1, 1), frange(0.5f, 2.5f), 0, -frange(2, 4), 1.2f, 0xd0f0ff);
}
static void parts_update(float dt) {
    for (int i = 0; i < MAXP; i++) {
        Part *p = &parts[i];
        if (!p->on) continue;
        p->life -= dt;
        if (p->life <= 0) { p->on = 0; continue; }
        p->x += p->vx * dt; p->y += p->vy * dt;
        if (p->type == PA_DROP) { p->vy += 46 * dt; if (p->y > 0) p->on = 0; }
        else if (p->type == PA_BUBBLE) { p->x += sinf(p->life * 9 + i) * dt * 1.5f; if (p->y < 0.3f) p->on = 0; }
        else if (p->type == PA_SPARK) p->vy += 6 * dt;
    }
}
static void parts_draw(void) {
    for (int i = 0; i < MAXP; i++) {
        Part *p = &parts[i];
        if (!p->on) continue;
        float sx = p->x * U - cam, sy = yw + p->y * U, f = p->life / p->max;
        int ix = (int)sx & ~1, iy = (int)sy & ~1;
        switch (p->type) {
            case PA_DROP: for (int k = 0; k < 4; k++) PA(ix + (k & 1), iy + (k >> 1), litc(p->col), 220); break;
            case PA_BUBBLE: disc(sx, sy, maxf(1.0f, 0.5f * U), uw(p->col, (int)sy), (int)(150 * minf(1, f * 3))); break;
            case PA_SPARK: for (int k = 0; k < 4; k++) PA(ix + (k & 1), iy + (k >> 1), p->col, (int)(256 * f)); break;
            case PA_RING: {
                float r = (1 - f) * 9 * U;
                for (int k = 0; k < 3; k++) {
                    int y = yw - 1 - k * (int)maxf(1, 0.6f * U);
                    float rr = r * (1 - 0.25f * k);
                    int l = 1 + (int)(rr * 0.25f);
                    if (y < yh) break;
                    for (int j = 0; j < l; j++) { PA((int)(sx - rr) + j, y, litc(p->col), (int)(190 * f)); PA((int)(sx + rr) - j, y, litc(p->col), (int)(190 * f)); }
                }
            } break;
        }
    }
}

/* ---------------------------------------------------------------- agents */
/* Coding agents working elsewhere on this computer (the host reads their hook events).
   Each one gets a signal buoy near the left edge and a line in the HUD. */

enum { AG_WORK, AG_WAIT, AG_DONE, AG_ERR, AG_IDLE };
typedef struct { int on, kind, state; float secs, since; char proj[48], text[128]; } Agent;
#define NAGENT 3
static Agent agents[NAGENT];
static const char *AG_NAME[3] = { "Claude Code", "Codex", "Agent" };
static const u32 AG_COL[3] = { 0xf0935a, 0x6fd6b0, 0xb8a6ff };

static float buoy_x(int slot) {              /* screen x in pixels of an agent's buoy */
    int n = 0;
    for (int i = 0; i < slot; i++) n += agents[i].on;
    return (9 + 10.0f * n) * U;
}

static void draw_buoys(void) {
    float t = (float)g_time, nt = sstep(0.7f, 0.2f, S.day);
    for (int i = 0; i < NAGENT; i++) {
        Agent *a = &agents[i];
        if (!a->on) continue;
        float x = buoy_x(i), y = yw + sinf(t * 1.1f + i * 2.1f) * 0.35f * U, k;
        u32 col = AG_COL[a->kind], lamp;
        switch (a->state) {
            case AG_WORK: k = 0.55f + 0.45f * sinf(t * 3.2f + i); lamp = col; break;                 /* slow pulse */
            case AG_WAIT: k = fmodf(t * 2.4f, 1) < 0.5f ? 1.0f : 0.12f; lamp = 0xffd24a; break;       /* insistent blink */
            case AG_DONE: k = 0.9f; lamp = 0x7dff9a; break;                                          /* steady green */
            case AG_ERR: k = fmodf(t * 1.2f, 1) < 0.6f ? 1.0f : 0.3f; lamp = 0xff5a4a; break;
            default: k = 0.22f; lamp = mixi(col, 0x808890, 128); break;
        }
        seg(x, y - 1.0f * U, x, y - 6.0f * U, maxf(1, 0.45f * U), litc(0x2a2a30), 256);
        tri(x, y - 5.3f * U, x + 2.7f * U, y - 4.5f * U + sinf(t * 4 + i) * 0.3f * U, x, y - 3.7f * U, litc(col), 256);
        ellipse(x, y - 0.3f * U, 2.0f * U, 1.4f * U, litc(0xd8483a), 256);
        rect(x - 1.7f * U, y - 0.75f * U, x + 1.7f * U, y - 0.15f * U, litc(0xf2eee2), 256);
        disc(x, y - 6.7f * U, 1.0f * U, mixf(litc(0x40444c), lamp, k), 256);
        glow(x, y - 6.7f * U, (4 + 5 * k) * U, lamp, (0.20f + 0.4f * nt) * k);
    }
}

/* ------------------------------------------------------------------ boat */

static inline u32 boatlit(u32 c, float nt) {
    return addc(litc(c), mulc(c, RGB((int)(150 * nt), (int)(96 * nt), (int)(44 * nt))));
}

static void draw_boat(void) {
    float s = U * BS, d = (float)boat_dir, t = (float)g_time;
    float bx = boat_x * U - cam, by = yw + sinf(t * 1.3f) * 0.3f * U;
    float nt = sstep(0.7f, 0.2f, S.day);
#define BX(u) (bx + (u) * s * d)
#define BY(v) (by + (v) * s)
#define BL(c) boatlit(c, nt)
    int excited = G.st == GS_BITE || G.st == GS_FIGHT || G.bark_t > 0;
    /* lantern on a pole at the stern */
    seg(BX(-10.6f), BY(-2.4f), BX(-10.6f), BY(-9.0f), maxf(1, 0.4f * s), BL(0x2a2420), 256);
    seg(BX(-10.6f), BY(-9.0f), BX(-9.3f), BY(-9.0f), maxf(1, 0.4f * s), BL(0x2a2420), 256);
    rect(BX(-10.0f), BY(-8.7f), BX(-8.7f), BY(-7.0f), mixf(BL(0x8a8870), 0xffe08a, nt), 256);
    /* the dog */
    float hy = excited ? -0.5f : 0.0f;
    u32 fur = BL(0xd8a050), fur2 = BL(0xa87030), chest = BL(0xf0d498);
    seg(BX(-8.0f), BY(-3.0f), BX(-9.5f), BY(-4.9f + sinf(t * (excited ? 16 : 5)) * (excited ? 0.9f : 0.35f)), maxf(1, 0.7f * s), fur, 256);
    ellipse(BX(-6.6f), BY(-4.1f), 1.8f * s, 2.2f * s, fur, 256);
    ellipse(BX(-5.9f), BY(-3.7f), 0.9f * s, 1.5f * s, chest, 256);
    disc(BX(-5.4f), BY(-6.8f + hy), 1.3f * s, fur, 256);
    rect(BX(-4.7f), BY(-6.8f + hy), BX(-3.2f), BY(-5.9f + hy), fur, 256);
    rect(BX(-3.6f), BY(-6.8f + hy), BX(-3.2f), BY(-6.3f + hy), BL(0x2a1c14), 256);
    tri(BX(-6.4f), BY(-7.8f + hy), BX(-5.5f), BY(-7.4f + hy), BX(-6.7f), BY(-5.8f + hy), fur2, 256);
    rect(BX(-5.2f), BY(-7.3f + hy), BX(-4.8f), BY(-6.9f + hy), 0x1a1210, 256);
    /* the angler */
    u32 coat = BL(0xc8503c), coat2 = BL(0x9a3a2c), skin = BL(0xe8b890), hat = BL(0xd8b868), band = BL(0x7a4a2a);
    rect(BX(0.6f), BY(-7.1f), BX(3.5f), BY(-2.2f), coat, 256);
    rect(BX(0.6f), BY(-7.1f), BX(1.3f), BY(-2.2f), coat2, 256);
    disc(BX(2.1f), BY(-8.3f), 1.3f * s, skin, 256);
    rect(BX(0.1f), BY(-9.7f), BX(4.6f), BY(-9.1f), hat, 256);
    rect(BX(0.9f), BY(-11.0f), BX(3.4f), BY(-9.6f), hat, 256);
    rect(BX(0.9f), BY(-9.95f), BX(3.4f), BY(-9.6f), band, 256);
    /* hull */
    int y0 = (int)BY(-2.5f), y1 = (int)BY(1.3f);
    u32 rim = BL(0xc08a4c), hull = BL(0x7e4c2e), hull2 = BL(0x5e3622);
    for (int y = y0; y <= y1; y++) {
        float f = (float)(y - y0) / (y1 - y0 + 0.001f);
        float xa = BX(lerpf(-11.6f, -9.0f, f)), xb = BX(lerpf(13.6f, 8.6f, sqrtf(f)));
        u32 c = f < 0.22f ? rim : (f > 0.52f && f < 0.64f) ? hull2 : hull;
        if (y >= yw) c = mixi(uw(c, y), wrow[clampi(y, 0, H - 1)], 70);
        rect(minf(xa, xb), (float)y, maxf(xa, xb), (float)y + 1, c, 256);
    }
    /* arm, rod */
    float hx, hy2, tx, ty;
    rod_geom(&hx, &hy2, &tx, &ty);
    float shx = hx * U - cam, shy = yw + hy2 * U, stx = tx * U - cam, sty = yw + ty * U;
    seg(BX(3.0f), BY(-6.3f), shx, shy, maxf(1.5f, 1.0f * s), coat2, 256);
    disc(shx, shy, maxf(1, 0.5f * s), skin, 256);
    {
        float th = G.st == GS_AIM ? 1.15f + 0.80f * G.power : G.cast_anim > 0 ? lerpf(0.55f, 1.95f, G.cast_anim * G.cast_anim) : (G.st == GS_FIGHT || G.st == GS_BITE) ? 1.18f : 0.95f;
        float cxp = shx + d * cosf(th) * 9 * s, cyp = shy - sinf(th) * 9 * s;     /* control point on the unbent rod */
        float px = shx, py = shy;
        for (int i = 1; i <= 7; i++) {
            float f = i / 7.0f, a = (1 - f) * (1 - f), b = 2 * f * (1 - f), c = f * f;
            float qx = a * shx + b * cxp + c * stx, qy = a * shy + b * cyp + c * sty;
            seg(px, py, qx, qy, maxf(1.0f, (0.62f - 0.34f * f) * s), BL(i < 3 ? 0x4a3020 : 0x2c2622), 256);
            px = qx; py = qy;
        }
    }
    /* line and lure */
    float lx, ly, sag = 0;
    u32 lc = litc(0xeeeee4);
    int la = 170;
    if (G.st <= GS_AIM || G.st == GS_CARD) { lx = stx + sinf(t * 1.7f) * 0.5f * U; ly = sty + 4.5f * U; }
    else {
        lx = G.lx * U - cam; ly = yw + G.ly * U;
        float dist = fabsf(lx - stx);
        if (G.st == GS_FIGHT) { sag = (1 - minf(1, G.tension * 1.6f)) * dist * 0.10f; lc = mixf(lc, 0xff5a40, sstep(0.62f, 1.0f, G.tension)); la = 210; }
        else if (G.st == GS_FLY) sag = -dist * 0.06f;
        else sag = dist * 0.10f;
    }
    {
        float mx = (stx + lx) * 0.5f, my = (sty + ly) * 0.5f + sag, px = stx, py = sty;
        for (int i = 1; i <= 12; i++) {
            float f = i / 12.0f, a = (1 - f) * (1 - f), b = 2 * f * (1 - f), c = f * f;
            float qx = a * stx + b * mx + c * lx, qy = a * sty + b * my + c * ly;
            seg(px, py, qx, qy, maxf(1.15f, 0.42f * U), lc, la);
            px = qx; py = qy;
        }
    }
    if (G.st != GS_FIGHT && G.st != GS_BITE) {
        u32 c = LURE_COL[PL.gear[3]];
        float r = maxf(1.3f, 0.75f * U);
        if (PL.gear[3] >= 3 && ly > yw) glow(lx, ly, 5 * U, c, 0.25f);
        disc(lx, ly, r, c, 256);
        disc(lx - r * 0.3f, ly - r * 0.3f, r * 0.4f, 0xffffff, 200);
        seg(lx, ly + r, lx + r * 0.8f, ly + r * 1.9f, maxf(1, 0.3f * U), 0xc8c8c8, 230);
    }
    if (nt > 0.05f) glow(BX(-9.3f), BY(-7.8f), 20 * U, 0xff9a3c, 0.55f * nt);
#undef BX
#undef BY
#undef BL
}
