"""Writes font_data.h: the screens' letters and icons as 16-level masks.

Run:  python make_fonts.py FONT_FOLDER      (needs Pillow)
FONT_FOLDER holds TitilliumWeb-Light/Regular/SemiBold/Bold.ttf (SIL Open Font License, see
fonts/OFL-TitilliumWeb.txt).
"""
import os
import sys
from PIL import Image, ImageDraw, ImageFont

FONTS = [  # id, weight, pixel size, characters
    ('LABEL', 'SemiBold', 13, 'all'), ('SMALL', 'Regular', 13, 'all'), ('KEY', 'Regular', 15, 'all'),
    ('NAME', 'SemiBold', 15, 'all'), ('BADGE', 'Bold', 13, 'ascii'), ('VALUE', 'Regular', 20, 'all'),
    ('VALUE_S', 'Regular', 17, 'all'), ('TRACK', 'Regular', 24, 'all'), ('NUMBER', 'Light', 26, 'ascii'),
    ('BIG', 'Light', 34, 'digits'), ('HUGE', 'Light', 46, 'digits'), ('IDLE', 'Light', 104, 'digits'),
    ('IDLE_M', 'Light', 58, 'digits'), ('IDLE_T', 'SemiBold', 34, 'all'),
]
SETS = {
    'digits': ' -.0123456789:',
    'ascii': ''.join(map(chr, range(32, 127))),
    'all': ''.join(map(chr, list(range(32, 127)) + list(range(161, 256)))),
}


def mask(w, h, draw):
    k = 4
    m = Image.new('L', (w * k, h * k), 0)
    draw(ImageDraw.Draw(m), k)
    return m.resize((w, h), Image.Resampling.LANCZOS)


def poly(*points):
    return lambda d, k: d.polygon([(x * k, y * k) for x, y in points], fill=255)


def check(d, k):
    d.line([(k, 6 * k), (5 * k, 10 * k), (12 * k, 2 * k)], fill=255, width=int(1.8 * k), joint='curve')


def clock(d, k):
    d.ellipse((0, 0, 18 * k - 1, 18 * k - 1), fill=255)
    d.line([(5 * k, 8 * k), (9 * k, 12 * k), (13 * k, 5 * k)], fill=0, width=int(2.2 * k), joint='curve')


def loop(d, k):
    d.rounded_rectangle((k, 3 * k, 19 * k, 13 * k), 5 * k, outline=255, width=int(1.6 * k))
    d.rectangle((9 * k, 10 * k, 14 * k, 15 * k), fill=0)
    d.polygon([(14 * k, 9 * k), (14 * k, 16 * k), (9 * k, 12.5 * k)], fill=255)


ICONS = [
    ('PLAY', mask(11, 13, poly((1, 0), (1, 12), (10, 6)))),
    ('DOT', mask(10, 10, lambda d, k: d.ellipse((k, k, 9 * k, 9 * k), fill=255))),
    ('CHECK', mask(13, 12, check)),
    ('CLOCK', mask(18, 18, clock)),
    ('LOOP', mask(20, 17, loop)),
    ('CAP', mask(10, 10, poly((0, 5), (4, 0), (10, 0), (10, 10), (4, 10)))),
    ('ARROW', mask(6, 8, poly((0, 0), (0, 8), (6, 4)))),
    ('CORNER', mask(7, 7, poly((0, 0), (7, 0), (7, 7)))),
]

pixels = []        # two pixels to a byte, each mask starts on a new byte


def add(image):
    """Stores a mask and returns where it starts."""
    start = len(pixels)
    levels = [(v * 15 + 127) // 255 for v in image.tobytes()]
    levels += [0] * (len(levels) % 2)
    pixels.extend(a << 4 | b for a, b in zip(levels[::2], levels[1::2]))
    return start


glyphs, fonts = [], []
for name, weight, size, chars in FONTS:
    font = ImageFont.truetype(os.path.join(sys.argv[1], 'TitilliumWeb-%s.ttf' % weight), size,
                              layout_engine=ImageFont.Layout.BASIC)
    first_glyph = len(glyphs)
    text = SETS[chars]
    for c in text:
        m, (left, top) = font.getmask2(c, 'L', anchor='ls')
        w, h = m.size
        image = Image.frombytes('L', (w, h), bytes(m)) if w and h else None
        box = image.getbbox() if image else None
        if box:
            image = image.crop(box)
            glyphs.append((ord(c), add(image), image.width, image.height, left + box[0], top + box[1], font.getlength(c)))
        else:
            glyphs.append((ord(c), 0, 0, 0, 0, 0, font.getlength(c)))
    fonts.append((name, first_glyph, len(glyphs) - first_glyph))

icons = [(name, add(image), image.width, image.height) for name, image in ICONS]

out = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'font_data.h'), 'w', newline='\n')
out.write('// Written by make_fonts.py. Letters: Titillium Web, SIL Open Font License 1.1.\n')
out.write('enum { %s, FONT_COUNT };\n' % ', '.join('F_' + f[0] for f in fonts))
out.write('enum { %s };\n' % ', '.join('I_' + i[0] for i in icons))
out.write('// character, first byte of its mask, width, height, left, top, advance\n')
out.write('static const Glyph glyphs[] = {\n%s\n};\n' % '\n'.join('{%d,%d,%d,%d,%d,%d,%d},' % (*g[:6], round(g[6])) for g in glyphs))
out.write('static const Font fonts[] = {\n%s\n};\n' % '\n'.join('{%d,%d},  // %s' % (*f[1:], f[0]) for f in fonts))
out.write('static const Icon icons[] = {\n%s\n};\n' % '\n'.join('{%d,%d,%d},  // %s' % (*i[1:], i[0]) for i in icons))
out.write('static const unsigned char pixels[] = {\n')
for i in range(0, len(pixels), 32):
    out.write(','.join(map(str, pixels[i:i + 32])) + ',\n')
out.write('};\n')
out.close()
print(len(glyphs), 'glyphs,', len(pixels), 'bytes of masks')
