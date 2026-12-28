"""Generate data/ui/emoji.bin: color emoji for the interface fonts.

Usage: python tools/generate_emoji.py --font NotoColorEmoji.ttf [--sheet preview.png]
Needs Pillow and fontTools. The font is Noto Color Emoji, the bitmap (CBDT)
version, SIL OFL 1.1: licenses/NotoColorEmoji-OFL.txt. src/ui/emoji_font.c
describes the file. Emoji made of several code points are drawn part by part.
"""
import argparse
import struct
import unicodedata
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parent.parent
TEXT, PANEL, STRIKE = 15, 24, 109
# The panel, ten per line and at most five lines per page.
PAGES = ['😀😃😄😁😆😅🤣😂🙂😉😊😇🥰😍🤩😘😋😛😜🤪🤗🤭🤫🤔🤐😐😏😒🙄😬😌😔😴😷🤒🤢🥵🥶🤯🥳😎🤓😕😮😳🥺😢😭😱😡',
         '👍👎👌✌🤞🤟🤘🤙👈👉👆👇☝✋👋👏🙌🤝🙏✍💪👀🧠👶👦👧👨👩👴👵🤦🤷🙋🙆🙅💁🏃💃🕺👑🎩👓👻💀🤖💩😺🙈🙉🙊',
         '❤🧡💛💚💙💜🖤💔💕💖💘💋💯💢💥💦💤✅❌❗❓⚠🚫⭐🌟✨⚡🔥🎉🎊🎁🎈🏆🎵🎶🔔🔕📌📍🔒🔑➕➖✔♻🔴🟢🔵🟡⬛',
         '🐶🐱🐭🐰🦊🐻🐼🐯🦁🐮🐷🐸🐵🐔🐧🐦🦆🦉🐴🦄🐝🦋🐌🐞🐢🐍🐙🐟🐬🐳🦈🐘🌵🌲🌴🌱🍀🌹🌻🌸☀🌙☁🌧🌈❄🌊🌎🍁🐾',
         '🍎🍌🍉🍇🍓🍒🍍🥭🍑🍋🥑🍅🌽🥕🥔🍞🧀🥚🥓🥩🍗🍔🍟🍕🌭🥪🌮🥗🍝🍜🍣🍚🍿🍦🍩🍪🎂🍰🍫🍬☕🍵🥛🥤🍺🍻🍷🍸🧉🍽',
         '⚽🏀🏐🎾🎮🎲🎸🎤🎬🎨🚗🚕🚌🚲🏍🚆✈🚀🚢⛽🏠🏢🏥🏫🏖⛰🏕🗺📱💻⌚📷🔋💡🔧🔨📚📝📅⏰💰💳🛒✂💊🩺🧹🛏🚿🎓']


def pixels(image):
    out = bytearray()
    for r, g, b, a in zip(*[iter(image.tobytes())] * 4):
        value = r >> 3 << 11 | g >> 2 << 5 | b >> 3
        out += bytes((value >> 8, value & 255, a))  # LV_COLOR_16_SWAP=1
    return bytes(out)


def scaled(image, side):
    # Premultiplied alpha, so that the edges do not darken.
    return image.convert('RGBa').resize((side, side), Image.LANCZOS).convert('RGBA')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--font', type=Path, required=True)
    parser.add_argument('--sheet', type=Path, help='Also save the panel pages as an image')
    args = parser.parse_args()
    known = set(TTFont(args.font).getBestCmap())
    font = ImageFont.truetype(str(args.font), STRIKE)

    def picture(code):
        canvas = Image.new('RGBA', (STRIKE * 2, STRIKE * 2))
        ImageDraw.Draw(canvas).text((20, 20), chr(code), font=font, embedded_color=True)
        box = canvas.getbbox()
        if not box:
            return None
        side = max(box[2] - box[0], box[3] - box[1], 118)  # Small signs stay small.
        square = Image.new('RGBA', (side, side))
        cut = canvas.crop(box)
        square.paste(cut, ((side - cut.width) // 2, (side - cut.height) // 2))
        return square

    codes, small, large = [], [], []
    skip = {0x200D, 0x20E3, 0xFE0E, 0xFE0F, *range(0x1F3FB, 0x1F400), *range(0xE0000, 0xE0100)}
    for code in sorted(known):
        if code < 0x2000 or code > 0x1FFFF or code in skip:
            continue
        image = picture(code)
        if image:
            codes.append(code)
            small.append(scaled(image, TEXT))
    panel = [ord(c) for page in PAGES for c in page]
    missing = [f'{c:X} {unicodedata.name(chr(c), "?")}' for c in panel if c not in codes]
    if missing or len(set(panel)) != len(panel) or any(len(page) > 50 for page in PAGES):
        raise SystemExit(f'Panel: missing {missing}, repeated {[chr(c) for c in set(panel) if panel.count(c) > 1]}, sizes {[len(p) for p in PAGES]}')
    large = [scaled(picture(c), PANEL) for c in panel]
    outline = Image.new('RGBA', (TEXT * 8, TEXT * 8))
    ImageDraw.Draw(outline).rounded_rectangle([14, 14, TEXT * 8 - 15, TEXT * 8 - 15], 20, outline=(128, 138, 156, 255), width=9)
    sizes = bytes(len(page) for page in PAGES)
    data = b'EMJ1' + struct.pack('<HHBBBB', len(codes), len(panel), TEXT, PANEL, len(PAGES), 0)
    data += struct.pack(f'<{len(codes) + len(panel)}I', *codes, *panel) + sizes + bytes(-len(sizes) % 4)
    data += b''.join(pixels(x) for x in [scaled(outline, TEXT), *small, *large])
    target = ROOT / 'data/ui/emoji.bin'
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(data)
    print(f'{len(codes)} emoji, {len(panel)} in the panel, {len(data)} bytes')
    if args.sheet:
        rows = -(-len(small) // 50)
        sheet = Image.new('RGB', (850, 5 * 28 * 2 + rows * 17), (255, 255, 255))
        at = 0
        for i, page in enumerate(PAGES):
            for j in range(len(page)):
                sheet.paste(large[at], (i % 3 * 283 + j % 10 * 28, i // 3 * 140 + j // 10 * 28), large[at])
                at += 1
        for i, image in enumerate(small):
            sheet.paste(image, (i % 50 * 17, 280 + i // 50 * 17), image)
        sheet.save(args.sheet)


if __name__ == '__main__':
    main()
