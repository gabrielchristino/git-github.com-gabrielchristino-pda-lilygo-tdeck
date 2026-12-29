"""Generate data/ui/emoji.bin: color emoji for the interface fonts.

Usage: python tools/generate_emoji.py PNG_FOLDER [--sheet preview.png]
Needs Pillow and NumPy. PNG_FOLDER has the pictures of one code point of
Twemoji (github.com/jdecked/twemoji, v15.1.0, assets/72x72: 1f600.png, not
1f1e7-1f1f7.png), CC-BY 4.0: licenses/Twemoji-CC-BY-4.0.txt, credit in
THIRD_PARTY.md. src/ui/emoji_font.c describes the file. Emoji made of several
code points are drawn part by part.
"""
import argparse
import struct
import unicodedata
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
TEXT, PANEL = 15, 24
# The panel, ten per line and at most five lines per page.
PAGES = ['😀😄😁😆😅🤣😂🙂😉😊😇🥰😍🤩😘😋😜🤪🤗🤭🤫🤔🤐😐😏😒🙄😬😌😔😴😷🤒🤢🥵🥶🤯🥳😎🤓😕😮😳🥺😢😭😱😡🫠🫡',
         '👍👎👌✌🤞🤟🤘🤙👈👉👆👇☝✋👋👏🙌🤝🙏✍💪👀🧠👶👦👧👨👩👴👵🤦🤷🙋🙆🙅💁🏃💃🕺👑🎩👓👻💀🤖💩😺🙈🙉🙊',
         '❤🧡💛💚💙💜🖤💔💕💖💘💋💯💢💥💦💤✅❌❗❓⚠🚫⭐🌟✨⚡🔥🎉🎊🎁🎈🏆🎵🎶🔔🔕📌📍🔒🔑➕➖✔♻🔴🟢🔵🟡⬛',
         '🐶🐱🐭🐰🦊🐻🐼🐯🦁🐮🐷🐸🐵🐔🐧🐦🦆🦉🐴🦄🐝🦋🐌🐞🐢🐍🐙🐟🐬🐳🦈🐘🌵🌲🌴🌱🍀🌹🌻🌸☀🌙☁🌧🌈❄🌊🌎🍁🐾',
         '🍎🍌🍉🍇🍓🍒🍍🥭🍑🍋🥑🍅🌽🥕🥔🍞🧀🥚🥓🥩🍗🍔🍟🍕🌭🥪🌮🥗🍝🍜🍣🍚🍿🍦🍩🍪🎂🍰🍫🍬☕🍵🥛🥤🍺🍻🍷🍸🧉🍽',
         '⚽🏀🏐🎾🎮🎲🎸🎤🎬🎨🚗🚕🚌🚲🏍🚆✈🚀🚢⛽🏠🏢🏥🏫🏖⛰🏕🗺📱💻⌚📷🔋💡🔧🔨📚📝📅⏰💰💳🛒✂💊🩺🧹🛏🚿🎓']
INK, GREY = (0x31, 0x37, 0x3D), (0x80, 0x8A, 0x9C)


def reduced(image):
    """16 colors by k-means on premultiplied RGBA, the first transparent, and the position of each pixel."""
    px = np.frombuffer(image.tobytes(), np.uint8).reshape(-1, 4).astype(float)
    pre = np.concatenate([px[:, :3] * px[:, 3:] / 255, px[:, 3:]], axis=1)
    seen = pre[px[:, 3] >= 4]
    centers = np.unique(seen, axis=0)
    if len(centers) > 15:
        rng, best = np.random.default_rng(1), None
        for _ in range(4):
            centers = seen[rng.integers(len(seen))][None]
            while len(centers) < 15:
                d = ((seen[:, None] - centers) ** 2).sum(2).min(1)
                centers = np.vstack([centers, seen[rng.choice(len(seen), p=d / d.sum())]])
            for _ in range(20):
                near = ((seen[:, None] - centers) ** 2).sum(2).argmin(1)
                centers = np.array([seen[near == k].mean(0) if (near == k).any() else centers[k] for k in range(15)])
            error = ((seen[:, None] - centers) ** 2).sum(2).min(1).sum()
            if best is None or error < best[0]:
                best = error, centers
        centers = best[1]
    centers = np.vstack([np.zeros((1, 4)), centers, np.zeros((15 - len(centers), 4))])
    return centers, ((pre[:, None] - centers) ** 2).sum(2).argmin(1)


def packed(image):
    centers, index = reduced(image)
    out = bytearray()
    for *color, a in centers:
        r, g, b = (min(255, round(v * 255 / a)) if a else 0 for v in color)
        value = r >> 3 << 11 | g >> 2 << 5 | b >> 3
        out += bytes((value >> 8, value & 255, round(a)))  # LV_COLOR_16_SWAP=1
    index = [*index, 0][:len(index) + len(index) % 2]
    return bytes(out) + bytes(int(a) << 4 | int(b) for a, b in zip(index[::2], index[1::2]))


def unpacked(data, side):
    """What the device will show, for the sheet."""
    def color(at):
        value = data[3 * at] << 8 | data[3 * at + 1]
        return value >> 11 << 3, (value >> 5 & 63) << 2, (value & 31) << 3, data[3 * at + 2]
    image = Image.new('RGBA', (side, side))
    image.putdata([color(data[48 + i // 2] >> (0 if i % 2 else 4) & 15) for i in range(side * side)])
    return image


def scaled(image, side):
    # Premultiplied alpha, so that the edges do not darken.
    return image.convert('RGBa').resize((side, side), Image.LANCZOS).convert('RGBA')


def picture(path):
    image = Image.open(path).convert('RGBA')
    px = np.array(image)
    solid = px[px[..., 3] > 200][:, :3].astype(int)
    if (abs(solid - INK).max(1) < 12).all():  # Plain dark signs vanish on the dark theme.
        px[..., :3] = GREY
        image = Image.fromarray(px)
    return image


def text_picture(path):
    return packed(scaled(picture(path), TEXT))


def panel_picture(path):
    return packed(scaled(picture(path), PANEL))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('--sheet', type=Path, help='Also save the panel pages and all the drawings as an image')
    args = parser.parse_args()
    skip = {0x200D, 0x20E3, 0xFE0E, 0xFE0F, *range(0x1F3FB, 0x1F400)}
    files = {int(p.stem, 16): p for p in args.source.glob('*.png') if '-' not in p.stem}
    codes = sorted(c for c in files if 0x2000 <= c <= 0x1FFFF and c not in skip)
    panel = [ord(c) for page in PAGES for c in page]
    missing = [f'{c:X} {unicodedata.name(chr(c), "?")}' for c in panel if c not in codes]
    if missing or len(set(panel)) != len(panel) or any(len(page) > 50 for page in PAGES):
        raise SystemExit(f'Panel: missing {missing}, repeated {[chr(c) for c in set(panel) if panel.count(c) > 1]}, sizes {[len(p) for p in PAGES]}')
    with ProcessPoolExecutor(6) as pool:
        small = list(pool.map(text_picture, [files[c] for c in codes], chunksize=20))
        large = list(pool.map(panel_picture, [files[c] for c in panel], chunksize=10))
    outline = Image.new('RGBA', (TEXT * 8, TEXT * 8))
    ImageDraw.Draw(outline).rounded_rectangle([14, 14, TEXT * 8 - 15, TEXT * 8 - 15], 20, outline=(128, 138, 156, 255), width=9)
    data = b'EMJ2' + struct.pack('<HHBBBB', len(codes), len(panel), TEXT, PANEL, len(PAGES), 0)
    data += struct.pack(f'<{len(codes) + len(panel)}I', *codes, *panel) + bytes(len(page) for page in PAGES)
    data += b''.join([packed(scaled(outline, TEXT)), *small, *large])
    (ROOT / 'data/ui/emoji.bin').write_bytes(data)
    print(f'{len(codes)} emoji, {len(panel)} in the panel, {len(data)} bytes')
    if args.sheet:
        height = 280 + -(-len(small) // 50) * 17
        sheet = Image.new('RGB', (1700, height), (255, 255, 255))
        sheet.paste((18, 22, 30), (850, 0, 1700, height))
        places = [(i % 3 * 283 + j % 10 * 28, i // 3 * 140 + j // 10 * 28) for i, page in enumerate(PAGES) for j in range(len(page))]
        drawings = [(unpacked(d, PANEL), at) for d, at in zip(large, places)]
        drawings += [(unpacked(d, TEXT), (i % 50 * 17, 280 + i // 50 * 17)) for i, d in enumerate(small)]
        for image, (x, y) in drawings:
            sheet.paste(image, (x, y), image)
            sheet.paste(image, (x + 850, y), image)
        sheet.save(args.sheet)


if __name__ == '__main__':
    main()
