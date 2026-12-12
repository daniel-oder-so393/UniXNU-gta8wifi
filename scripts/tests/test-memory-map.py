#!/usr/bin/env python3
"""Check the UEFI memory table against the reserved memory in dts/bbk-a2.dts.

1. No two regions overlap (Silicium's MemoryPeim dead-loops on overlap).
2. No RAM handed to the allocator touches a reserved range.
3. DRAM regions stay inside the device tree's memory node.
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
table = (ROOT / 'uefi/Platforms/Unisoc/bbkA2Pkg/Library/MemoryMapLib/MemoryMapLib.c').read_text(encoding='utf-8')
dts = (ROOT / 'dts/bbk-a2.dts').read_text(encoding='utf-8')

regions = [(m[1], int(m[2], 16), int(m[2], 16) + int(m[3], 16), m[4], m[5]) for m in re.finditer(
    r'^\s*\{"([^"]+)",\s*(0x[0-9A-Fa-f]+),\s*(0x[0-9A-Fa-f]+),\s*(\w+),\s*(\w+)', table, re.M)]
node = re.search(r'reserved-memory\s*\{(.*?)\n\t\};', dts, re.S)[1]
reserved = [(m[1], int(m[2], 16), int(m[2], 16) + int(m[3], 16)) for m in re.finditer(
    r'([\w-]+@[0-9a-f]+)\s*\{[^}]*?reg = <0 (0x[0-9a-f]+) 0 (0x[0-9a-f]+)>', node)]
ram = re.search(r'memory@80000000\s*\{.*?reg = <0 (0x[0-9a-f]+) (\w+) (0x[0-9a-f]+)>', dts, re.S)
ram_start = int(ram[1], 16)
ram_end = ram_start + (int(ram[2], 0) << 32) + int(ram[3], 16)
assert len(regions) > 30 and len(reserved) > 15, (len(regions), len(reserved))

ordered = sorted(regions, key=lambda r: r[1])
for a, b in zip(ordered, ordered[1:]):
    assert a[2] <= b[1], f'overlap: {a[0]} ends {a[2]:#x}, {b[0]} starts {b[1]:#x}'
for name, start, end, hob, kind in regions:
    if hob != 'AddMem':
        continue
    assert ram_start <= start and end <= ram_end, f'{name} is outside the memory node'
    if kind == 'SYS_MEM':
        for rname, rstart, rend in reserved:
            assert end <= rstart or rend <= start, f'{name} hands out {rname}'
print(f'memory map ok: {len(regions)} regions, {len(reserved)} reserved ranges')
