# Bakes two DejaVu faces into assets/font.bin (glyph table + 1024x1024 8-bit atlas). Needs Pillow.
import struct
from PIL import Image, ImageDraw, ImageFont
D = '/usr/share/fonts/truetype/dejavu/'
W = 1024
img = Image.new('L', (W, W), 0)
dr = ImageDraw.Draw(img)
x = y = 2; rowh = 0; out = b''
for path, size in ((D + 'DejaVuSans-Bold.ttf', 48), (D + 'DejaVuSerif-Bold.ttf', 84)):
    f = ImageFont.truetype(path, size)
    asc, desc = f.getmetrics()
    out += struct.pack('<ff', size, asc)
    for c in range(32, 127):
        ch = chr(c); l, t, r, b = f.getbbox(ch); w, h = r - l, b - t
        if x + w + 4 > W: x = 2; y += rowh + 4; rowh = 0
        dr.text((x - l, y - t), ch, font=f, fill=255)
        out += struct.pack('<7f', x, y, w, h, l, t, f.getlength(ch))
        x += w + 4; rowh = max(rowh, h)
assert y + rowh < W, 'atlas full'
open('assets/font.bin', 'wb').write(out + img.tobytes())
