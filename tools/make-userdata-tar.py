#!/usr/bin/env python3
"""Pack the system image (userdata-root.img, from the private 'data volume' build) for Odin.

    make-userdata-tar.py OUT.tar.md5 SHA256SUMS PART [PART ...]

PARTs are the gzip pieces from the release, in order. The output is an Odin tar.md5 holding one
Android sparse `userdata.img` (4 KiB blocks): data blocks as RAW chunks, all-zero runs as FILL
chunks, the same chunk types Samsung's own userdata.img uses on this tablet, so every byte of the
image is written and nothing of the old partition shows through. The result is checked by
re-reading it: the expanded sparse data must match the build's SHA-256 and the tar's MD5 is
computed in the same pass. Nothing is flashed here. Dev tool only (runs on the PC).
"""
import gzip
import hashlib
import struct
import sys
import tarfile
import tomllib
from pathlib import Path

BLOCK = 4096
RAW, FILL = 0xCAC1, 0xCAC2
USERDATA = tomllib.loads((Path(__file__).resolve().parents[1] / 'board.toml').read_text())['userdata']
USERDATA_BYTES = (USERDATA['last_lba'] - USERDATA['first_lba'] + 1) * USERDATA['lba_bytes']


class Parts:
    """The split gzip pieces read as one stream."""
    def __init__(self, paths):
        self.files = [open(p, 'rb') for p in paths]

    def read(self, n=-1):
        out = b''
        while self.files and (n < 0 or len(out) < n):
            data = self.files[0].read(-1 if n < 0 else n - len(out))
            if not data:
                self.files.pop(0).close()
                continue
            out += data
        return out


def write(out_path, parts):
    zero = bytes(BLOCK)
    source = gzip.GzipFile(fileobj=Parts(parts))
    with open(out_path, 'wb') as out:
        out.write(bytes(512 + 28))                    # tar header and sparse header, filled in at the end
        chunks = blocks = 0
        run_type, run_blocks, run_data = None, 0, []

        def flush():
            nonlocal chunks, run_type, run_blocks, run_data
            if not run_blocks:
                return
            if run_type == RAW:
                out.write(struct.pack('<HHII', RAW, 0, run_blocks, 12 + run_blocks * BLOCK))
                out.writelines(run_data)
            else:
                out.write(struct.pack('<HHIII', FILL, 0, run_blocks, 16, 0))
            chunks += 1
            run_type, run_blocks, run_data = None, 0, []

        while True:
            block = source.read(BLOCK)
            if not block:
                break
            if len(block) != BLOCK:
                raise SystemExit('image size is not a multiple of 4 KiB')
            kind = FILL if block == zero else RAW
            # RAW runs are kept to 64 MiB so a run never needs much memory.
            if kind != run_type or (kind == RAW and run_blocks == 16384):
                flush()
                run_type = kind
            run_blocks += 1
            if kind == RAW:
                run_data.append(block)
            blocks += 1
        flush()
        if blocks * BLOCK > USERDATA_BYTES:
            raise SystemExit(f'image is {blocks * BLOCK} bytes, userdata holds {USERDATA_BYTES}')
        member = out.tell() - 512
        out.write(bytes((-member) % 512 + 1024))     # tar padding and end-of-archive blocks
        info = tarfile.TarInfo('userdata.img')
        info.size, info.mode = member, 0o644
        header = info.tobuf(format=tarfile.USTAR_FORMAT)   # raises if the member is too large for ustar (8 GiB)
        out.seek(0)
        out.write(header)
        out.write(struct.pack('<IHHHHIIII', 0xED26FF3A, 1, 0, 28, 12, BLOCK, blocks, chunks, 0))
    return blocks, chunks


def check(out_path, expected_sha256):
    """One pass: MD5 of the tar, and the SHA-256 of the image the sparse data expands to."""
    md5, sha = hashlib.md5(), hashlib.sha256()
    with open(out_path, 'rb') as tar:
        def take(n):
            data = tar.read(n)
            if len(data) != n:
                raise SystemExit('short tar')
            md5.update(data)
            return data
        take(512)
        magic, _, _, _, _, block, total, chunks, _ = struct.unpack('<IHHHHIIII', take(28))
        assert magic == 0xED26FF3A and block == BLOCK
        for _ in range(chunks):
            kind, _, count, size = struct.unpack('<HHII', take(12))
            if kind == RAW:
                for _ in range(count):
                    sha.update(take(BLOCK))
            else:
                take(4)
                zero = bytes(BLOCK)
                for _ in range(count):
                    sha.update(zero)
        for data in iter(lambda: tar.read(1 << 20), b''):
            md5.update(data)
    if sha.hexdigest() != expected_sha256:
        raise SystemExit(f'image sha256 {sha.hexdigest()} does not match the build {expected_sha256}')
    return md5.hexdigest()


def main():
    if len(sys.argv) < 4:
        raise SystemExit(__doc__)
    out, sums, parts = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3:]
    expected = sums.read_text().split()[0]
    blocks, chunks = write(out, sorted(parts))
    digest = check(out, expected)
    with open(out, 'ab') as handle:
        handle.write(f'{digest}  {out.name[:-4]}\n'.encode())
    print(f'{out}: userdata.img {blocks * BLOCK} bytes in {chunks} chunks, image sha256 {expected} verified')


if __name__ == '__main__':
    main()
