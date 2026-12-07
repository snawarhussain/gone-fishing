
/* ============================================================ cell output */

typedef struct { u32 fg, bg; u16 ch; u8 kind, pat; } Cell;
enum { CK_GLYPH = 0, CK_BLOCK = 1 };

/* quadrant glyphs indexed by a 4-bit mask: 1 = upper left, 2 = upper right, 4 = lower left, 8 = lower right */
static const u16 QUAD[16] = { ' ',    0x2598, 0x259D, 0x2580, 0x2596, 0x258C, 0x259E, 0x259B,
                              0x2597, 0x259A, 0x2590, 0x259C, 0x2584, 0x2599, 0x259F, 0x2588 };

static Cell *cells, *prevc;
static char *ob;
static size_t obn, obcap;
static char DEC[256][4];
static u8 DECN[256];
static u32 cur_fg = 0xFFFFFFFF, cur_bg = 0xFFFFFFFF;
static int g_row_off = 0;   /* terminal row of the picture's first row: the game can sit below your shell history */
static int g_inline = 0;    /* 1: never clear the screen, only repaint our own rows */

static inline void ob_s(const char *s, size_t n) { memcpy(ob + obn, s, n); obn += n; }
#define OB_LIT(s) ob_s(s, sizeof(s) - 1)
static inline void ob_num(int v) { memcpy(ob + obn, DEC[v], 4); obn += DECN[v]; }
static inline void ob_int(int v) {
    if (v < 256) { ob_num(v); return; }
    char t[12]; int n = 0;
    while (v) { t[n++] = (char)('0' + v % 10); v /= 10; }
    while (n) ob[obn++] = t[--n];
}
static inline void ob_utf8(u32 c) {
    if (c < 0x80) ob[obn++] = (char)c;
    else if (c < 0x800) { ob[obn++] = (char)(0xC0 | (c >> 6)); ob[obn++] = (char)(0x80 | (c & 63)); }
    else { ob[obn++] = (char)(0xE0 | (c >> 12)); ob[obn++] = (char)(0x80 | ((c >> 6) & 63)); ob[obn++] = (char)(0x80 | (c & 63)); }
}

static inline void ob_rgb(u32 c) { ob_num(CR(c)); ob[obn++] = ';'; ob_num(CG(c)); ob[obn++] = ';'; ob_num(CB(c)); }

static inline void set_colors(int nf, u32 fg, int nb, u32 bg) {
    if (!nf && !nb) return;
    ob[obn++] = 0x1b; ob[obn++] = '[';
    if (nf) {
        if (g_tc) { OB_LIT("38;2;"); ob_rgb(fg); } else { OB_LIT("38;5;"); ob_num((int)fg & 255); }
        cur_fg = fg;
    }
    if (nb) {
        if (nf) ob[obn++] = ';';
        if (g_tc) { OB_LIT("48;2;"); ob_rgb(bg); } else { OB_LIT("48;5;"); ob_num((int)bg & 255); }
        cur_bg = bg;
    }
    ob[obn++] = 'm';
}

/*
 * Encode the frame into the output buffer. A cell is skipped when it equals what the terminal already
 * shows. Block cells have two equivalent encodings (glyph + colours, or the
 * inverse glyph with the colours swapped); the one that needs fewer colour
 * changes given the current SGR state is chosen, which roughly halves the
 * escape bytes along horizontal runs.
 */
static void present(void) {
    int cx = -1, cy = -1;
    OB_LIT("\x1b[?2026h");
    if (g_force) {
        if (g_inline) OB_LIT("\x1b[0m"); else OB_LIT("\x1b[0m\x1b[2J");
        cur_fg = cur_bg = 0xFFFFFFFF;
        for (int i = 0; i < COLS * ROWS; i++) prevc[i].ch = 0xFFFF;
        g_force = 0;
    }
    for (int y = 0; y < ROWS; y++) {
        Cell *c = cells + y * COLS, *o = prevc + y * COLS;
        for (int x = 0; x < COLS; x++) {
            if (c[x].fg == o[x].fg && c[x].bg == o[x].bg && c[x].ch == o[x].ch) continue;
            if (cy != y) { OB_LIT("\x1b["); ob_int(y + 1 + g_row_off); ob[obn++] = ';'; ob_int(x + 1); ob[obn++] = 'H'; }
            else if (cx != x) {
                OB_LIT("\x1b[");
                if (x - cx > 1) ob_int(x - cx);
                ob[obn++] = 'C';
            }
            u32 fg = c[x].fg, bg = c[x].bg, ch = c[x].ch;
            if (c[x].kind == CK_BLOCK) {
                int pat = c[x].pat;
                if (pat == 0) {
                    if (bg != cur_bg && bg == cur_fg) ch = 0x2588;        /* full block in the current fg */
                    else set_colors(0, 0, bg != cur_bg, bg);
                } else {
                    int ca = (fg != cur_fg) + (bg != cur_bg), cb = (bg != cur_fg) + (fg != cur_bg);
                    if (cb < ca) { ch = QUAD[15 - pat]; set_colors(bg != cur_fg, bg, fg != cur_bg, fg); }
                    else set_colors(fg != cur_fg, fg, bg != cur_bg, bg);
                }
            } else if (ch == ' ') set_colors(0, 0, bg != cur_bg, bg);
            else set_colors(fg != cur_fg, fg, bg != cur_bg, bg);
            ob_utf8(ch);
            o[x] = c[x];
            cx = x + 1; cy = y;
        }
    }
    OB_LIT("\x1b[?2026l");
}

static void term_init_tables(void) {
    for (int i = 0; i < 256; i++) {
        int n = 0;
        if (i >= 100) DEC[i][n++] = (char)('0' + i / 100);
        if (i >= 10) DEC[i][n++] = (char)('0' + (i / 10) % 10);
        DEC[i][n++] = (char)('0' + i % 10);
        DECN[i] = (u8)n;
    }
}

/* ------------------------------------------------------------------ input */

enum { K_UP = 1000, K_DOWN, K_LEFT, K_RIGHT, K_BTAB, K_ESC = 27, K_ENTER = 13, K_TAB = 9 };
