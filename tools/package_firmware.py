#!/usr/bin/env python3
"""Package Cardputer/Adv firmware without rewriting the ROM boot header.

The ESP32-S3 Arduino bootloader starts in DIO even when its later flash driver
uses QIO. Forcing merge_bin --flash_mode qio makes ROM boot fail before setup().
"""
import argparse
import hashlib
import json
import re
import struct
from pathlib import Path


def validate_image(data, label):
    if len(data) < 24 or data[0] != 0xE9 or not 1 <= data[1] <= 16:
        raise ValueError(f'{label}: invalid ESP image header')
    if struct.unpack_from('<H', data, 12)[0] != 9:
        raise ValueError(f'{label}: expected ESP32-S3 chip ID')
    if data[2] != 2 or data[3] != 0x3F:
        raise ValueError(f'{label}: expected unchanged DIO / 80MHz / 8MB header')
    pos = 24
    checksum = 0xEF
    for _ in range(data[1]):
        if pos + 8 > len(data):
            raise ValueError(f'{label}: truncated segment header')
        length = struct.unpack_from('<I', data, pos + 4)[0]
        pos += 8
        if pos + length > len(data):
            raise ValueError(f'{label}: truncated segment')
        for value in data[pos:pos + length]:
            checksum ^= value
        pos += length
    checksum_at = (pos // 16 + 1) * 16 - 1
    if checksum_at >= len(data) or data[checksum_at] != checksum:
        raise ValueError(f'{label}: invalid image checksum')
    if data[23] != 1:
        raise ValueError(f'{label}: expected appended image SHA-256')
    end = checksum_at + 1
    if data[end:end + 32] != hashlib.sha256(data[:end]).digest():
        raise ValueError(f'{label}: invalid image SHA-256')


def merged_image(bootloader, partitions, application):
    validate_image(bootloader, 'bootloader')
    validate_image(application, 'application')
    if len(bootloader) > 0x8000 or len(partitions) != 0xC00 or len(application) > 0x600000:
        raise ValueError('Image exceeds project partition boundaries')
    factory = None
    for at in range(0, len(partitions), 32):
        magic, kind, subtype, offset, size, name, _ = struct.unpack_from('<HBBII16sI', partitions, at)
        if magic == 0x50AA and kind == 0 and subtype == 0:
            factory = (offset, size)
    if factory != (0x10000, 0x600000):
        raise ValueError('Unexpected factory partition offset/size')
    merged = bytearray(b'\xff' * (0x10000 + len(application)))
    for address, data in [(0, bootloader), (0x8000, partitions), (0x10000, application)]:
        merged[address:address + len(data)] = data
    # All component bytes, including SHA-256 and flash mode, stay untouched.
    assert merged[:len(bootloader)] == bootloader
    assert merged[0x9000:0x10000] == b'\xff' * 0x7000
    return bytes(merged)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, default=Path('.pio/build/cardputer'))
    parser.add_argument('--version', required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if not re.fullmatch(r'\d+\.\d+\.\d+', args.version):
        parser.error('version must be x.y.z')
    boot = (args.build_dir / 'bootloader.bin').read_bytes()
    parts = (args.build_dir / 'partitions.bin').read_bytes()
    app = (args.build_dir / 'firmware.bin').read_bytes()
    merged = merged_image(boot, parts, app)
    args.output.mkdir(parents=True, exist_ok=True)
    files = {}
    for suffix, data, address in [('app', app, '0x10000'), ('merged', merged, '0x0')]:
        name = f'CardputerDict-{args.version}-{suffix}.bin'
        (args.output / name).write_bytes(data)
        files[name] = {'bytes': len(data), 'sha256': hashlib.sha256(data).hexdigest(), 'address': address}
    manifest = {'version': args.version, 'chip': 'ESP32-S3', 'flash_size': '8MB',
                'rom_boot_mode': 'DIO', 'flash_frequency': '80MHz',
                'component_bytes_unchanged': True, 'nvs_blank_in_merged': True, 'firmware': files}
    (args.output / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    print(json.dumps(manifest, indent=2))


if __name__ == '__main__':
    main()
