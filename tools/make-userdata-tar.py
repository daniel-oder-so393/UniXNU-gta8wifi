#!/usr/bin/env python3
"""Pack the system image (userdata-root.img, from the private 'data volume' build) for Odin.

    make-userdata-tar.py [--single] OUT.tar.md5 SHA256SUMS PART [PART ...]

--single writes one file whatever its size (GNU tar size field past 8 GiB, for Odin 3.14.4).

PARTs are the gzip pieces from the release, in order. Odin's tar holds a file below 8 GiB and this
bootloader (LK) has no LZ4, so the image is cut into OUT-A.tar.md5, OUT-B.tar.md5 (...), flashed to
userdata one after the other: each writes its own range and marks the rest DONT_CARE, which the
bootloader skips. Each holds an Android sparse `userdata.img` (4 KiB blocks): data blocks as RAW chunks, all-zero runs as FILL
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
RAW, FILL, DONT_CARE = 0xCAC1, 0xCAC2, 0xCAC3
RAW_BUDGET = 7 * 2**30 + 2**29    # 7.5 GiB of data per file: ustar holds a member below 8 GiB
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


class Sparse:
    """One Odin tar.md5 holding a sparse userdata.img; blocks it does not carry are DONT_CARE."""
    def __init__(self, path, skip):
        self.out = open(path, 'wb')
        self.out.write(bytes(512 + 28))           # tar header and sparse header, filled in by close()
        self.chunks = self.blocks = self.raw = 0
        self.kind, self.count, self.data = None, 0, []
        if skip:
            self.dont_care(skip)

    def dont_care(self, count):
        self.out.write(struct.pack('<HHII', DONT_CARE, 0, count, 12))
        self.chunks += 1
        self.blocks += count

    def flush(self):
        if not self.count:
            return
        if self.kind == RAW:
            self.out.write(struct.pack('<HHII', RAW, 0, self.count, 12 + self.count * BLOCK))
            self.out.writelines(self.data)
            self.raw += self.count * BLOCK
        else:
            self.out.write(struct.pack('<HHIII', FILL, 0, self.count, 16, 0))
        self.chunks += 1
        self.blocks += self.count
        self.kind, self.count, self.data = None, 0, []

    def add(self, kind, block):
        # RAW runs are kept to 64 MiB so a run never needs much memory.
        if kind != self.kind or (kind == RAW and self.count == 16384):
            self.flush()
            self.kind = kind
        self.count += 1
        if kind == RAW:
            self.data.append(block)

    def close(self, total):
        self.flush()
        if self.blocks < total:
            self.dont_care(total - self.blocks)
        member = self.out.tell() - 512
        self.out.write(bytes((-member) % 512 + 1024))   # tar padding and end-of-archive blocks
        info = tarfile.TarInfo('userdata.img')
        info.size, info.mode = member, 0o644
        # GNU base-256 size for a member of 8 GiB or more (--single); plain ustar otherwise.
        header = info.tobuf(format=tarfile.GNU_FORMAT if member >= 8 << 30 else tarfile.USTAR_FORMAT)
        assert len(header) == 512
        self.out.seek(0)
        self.out.write(header)
        self.out.write(struct.pack('<IHHHHIIII', 0xED26FF3A, 1, 0, 28, 12, BLOCK, total, self.chunks, 0))
        self.out.close()


def write(outs, parts):
    """Fill outs[0] up to RAW_BUDGET bytes of data, then the next one; returns the image size in blocks."""
    zero = bytes(BLOCK)
    source = gzip.GzipFile(fileobj=Parts(parts))
    writers = [Sparse(outs[0], 0)]
    blocks = 0
    while True:
        block = source.read(BLOCK)
        if not block:
            break
        if len(block) != BLOCK:
            raise SystemExit('image size is not a multiple of 4 KiB')
        kind = FILL if block == zero else RAW
        if kind == RAW and writers[-1].raw + (writers[-1].count + 1) * BLOCK > RAW_BUDGET:
            if len(writers) == len(outs):
                raise SystemExit('the image needs more output files')
            writers[-1].flush()
            writers.append(Sparse(outs[len(writers)], blocks))
        writers[-1].add(kind, block)
        blocks += 1
    if blocks * BLOCK > USERDATA_BYTES:
        raise SystemExit(f'image is {blocks * BLOCK} bytes, userdata holds {USERDATA_BYTES}')
    for writer in writers:
        writer.close(blocks)
    return blocks, len(writers)


def check(paths, expected_sha256):
    """Overlay the files in flash order and hash the image they write; returns each tar's MD5.

    Each file must write one contiguous range and the ranges must follow each other exactly."""
    sha, digests, done = hashlib.sha256(), [], 0
    zero = bytes(BLOCK)
    for path in paths:
        md5 = hashlib.md5()
        with open(path, 'rb') as tar:
            def take(n):
                data = tar.read(n)
                if len(data) != n:
                    raise SystemExit('short tar')
                md5.update(data)
                return data
            take(512)
            magic, _, _, _, _, block, total, chunks, _ = struct.unpack('<IHHHHIIII', take(28))
            assert magic == 0xED26FF3A and block == BLOCK
            at, wrote = 0, False
            for _ in range(chunks):
                kind, _, count, size = struct.unpack('<HHII', take(12))
                if kind == DONT_CARE:
                    assert (not wrote and at + count == done) or (wrote and at + count == total), 'file leaves a gap or overlaps'
                    at += count
                    continue
                assert at == done, 'file leaves a gap or overlaps'
                if kind == RAW:
                    for _ in range(count):
                        sha.update(take(BLOCK))
                else:
                    take(4)
                    for _ in range(count):
                        sha.update(zero)
                at += count
                done += count
                wrote = True
            assert at == total
            for data in iter(lambda: tar.read(1 << 20), b''):
                md5.update(data)
        digests.append(md5.hexdigest())
    assert done == total, 'the files do not cover the whole image'
    if sha.hexdigest() != expected_sha256:
        raise SystemExit(f'image sha256 {sha.hexdigest()} does not match the build {expected_sha256}')
    return digests


def main():
    global RAW_BUDGET
    single = sys.argv[1:2] == ['--single']
    args = sys.argv[2:] if single else sys.argv[1:]
    if len(args) < 3:
        raise SystemExit(__doc__)
    out, sums, parts = Path(args[0]), Path(args[1]), args[2:]
    if single:
        RAW_BUDGET = 1 << 62
    expected = sums.read_text().split()[0]
    stem = out.name[:-len('.tar.md5')]
    outs = [out] if single else [out.with_name(f'{stem}{suffix}.tar.md5') for suffix in ('-A', '-B', '-C')]
    blocks, used = write(outs, sorted(parts))
    outs = outs[:used]
    for path, digest in zip(outs, check(outs, expected)):
        with open(path, 'ab') as handle:
            handle.write(f'{digest}  {path.name[:-4]}\n'.encode())
    print(f'userdata.img {blocks * BLOCK} bytes, image sha256 {expected} verified; flash in this order: '
          + ', '.join(p.name for p in outs))


if __name__ == '__main__':
    main()
