"""Builds assets.bin: the map, the addresses and the emoji, for the assets partition.

python tools/assets/build_assets.py [OUT]   (default build/assets.bin)

The format is in include/pda/assets.h. The map comes from the generated tables
src/core/map_data.inc and map_addresses.inc; tests/assets_test.cpp compares the
result with what the C++ compiler makes of the same tables.
"""
from array import array
from pathlib import Path
import re
import struct
import sys
import zlib

ROOT = Path(__file__).resolve().parents[2]
PARTITION = 0x680000


def tables(path):
    """name -> its integers, in order, for every array of a generated file."""
    text = re.sub(r'//[^\n]*', '', path.read_text(encoding='utf-8'))
    found = {}
    for match in re.finditer(r'(\w+)\[\]\s*=\s*\{(.*?)\};', text, re.S):
        found[match.group(1)] = [int(x) for x in re.findall(r'-?\d+', match.group(2))]
    return text, found


def pack(kind, values):
    result = array(kind, values)
    if sys.byteorder != 'little':
        result.byteswap()
    return result.tobytes()


def rows(layout, values):
    """layout: one letter per field, 't' being a 24 bit number."""
    if len(values) % len(layout):
        raise ValueError('incomplete row')
    fields = {'b': 1, 'h': 2, 'H': 2, 't': 3}
    out = bytearray()
    for i in range(0, len(values), len(layout)):
        for kind, value in zip(layout, values[i:i + len(layout)]):
            out += value.to_bytes(fields[kind], 'little', signed=kind == 'h')
    return bytes(out)


def build():
    map_text, m = tables(ROOT / 'src/core/map_data.inc')
    address_text, a = tables(ROOT / 'src/core/map_addresses.inc')
    header = (ROOT / 'include/pda/map.h').read_text(encoding='utf-8')
    origin = [round(float(re.search(name + r' = (-?[\d.]+)', header).group(1)) * 1e6) for name in ('originLat', 'originLon')]
    coverage = [int(x) for x in re.search(r'coverage = \{([^}]*)\}', map_text).group(1).split(',')]
    grid = [int(re.search(name + r'=(\d+)', map_text).group(1)) for name in ('gridMeters', 'gridColumns', 'gridRows')]
    names = [int(re.search(name + r'Blocks,sizeof\(\w+\),(\d+)', text).group(1))
             for name, text in (('mapNames', map_text), ('addressNames', address_text))]
    parts = [
        ('meta', pack('i', origin + coverage + grid + names)),
        ('points', pack('h', m['points'])),
        ('features', rows('tbbthhhh', m['features'])),
        ('names', bytes(m['mapNamesData'])),
        ('nameblk', rows('t', m['mapNamesBlocks'])),
        ('cells', pack('I', m['spatialCells'])),
        ('ids', pack('H', m['spatialIds'])),
        ('streets', rows('ttH', a['addressStreets'])),
        ('anames', bytes(a['addressNamesData'])),
        ('anameblk', rows('t', a['addressNamesBlocks'])),
        ('postcode', pack('I', a['addressPostcodes'])),
        ('ranges', rows('tbH', a['addressRanges'])),
        ('anchors', bytes(a['addressAnchors'])),
        ('emoji', (ROOT / 'data/ui/emoji.bin').read_bytes()),
    ]
    version = int(re.search(r'assetsFormat = (\d+)', (ROOT / 'include/pda/assets.h').read_text(encoding='utf-8')).group(1))
    start = 24 + 16 * len(parts)
    table, body = b'', bytearray()
    for name, data in parts:
        body += bytes(-(start + len(body)) % 16)
        table += struct.pack('<8sII', name.encode('ascii'), start + len(body), len(data))
        body += data
    head = struct.pack('<4sIIII', b'PDAA', version, start + len(body), zlib.crc32(body), len(parts))
    result = head + struct.pack('<I', zlib.crc32(head + table)) + table + bytes(body)
    if len(result) > PARTITION:
        raise ValueError(f'{len(result)} bytes do not fit the assets partition')
    return result


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'build/assets.bin'
    out.parent.mkdir(parents=True, exist_ok=True)
    data = build()
    if not out.is_file() or out.read_bytes() != data:
        out.write_bytes(data)
    print(f'{out}: {len(data):,} bytes')


if __name__ == '__main__':
    main()
