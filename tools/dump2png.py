"""Render an EmberWriter screen dump (raw CGA text memory) as a PNG,
the way the PG 710's two-tone LCD shows it: colour 0 (and 8 as background)
is blank, everything else is ink. Usage: dump2png.py in.bin out.png [monitor]"""
import sys
from PIL import Image, ImageDraw, ImageFont

src, dst = sys.argv[1], sys.argv[2]
monitor = len(sys.argv) > 3
data = open(src, "rb").read()
cols = 80 if len(data) >= 4000 else 40
CW, CH = (9, 16) if cols == 80 else (18, 16)
BLANK, INK = (200, 205, 184), (40, 44, 36)
CGA = [(0,0,0),(0,0,170),(0,170,0),(0,170,170),(170,0,0),(170,0,170),(170,85,0),(170,170,170),
       (85,85,85),(85,85,255),(85,255,85),(85,255,255),(255,85,85),(255,85,255),(255,255,85),(255,255,255)]
font = ImageFont.truetype("/usr/share/fonts/liberation-mono-fonts/LiberationMono-Regular.ttf", 14 if cols == 80 else 14)
img = Image.new("RGB", (cols * CW, 25 * CH), BLANK)
d = ImageDraw.Draw(img)

def colour(i, bg):
    if monitor: return CGA[i & (7 if bg else 15)]
    if bg: return BLANK if (i & 7) == 0 else INK
    return BLANK if i == 0 else INK

for r in range(25):
    for c in range(cols):
        o = (r * cols + c) * 2
        ch, at = data[o], data[o + 1]
        fg, bg = colour(at & 15, False), colour(at >> 4, True)
        x, y = c * CW, r * CH
        d.rectangle([x, y, x + CW - 1, y + CH - 1], fill=bg)
        if ch in (0xB0, 0xB1, 0xB2):                  # shades as dot patterns
            for py in range(CH):
                for px in range(CW):
                    on = {0xB0: (px % 2 == 0 and py % 4 == 0) or (px % 2 == 1 and py % 4 == 2),
                          0xB1: (px + py) % 2 == 0,
                          0xB2: not ((px % 2 == 0 and py % 4 == 0) or (px % 2 == 1 and py % 4 == 2))}[ch]
                    if on: img.putpixel((x + px, y + py), fg)
        elif ch == 0xDB:
            d.rectangle([x, y, x + CW - 1, y + CH - 1], fill=fg)
        elif ch not in (0, 32):
            u = bytes([ch]).decode("cp437")
            if cols == 40:
                tmp = Image.new("RGB", (9, CH), bg); ImageDraw.Draw(tmp).text((0, 0), u, font=font, fill=fg)
                img.paste(tmp.resize((CW, CH)), (x, y))
            else:
                d.text((x, y), u, font=font, fill=fg)
img.save(dst)
