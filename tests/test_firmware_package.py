import hashlib
import struct
import sys
import unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from package_firmware import merged_image, validate_image


def image(payload=b'boot code', mode=2):
    header = bytearray(24)
    header[0:4] = bytes([0xE9, 1, mode, 0x3F])
    struct.pack_into('<H', header, 12, 9)
    header[23] = 1
    body = header + struct.pack('<II', 0x403C0000, len(payload)) + payload
    checksum = 0xEF
    for value in payload:
        checksum ^= value
    body += b'\x00' * (15 - len(body) % 16) + bytes([checksum])
    return bytes(body) + hashlib.sha256(body).digest()


def partitions():
    record = struct.pack('<HBBII16sI', 0x50AA, 0, 0, 0x10000, 0x600000, b'factory', 0)
    return record.ljust(0xC00, b'\xff')


class FirmwarePackagingTests(unittest.TestCase):
    def test_preserve_original_boot_header_and_every_component_byte(self):
        boot, app, parts = image(), image(b'app code'), partitions()
        merged = merged_image(boot, parts, app)
        self.assertEqual(merged[:len(boot)], boot)
        self.assertEqual(merged[2], 2)
        self.assertEqual(merged[0x8000:0x8C00], parts)
        self.assertEqual(merged[0x10000:], app)
        self.assertEqual(merged[0x9000:0x10000], b'\xff' * 0x7000)

    def test_reject_qio_rom_boot_even_with_valid_digest(self):
        with self.assertRaisesRegex(ValueError, 'DIO'):
            merged_image(image(mode=0), partitions(), image())

    def test_reject_corruption_and_truncation(self):
        valid = image()
        for bad in [valid[:-1], valid[:30], valid[:-1] + bytes([valid[-1] ^ 1])]:
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                validate_image(bad, 'bootloader')

    def test_reject_wrong_application_offset(self):
        parts = bytearray(partitions())
        struct.pack_into('<I', parts, 4, 0x20000)
        with self.assertRaisesRegex(ValueError, 'partition'):
            merged_image(image(), parts, image())
