#!/usr/bin/env python3
"""Put our kernel field (BootShim + UEFI) into the tablet's own stock recovery image.

Ramdisk, recovery DTBO, DTB table, addresses and command line stay Samsung's, so
only the kernel differs from what its bootloader already accepts.  Run locally:
the result contains Samsung files and must not be published.

    python tools/make-recovery-test.py STOCK_RECOVERY OUR_BOOT_IMG OUT [RAMDISK]

RAMDISK (optional) replaces Samsung's ramdisk, e.g. with the UniXNU payload FAT.
If the image then reaches Samsung's vbmeta, the vbmeta moves to the end of the
partition and the AVB footer is updated to point at it.
"""
import hashlib
import struct
import sys
from pathlib import Path

PARTITION = 64 << 20
TRAILER = b'SEANDROIDENFORCE'


def parse(data):
    """Return (page size, [kernel, ramdisk, second, recovery_dtbo, dtb], end offset)."""
    assert data[:8] == b'ANDROID!' and data[40] == 2, 'not an Android v2 boot image'
    page, = struct.unpack_from('<I', data, 36)
    sizes = [struct.unpack_from('<I', data, at)[0] for at in (8, 16, 24, 1632, 1648)]
    parts, at = [], page
    for size in sizes:
        assert at + size <= len(data), 'truncated image'
        parts.append(data[at:at + size])
        at += -(-size // page) * page
    return page, parts, at


def image_id(parts):
    digest = hashlib.sha1()
    for part in parts:
        digest.update(part + struct.pack('<I', len(part)))
    return digest.digest().ljust(32, b'\0')


def build(stock, ours, ramdisk=None):
    page, parts, end = parse(stock)
    assert stock[end:end + 16] == TRAILER, 'stock image has no SEANDROIDENFORCE trailer'
    assert stock[576:608] == image_id(parts), 'stock header id does not match its contents'
    kernel = parse(ours)[1][0]
    assert kernel[56:60] == b'ARM\x64', 'our kernel field is not an arm64 image'
    new = [kernel, parts[1] if ramdisk is None else ramdisk] + parts[2:]
    pad = lambda blob: blob + b'\0' * (-len(blob) % page)
    header = bytearray(stock[:page])
    struct.pack_into('<I', header, 8, len(kernel))
    struct.pack_into('<I', header, 16, len(new[1]))
    if new[3]:
        struct.pack_into('<Q', header, 1636, page + sum(len(pad(p)) for p in new[:3]))
    header[576:608] = image_id(new)
    out = bytes(header) + b''.join(map(pad, new)) + TRAILER
    assert len(out) <= PARTITION, 'does not fit the partition'
    # Keep Samsung's signed vbmeta and footer.  Without them its bootloader stops
    # verifying at `recovery`, passes no vbmeta values on, and Android boot-loops.
    # The hash no longer matches, which an unlocked bootloader tolerates.
    assert len(stock) == PARTITION and stock[-64:-60] == b'AVBf', 'stock image has no AVB footer'
    vbmeta, size = struct.unpack('>QQ', stock[-44:-28])
    assert stock[vbmeta:vbmeta + 4] == b'AVB0', 'stock vbmeta not found'
    footer = bytearray(stock[-64:])
    blob = stock[vbmeta:vbmeta + size]
    if len(out) > vbmeta:
        vbmeta = (PARTITION - 64 - size) & ~0xFFF
        assert len(out) <= vbmeta, 'image too large to keep a vbmeta in the partition'
        struct.pack_into('>QQ', footer, 12, len(out), vbmeta)  # original size, vbmeta offset
    out = bytearray(out.ljust(PARTITION, b'\0'))
    out[vbmeta:vbmeta + size] = blob
    out[-64:] = footer
    assert parse(out)[1] == new
    return bytes(out)


if __name__ == '__main__':
    if len(sys.argv) not in (4, 5):
        sys.exit(__doc__)
    stock, ours, target = map(Path, sys.argv[1:4])
    ramdisk = Path(sys.argv[4]).read_bytes() if len(sys.argv) == 5 else None
    image = build(stock.read_bytes(), ours.read_bytes(), ramdisk)
    target.write_bytes(image)
    print(f'{target}: {len(image)} bytes, sha256 {hashlib.sha256(image).hexdigest()}')
