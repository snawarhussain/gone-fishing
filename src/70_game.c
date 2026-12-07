
/* =================================================================== game */

static void save_game(void) { g_save_dirty = 1; }

static void toast(u32 col, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(G.toast, sizeof G.toast, fmt, ap);
    va_end(ap);
    G.toast_t = 3.6f;
    G.toast_col = col;
}

/* how willing a species is to feed at the current hour, 0..1 */
static float activity(const Sp *s) {
    float h = g_hour;
    float day = sstep(6.5f, 8.0f, h) * sstep(19.0f, 17.5f, h);
    float night = 1 - sstep(4.5f, 6.0f, h) * sstep(21.5f, 20.0f, h);
    float tw = maxf(1 - sstep(0, 1.7f, fabsf(h - 6.2f)), 1 - sstep(0, 1.9f, fabsf(h - 19.2f)));
    float a = 0.06f;
    if (s->when & 1) a = maxf(a, day);
    if (s->when & 2) a = maxf(a, tw);
    if (s->when & 4) a = maxf(a, night);
    if (wx.rain > 0.5f) a = minf(1, a * 1.25f);        /* rain stirs them up */
    return a;
}

static int pick_species(void) {
    float w[64], tot = 0;
    int first = 0;
    for (int i = 0; i < NSP; i++) {
        const Sp *s = &SPECIES[i];
        w[i] = 0;
        if (s->loc != PL.loc) continue;
        if (!tot) first = i;
        float a = activity(s), ww = RAR_W[s->rar] * a * a;
        if (s->rar >= 2) ww *= 0.5f + 0.5f * GEAR_LURE[PL.gear[3]];
        if (s->rar == 4) for (int j = 0; j < nfish; j++) if (fish[j].sp == i) ww = 0;
        w[i] = ww;
        tot += ww + 1e-6f;
    }
    float r = frand() * tot;
    for (int i = 0; i < NSP; i++) {
        if (w[i] <= 0) continue;
        r -= w[i];
        if (r <= 0) return i;
    }
    return first;
}

static void place_fish(Fish *f, int sp, float x) {
    const Sp *s = &SPECIES[sp];
    memset(f, 0, sizeof *f);
    f->sp = sp;
    f->x = x;
    float dep = depth_u(x), r = frand();
    f->y = clampf(lerpf(s->d0, s->d1, frand()) * dep, 2.0f, maxf(2.2f, dep - 1.5f));
    f->len = lerpf(s->lmin, s->lmax, s->rar == 4 ? r : r * r * (0.4f + 0.6f * r));
    f->dir = frand() < 0.5f ? -1 : 1;
    f->ph = frand() * 6;
    f->seed = rnd();
    f->st = F_SWIM;
    f->tx = x; f->ty = f->y;
}

static int g_grp = 1;
static void spawn_group(float x) {
    if (nfish >= MAXF) return;
    int sp = pick_species();
    const Sp *s = &SPECIES[sp];
    int n = s->school ? 3 + (int)(rnd() % 3) : 1, grp = s->school ? g_grp++ : 0;
    float len0 = 0, y0 = 0;
    for (int k = 0; k < n && nfish < MAXF; k++) {
        Fish *f = &fish[nfish++];
        place_fish(f, sp, clampf(x + (k ? frange(-5, 5) : 0), 6, WORLD_U - 6));
        f->grp = grp;
        if (k == 0) { len0 = f->len; y0 = f->y; }
        else {
            f->len = clampf(len0 * frange(0.85f, 1.15f), s->lmin, s->lmax);
            f->y = clampf(y0 + frange(-2.5f, 2.5f), 1.8f, maxf(2, depth_u(f->x) - 1.4f));
        }
        f->ox = k ? frange(-5, 5) : 0;
        f->oy = k ? frange(-2.2f, 2.2f) : 0;
    }
}
static void populate(void) {
    nfish = 0;
    G.hooked = -1;
    for (int guard = 0; nfish < 30 && guard < 200; guard++) spawn_group(frange(10, WORLD_U - 10));
}
static void remove_fish(int i) {
    fish[i] = fish[--nfish];
    if (G.hooked == nfish) G.hooked = i;
    else if (G.hooked == i) G.hooked = -1;
}

static void new_target(Fish *f) {
    const Sp *s = &SPECIES[f->sp];
    float tx = clampf(f->x + frange(-70, 70), 8, WORLD_U - 8), dep = depth_u(tx);
    float ty = clampf(lerpf(s->d0, s->d1, frand()) * dep, 2.0f, maxf(2.2f, dep - 1.5f)), tm = frange(4, 10);
    if (!f->grp) { f->tx = tx; f->ty = ty; f->timer = tm; return; }
    for (int j = 0; j < nfish; j++)
        if (fish[j].grp == f->grp && fish[j].st == F_SWIM) { fish[j].tx = tx + fish[j].ox; fish[j].ty = ty + fish[j].oy; fish[j].timer = tm + frange(0, 0.6f); }
}

static void swim_to(Fish *f, float tx, float ty, float speed, float dt) {
    float dx = tx - f->x, dy = ty - f->y, d = sqrtf(dx * dx + dy * dy) + 0.001f;
    float sp = speed * minf(1, d / 6.0f + 0.25f), r = minf(1, dt * 1.7f);
    f->vx += (dx / d * sp - f->vx) * r;
    f->vy += (dy / d * sp * 0.6f - f->vy) * r;
    f->x += f->vx * dt;
    f->y += f->vy * dt;
    float dep = depth_u(f->x);
    f->y = clampf(f->y, 1.6f, maxf(1.8f, dep - 1.2f));
    if (f->vx > 0.4f) f->dir = 1; else if (f->vx < -0.4f) f->dir = -1;
    f->ph += dt * (2.5f + sqrtf(f->vx * f->vx + f->vy * f->vy) * 0.9f);
}

static void let_go(Fish *f, int flee) {
    f->st = flee ? F_FLEE : F_SWIM;
    f->timer = flee ? 2.4f : 0;
    if (flee) { f->tx = clampf(f->x + (f->x > boat_x ? 45.0f : -45.0f), 8, WORLD_U - 8); f->ty = f->y + 6; }
    G.hooked = -1;
}

static void fish_update(float dt) {
    for (int i = 0; i < nfish; i++) {
        Fish *f = &fish[i];
        const Sp *s = &SPECIES[f->sp];
        switch (f->st) {
            case F_SWIM:
                f->timer -= dt;
                if (f->timer <= 0) new_target(f);
                swim_to(f, f->tx, f->ty, s->spd * 0.55f, dt);
                break;
            case F_SEEK: {
                if (G.st != GS_WET || G.hooked != i) { f->st = F_SWIM; f->timer = 0; if (G.hooked == i) G.hooked = -1; break; }
                swim_to(f, G.lx - f->dir * fish_u(f->len) * 0.45f, G.ly, s->spd * 1.5f, dt);
                float dx = f->x + f->dir * fish_u(f->len) * 0.45f - G.lx, dy = f->y - G.ly;
                f->timer -= dt;
                if (dx * dx + dy * dy < 2.6f) { f->st = F_NIB; f->nib = (int)(rnd() % 3); f->timer = frange(0.3f, 0.9f); }
                else if (f->timer <= 0) let_go(f, 0);
            } break;
            case F_NIB: {
                if (G.st != GS_WET || G.hooked != i) { f->st = F_SWIM; f->timer = 0; if (G.hooked == i) G.hooked = -1; break; }
                swim_to(f, G.lx - f->dir * fish_u(f->len) * 0.45f, G.ly, s->spd, dt);
                float dx = f->x - G.lx, dy = f->y - G.ly;
                if (dx * dx + dy * dy > 90) { f->st = F_SEEK; f->timer = 4; break; }
                f->timer -= dt;
                if (f->timer <= 0) {
                    if (f->nib > 0) {
                        f->nib--;
                        f->timer = frange(0.4f, 1.1f);
                        G.ly += 0.5f;
                        spawn(PA_BUBBLE, G.lx, G.ly, 0, -3, 1.0f, 0xd0f0ff);
                        spawn(PA_RING, G.lx, 0, 0, 0, 0.9f, 0xe8f6ff);
                    } else {
                        f->st = F_BITE;
                        G.st = GS_BITE;
                        G.bite_t = clampf(1.2f - 0.1f * s->rar + 0.04f * PL.gear[0], 0.65f, 1.4f);
                        G.ai_lag = frange(0.2f, G.bite_t * 1.15f);
                        spawn(PA_RING, G.lx, 0, 0, 0, 1.2f, 0xffffff);
                    }
                }
            } break;
            case F_BITE:
                G.ly = minf(G.ly + 3.5f * dt, depth_u(G.lx) - 0.8f);
                G.lx += sinf((float)g_time * 30) * dt * 3;
                f->x = G.lx - f->dir * fish_u(f->len) * 0.45f;
                f->y = G.ly;
                f->ph += dt * 14;
                break;
            case F_FLEE:
                swim_to(f, f->tx, f->ty, s->spd * 2.4f, dt);
                f->timer -= dt;
                if (f->timer <= 0) { f->st = F_SWIM; f->timer = 0; }
                break;
            default: break;
        }
    }
    /* does anything notice the lure? */
    if (G.st == GS_WET && G.hooked < 0 && G.ly > 0.6f) {
        G.int_t -= dt;
        G.wait_t += dt;
        if (G.int_t <= 0) {
            G.int_t = 0.4f;
            float lure = GEAR_LURE[PL.gear[3]], bd = 1e9f;
            int best = -1;
            float R = (9 + 5 * lure) * (G.twitch > 0 ? 1.5f : 1.0f) + minf(12, G.wait_t * 0.5f);
            for (int i = 0; i < nfish; i++) {
                Fish *f = &fish[i];
                if (f->st != F_SWIM) continue;
                const Sp *s = &SPECIES[f->sp];
                float dx = f->x - G.lx, dy = (f->y - G.ly) * 1.6f, d = sqrtf(dx * dx + dy * dy);
                if (d > R) continue;
                float p = (0.14f + (G.twitch > 0 ? 0.22f : 0) + minf(0.4f, G.wait_t * 0.035f)) * (0.35f + 0.65f * activity(s)) * (s->rar == 4 ? 0.5f : 1.0f);
                if (frand() < p && d < bd) { bd = d; best = i; }
            }
            if (best >= 0) { fish[best].st = F_SEEK; fish[best].timer = frange(5, 9); G.hooked = best; }
        }
    }
    /* slowly rotate the population off screen so it follows the time of day */
    G.pop_t -= dt;
    if (G.pop_t <= 0) {
        G.pop_t = 2.5f;
        float mid = (cam + W * 0.5f) / U, half = W * 0.5f / U + 25;
        if (nfish > 0) {
            int j = (int)(rnd() % (u32)nfish);
            if (fish[j].st == F_SWIM && fabsf(fish[j].x - mid) > half) remove_fish(j);
        }
        for (int tries = 0; nfish < 30 && tries < 6; tries++) {
            float x = frange(10, WORLD_U - 10);
            if (fabsf(x - mid) > half) spawn_group(x);
        }
    }
}

/* where the lure would land for a given power */
static void cast_plan(float power, float *tx, float *ty, float *land) {
    float bob = sinf((float)g_time * 1.3f) * 0.3f;
    *tx = boat_x + boat_dir * (5.4f * BS + cosf(0.75f) * 15 * BS);
    *ty = -5.0f * BS + bob - sinf(0.75f) * 15 * BS;
    float maxc = minf(GEAR_CAST[PL.gear[0]], 0.58f * W / U);
    *land = clampf(*tx + boat_dir * (0.16f + 0.84f * power) * maxc, 6, WORLD_U - 6);
}

#define CAST_G 150.0f
static void do_cast(void) {
    float tx, ty, land;
    cast_plan(G.power, &tx, &ty, &land);
    /* projectile: x(t) = x0 + vx t, y(t) = y0 + vy t + g t^2 / 2, landing at t = Tf */
    float Tf = 0.55f + 0.40f * G.power;
    G.lx = tx; G.ly = ty;
    G.lvx = (land - tx) / Tf;
    G.lvy = -ty / Tf - 0.5f * CAST_G * Tf;
    G.st = GS_FLY;
    G.cast_anim = 1;
    G.retrieve = 0;
    G.hooked = -1;
    G.wait_t = 0; G.twitch = 0; G.reel_t = 0;
    float dep = depth_u(land);
    G.ai_goal = frange(0.25f, 0.92f) * dep;
}

static void lose_fish(const char *msg) {
    if (G.hooked >= 0) let_go(&fish[G.hooked], 1);
    G.st = GS_READY;
    G.ai_t = frange(1.5f, 3.0f);
    toast(UI_RED, "%s", msg);
}

static void hook_fish(void) {
    Fish *f = &fish[G.hooked];
    const Sp *s = &SPECIES[f->sp];
    float fr = (f->len - s->lmin) / (s->lmax - s->lmin);
    f->st = F_HOOK;
    G.f_str = s->fight * (0.7f + 0.6f * fr);
    G.stam0 = G.stamina = 2.2f + G.f_str * 3.2f;
    G.tension = 0.35f;
    G.surge = 1; G.surge_seen = 1;
    G.surge_t = frange(0.6f, 1.1f);
    G.snap_t = G.slack_t = G.reel_t = 0;
    G.ai_lag = 0.2f;
    G.st = GS_FIGHT;
    spawn(PA_RING, G.lx, 0, 0, 0, 1.2f, 0xffffff);
    toast(UI_GOLD, "Fish on!");
}

static void land_fish(void) {
    Fish *f = &fish[G.hooked];
    const Sp *s = &SPECIES[f->sp];
    float fr = (f->len - s->lmin) / (s->lmax - s->lmin);
    float wt = s->wa * powf(f->len, s->wb) / 1000.0f * frange(0.93f, 1.07f);
    int val = (int)(s->val * (0.6f + 1.1f * fr * fr) + 0.5f);
    if (val < 1) val = 1;
    G.c_sp = f->sp; G.c_len = f->len; G.c_wt = wt; G.c_val = val; G.c_seed = f->seed;
    G.c_new = PL.caught[f->sp] == 0;
    G.c_rec = f->len > PL.best[f->sp];
    PL.caught[f->sp]++;
    if (G.c_rec) PL.best[f->sp] = f->len;
    PL.coins += val;
    PL.total++;
    G.session_n++; G.session_coins += val;
    if (g_logn < 24) { g_log[g_logn].sp = (u8)f->sp; g_log[g_logn].isnew = (u8)G.c_new; g_log[g_logn].len = f->len; g_logn++; }
    splash(f->x, 1.0f);
    for (int i = 0; i < 14; i++) spawn(PA_SPARK, f->x + frange(-3, 3), -frange(2, 9), frange(-4, 4), -frange(2, 9), frange(0.6f, 1.4f), RAR_COL[s->rar]);
    remove_fish(G.hooked);
    G.hooked = -1;
    G.bark_t = 2.2f;
    if (G.idle && !G.c_new && s->rar < 3) {
        toast(RAR_COL[s->rar], "%s  %.0f cm  %.2f kg  +%d%s", s->name, G.c_len, G.c_wt, val, G.c_rec ? "  new record" : "");
        G.st = GS_READY;
        G.ai_t = frange(1.6f, 3.2f);
    } else { G.st = GS_CARD; G.card_t = 0; }
    save_game();
}

static void fight_update(float dt, float tipx) {
    Fish *f = &fish[G.hooked];
    const Sp *s = &SPECIES[f->sp];
    float ratio = G.f_str / GEAR_LINE[PL.gear[2]];
    float rodk = 1.0f - 0.06f * PL.gear[0];
    G.surge_t -= dt;
    if (G.surge_t <= 0) {
        if (G.stamina <= 0) { G.surge = 0; G.surge_t = 1; }
        else {
            G.surge = !G.surge;
            G.surge_t = G.surge ? frange(0.7f, 1.3f) + 0.5f * minf(1.2f, ratio) : frange(1.1f, 2.1f) / (0.7f + 0.5f * minf(1.5f, ratio));
        }
    }
    if (G.idle) {       /* the angler on autopilot reacts a beat late, like a person would */
        G.ai_lag -= dt;
        if (G.ai_lag <= 0) { G.surge_seen = G.surge; G.ai_lag = 0.24f; }
        if ((!G.surge_seen && G.tension < 0.8f) || G.tension < 0.34f) G.reel_t = 0.12f;
    }
    int reel = G.reel_t > 0;
    G.reel_t -= dt;
    /* tension relaxes toward a target set by what both ends of the line are doing: dT/dt = (T* - T) / tau */
    float target = (reel ? 0.42f : 0.06f) + (G.surge ? (reel ? 0.35f + 0.45f * ratio * rodk : 0.12f + 0.12f * ratio) : (reel ? 0.10f * ratio : 0));
    G.tension += (target - G.tension) * minf(1, dt * 3.2f);
    float dx = f->x - tipx, sg = dx >= 0 ? 1.0f : -1.0f, dist = fabsf(dx);
    float reelv = GEAR_REEL[PL.gear[1]] * 0.75f / (0.6f + 0.5f * minf(2, ratio));
    float dep = depth_u(f->x);
    if (G.surge) {
        f->x += sg * s->spd * (reel ? 0.35f : 1.3f) * dt;
        float py = clampf(lerpf(s->d0, s->d1, 0.6f) * dep, 3, maxf(3, dep - 1.5f));
        f->y += (py - f->y) * minf(1, dt * 1.3f);
        f->dir = sg > 0 ? 1 : -1;
    } else if (reel) {
        f->x -= sg * reelv * dt;
        f->y += (1.6f - f->y) * minf(1, dt * (0.35f + 2.0f / (dist + 3)));
        f->dir = sg > 0 ? -1 : 1;
    }
    f->x = clampf(f->x, 4, WORLD_U - 4);
    f->y = clampf(f->y, 1.2f, maxf(1.4f, dep - 1.0f));
    f->ph += dt * (G.surge ? 17 : 8);
    f->vx = f->vy = 0;
    G.lx = f->x + f->dir * fish_u(f->len) * 0.46f;
    G.ly = f->y;
    if (frand() < dt * 3) spawn(PA_BUBBLE, f->x + frange(-1, 1), f->y, 0, -frange(2, 4), 1.2f, 0xd0f0ff);
    if (G.tension > 0.30f && G.tension < 0.92f && G.stamina > 0) G.stamina -= dt * (0.45f + G.tension);
    if (G.tension >= 1.0f) { G.snap_t += dt; if (G.snap_t > 0.32f) { lose_fish("The line snapped."); return; } }
    else G.snap_t = maxf(0, G.snap_t - dt * 0.5f);
    if (G.surge && G.tension < 0.15f) { G.slack_t += dt; if (G.slack_t > 2.6f) { lose_fish("It shook the hook."); return; } }
    else G.slack_t = maxf(0, G.slack_t - dt);
    if (dist > GEAR_CAST[PL.gear[0]] * 1.5f + 25) { lose_fish("It ran out all your line."); return; }
    if (dist < 5.5f && f->y < 3.4f) land_fish();
}

static void set_idle(int on) {
    G.idle = on;
    G.ai_t = 0.6f;
    toast(UI_GREEN, on ? "Auto-fishing. Sit back." : "The rod is yours.");
}

static void game_key(int k) {
    if (k == ' ' || k == K_UP) {
        if (G.idle && G.st != GS_CARD) { set_idle(0); return; }
        switch (G.st) {
            case GS_READY: if (k == ' ') { G.st = GS_AIM; G.aim_t = 0; G.power = 0; } break;
            case GS_AIM: if (k == ' ') do_cast(); break;
            case GS_WET: G.reel_t = 0.16f; G.twitch = 1.0f; break;
            case GS_BITE: hook_fish(); break;
            case GS_FIGHT: G.reel_t = 0.16f; break;
            case GS_CARD: if (G.card_t > 0.35f) { G.st = GS_READY; G.ai_t = 1.2f; } break;
            default: break;
        }
    } else if (k == K_LEFT || k == 'a') { if (G.st <= GS_AIM) { G.mvl = 0.24f; G.mvr = 0; if (G.st == GS_READY) boat_dir = -1; } }
    else if (k == K_RIGHT || k == 'd') { if (G.st <= GS_AIM) { G.mvr = 0.24f; G.mvl = 0; if (G.st == GS_READY) boat_dir = 1; } }
    else if (k == K_ESC || k == 'r' || k == K_DOWN) {
        if (G.st == GS_AIM) G.st = GS_READY;
        else if (G.st == GS_WET) G.retrieve = 1;
        else if (G.st == GS_CARD) { G.st = GS_READY; G.ai_t = 1.2f; }
    } else if (k == K_ENTER) { if (G.st == GS_CARD && G.card_t > 0.35f) { G.st = GS_READY; G.ai_t = 1.2f; } }
    else if (k == 'i') set_idle(!G.idle);
}

static void game_update(float dt) {
    float hx, hy, tipx, tipy;
    rod_geom(&hx, &hy, &tipx, &tipy);
    /* boat */
    float want = ((G.mvr > 0) - (G.mvl > 0)) * 17.0f;
    if (G.st > GS_AIM) want = 0;
    G.mvl -= dt; G.mvr -= dt;
    boat_vx += (want - boat_vx) * minf(1, dt * 3.0f);
    boat_x = clampf(boat_x + boat_vx * dt, 14, WORLD_U - 14);
    if (G.cast_anim > 0) G.cast_anim -= dt * 3.2f;
    if (G.bark_t > 0) G.bark_t -= dt;
    if (G.toast_t > 0) G.toast_t -= dt;
    if (G.twitch > 0) G.twitch -= dt;

    switch (G.st) {
        case GS_READY:
            if (G.idle) { G.ai_t -= dt; if (G.ai_t <= 0) { G.st = GS_AIM; G.aim_t = 0; G.power = 0; G.ai_lag = frange(0.30f, 0.98f); } }
            break;
        case GS_AIM:
            G.aim_t += dt;
            G.power = 0.5f - 0.5f * cosf(G.aim_t * PI * 1.25f);
            if (G.idle && G.aim_t < 0.8f && G.power >= G.ai_lag) do_cast();
            else if (G.idle && G.aim_t > 1.0f) do_cast();
            break;
        case GS_FLY:
            G.lvy += CAST_G * dt;
            G.lx += G.lvx * dt;
            G.ly += G.lvy * dt;
            if (G.ly >= 0) {
                splash(G.lx, 0.5f + 0.5f * G.power);
                G.st = GS_WET; G.ly = 0.3f; G.lvy = 4; G.int_t = 0.7f; G.wait_t = 0; G.ai_t = 1.5f;
            }
            break;
        case GS_WET: {
            if (G.idle) {
                G.ai_t -= dt;
                if (G.ai_t <= 0) { if (G.ly > G.ai_goal || frand() < 0.3f) { G.reel_t = frange(0.25f, 0.6f); G.twitch = 1; } G.ai_t = frange(0.9f, 2.4f); }
                if (G.wait_t > 20) G.retrieve = 1;
            }
            int reeling = G.reel_t > 0 || G.retrieve;
            G.reel_t -= dt;
            if (reeling) {
                float dx = tipx - G.lx, dy = -0.5f - G.ly, d = sqrtf(dx * dx + dy * dy) + 0.001f;
                float sp = GEAR_REEL[PL.gear[1]] * (G.retrieve ? 2.0f : 1.0f);
                G.lx += dx / d * sp * dt;
                G.ly += dy / d * sp * dt;
                G.lvy = 0;
            } else {
                G.lvy += (5.0f - G.lvy) * minf(1, dt * 2);       /* sinks at its terminal speed */
                G.ly += G.lvy * dt;
            }
            float dep = depth_u(G.lx) - 0.6f;
            if (G.ly > dep) { G.ly = dep; G.lvy = 0; }
            if (G.ly < 0.3f) G.ly = 0.3f;
            if (G.ly < 1.2f && fabsf(G.lx - tipx) < 5.5f) {
                if (G.hooked >= 0) let_go(&fish[G.hooked], 0);
                G.st = GS_READY;
                G.ai_t = frange(1.0f, 2.4f);
            }
        } break;
        case GS_BITE:
            G.bite_t -= dt;
            if (G.idle) { G.ai_lag -= dt; if (G.ai_lag <= 0 && G.bite_t > 0) { hook_fish(); break; } }
            if (G.bite_t <= 0) {
                if (G.hooked >= 0) let_go(&fish[G.hooked], 1);
                G.st = GS_WET;
                G.wait_t = 0;
                toast(UI_DIM, "Too slow. It spat the lure.");
            }
            break;
        case GS_FIGHT:
            if (G.hooked < 0) { G.st = GS_READY; break; }
            fight_update(dt, tipx);
            break;
        case GS_CARD:
            G.card_t += dt;
            if (G.idle && G.card_t > 5.0f) { G.st = GS_READY; G.ai_t = 1.5f; }
            break;
    }
    fish_update(dt);
    parts_update(dt);

    /* camera looks ahead of the boat, in the direction it faces */
    float ct = boat_x * U - W * (0.5f - 0.15f * boat_dir);
    cam += (ct - cam) * minf(1, dt * 2.0f);
    cam = clampf(cam, 0, maxf(0, WORLD_U * U - W));
    int ci = (int)cam;
    if (ci != cami) { cami = ci; g_static_dirty = 1; }

    /* in a short window the water column does not fit: follow the lure down, come back up after */
    float want_y = 0;
    if (G.st == GS_WET || G.st == GS_BITE || G.st == GS_FIGHT) want_y = clampf(base_yh + band_px + (G.ly + 8) * U - H, 0, camy_max);
    camy += (want_y - camy) * minf(1, dt * 2.5f);
    ci = (int)(camy + 0.5f);
    if (ci != camyi) { camyi = ci; yh = base_yh - camyi; yw = yh + band_px; g_static_dirty = 1; }
}

static void travel(int loc) {
    PL.loc = loc;
    boat_x = WORLD_U * 0.5f;
    boat_vx = 0;
    cam = clampf(boat_x * U - W * 0.5f, 0, maxf(0, WORLD_U * U - W));
    cami = (int)cam;
    G.st = GS_READY;
    G.ai_t = 2;
    populate();
    g_static_dirty = 1;
    toast(UI_CYAN, "%s", LOCS[loc].name);
}

/* ------------------------------------------------------------------- save */
/* The host owns the file; the engine only writes and reads its text. */

static char g_savebuf[6144];

static const char *save_text(void) {
    int n = snprintf(g_savebuf, sizeof g_savebuf, "gone-fishing 1\ncoins %d\ngear %d %d %d %d\nloc %d\nunlocked %d %d %d %d\nlook %d %d\ntotal %d\n", PL.coins, PL.gear[0],
                     PL.gear[1], PL.gear[2], PL.gear[3], PL.loc, PL.unlocked[0], PL.unlocked[1], PL.unlocked[2], PL.unlocked[3], g_style, g_ramp, PL.total);
    for (int i = 0; i < NSP && n < (int)sizeof g_savebuf - 96; i++)
        if (PL.caught[i]) n += snprintf(g_savebuf + n, sizeof g_savebuf - (size_t)n, "fish %s|%d|%.1f\n", SPECIES[i].name, PL.caught[i], PL.best[i]);
    return g_savebuf;
}

static void load_text(char *text) {
    memset(&PL, 0, sizeof PL);
    PL.unlocked[0] = 1;
    for (char *line = text; line && *line;) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = 0;
        int a, b, c, d;
        if (sscanf(line, "coins %d", &a) == 1) PL.coins = a < 0 ? 0 : a;
        else if (sscanf(line, "gear %d %d %d %d", &a, &b, &c, &d) == 4) { PL.gear[0] = clampi(a, 0, 4); PL.gear[1] = clampi(b, 0, 4); PL.gear[2] = clampi(c, 0, 4); PL.gear[3] = clampi(d, 0, 4); }
        else if (sscanf(line, "loc %d", &a) == 1) PL.loc = clampi(a, 0, NLOC - 1);
        else if (sscanf(line, "unlocked %d %d %d %d", &a, &b, &c, &d) == 4) { PL.unlocked[1] = (u8)!!b; PL.unlocked[2] = (u8)!!c; PL.unlocked[3] = (u8)!!d; }
        else if (sscanf(line, "look %d %d", &a, &b) == 2) { g_style = clampi(a, 0, ST_N - 1); g_ramp = clampi(b, 0, NRAMP - 1); }
        else if (sscanf(line, "total %d", &a) == 1) PL.total = a < 0 ? 0 : a;
        else if (!strncmp(line, "fish ", 5)) {
            char *n = line + 5, *bar = strchr(n, '|');
            if (bar) {
                *bar = 0;
                float best = 0;
                int cnt = 0;
                if (sscanf(bar + 1, "%d|%f", &cnt, &best) >= 1)
                    for (int i = 0; i < NSP; i++)
                        if (!strcmp(SPECIES[i].name, n)) { PL.caught[i] = cnt < 0 ? 0 : cnt; PL.best[i] = best; }
            }
        }
        line = nl ? nl + 1 : 0;
    }
    if (!PL.unlocked[PL.loc]) PL.loc = 0;
}
