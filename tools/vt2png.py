#!/usr/bin/env python3
"""Replay a recorded terminal byte stream and draw the final screen as a PNG.

Understands exactly what stillwater emits: CUP, CUF, SGR 38/48 (2;r;g;b and 5;n), ED 2, and UTF-8 text.
Block and braille glyphs are drawn geometrically so the picture does not depend on font metrics.
usage: vt2png.py stream.bin COLSxROWS out.png [cell_w]
"""
import re, sys
from PIL import Image, ImageDraw, ImageFont

data = open(sys.argv[1], "rb").read().decode("utf-8", "replace")
cols, rows = map(int, sys.argv[2].split("x"))
out = sys.argv[3]
cw = int(sys.argv[4]) if len(sys.argv) > 4 else 8
chh = cw * 2

def x256(n):
    if n < 16:
        base = [(0,0,0),(128,0,0),(0,128,0),(128,128,0),(0,0,128),(128,0,128),(0,128,128),(192,192,192),
                (128,128,128),(255,0,0),(0,255,0),(255,255,0),(0,0,255),(255,0,255),(0,255,255),(255,255,255)]
        return base[n]
    if n < 232:
        n -= 16; lv = [0, 95, 135, 175, 215, 255]
        return (lv[n // 36], lv[(n // 6) % 6], lv[n % 6])
    v = 8 + (n - 232) * 10
    return (v, v, v)

grid = [[(" ", (200, 200, 200), (0, 0, 0)) for _ in range(cols)] for _ in range(rows)]
fg, bg = (200, 200, 200), (0, 0, 0)
cx = cy = 0
unknown = set()
i = 0
tok = re.compile(r"\x1b\[([?0-9;]*)([A-Za-z])")
while i < len(data):
    c = data[i]
    if c == "\x1b":
        m = tok.match(data, i)
        if not m:
            i += 1; continue
        args, fin = m.group(1), m.group(2)
        i = m.end()
        if args.startswith("?"):
            continue
        p = [int(a) if a else 0 for a in args.split(";")] if args else []
        if fin == "H":
            cy = (p[0] if len(p) > 0 and p[0] else 1) - 1; cx = (p[1] if len(p) > 1 and p[1] else 1) - 1
        elif fin == "C":
            cx += p[0] if p and p[0] else 1
        elif fin == "J":
            grid = [[(" ", fg, (0, 0, 0)) for _ in range(cols)] for _ in range(rows)]
        elif fin == "m":
            k = 0
            if not p: p = [0]
            while k < len(p):
                if p[k] == 0: fg, bg = (200, 200, 200), (0, 0, 0)
                elif p[k] in (38, 48):
                    if p[k + 1] == 2: col = tuple(p[k + 2:k + 5]); adv = 4
                    else: col = x256(p[k + 2]); adv = 2
                    if p[k] == 38: fg = col
                    else: bg = col
                    k += adv
                k += 1
        else:
            unknown.add(fin)
        continue
    if 0 <= cy < rows and 0 <= cx < cols:
        grid[cy][cx] = (c, fg, bg)
    else:
        unknown.add("oob")
    if cx < cols - 1 or True:
        cx += 1
    i += 1

img = Image.new("RGB", (cols * cw, rows * chh))
d = ImageDraw.Draw(img)
font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", int(cw * 1.66))
QUAD = {0x2598: 1, 0x259D: 2, 0x2580: 3, 0x2596: 4, 0x258C: 5, 0x259E: 6, 0x259B: 7, 0x2597: 8, 0x259A: 9, 0x2590: 10,
        0x259C: 11, 0x2584: 12, 0x2599: 13, 0x259F: 14, 0x2588: 15}
DOT = [(0, 0, 1), (0, 1, 2), (0, 2, 4), (1, 0, 8), (1, 1, 16), (1, 2, 32), (0, 3, 64), (1, 3, 128)]
for y in range(rows):
    for x in range(cols):
        ch, f, b = grid[y][x]
        x0, y0 = x * cw, y * chh
        d.rectangle([x0, y0, x0 + cw - 1, y0 + chh - 1], fill=b)
        o = ord(ch)
        if ch == " ":
            continue
        if o in QUAD:
            m = QUAD[o]; hw, hh = cw // 2, chh // 2
            for bit, (qx, qy) in zip((1, 2, 4, 8), ((0, 0), (1, 0), (0, 1), (1, 1))):
                if m & bit: d.rectangle([x0 + qx * hw, y0 + qy * hh, x0 + qx * hw + hw - 1, y0 + qy * hh + hh - 1], fill=f)
        elif 0x2800 <= o <= 0x28FF:
            bits = o - 0x2800; r = cw * 0.17
            for (dx, dy, bit) in DOT:
                if bits & bit:
                    px = x0 + cw * (0.27 + 0.46 * dx); py = y0 + chh * (0.14 + 0.24 * dy)
                    d.ellipse([px - r, py - r, px + r, py + r], fill=f)
        elif 0x2589 <= o <= 0x258F:
            frac = (0x2590 - o) / 8.0
            d.rectangle([x0, y0, x0 + max(1, int(cw * frac)) - 1, y0 + chh - 1], fill=f)
        else:
            d.text((x0, y0 - int(chh * 0.02)), ch, fill=f, font=font)
img.save(out)
if unknown: print("unhandled:", unknown)
