# Measures how much ink each ASCII glyph puts into a 2x4 grid of its cell (DejaVu Sans Mono),
# and writes a C table used by the shape-matching ASCII renderer.
from PIL import Image, ImageDraw, ImageFont
import numpy as np
chars = " .'`^\",:;-_~=+*!|/\\()[]{}<>iltrcvoxzunsaeYJCLTVXZ0OQ#MW&8%B@$"
f = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", 66)
asc, desc = f.getmetrics()
cw = int(round(f.getlength("M"))); ch = asc + desc
rows = []
for c in chars:
    im = Image.new("L", (cw, ch), 0)
    ImageDraw.Draw(im).text((0, 0), c, fill=255, font=f)
    a = np.asarray(im, dtype=np.float32) / 255.0
    v = [a[int(j*ch/4):int((j+1)*ch/4), int(i*cw/2):int((i+1)*cw/2)].mean() for j in range(4) for i in range(2)]
    rows.append(v)
m = np.array(rows); m = m / np.quantile(m[m > 0], 0.97); m = np.clip(m, 0, 1)
with open("src/15_glyphs.c", "w") as o:
    o.write("/* ink coverage of each glyph in a 2x4 grid of its cell (rows top to bottom), 0..255 */\n")
    o.write("#define NGLY %d\n" % len(chars))
    o.write("static const char GLYCH[NGLY+1] = \"%s\";\n" % chars.replace("\\", "\\\\").replace('"', '\\"'))
    o.write("static const u8 GLY[NGLY][8] = {\n")
    for r in m: o.write("  {" + ",".join("%3d" % int(round(x*255)) for x in r) + "},\n")
    o.write("};\n")
print(len(chars), "glyphs", cw, ch); print(open("src/15_glyphs.c").read()[:700])
