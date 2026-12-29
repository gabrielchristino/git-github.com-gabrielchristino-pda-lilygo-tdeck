"""The version inside a firmware image, and the manifest of a release (docs/OTA.md).

python tools/version.py show FIRMWARE.bin
python tools/version.py manifest FIRMWARE.bin OUT.json [--expect-version vX.Y.Z] [--map assets.bin]

The prebuilt Arduino libraries fill esp_app_desc_t with their own version, so
the build writes ours over it (tools/pio_version.py) and repeats the checksum
and SHA-256 that the bootloader and the updater verify.
"""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import zlib

ROOT = Path(__file__).resolve().parents[1]
DESCRIPTION = 32
PROJECT = 'pda-os'
MAX_BYTES = 0x300000


def current():
    """PDA_VERSION, or git describe: v1.2.0, v1.2.0-3-gabc1234-dirty, or a bare commit before the first tag."""
    if os.environ.get('PDA_VERSION'):
        return os.environ['PDA_VERSION']
    result = subprocess.run(['git', 'describe', '--tags', '--always', '--dirty', '--match', 'v*'], cwd=ROOT, capture_output=True, text=True)
    return result.stdout.strip() if result.returncode == 0 and result.stdout.strip() else 'unknown'


def assets_format():
    return int(re.search(r'assetsFormat = (\d+)', (ROOT / 'include/pda/assets.h').read_text(encoding='utf-8')).group(1))


def check(image):
    """Offset of the checksum byte of a valid ESP32-S3 application image."""
    if len(image) < DESCRIPTION + 256 or image[0] != 0xE9 or struct.unpack_from('<H', image, 12)[0] != 9:
        raise ValueError('not an ESP32-S3 application image')
    if struct.unpack_from('<I', image, DESCRIPTION)[0] != 0xABCD5432:
        raise ValueError('no esp_app_desc_t')
    at, checksum = 24, 0xEF
    for _ in range(image[1]):
        size = struct.unpack_from('<I', image, at + 4)[0]
        data = image[at + 8:at + 8 + size]
        if len(data) != size:
            raise ValueError('incomplete image')
        folded = 0
        for i in range(0, size, 1 << 16):  # XOR of all bytes, through big integers.
            block = data[i:i + (1 << 16)]
            value, width = int.from_bytes(block, 'little'), 1 << 16
            while width > 1:
                width //= 2
                value = (value >> (8 * width)) ^ (value & ((1 << (8 * width)) - 1))
            folded ^= value
        checksum ^= folded
        at += 8 + size
    at |= 15
    if image[23] != 1 or len(image) != at + 33:
        raise ValueError('image without its SHA-256')
    return at, checksum


def stamp(image, version, assets, now=None):
    now = now or datetime.now(timezone.utc)
    image = bytearray(image)
    check(image)
    name = version.encode('ascii')
    if not 0 < len(name) < 32:
        raise ValueError('version does not fit: ' + version)
    for offset, size, text in ((16, 32, name), (48, 32, PROJECT.encode()), (80, 16, now.strftime('%H:%M:%S').encode()),
                               (96, 16, now.strftime('%Y-%m-%d').encode())):
        image[DESCRIPTION + offset:DESCRIPTION + offset + size] = text.ljust(size, b'\0')
    struct.pack_into('<I', image, DESCRIPTION + 176, assets)
    at, checksum = check(image)
    image[at] = checksum
    image[at + 1:] = hashlib.sha256(image[:at + 1]).digest()
    return bytes(image)


def describe(image):
    at, checksum = check(image)
    if image[at] != checksum or image[at + 1:] != hashlib.sha256(image[:at + 1]).digest():
        raise ValueError('image checksum mismatch')

    def text(offset, size):
        return image[DESCRIPTION + offset:DESCRIPTION + offset + size].split(b'\0')[0].decode('ascii')
    return {'version': text(16, 32), 'project': text(48, 32), 'time': text(80, 16), 'date': text(96, 16),
            'assets': struct.unpack_from('<I', image, DESCRIPTION + 176)[0]}


def manifest(image, expect=None):
    result = describe(image)
    if result['project'] != PROJECT:
        raise ValueError('not a PDA-OS image')
    if expect and result['version'] != expect:
        raise ValueError(f"image version {result['version']} is not {expect}")
    if len(image) > MAX_BYTES:
        raise ValueError('image does not fit the application partition')
    return dict(result, size=len(image), sha256=hashlib.sha256(image).hexdigest(), asset='pda-os-firmware.bin')


def map_manifest(data):
    """What the app needs to know about the map of a release. id: Assets::id()."""
    if len(data) < 24 or data[:4] != b'PDAA':
        raise ValueError('not an assets file')
    form, size, body, parts, head = struct.unpack_from('<IIIII', data, 4)
    start = 24 + 16 * parts
    if form != assets_format() or size != len(data) or zlib.crc32(data[start:]) != body or zlib.crc32(data[:20] + data[24:start]) != head:
        raise ValueError('damaged assets file, or of another format')
    return {'id': f'{head:08x}', 'size': size, 'sha256': hashlib.sha256(data).hexdigest(), 'asset': 'pda-os-map.bin'}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['show', 'manifest'])
    parser.add_argument('firmware', type=Path)
    parser.add_argument('out', type=Path, nargs='?')
    parser.add_argument('--expect-version')
    parser.add_argument('--map', type=Path)
    args = parser.parse_args()
    image = args.firmware.read_bytes()
    try:
        result = describe(image) if args.action == 'show' else manifest(image, args.expect_version)
        if args.map:
            result['map'] = map_manifest(args.map.read_bytes())
        result = json.dumps(result, indent=2)
    except ValueError as error:
        sys.exit(str(error))
    if args.out:
        args.out.write_text(result + '\n', encoding='utf-8')
    print(result)


if __name__ == '__main__':
    main()
