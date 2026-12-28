"""Safety checks for the layouts, their migration gates and the version in the image (no serial access)."""
import hashlib
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from flash_device import ASSETS, LEGACY, OTA, SINGLE, partitions, validate
import version


def binary(rows):
    data = b''.join(struct.pack('<HBBII16sI', 0x50AA, kind, subtype, offset, size,
                                name.encode('ascii'), flags)
                    for kind, subtype, offset, size, name, flags in rows)
    return data + b'\xeb\xeb' + b'\xff' * 14 + hashlib.md5(data).digest()


class LayoutTests(unittest.TestCase):
    def test_legacy_and_single_table_integrity(self):
        for rows in (LEGACY, SINGLE, OTA):
            self.assertEqual(partitions(binary(rows)), rows)

    def test_corruption_and_missing_checksum_rejected(self):
        corrupted = bytearray(binary(SINGLE))
        corrupted[8] ^= 1
        for payload in (bytes(corrupted), binary(SINGLE)[:-32], b'\xff' * 4096):
            with self.assertRaises(ValueError):
                partitions(payload)

    def test_two_equal_copies_and_preserved_data_regions(self):
        apps = [row for row in OTA if row[0] == 0]
        self.assertEqual([row[1] for row in apps], [0x10, 0x11])
        self.assertEqual(apps[0][3], apps[1][3])
        self.assertEqual(apps[0][3], version.MAX_BYTES)
        for row in LEGACY:  # Configuration, documents and coredump stay where they were.
            if row[0] == 1:
                self.assertIn(row, OTA)
        for first, second in zip(OTA, OTA[1:]):
            self.assertLessEqual(first[2] + first[3], second[2])
        for row in apps:
            self.assertEqual(row[2] % 0x10000, 0)
        self.assertEqual(ASSETS[2] % 0x10000, 0)  # Mapped in 64 KiB pages.
        self.assertEqual(OTA[-1][2] + OTA[-1][3], 16 * 1024 * 1024)

    def test_table_file_matches(self):
        rows = []
        kinds = {'app': 0, 'data': 1}
        subtypes = {'nvs': 2, 'ota': 0, 'ota_0': 0x10, 'ota_1': 0x11, 'spiffs': 0x82, 'coredump': 3}
        for line in (Path(__file__).resolve().parents[1] / 'partitions_ota.csv').read_text().splitlines():
            if line and not line.startswith('#'):
                name, kind, subtype, offset, size = [x.strip() for x in line.split(',')][:5]
                rows.append((kinds[kind], subtypes[subtype] if subtype in subtypes else int(subtype, 0), int(offset, 0), int(size, 0), name, 0))
        self.assertEqual(rows, OTA)

    def test_migration_requires_explicit_option(self):
        for installed in (LEGACY, SINGLE):
            with self.assertRaises(ValueError):
                validate(OTA, installed, 1_700_000, 5_500_000, False)
            validate(OTA, installed, 1_700_000, 5_500_000, True)

    def test_unknown_layout_rejected_even_with_migration(self):
        changed = list(SINGLE)
        changed[-2] = (1, 0x82, 0xCA0000, 0x350000, 'spiffs', 0)
        with self.assertRaises(ValueError):
            validate(OTA, changed, 1_700_000, 5_500_000, True)

    def test_stale_build_and_oversized_files_rejected(self):
        for target, size, assets in ((SINGLE, 1_700_000, 5_500_000), (OTA, 0, 5_500_000), (OTA, 0x300001, 5_500_000),
                                     (OTA, 1_700_000, 0), (OTA, 1_700_000, 0x680001)):
            with self.assertRaises(ValueError):
                validate(target, OTA, size, assets, True)

    def test_normal_update_after_migration(self):
        validate(OTA, OTA, 0x300000, 0x680000, False)


def image(segments=((0x3C000020, 400), (0x40370000, 70001))):
    """A small image with the structure of the real one."""
    data = bytearray([0xE9, len(segments), 2, 0x4F]) + struct.pack('<I', 0x40370000) + bytes([0xEE]) + bytes(3) + struct.pack('<H', 9) + bytes(9) + b'\x01'
    for address, size in segments:
        data += struct.pack('<II', address, size) + bytes((i * 7 + size) % 251 for i in range(size))
    struct.pack_into('<I', data, 32, 0xABCD5432)
    data += bytes(-(len(data) + 1) % 16) + b'\0'
    return bytes(data + hashlib.sha256(data).digest())


class VersionTests(unittest.TestCase):
    def test_stamped_image_is_consistent(self):
        stamped = version.stamp(image(), 'v1.2.3', 7)
        found = version.describe(stamped)
        self.assertEqual((found['version'], found['project'], found['assets']), ('v1.2.3', 'pda-os', 7))
        self.assertEqual(len(stamped), len(image()))
        checksum, at = 0xEF, 24
        for _ in range(stamped[1]):  # One byte at a time, as the bootloader does.
            size = struct.unpack_from('<I', stamped, at + 4)[0]
            for byte in stamped[at + 8:at + 8 + size]:
                checksum ^= byte
            at += 8 + size
        self.assertEqual(stamped[-33], checksum)
        self.assertEqual(version.describe(version.stamp(stamped, 'v1.2.4', 7))['version'], 'v1.2.4')

    def test_manifest_and_refusals(self):
        stamped = version.stamp(image(), 'v1.2.3', 1)
        manifest = version.manifest(stamped, 'v1.2.3')
        self.assertEqual((manifest['size'], manifest['sha256']), (len(stamped), hashlib.sha256(stamped).hexdigest()))
        broken = bytearray(stamped)
        broken[300] ^= 1
        other_chip = bytearray(stamped)
        other_chip[12] = 5
        for data, expect in ((stamped, 'v1.2.4'), (bytes(broken), None), (bytes(other_chip), None), (stamped[:-1], None), (b'', None)):
            with self.assertRaises(ValueError):
                version.manifest(data, expect)
        with self.assertRaises(ValueError):
            version.stamp(image(), 'v' * 32, 1)


if __name__ == '__main__':
    unittest.main()
