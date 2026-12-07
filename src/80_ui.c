
/* ===================================================================== ui */

enum { UI_NONE, UI_HELP, UI_JOURNAL, UI_SHOP, UI_MAP };
static int ui_mode, ui_sel, ui_tab;
static double perf_ms, perf_kb;
static void rescale(int dir);

#define HUD_DIM 120

static void bar(int x, int y, int w, float v, float z0, float z1, u32 lowc, u32 midc, u32 hic) {
    static const u16 PART[8] = { ' ', 0x258F, 0x258E, 0x258D, 0x258C, 0x258B, 0x258A, 0x2589 };
    for (int i = 0; i < w; i++) {
        float p = (i + 0.5f) / w;
        u32 zc = p < z0 ? lowc : p < z1 ? midc : hic;
        float f = clampf(v * w - i, 0, 1);
        u32 ch = f >= 1 ? 0x2588 : PART[(int)(f * 8)];
        oput(x + i, y, ch, zc, 2, 0, mixi(zc, 0x05080c, 205));
    }
}

static void stars(int x, int y, int rar) {
    for (int i = 0; i < 5; i++) oput(x + i, y, i <= rar ? 0x2605 : 0x00B7, i <= rar ? RAR_COL[rar] : 0x566270, 1, PANEL_DIM, 0);
}

static const char *depth_word(const Sp *s) {
    float m = (s->d0 + s->d1) * 0.5f;
    return m < 0.33f ? "near the surface" : m < 0.66f ? "mid water" : "deep, near the bed";
}
static void when_words(const Sp *s, char *b, size_t n) {
    snprintf(b, n, "%s%s%s", (s->when & 1) ? "day " : "", (s->when & 2) ? "dawn/dusk " : "", (s->when & 4) ? "night" : "");
}

static void hud(void) {
    char b[200];
    int hh = (int)g_hour, mm = (int)((g_hour - hh) * 60);
    if (COLS >= 76) snprintf(b, sizeof b, " %s  %02d:%02d  %s ", LOCS[PL.loc].name, hh, mm, wx.kind == WX_RAIN && LOCS[PL.loc].snowfall ? "snow" : WX_NAME[wx.kind]);
    else snprintf(b, sizeof b, " %s  %02d:%02d ", LOCS[PL.loc].name, hh, mm);
    otext(1, 0, UI_FG, 1, HUD_DIM, 0, b);
    snprintf(b, sizeof b, " %d coins ", PL.coins);
    int n = ulen(b);
    otext(COLS - n - 1, 0, UI_GOLD, 1, HUD_DIM, 0, b);
    if (G.idle) {
        if (COLS >= 76) snprintf(b, sizeof b, " AUTO  %d caught  +%d ", G.session_n, G.session_coins);
        else snprintf(b, sizeof b, " AUTO ");
        otext(COLS - n - 2 - ulen(b), 0, UI_GREEN, 1, HUD_DIM, 0, b);
    }
    if (g_perf) otextf(1, ROWS - 2, UI_CYAN, 1, HUD_DIM, " %dx%d cells  %.2f px/unit  %s/%s  %.2f ms/frame  %.1f kB/frame  %d fps ", COLS, ROWS, (double)U, STYLE_NAME[g_style], RAMPS[g_ramp].name, perf_ms, perf_kb, g_fps);
    /* one line per agent working elsewhere on this machine */
    int arow = 1;
    static const char *SPIN[10] = { "\xE2\xA0\x8B", "\xE2\xA0\x99", "\xE2\xA0\xB9", "\xE2\xA0\xB8", "\xE2\xA0\xBC", "\xE2\xA0\xB4", "\xE2\xA0\xA6", "\xE2\xA0\xA7", "\xE2\xA0\x87", "\xE2\xA0\x8F" };
    static const char *AG_WORD[5] = { "working", "needs you", "finished", "stopped on an error", "idle" };
    for (int i = 0; i < NAGENT; i++) {
        const Agent *a = &agents[i];
        if (!a->on) continue;
        const char *mark = a->state == AG_WORK ? SPIN[(int)(g_time * 10) % 10] : a->state == AG_WAIT ? (fmod(g_time * 2.4, 1) < 0.5 ? "!" : " ")
                         : a->state == AG_DONE ? "\xE2\x9C\x93" : a->state == AG_ERR ? "x" : "\xC2\xB7";
        u32 col = a->state == AG_WORK ? AG_COL[a->kind] : a->state == AG_WAIT ? UI_GOLD : a->state == AG_DONE ? (a->since < 90 ? UI_GREEN : 0x7f9a86)
                : a->state == AG_ERR ? UI_RED : UI_DIM;
        int sec = (int)a->secs, room = COLS - 4;
        char tm[24];
        if (sec >= 3600) snprintf(tm, sizeof tm, "%d:%02d:%02d", sec / 3600, sec / 60 % 60, sec % 60);
        else snprintf(tm, sizeof tm, "%d:%02d", sec / 60, sec % 60);
        int n = otextf(1, arow, col, 1, HUD_DIM, " %s %s ", mark, AG_NAME[a->kind]);
        if (a->proj[0] && COLS >= 70) n += otextf(1 + n, arow, UI_FG, 1, HUD_DIM, "%.24s ", a->proj);
        const char *tx = a->text[0] ? a->text : AG_WORD[a->state];
        int left = room - n - (int)strlen(tm) - 2;
        if (left > 72) left = 72;                      /* a status line, not a transcript */
        if (left > 6) n += otextf(1 + n, arow, a->state == AG_DONE || a->state == AG_IDLE ? UI_DIM : UI_FG, 1, HUD_DIM, " %.*s ", left, tx);
        if (a->state != AG_IDLE) otextf(1 + n, arow, UI_DIM, 1, HUD_DIM, " %s ", tm);
        arow++;
    }
    if (arow == 1 && g_hint_connect && g_time < 25 && COLS >= 70) { otext(1, 1, UI_DIM, 1, HUD_DIM, 0, " no agent linked yet: run  gone-fishing connect  to watch Claude Code or Codex from here "); arow++; }
    if (G.toast_t > 0) {
        int tn = ulen(G.toast) + 2, ty = arow + 1;
        otext((COLS - tn) / 2, ty, G.toast_col, 1, 90, 0, " ");
        otext((COLS - tn) / 2 + 1, ty, G.toast_col, 1, 90, 0, G.toast);
        otext((COLS - tn) / 2 + tn - 1, ty, G.toast_col, 1, 90, 0, " ");
    }
    if (ui_mode) return;

    const char *hint = "";
    u32 hc = UI_DIM;
    int by = ROWS - 3, bw = clampi(COLS - 30, 16, 44), bx = (COLS - bw) / 2;
    float bsx = boat_x * U - cam, bsy = yw - 13.5f * BS * U;
    switch (G.st) {
        case GS_READY: hint = "SPACE cast   \xE2\x86\x90\xE2\x86\x92 row   I auto   J journal   B shop   M travel   TAB look   ? help"; break;
        case GS_AIM: {
            hint = "SPACE release   ESC cancel";
            otext(bx - 7, by, UI_FG, 1, HUD_DIM, 0, " power ");
            bar(bx, by, bw, G.power, 0.0f, 0.75f, UI_CYAN, UI_CYAN, UI_GOLD);
            float tx, ty, land;
            cast_plan(G.power, &tx, &ty, &land);
            oput((int)((land * U - cam) / 2), yw / 4 - 1, 0x25BC, UI_GOLD, 1, 150, 0);
        } break;
        case GS_FLY: break;
        case GS_WET: hint = "SPACE reel and twitch   R reel all the way in"; break;
        case GS_BITE:
            hint = "SPACE!   SPACE!   SPACE!";
            hc = UI_GOLD;
            otext((int)(bsx / 2) + boat_dir, (int)(bsy / 4), 0xffffff, 2, 0, 0xd8402c, " ! ");
            break;
        case GS_FIGHT: {
            hint = G.surge ? "it runs: ease off" : "SPACE reel";
            hc = G.surge ? UI_RED : UI_GREEN;
            otext(bx - 9, by - 1, UI_FG, 1, HUD_DIM, 0, " tension ");
            bar(bx, by - 1, bw, minf(G.tension, 1.0f), 0.30f, 0.92f, 0x8a97a6, UI_GREEN, UI_RED);
            otext(bx - 9, by, UI_FG, 1, HUD_DIM, 0, "    fish ");
            bar(bx, by, bw, clampf(G.stamina / G.stam0, 0, 1), 0, 2, UI_GOLD, UI_GOLD, UI_GOLD);
        } break;
        default: break;
    }
    if (G.idle && G.st != GS_CARD) { hint = "auto-fishing   SPACE take the rod   I stop   TAB look   P palette   ? help"; hc = UI_DIM; }
    if (G.bark_t > 1.2f) otext((int)((bsx - boat_dir * 8 * BS * U) / 2) - 2, (int)(bsy / 4) + 1, UI_FG, 1, HUD_DIM, 0, " woof! ");
    if (*hint) {
        int hn = ulen(hint);
        if (hn + 2 > COLS) { hint = "SPACE cast   ? help"; hn = ulen(hint); if (G.st != GS_READY || G.idle) hn = 0; }
        if (hn) {
            otext((COLS - hn) / 2 - 1, ROWS - 1, hc, 1, HUD_DIM, 0, " ");
            otext((COLS - hn) / 2, ROWS - 1, hc, 1, HUD_DIM, 0, hint);
            otext((COLS - hn) / 2 + hn, ROWS - 1, hc, 1, HUD_DIM, 0, " ");
        }
    }
}

/* draw a species portrait into a rectangle of cells (a hole in a panel) */
static void portrait(int x, int y, int w, int h, int sp, u32 seed, int silhouette) {
    ohole(x, y, w, h);
    const Sp *s = &SPECIES[sp];
    float pw = w * 2.0f, ph = h * 4.0f;
    float len = minf(pw * 0.86f, ph * 0.80f / (s->asp * (1.0f + SHAPE[s->shape][6] * 0.9f)));
    T = fb;
    draw_fish(x * 2 + pw * 0.5f, y * 4 + ph * 0.52f, len, s, 1, (float)g_time * 2.2f, 0, seed, silhouette, -1);
}

static void card(void) {
    const Sp *s = &SPECIES[G.c_sp];
    int w = clampi(COLS - 6, 34, 50), h = clampi(ROWS - 4, 13, 17), x = (COLS - w) / 2, y = (ROWS - h) / 2;
    char b[160];
    opanel(x, y, w, h, G.c_new ? "NEW SPECIES" : "CATCH");
    portrait(x + 2, y + 1, w - 4, h - 8, G.c_sp, G.c_seed, 0);
    int ty = y + h - 6;
    otext(x + 3, ty, RAR_COL[s->rar], 1, PANEL_DIM, 0, s->name);
    stars(x + w - 8, ty, s->rar);
    snprintf(b, sizeof b, "%.1f cm    %.2f kg    %s", G.c_len, G.c_wt, RAR_NAME[s->rar]);
    otext(x + 3, ty + 1, UI_FG, 1, PANEL_DIM, 0, b);
    snprintf(b, sizeof b, "+%d coins", G.c_val);
    otext(x + 3, ty + 2, UI_GOLD, 1, PANEL_DIM, 0, b);
    if (G.c_rec && !G.c_new) otext(x + w - 14, ty + 2, UI_GREEN, 1, PANEL_DIM, 0, "new record!");
    const char *k = G.idle ? "auto-fishing continues" : "SPACE to continue";
    otext(x + (w - ulen(k)) / 2, y + h - 2, UI_DIM, 1, PANEL_DIM, 0, k);
}

static int loc_species(int loc, int *out) {
    int n = 0;
    for (int i = 0; i < NSP; i++) if (SPECIES[i].loc == loc) out[n++] = i;
    return n;
}

static void panels(void) {
    char b[200];
    if (G.st == GS_CARD && !ui_mode) { card(); return; }
    if (!ui_mode) return;
    int w = clampi(COLS - 4, 40, 78), h = clampi(ROWS - 2, 14, 24), x = (COLS - w) / 2, y = (ROWS - h) / 2;
    switch (ui_mode) {
        case UI_HELP: {
            static const char *L[] = {
                "SPACE        cast: once to swing, again to release",
                "             in the water: reel in a little, twitch the lure",
                "             on a bite (!): strike.  hooked: reel",
                "\xE2\x86\x90 \xE2\x86\x92  A D    row the boat",
                "R / ESC      reel all the way in",
                "I            auto-fishing on / off (idle mode)",
                "J  B  M      journal, tackle shop, travel",
                "TAB / V      look: pixel, quad, dither, dots, ascii",
                "P            palette: natural, dusk, ice, moss, ink, ...",
                "T  [ ]       clock: flowing / wall clock / frozen, scrub time",
                "-  =         pixel scale: see more of the lake, or see it bigger",
                "W            change the weather",
                "F            performance readout",
                "Q            quit (progress is saved)",
                "",
                "Fish keep to their own depths and hours. Let the lure sink",
                "to where they are, then twitch it. In a fight, reel while",
                "the fish rests and ease off when it runs, or the line snaps.",
                "",
                "Buoys on the left are your coding agents: pulsing = working,",
                "blinking gold = needs you, green = finished.",
            };
            int n = (int)(sizeof L / sizeof L[0]);
            h = clampi(n + 4, 8, ROWS); y = (ROWS - h) / 2; w = clampi(66, 30, COLS); x = (COLS - w) / 2;
            opanel(x, y, w, h, "GONE FISHING");
            for (int i = 0; i < n && i < h - 3; i++) otext(x + 3, y + 2 + i, i < 14 ? UI_FG : UI_DIM, 1, PANEL_DIM, 0, L[i]);
        } break;
        case UI_SHOP: {
            h = clampi(15, 10, ROWS); y = (ROWS - h) / 2;
            opanel(x, y, w, h, "TACKLE SHOP");
            snprintf(b, sizeof b, "%d coins", PL.coins);
            otext(x + w - 3 - ulen(b), y + 1, UI_GOLD, 1, PANEL_DIM, 0, b);
            for (int i = 0; i < 4; i++) {
                int lv = PL.gear[i], yy = y + 3 + i * 2;
                u32 c = i == ui_sel ? UI_FG : UI_DIM;
                otext(x + 2, yy, UI_GOLD, 1, PANEL_DIM, 0, i == ui_sel ? "\xE2\x96\xB8" : " ");
                otext(x + 4, yy, c, 1, PANEL_DIM, 0, GEAR_TRACK[i]);
                for (int k = 0; k < 5; k++) oput(x + 10 + k, yy, k <= lv ? 0x25A0 : 0x25A1, k <= lv ? UI_CYAN : 0x566270, 1, PANEL_DIM, 0);
                otext(x + 17, yy, c, 1, PANEL_DIM, 0, GEAR_NAME[i][lv]);
                if (lv < 4) {
                    snprintf(b, sizeof b, "\xE2\x86\x92 %s  %d", GEAR_NAME[i][lv + 1], GEAR_PRICE[lv + 1]);
                    otext(x + w - 3 - ulen(b), yy, PL.coins >= GEAR_PRICE[lv + 1] ? UI_GREEN : 0x8a6a6a, 1, PANEL_DIM, 0, b);
                } else otext(x + w - 3 - 4, yy, UI_GOLD, 1, PANEL_DIM, 0, "best");
            }
            otext(x + 4, y + h - 4, UI_CYAN, 1, PANEL_DIM, 0, GEAR_WHAT[ui_sel]);
            otext(x + 4, y + h - 2, UI_DIM, 1, PANEL_DIM, 0, "\xE2\x86\x91\xE2\x86\x93 choose   ENTER buy   ESC close");
        } break;
        case UI_MAP: {
            h = clampi(4 + NLOC * 3 + 1, 10, ROWS); y = (ROWS - h) / 2;
            opanel(x, y, w, h, "TRAVEL");
            for (int i = 0; i < NLOC; i++) {
                int yy = y + 2 + i * 3;
                u32 c = i == ui_sel ? UI_FG : UI_DIM;
                otext(x + 2, yy, UI_GOLD, 1, PANEL_DIM, 0, i == ui_sel ? "\xE2\x96\xB8" : " ");
                otext(x + 4, yy, c, 1, PANEL_DIM, 0, LOCS[i].name);
                if (i == PL.loc) otext(x + w - 3 - 4, yy, UI_CYAN, 1, PANEL_DIM, 0, "here");
                else if (PL.unlocked[i]) otext(x + w - 3 - 4, yy, UI_GREEN, 1, PANEL_DIM, 0, "open");
                else { snprintf(b, sizeof b, "%d coins", LOCS[i].price); otext(x + w - 3 - ulen(b), yy, PL.coins >= LOCS[i].price ? UI_GOLD : 0x8a6a6a, 1, PANEL_DIM, 0, b); }
                snprintf(b, sizeof b, "%.*s", w - 8, LOCS[i].blurb);
                otext(x + 4, yy + 1, i == ui_sel ? UI_DIM : 0x66727e, 1, PANEL_DIM, 0, b);
            }
            otext(x + 4, y + h - 2, UI_DIM, 1, PANEL_DIM, 0, "\xE2\x86\x91\xE2\x86\x93 choose   ENTER go   ESC close");
        } break;
        case UI_JOURNAL: {
            int ids[16], n = loc_species(ui_tab, ids), got = 0, all = 0, mine = 0;
            for (int i = 0; i < NSP; i++) { all++; if (PL.caught[i]) mine++; }
            for (int i = 0; i < n; i++) if (PL.caught[ids[i]]) got++;
            h = clampi(n + 8, 12, ROWS); y = (ROWS - h) / 2;
            opanel(x, y, w, h, "JOURNAL");
            snprintf(b, sizeof b, "\xE2\x97\x82 %s \xE2\x96\xB8   %d / %d", LOCS[ui_tab].name, got, n);
            otext(x + 3, y + 1, UI_CYAN, 1, PANEL_DIM, 0, b);
            snprintf(b, sizeof b, "%d of %d species   %d fish landed", mine, all, PL.total);
            if (w > 62) otext(x + w - 3 - ulen(b), y + 1, UI_DIM, 1, PANEL_DIM, 0, b);
            int lw = 30;
            ui_sel = clampi(ui_sel, 0, n - 1);
            for (int i = 0; i < n && i < h - 5; i++) {
                const Sp *s = &SPECIES[ids[i]];
                int yy = y + 3 + i, have = PL.caught[ids[i]] > 0;
                otext(x + 2, yy, UI_GOLD, 1, PANEL_DIM, 0, i == ui_sel ? "\xE2\x96\xB8" : " ");
                otext(x + 4, yy, have ? RAR_COL[s->rar] : 0x566270, 1, PANEL_DIM, 0, have ? s->name : "? ? ?");
                if (have) { snprintf(b, sizeof b, "x%d", PL.caught[ids[i]]); otext(x + lw - ulen(b), yy, i == ui_sel ? UI_FG : UI_DIM, 1, PANEL_DIM, 0, b); }
            }
            int px = x + lw + 3, pw = w - lw - 5;
            if (pw >= 18) {
                const Sp *s = &SPECIES[ids[ui_sel]];
                int have = PL.caught[ids[ui_sel]] > 0, phh = clampi(h - 10, 3, 8);
                portrait(px, y + 3, pw, phh, ids[ui_sel], 0x51f1 + (u32)ids[ui_sel] * 77, !have);
                int ty = y + 3 + phh + 1;
                otext(px, ty, have ? RAR_COL[s->rar] : UI_DIM, 1, PANEL_DIM, 0, have ? s->name : "not yet caught");
                stars(px + pw - 5, ty, s->rar);
                snprintf(b, sizeof b, "%s", depth_word(s));
                otext(px, ty + 1, UI_FG, 1, PANEL_DIM, 0, b);
                char wb[64];
                when_words(s, wb, sizeof wb);
                snprintf(b, sizeof b, "feeds: %s", wb);
                otext(px, ty + 2, UI_FG, 1, PANEL_DIM, 0, b);
                if (have) { snprintf(b, sizeof b, "best %.1f cm of %.0f-%.0f", PL.best[ids[ui_sel]], s->lmin, s->lmax); otext(px, ty + 3, UI_GOLD, 1, PANEL_DIM, 0, b); }
            }
            otext(x + 4, y + h - 2, UI_DIM, 1, PANEL_DIM, 0, "\xE2\x86\x90\xE2\x86\x92 place   \xE2\x86\x91\xE2\x86\x93 fish   ESC close");
        } break;
    }
}

static void look_toast(void) { toast(UI_CYAN, "look: %s   palette: %s", STYLE_NAME[g_style], RAMPS[g_ramp].name); }

static void ui_key(int k) {
    /* keys that work everywhere */
    switch (k) {
        case K_TAB: case 'v': g_style = (g_style + 1) % ST_N; style_setup(); look_toast(); return;
        case K_BTAB: g_style = (g_style + ST_N - 1) % ST_N; style_setup(); look_toast(); return;
        case 'p': g_ramp = (g_ramp + 1) % NRAMP; style_setup(); look_toast(); return;
        case 'f': g_perf = !g_perf; return;
        case '-': case '_': rescale(-1); return;
        case '=': case '+': rescale(1); return;
        case 't':
            g_timemode = (g_timemode + 1) % 3;
            toast(UI_CYAN, "clock: %s", g_timemode == 0 ? "flowing" : g_timemode == 1 ? "wall clock" : "frozen");
            return;
        case '[': g_hour = fmodf(g_hour + 23, 24); if (g_timemode == 1) g_timemode = 0; g_static_dirty = 1; return;
        case ']': g_hour = fmodf(g_hour + 1, 24); if (g_timemode == 1) g_timemode = 0; g_static_dirty = 1; return;
        case 'w': wx_set((wx.kind + 1) % WX_N); wx.timer = 180; wx.cov = lerpf(wx.cov, wx.tcov, 0.6f); wx.rain = lerpf(wx.rain, wx.train, 0.6f); wx.fog = lerpf(wx.fog, wx.tfog, 0.6f);
            toast(UI_CYAN, "weather: %s", WX_NAME[wx.kind]); g_static_dirty = 1; return;
    }
    if (!ui_mode) {
        switch (k) {
            case 'q': g_quit = 1; return;
            case '?': case 'h': ui_mode = UI_HELP; return;
            case 'j': ui_mode = UI_JOURNAL; ui_tab = PL.loc; ui_sel = 0; return;
            case 'b': ui_mode = UI_SHOP; ui_sel = 0; return;
            case 'm': ui_mode = UI_MAP; ui_sel = PL.loc; return;
        }
        game_key(k);
        return;
    }
    int close_key = ui_mode == UI_HELP ? '?' : ui_mode == UI_JOURNAL ? 'j' : ui_mode == UI_SHOP ? 'b' : 'm';
    if (k == K_ESC || k == 'q' || k == close_key || (ui_mode == UI_HELP && (k == ' ' || k == K_ENTER || k == 'h'))) { ui_mode = UI_NONE; return; }
    int n = ui_mode == UI_SHOP ? 4 : ui_mode == UI_MAP ? NLOC : 9;
    if (k == K_UP) ui_sel = (ui_sel + n - 1) % n;
    else if (k == K_DOWN) ui_sel = (ui_sel + 1) % n;
    else if (ui_mode == UI_JOURNAL && k == K_LEFT) { ui_tab = (ui_tab + NLOC - 1) % NLOC; ui_sel = 0; }
    else if (ui_mode == UI_JOURNAL && k == K_RIGHT) { ui_tab = (ui_tab + 1) % NLOC; ui_sel = 0; }
    else if (k == K_ENTER || k == ' ') {
        if (ui_mode == UI_SHOP) {
            int lv = PL.gear[ui_sel];
            if (lv >= 4) toast(UI_DIM, "Nothing better exists.");
            else if (PL.coins < GEAR_PRICE[lv + 1]) toast(UI_RED, "Not enough coins: %d short.", GEAR_PRICE[lv + 1] - PL.coins);
            else { PL.coins -= GEAR_PRICE[lv + 1]; PL.gear[ui_sel]++; toast(UI_GREEN, "%s", GEAR_NAME[ui_sel][lv + 1]); save_game(); }
        } else if (ui_mode == UI_MAP) {
            if (ui_sel == PL.loc) ui_mode = UI_NONE;
            else if (!PL.unlocked[ui_sel]) {
                if (PL.coins < LOCS[ui_sel].price) toast(UI_RED, "Not enough coins: %d short.", LOCS[ui_sel].price - PL.coins);
                else { PL.coins -= LOCS[ui_sel].price; PL.unlocked[ui_sel] = 1; ui_mode = UI_NONE; travel(ui_sel); save_game(); }
            } else { ui_mode = UI_NONE; travel(ui_sel); save_game(); }
        }
    }
}
