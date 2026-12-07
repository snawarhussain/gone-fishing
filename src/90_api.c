
/* ==================================================================== api */
/* What the host calls. Order at start: gf_init, gf_load, gf_set..., gf_resize, then gf_frame repeatedly. */

static char g_scratch[8192];        /* the host writes strings here before gf_load / gf_agent */
static double static_t = -1;
static int g_started = 0;

static void *xrealloc(void *p, size_t n) {
    p = realloc(p, n);
    if (!p) abort();
    return p;
}

static void relayout(void) {
    float Hu = H / U;
    float sky_u = Hu >= 100 ? SKY_U + (Hu - 100) * 0.55f : maxf(SKY_U * 0.45f, SKY_U - (100 - Hu) * 0.42f);
    band_px = ((int)(BAND_U * U) + 2) & ~3;
    if (band_px < 4) band_px = 4;
    base_yh = ((int)(sky_u * U)) & ~3;
    if (base_yh > H - band_px - 8) base_yh = (H - band_px - 8) & ~3;
    if (base_yh < 4) base_yh = 4;
    camy_max = maxf(0, base_yh + band_px + (UWU + 3) * U - H);
    camy = clampf(camy, 0, camy_max);
    camyi = (int)(camy + 0.5f);
    yh = base_yh - camyi;
    yw = yh + band_px;
    cam = clampf(boat_x * U - W * (0.5f - 0.15f * boat_dir), 0, maxf(0, WORLD_U * U - W));
    cami = (int)cam;
    g_force = 1;
    g_static_dirty = 1;
}

void EXPORT(gf_resize)(int c, int r) {
    c = clampi(c, 20, 600);
    r = clampi(r, 8, 250);
    COLS = c; ROWS = r; W = c * 2; H = r * 4;
    /* the pixel scale is chosen once, from the first window, and then kept */
    if (U <= 0) U = clampf(H / 100.0f, 1.8f, 3.0f);
    size_t np = (size_t)W * (size_t)H, nc = (size_t)c * (size_t)r;
    fb = xrealloc(fb, np * 4); stl = xrealloc(stl, np * 4);
    cells = xrealloc(cells, nc * sizeof(Cell)); prevc = xrealloc(prevc, nc * sizeof(Cell));
    ov = xrealloc(ov, nc * sizeof(Ov));
    obcap = nc * 48 + 1024; ob = xrealloc(ob, obcap); obn = 0;
    wrow = xrealloc(wrow, (size_t)H * 4); attrow = xrealloc(attrow, (size_t)H * 4);
    gnd0 = xrealloc(gnd0, (size_t)W * sizeof(float)); gnd1 = xrealloc(gnd1, (size_t)W * sizeof(float));
    rayb = xrealloc(rayb, (size_t)(W + 4 * 250 + 64) * sizeof(float));
    memset(cells, 0, nc * sizeof(Cell)); memset(prevc, 0, nc * sizeof(Cell));
    if (!g_started) { boat_x = WORLD_U * 0.5f; }
    relayout();
    if (!g_started) {
        g_started = 1;
        populate();
        if (G.idle) G.ai_t = 2.0f;
        if (H / U < 76) toast(UI_CYAN, "%s", "Small window: you see part of the lake. Zoom the terminal out, or press - for a wider view.");
        else if (!G.idle) toast(UI_FG, "%s", "SPACE to cast.   I for auto-fishing.   ? for help.");
    }
}

/* - and = : trade field of view against size, in steps; never tied to the window size */
static void rescale(int dir) {
    float u = clampf(U * (dir > 0 ? 1.2f : 1 / 1.2f), 1.25f, 4.2f);
    if (fabsf(u - U) < 0.01f) return;
    U = u;
    rayb = xrealloc(rayb, (size_t)(W + 4 * 250 + 64) * sizeof(float));
    relayout();
    toast(UI_CYAN, "scale: %.2f px per unit", (double)U);
}

static void render_frame(void) {
    if (COLS < 40 || ROWS < 12) {
        for (int i = 0; i < COLS * ROWS; i++) { cells[i].kind = CK_GLYPH; cells[i].ch = ' '; cells[i].fg = 0; cells[i].bg = g_tc ? 0x0a1018 : 233; cells[i].pat = 0; }
        const char *m = "gone-fishing needs 40x12";
        for (int i = 0; m[i] && i < COLS; i++) { cells[(ROWS / 2) * COLS + i].ch = (u16)m[i]; cells[(ROWS / 2) * COLS + i].fg = g_tc ? 0xf2e8d0 : 230; }
        present();
        return;
    }
    if (g_static_dirty || g_time - static_t > 0.25) { render_static(); static_t = g_time; g_static_dirty = 0; }
    memcpy(fb, stl, (size_t)W * (size_t)H * 4);
    T = fb;
    sky_life();
    precipitation(0);
    reflect_band();
    precipitation(1);
    light_rays();
    draw_weeds();
    draw_fishes();
    surface_line();
    draw_buoys();
    draw_boat();
    parts_draw();
    exposure_update();
    ov_clear();
    hud();
    panels();
    to_cells();
    present();
}

static void tick(float dt) {
    g_time += dt;
    if (g_timemode == 0) g_hour = fmodf(g_hour + dt * (24.0f / (14 * 60.0f)), 24.0f);     /* one day every 14 minutes */
    else if (g_timemode == 1) g_hour = g_wall_hour;
    wx_update(dt);
    for (int i = 0; i < NAGENT; i++) agents[i].since += dt;
    if (ui_mode == UI_NONE) game_update(dt);
    else { if (G.toast_t > 0) G.toast_t -= dt; parts_update(dt); }
}

void EXPORT(gf_init)(int seed) {
    rng_s = (u32)seed * 2654435761U;
    if (!rng_s) rng_s = 1;
    memset(&PL, 0, sizeof PL);
    PL.unlocked[0] = 1;
    G.hooked = -1;
    wx_set(WX_CLEAR);
    wx.timer = frange(100, 200);
    term_init_tables();
    bn_init();
    style_setup();
}

char *EXPORT(gf_scratch)(void) { return g_scratch; }
const char *EXPORT(gf_out)(void) { return ob; }
const char *EXPORT(gf_save)(void) { g_save_dirty = 0; return save_text(); }

void EXPORT(gf_load)(void) {
    g_scratch[sizeof g_scratch - 1] = 0;
    load_text(g_scratch);
    style_setup();
}

enum { OPT_STYLE = 1, OPT_RAMP, OPT_TRUECOLOR, OPT_IDLE, OPT_HOUR, OPT_TIMEMODE, OPT_WEATHER, OPT_PLACE, OPT_UNLOCK, OPT_COINS, OPT_PERF, OPT_SCALE,
       OPT_WALL_HOUR, OPT_FPS, OPT_PERF_US, OPT_PERF_BYTES, OPT_HINT_CONNECT, OPT_ROW_OFFSET, OPT_INLINE };

void EXPORT(gf_set)(int key, int v) {
    switch (key) {
        case OPT_STYLE: g_style = clampi(v, 0, ST_N - 1); style_setup(); break;
        case OPT_RAMP: g_ramp = clampi(v, 0, NRAMP - 1); style_setup(); break;
        case OPT_TRUECOLOR: g_tc = !!v; style_setup(); break;
        case OPT_IDLE: G.idle = !!v; G.ai_t = 2.0f; break;
        case OPT_HOUR: g_hour = fmodf(v / 100.0f + 24, 24.0f); g_static_dirty = 1; break;
        case OPT_TIMEMODE: g_timemode = clampi(v, 0, 2); break;
        case OPT_WEATHER: wx_set(clampi(v, 0, WX_N - 1)); wx.cov = wx.tcov; wx.rain = wx.train; wx.fog = wx.tfog; wx.lock = 1; break;
        case OPT_PLACE: if (v >= 0 && v < NLOC && PL.unlocked[v]) PL.loc = v; break;
        case OPT_UNLOCK: for (int i = 0; i < NLOC; i++) PL.unlocked[i] = 1; break;
        case OPT_COINS: PL.coins = v < 0 ? 0 : v; break;
        case OPT_PERF: g_perf = !!v; break;
        case OPT_SCALE: U = clampf(v / 100.0f, 1.25f, 4.2f); if (g_started) relayout(); break;
        case OPT_WALL_HOUR: g_wall_hour = fmodf(v / 100.0f + 24, 24.0f); break;
        case OPT_FPS: g_fps = v; break;
        case OPT_PERF_US: perf_ms = v / 1000.0; break;
        case OPT_PERF_BYTES: perf_kb = v / 1000.0; break;
        case OPT_HINT_CONNECT: g_hint_connect = !!v; break;
        case OPT_ROW_OFFSET: g_row_off = clampi(v, 0, 2000); g_force = 1; break;
        case OPT_INLINE: g_inline = !!v; g_force = 1; break;
    }
}

int EXPORT(gf_get)(int key) {
    switch (key) {
        case 1: return g_quit;
        case 2: return g_save_dirty;
        case 3: return g_style;
        case 4: return g_ramp;
        case 5: return G.st;
        case 6: return G.session_n;
        case 7: return PL.coins;
        case 8: return (int)(U * 100);
        case 9: return yw;
        case 10: return (int)G.ly;
        case 11: return G.idle;
    }
    return 0;
}

void EXPORT(gf_key)(int k) { ui_key(k); }

/* this session, for the host to print when the game ends: "place|fish|coins|Name:cm:new;Name:cm:new;..." */
const char *EXPORT(gf_report)(void) {
    static char buf[1400];
    int n = snprintf(buf, sizeof buf, "%s|%d|%d|", LOCS[PL.loc].name, G.session_n, G.session_coins);
    for (int i = 0; i < g_logn && n < (int)sizeof buf - 64; i++)
        n += snprintf(buf + n, sizeof buf - (size_t)n, "%s:%.0f:%d;", SPECIES[g_log[i].sp].name, (double)g_log[i].len, g_log[i].isnew);
    return buf;
}

/* advance by dt milliseconds and encode a frame; returns the number of bytes waiting at gf_out() */
int EXPORT(gf_frame)(int dt_ms) {
    if (!g_started) return 0;
    obn = 0;
    tick(clampf(dt_ms / 1000.0f, 0, 0.1f));
    render_frame();
    return (int)obn;
}

static void copy_clean(char *dst, size_t cap, const char *src) {
    size_t n = 0;
    for (; *src && n + 1 < cap; src++) {
        unsigned char c = (unsigned char)*src;
        dst[n++] = (c < 32 || c > 126) ? '?' : (char)c;       /* single-width printable ASCII only */
    }
    dst[n] = 0;
}

/* Set or clear an agent slot. Strings come from the scratch buffer: project at +0, text at +256.
   kind: 0 Claude Code, 1 Codex, 2 other; kind < 0 clears the slot. */
void EXPORT(gf_agent)(int slot, int kind, int state, int secs) {
    if (slot < 0 || slot >= NAGENT) return;
    Agent *a = &agents[slot];
    if (kind < 0) { a->on = 0; return; }
    g_scratch[255] = 0; g_scratch[511] = 0;
    state = clampi(state, 0, 4);
    if (!a->on || a->state != state) a->since = 0;
    a->on = 1; a->kind = clampi(kind, 0, 2); a->state = state; a->secs = (float)secs;
    copy_clean(a->proj, sizeof a->proj, g_scratch);
    copy_clean(a->text, sizeof a->text, g_scratch + 256);
}

/* something happened: 1 finished, 2 needs you, 3 error */
void EXPORT(gf_agent_event)(int slot, int type) {
    if (slot < 0 || slot >= NAGENT || !agents[slot].on || !g_started) return;
    const Agent *a = &agents[slot];
    const char *nm = AG_NAME[a->kind], *sep = a->proj[0] ? "  " : "";
    float xu = (cam + buoy_x(slot)) / U;
    int sec = (int)a->secs;
    if (type == 1) {
        for (int i = 0; i < 24; i++) spawn(PA_SPARK, xu + frange(-1, 1), -6.7f, frange(-7, 7), -frange(8, 22), frange(0.8f, 1.9f), (i & 1) ? 0x7dff9a : AG_COL[a->kind]);
        G.bark_t = 2.4f;
        toast(UI_GREEN, "%s finished%s%.30s  %d:%02d", nm, sep, a->proj, sec / 60, sec % 60);
    } else if (type == 2) {
        for (int i = 0; i < 8; i++) spawn(PA_SPARK, xu + frange(-1, 1), -6.7f, frange(-4, 4), -frange(5, 12), frange(0.5f, 1.1f), 0xffd24a);
        toast(UI_GOLD, "%s needs you%s%.30s", nm, sep, a->proj);
    } else if (type == 3) toast(UI_RED, "%s stopped on an error%s%.30s", nm, sep, a->proj);
}
