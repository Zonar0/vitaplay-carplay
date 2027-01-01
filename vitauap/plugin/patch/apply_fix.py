#!/usr/bin/env python3
"""Turns softap.skprx (built from softap.c) into vitauap.skprx: same file, with the fixes of fix.s.

    apply_fix.py softap.skprx fix.bin vitauap.skprx

Every place that is changed is checked first: a build that differs from the expected one is refused
rather than patched blindly.
"""
import struct
import sys
import zlib

# (start, end, bytes expected there or None for debug code that is overwritten)
FROM_ASM = [
    (0x3DC, 0x40E, None),
    (0x698, 0x6BC, None),
    (0x1016, 0x101A, "fff737f9"),
    (0x1150, 0x1154, "d4f80c34"),
    (0x116C, 0x1170, "fff7bcf8"),
    (0x11C4, 0x11C8, "d4f82454"),
]
DIRECT = [
    # softap.log: append instead of truncate, so that the app can tell what happened since boot
    (0x13C0, "40f20261", "40f20231"),
    # g_txpd_patch: upstream leaves r3 = 0xfffffffe where SceWlanBt expects 0xfffe. Now:
    #   movs r1,#1 / strb.w r1,[r8,#4] / movs r1,#16 / strh.w r1,[r8,#8] / movw r3,#0xfffe
    (0x2120, "1021a8f80810012188f80410cb4300bf", "012188f804101021a8f808104ff6fe73"),
]


def main(src, asm, dst):
    d = bytearray(open(src, "rb").read())
    fix = open(asm, "rb").read()
    table = struct.unpack_from("<Q", d, 0x58)[0]
    info = [struct.unpack_from("<QQQQ", d, table + 32 * i) for i in range(3)]

    def segment(i):
        off, size, packed, _ = info[i]
        raw = bytes(d[off : off + size])
        return zlib.decompress(raw) if packed == 2 else raw

    if info[0][2] != 2:
        sys.exit("unexpected file: the code is not compressed")
    code = bytearray(segment(0))
    relocs = [struct.unpack_from("<III", segment(2), i)[2] for i in range(0, len(segment(2)), 12)]
    if len(code) != 9196:
        sys.exit(f"unexpected code size {len(code)}, expected 9196: another compiler version?")
    changes = [(a, None if old is None else bytes.fromhex(old), fix[a:b]) for a, b, old in FROM_ASM]
    changes += [(a, bytes.fromhex(old), bytes.fromhex(new)) for a, old, new in DIRECT]
    for at, old, new in changes:
        if old is not None and code[at : at + len(old)] != old:
            sys.exit(f"unexpected bytes at {at:#x}: {code[at:at + len(old)].hex()}, expected {old.hex()}")
        if any(r < at + len(new) and r + 4 > at for r in relocs):
            sys.exit(f"a relocation falls inside the change at {at:#x}")
        code[at : at + len(new)] = new
    room = info[1][0] - info[0][0]
    packed = min((zlib.compress(bytes(code), level) for level in range(1, 10)), key=len)
    if len(packed) > room:
        sys.exit("the fixed code no longer fits once compressed")
    at = info[0][0]
    d[at : at + room] = packed + bytes(room - len(packed))
    struct.pack_into("<Q", d, table + 8, len(packed))
    open(dst, "wb").write(d)


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
