"""Generate the interface fonts (Noto Sans) and the app icons as LVGL 8 C arrays.

Usage: python tools/generate_ui_assets.py [--fonts DIR] [--sheet preview.png]
Needs Pillow. Outputs src/ui/font_ui.c and src/ui/icons.c.
"""
import argparse
import math
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
TEXT = [*range(32, 127), *range(160, 256), 0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026]
CLOCK = [ord(c) for c in '-0123456789:']
# name, file, pixels, codepoints, line height, base line, fallback
FONTS = [
    ('pda_font', 'NotoSans-Regular.ttf', 14, TEXT, 18, 4, '&pda_emoji_14'),
    ('pda_font_bold', 'NotoSans-Bold.ttf', 14, TEXT, 18, 4, '&pda_emoji_14'),
    ('pda_font_small', 'NotoSans-Regular.ttf', 11, TEXT, 15, 3, '&pda_emoji_12'),
    ('pda_font_title', 'NotoSans-Bold.ttf', 18, TEXT, 24, 5, '&pda_emoji_16'),
    ('pda_font_clock', 'NotoSans-Regular.ttf', 46, CLOCK, 40, 3, 'NULL'),
]


def ranges(codes):
    start = previous = codes[0]
    for code in codes[1:]:
        if code != previous + 1:
            yield start, previous
            start = code
        previous = code
    yield start, previous


def font_source(name, file, size, codes, line, base, fallback, folder):
    font = ImageFont.truetype(str(folder / file), size)
    data, glyphs = [], ['{0,0,0,0,0,0}']
    for code in codes:
        text = chr(code)
        image = Image.new('L', (size * 3, size * 3))
        origin = (size, size * 2)
        ImageDraw.Draw(image).text(origin, text, fill=255, font=font, anchor='ls')
        # Soft hyphen has an advance in some fonts but is never drawn.
        box = None if code == 0xAD else image.point(lambda v: 255 if v >= 9 else 0).getbbox()
        advance = round(font.getlength(text) * 16)
        if box is None:
            glyphs.append(f'{{{len(data)},{advance},0,0,0,0}}')
            continue
        glyph = image.crop(box)
        width, height = glyph.size
        glyphs.append(f'{{{len(data)},{advance},{width},{height},{box[0]-origin[0]},{origin[1]-box[3]}}}')
        values = [(v + 8) // 17 for v in glyph.tobytes()]
        values += [0] * (len(values) % 2)
        data += [values[i] << 4 | values[i + 1] for i in range(0, len(values), 2)]
    maps, index = [], 1
    for first, last in ranges(codes):
        maps.append(f'{{{first},{last-first+1},{index},NULL,NULL,0,LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY}}')
        index += last - first + 1
    body = '\n'.join(','.join(map(str, data[i:i + 32])) + ',' for i in range(0, len(data), 32))
    return f'''
static const uint8_t {name}_bitmap[] = {{
{body}
}};
static const lv_font_fmt_txt_glyph_dsc_t {name}_glyphs[] = {{
{','.join(glyphs)}
}};
static const lv_font_fmt_txt_cmap_t {name}_maps[] = {{{','.join(maps)}}};
static lv_font_fmt_txt_glyph_cache_t {name}_cache;
static const lv_font_fmt_txt_dsc_t {name}_dsc = {{.glyph_bitmap={name}_bitmap,.glyph_dsc={name}_glyphs,.cmaps={name}_maps,.kern_dsc=NULL,.kern_scale=0,.cmap_num={len(maps)},.bpp=4,.kern_classes=0,.bitmap_format=0,.cache=&{name}_cache}};
const lv_font_t {name} = {{.get_glyph_dsc=lv_font_get_glyph_dsc_fmt_txt,.get_glyph_bitmap=lv_font_get_bitmap_fmt_txt,.line_height={line},.base_line={base},.subpx=LV_FONT_SUBPX_NONE,.underline_position=-2,.underline_thickness=1,.dsc=&{name}_dsc,.fallback={fallback}}};
'''


# Icons are drawn on a 44-unit canvas, at 8x, then reduced with Lanczos.
U = 8
WHITE = (255, 255, 255, 255)


class Pen:
    def __init__(self, image):
        self.d = ImageDraw.Draw(image)

    def box(self, x0, y0, x1, y1, r=0, fill=WHITE):
        self.d.rounded_rectangle([x0 * U, y0 * U, x1 * U - 1, y1 * U - 1], r * U, fill=fill)

    def dot(self, x, y, r, fill=WHITE):
        self.d.ellipse([(x - r) * U, (y - r) * U, (x + r) * U, (y + r) * U], fill=fill)

    def ring(self, x, y, r, w, fill=WHITE):
        self.d.ellipse([(x - r) * U, (y - r) * U, (x + r) * U, (y + r) * U], outline=fill, width=int(w * U))

    def line(self, points, w, fill=WHITE):
        points = [(x * U, y * U) for x, y in points]
        self.d.line(points, fill=fill, width=int(w * U), joint='curve')
        for x, y in points:
            r = w * U / 2
            self.d.ellipse([x - r, y - r, x + r, y + r], fill=fill)

    def poly(self, points, fill=WHITE):
        self.d.polygon([(x * U, y * U) for x, y in points], fill=fill)

    def text(self, x, y, text, size, fill, folder):
        font = ImageFont.truetype(str(folder / 'NotoSans-Bold.ttf'), int(size * U))
        self.d.text((x * U, y * U), text, fill=fill, font=font, anchor='mm')


def agenda(p, c, f):
    for i, y in enumerate((14, 22, 30)):
        p.dot(13, y, 2.2)
        p.box(18, y - 1.6, 33 if i != 1 else 29, y + 1.6, 1.6)


def calendar(p, c, f):
    p.box(10, 11, 34, 34, 4)
    p.box(10, 11, 34, 18, 3.5, (255, 205, 205, 255))
    p.box(15, 8, 17.6, 14, 1.3); p.box(26.4, 8, 29, 14, 1.3)
    p.text(22, 26.2, '31', 12, c, f)


def notes(p, c, f):
    p.box(11, 9, 31, 35, 3.5)
    for y, x in ((15, 27), (20, 27), (25, 22)):
        p.box(15, y - 1.1, x, y + 1.1, 1.1, c)
    p.line([(24.5, 31.5), (34, 22)], 6, c); p.line([(25, 31), (33.5, 22.5)], 3.6)


def draw(p, c, f):
    p.line([(20, 25), (33, 11)], 4.4)
    p.dot(16.5, 28.5, 5.2); p.poly([(11.3, 29), (9, 34.6), (17, 33.6)])


def clock(p, c, f):
    p.dot(22, 22, 13)
    p.line([(22, 14.5), (22, 22), (27.5, 25.5)], 2.8, c)


def contacts(p, c, f):
    p.dot(22, 16.5, 6)
    p.d.pieslice([10.5 * U, 24.5 * U, 33.5 * U, 47 * U], 180, 360, fill=WHITE)


def calculator(p, c, f):
    p.box(12, 9, 32, 35, 4)
    p.box(15, 12, 29, 18, 1.6, c)
    for y in (22, 26.6, 31.2):
        for x in (16.8, 22, 27.2):
            p.dot(x, y, 1.6, c)


def sheet(p, c, f):
    p.box(10, 11, 34, 33, 3.5)
    for y in (17.6, 25):
        p.box(10, y - .8, 34, y + .8, 0, c)
    for x in (17.8, 26):
        p.box(x - .8, 17.6, x + .8, 33, 0, c)


def diagnostic(p, c, f):
    p.line([(8.5, 23), (15, 23), (19, 13), (24.5, 32), (28.5, 20.5), (30.5, 23), (35.5, 23)], 2.9)


def settings(p, c, f):
    for i in range(8):
        a = math.pi * i / 4
        p.line([(22 + 8 * math.cos(a), 22 + 8 * math.sin(a)), (22 + 11.4 * math.cos(a), 22 + 11.4 * math.sin(a))], 4.6)
    p.dot(22, 22, 9.6); p.dot(22, 22, 4.2, c)


def games(p, c, f):
    p.box(8, 14, 36, 31, 8.5)
    p.box(12.4, 21, 20.4, 23.8, 1, c); p.box(15, 18.4, 17.8, 26.4, 1, c)
    p.dot(27, 24.6, 1.9, c); p.dot(31, 20.4, 1.9, c)


def map_(p, c, f):
    p.dot(22, 18.5, 8.6); p.poly([(14.4, 22.6), (29.6, 22.6), (22, 35.5)]); p.dot(22, 18.5, 3.4, c)


def bluetooth(p, c, f):
    p.line([(15, 16), (28.5, 28), (22, 34), (22, 10), (28.5, 16), (15, 28)], 2.7)


def chat(p, c, f):
    p.box(9, 11, 35, 30, 7); p.poly([(14, 28), (14, 35.5), (22, 29)])
    for x in (16.5, 22, 27.5):
        p.dot(x, 20.5, 1.9, c)


def phone(p, c, f):
    p.box(14, 8, 30, 36, 4)
    p.box(16.6, 12, 27.4, 30, 1.2, c)
    p.dot(22, 33, 1.3, c)
    p.dot(30, 11, 5.4, c); p.dot(30, 11, 3.8, (255, 214, 90, 255))


def sms(p, c, f):
    p.box(9, 10, 29, 25, 5); p.poly([(13, 23), (13, 30), (20, 24)])
    p.box(16, 19, 36, 33, 5, c); p.box(17.4, 20.4, 35, 32, 4.4); p.poly([(31, 30), (31, 36.5), (24.5, 31)])
    for y, x in ((24, 31), (28.2, 27)):
        p.box(21, y - 1, x, y + 1, 1, c)


# Weather: drawn over a colored sky, on the same 44-unit canvas without a background.
SUN, MOON, CLOUD, GREY = (255, 201, 60, 255), (236, 238, 255, 255), (246, 249, 255, 255), (201, 212, 232, 255)
DROP, BOLT, FLAKE = (112, 196, 255, 255), (255, 208, 64, 255), (255, 255, 255, 255)


def sky_sun(p, x=22, y=22, r=8.6, ray=5.2):
    for i in range(8):
        a = math.pi * i / 4
        p.line([(x + (r + 3.4) * math.cos(a), y + (r + 3.4) * math.sin(a)), (x + (r + ray + 2) * math.cos(a), y + (r + ray + 2) * math.sin(a))], 2.8, SUN)
    p.dot(x, y, r, SUN)


def sky_moon(p, x=22, y=22, r=13):
    p.dot(x, y, r, MOON)
    p.dot(x + r * .52, y - r * .38, r * .86, (0, 0, 0, 0))


def sky_cloud(p, y=0, fill=CLOUD):
    p.dot(14, 27 + y, 7, fill); p.dot(23, 21.5 + y, 9.5, fill); p.dot(32, 27.5 + y, 6.5, fill); p.box(14, 24 + y, 32, 34 + y, 5, fill)


def sky_drops(p, places, fill=DROP):
    for x, y in places:
        p.line([(x, y), (x - 1.8, y + 5)], 2.7, fill)


def sky_partly_day(p):
    sky_sun(p, 30, 15, 6.6, 4); sky_cloud(p, 3)


def sky_partly_night(p):
    sky_moon(p, 30, 14, 9.5); sky_cloud(p, 3)


def sky_overcast(p):
    p.dot(31, 16.5, 7, GREY); p.dot(37, 21, 4.6, GREY); p.box(28, 17, 38, 25.6, 4, GREY); sky_cloud(p, 2)


def sky_rain(p):
    sky_cloud(p, -5, GREY); sky_drops(p, ((15, 33), (23.5, 33), (32, 33)))


def sky_storm(p):
    sky_cloud(p, -6, GREY); p.poly([(24.5, 25), (17, 34.6), (21.6, 34.6), (19.4, 42), (28, 31.6), (23, 31.6)], BOLT); sky_drops(p, ((13, 32), (33, 32)))


def sky_snow(p):
    sky_cloud(p, -5, GREY)
    for x, y in ((14, 34), (22.5, 38), (31, 34)):
        p.dot(x, y, 2.3, FLAKE)


def sky_fog(p):
    for y, x0, x1 in ((13, 12, 33), (20, 7, 37), (27, 10, 35), (34, 15, 31)):
        p.box(x0, y - 1.7, x1, y + 1.7, 1.7, CLOUD if y % 2 else GREY)


# WeatherIcon order, in include/pda/weather.h.
WEATHER = [('sun', sky_sun), ('moon', sky_moon), ('partly_day', sky_partly_day), ('partly_night', sky_partly_night), ('cloud', sky_overcast),
           ('rain', sky_rain), ('storm', sky_storm), ('snow', sky_snow), ('fog', sky_fog)]


def weather(p, c, f):
    sky_sun(p, 29, 16, 6, 3.6); sky_cloud(p, 2)


def weather_image(draw_icon):
    picture = Image.new('RGBA', (44 * U, 44 * U), (0, 0, 0, 0))
    draw_icon(Pen(picture)); return picture


# AppId order. App bars use darker relatives in include/pda/ui_style.h.
ICONS = [
    ('agenda', agenda, '2F6FED', '5B9BFF'), ('calendar', calendar, 'D93A45', 'FF6B6B'),
    ('notes', notes, 'C77800', 'FFB52E'), ('draw', draw, 'CF3F8C', 'FF7AB8'),
    ('clock', clock, '4B4FD0', '7F86FF'), ('contacts', contacts, '0D8F83', '2CC7B5'),
    ('calculator', calculator, 'DB5A0E', 'FF914D'), ('sheet', sheet, '1D8A54', '3CC47C'),
    ('diagnostic', diagnostic, '0884A8', '30BFE3'), ('settings', settings, '55617A', '8C99B3'),
    ('games', games, '7E3FC0', 'B277F0'), ('map', map_, '2B8A3E', '69C75B'),
    ('bluetooth', bluetooth, '0B62C4', '3C9BFF'), ('chat', chat, '6246C9', '9C7BFF'),
    ('phone', phone, '56790A', '9CCB3B'), ('sms', sms, '008577', '2FD0B5'),
    ('weather', weather, '1F62A8', '58B0F5'),
]


def rgb(value):
    return tuple(int(value[i:i + 2], 16) for i in (0, 2, 4))


def icon_image(draw_icon, low, high, folder):
    side = 44 * U
    dark, light = rgb(low), rgb(high)
    gradient = Image.new('RGBA', (1, side))
    for y in range(side):
        t = y / (side - 1)
        gradient.putpixel((0, y), tuple(round(a + (b - a) * t) for a, b in zip(light, dark)) + (255,))
    picture = gradient.resize((side, side))
    draw_icon(Pen(picture), dark + (255,), folder)
    mask = Image.new('L', (side, side))
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, side - 1, side - 1], 12 * U, fill=255)
    picture.putalpha(mask)
    return picture


def icon_source(name, image):
    size = image.width
    out = []
    for r, g, b, a in zip(*[iter(image.tobytes())] * 4):
        color = (r >> 3) << 11 | (g >> 2) << 5 | b >> 3
        out += [color >> 8, color & 255, a]  # LV_COLOR_16_SWAP=1
    body = '\n'.join(','.join(map(str, out[i:i + 36])) + ',' for i in range(0, len(out), 36))
    return f'''static const uint8_t {name}_map[] = {{
{body}
}};
static const lv_img_dsc_t {name} = {{.header={{.cf=LV_IMG_CF_TRUE_COLOR_ALPHA,.always_zero=0,.reserved=0,.w={size},.h={size}}},.data_size=sizeof({name}_map),.data={name}_map}};
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--fonts', type=Path, default=Path('C:/Windows/Fonts'), help='Folder with NotoSans-*.ttf')
    parser.add_argument('--sheet', type=Path, help='Also save a contact sheet of the icons')
    args = parser.parse_args()
    head = '/* Generated by tools/generate_ui_assets.py. Do not edit. */\n#include <lvgl.h>\n'
    (ROOT / 'src/ui/font_ui.c').write_text('/* Noto Sans, SIL OFL 1.1: licenses/NotoSans-OFL.txt */\n' + head + '#include "pda/emoji_font.h"\n' +
        ''.join(font_source(*font, args.fonts) for font in FONTS), encoding='utf-8', newline='\n')
    source, large, small = head + '#if LV_COLOR_DEPTH != 16 || LV_COLOR_16_SWAP != 1\n#error "Icons are stored as swapped RGB565 + alpha"\n#endif\n', [], []
    images = []
    for name, function, low, high in ICONS:
        image = icon_image(function, low, high, args.fonts)
        for size, group in ((36, large), (24, small)):
            reduced = image.resize((size, size), Image.LANCZOS)
            source += icon_source(f'{name}_{size}', reduced)
            group.append(f'&{name}_{size}')
            images.append(reduced)
    source += f'const lv_img_dsc_t *const pda_icons_36[] = {{{",".join(large)}}};\n'
    source += f'const lv_img_dsc_t *const pda_icons_24[] = {{{",".join(small)}}};\n'
    sky = {24: [], 60: []}
    for name, function in WEATHER:
        image = weather_image(function)
        for size, group in sky.items():
            reduced = image.resize((size, size), Image.LANCZOS)
            source += icon_source(f'sky_{name}_{size}', reduced)
            group.append(f'&sky_{name}_{size}')
            images.append(reduced)
    for size, group in sky.items():
        source += f'const lv_img_dsc_t *const pda_weather_{size}[] = {{{",".join(group)}}};\n'
    (ROOT / 'src/ui/icons.c').write_text(source, encoding='utf-8', newline='\n')
    if args.sheet:
        sheet = Image.new('RGB', (9 * 62, 3 * 90 + 110), (31, 98, 168))
        for i in range(len(ICONS)):
            for image, dy in ((images[i * 2], 6), (images[i * 2 + 1], 56)):
                sheet.paste(image, (i % 8 * 56 + (56 - image.width) // 2, i // 8 * 90 + dy), image)
        for i in range(len(WEATHER)):
            for image, x, y in ((images[len(ICONS) * 2 + i * 2], i * 62 + 18, 340), (images[len(ICONS) * 2 + i * 2 + 1], i * 62, 276)):
                sheet.paste(image, (x, y), image)
        sheet.resize((sheet.width * 2, sheet.height * 2), Image.NEAREST).save(args.sheet)


if __name__ == '__main__':
    main()
