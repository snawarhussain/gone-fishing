
/* ============================================================= primitives */

static inline void P(int x, int y, u32 c) {
    if ((unsigned)x < (unsigned)W && (unsigned)y < (unsigned)H) T[y * W + x] = c;
}
static inline void PA(int x, int y, u32 c, int a) {
    if ((unsigned)x < (unsigned)W && (unsigned)y < (unsigned)H) { u32 *p = &T[y * W + x]; *p = mixi(*p, c, a); }
}
static inline void PADD(int x, int y, u32 c) {
    if ((unsigned)x < (unsigned)W && (unsigned)y < (unsigned)H) { u32 *p = &T[y * W + x]; *p = addc(*p, c); }
}

static void rect(float x0, float y0, float x1, float y1, u32 c, int a) {
    if (x0 > x1) { float t = x0; x0 = x1; x1 = t; }
    int ix0 = clampi((int)lroundf(x0), 0, W), ix1 = clampi((int)lroundf(x1), 0, W);
    int iy0 = clampi((int)lroundf(y0), 0, H), iy1 = clampi((int)lroundf(y1), 0, H);
    if (ix1 == ix0 && x1 - x0 > 0.3f && ix1 < W) ix1++;
    if (iy1 == iy0 && y1 - y0 > 0.3f && iy1 < H) iy1++;
    for (int y = iy0; y < iy1; y++) {
        u32 *p = T + y * W;
        if (a >= 256) for (int x = ix0; x < ix1; x++) p[x] = c;
        else for (int x = ix0; x < ix1; x++) p[x] = mixi(p[x], c, a);
    }
}

/* filled circle with a soft one-pixel edge */
static void disc(float cx, float cy, float r, u32 c, int a) {
    int x0 = (int)floorf(cx - r - 1), x1 = (int)ceilf(cx + r + 1);
    int y0 = (int)floorf(cy - r - 1), y1 = (int)ceilf(cy + r + 1);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            float d = r - sqrtf(dx * dx + dy * dy) + 0.5f;
            if (d > 0) PA(x, y, c, (int)(minf(d, 1) * a));
        }
}

static void ellipse(float cx, float cy, float rx, float ry, u32 c, int a) {
    int x0 = (int)floorf(cx - rx), x1 = (int)ceilf(cx + rx);
    int y0 = (int)floorf(cy - ry), y1 = (int)ceilf(cy + ry);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            float dx = (x + 0.5f - cx) / rx, dy = (y + 0.5f - cy) / ry;
            float d = (1 - (dx * dx + dy * dy)) * minf(rx, ry) * 0.5f + 0.5f;
            if (d > 0) PA(x, y, c, (int)(minf(d, 1) * a));
        }
}

/* line with round caps, width w, soft edge */
static void seg(float x0, float y0, float x1, float y1, float w, u32 c, int a) {
    float dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy;
    if (len2 > 28 * 28) {
        float mx = (x0 + x1) * 0.5f, my = (y0 + y1) * 0.5f;
        seg(x0, y0, mx, my, w, c, a);
        seg(mx, my, x1, y1, w, c, a);
        return;
    }
    float r = w * 0.5f;
    int bx0 = (int)floorf(minf(x0, x1) - r - 1), bx1 = (int)ceilf(maxf(x0, x1) + r + 1);
    int by0 = (int)floorf(minf(y0, y1) - r - 1), by1 = (int)ceilf(maxf(y0, y1) + r + 1);
    float inv = len2 > 1e-6f ? 1 / len2 : 0;
    for (int y = by0; y <= by1; y++)
        for (int x = bx0; x <= bx1; x++) {
            float px = x + 0.5f - x0, py = y + 0.5f - y0;
            float t = clampf((px * dx + py * dy) * inv, 0, 1);
            float ex = px - dx * t, ey = py - dy * t;
            float d = r - sqrtf(ex * ex + ey * ey) + 0.5f;
            if (d > 0) PA(x, y, c, (int)(minf(d, 1) * a));
        }
}

static void tri(float ax, float ay, float bx, float by, float cx, float cy, u32 c, int a) {
    int x0 = clampi((int)floorf(minf(ax, minf(bx, cx))), 0, W - 1), x1 = clampi((int)ceilf(maxf(ax, maxf(bx, cx))), 0, W - 1);
    int y0 = clampi((int)floorf(minf(ay, minf(by, cy))), 0, H - 1), y1 = clampi((int)ceilf(maxf(ay, maxf(by, cy))), 0, H - 1);
    float area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    if (fabsf(area) < 1e-4f) return;
    float s = area > 0 ? 1.0f : -1.0f;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float e0 = ((bx - ax) * (py - ay) - (by - ay) * (px - ax)) * s;
            float e1 = ((cx - bx) * (py - by) - (cy - by) * (px - bx)) * s;
            float e2 = ((ax - cx) * (py - cy) - (ay - cy) * (px - cx)) * s;
            if (e0 >= -0.01f && e1 >= -0.01f && e2 >= -0.01f) { u32 *p = &T[y * W + x]; *p = a >= 256 ? c : mixi(*p, c, a); }
        }
}

/* additive radial glow, falloff (1 - d^2/r^2)^2 */
static void glow(float cx, float cy, float r, u32 c, float k) {
    int x0 = clampi((int)(cx - r), 0, W - 1), x1 = clampi((int)(cx + r), 0, W - 1);
    int y0 = clampi((int)(cy - r), 0, H - 1), y1 = clampi((int)(cy + r), 0, H - 1);
    float ir2 = 1 / (r * r);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            float f = 1 - (dx * dx + dy * dy) * ir2;
            if (f <= 0) continue;
            f = minf(f * f * k, 1);
            u32 *p = &T[y * W + x];
            *p = addc(*p, RGB((int)(CR(c) * f), (int)(CG(c) * f), (int)(CB(c) * f)));
        }
}
