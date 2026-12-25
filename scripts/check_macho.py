#!/usr/bin/env python3
"""Refuse armv7 binaries containing Thumb functions.

The linker in Xcode 27 omits the Thumb bit from LC_MAIN and from function pointers
in data (ObjC IMPs, callbacks), so iOS jumps into Thumb code in ARM state and
crashes (EXC_ARM_DA_ALIGN). We build with -marm; this catches stray Thumb objects.
"""
import struct, sys
d = open(sys.argv[1], "rb").read()
magic, cpu, _, _, ncmds = struct.unpack_from("<5I", d)
assert magic == 0xFEEDFACE and cpu == 12, "expected a thin 32-bit ARM Mach-O"
o, sym = 28, None
for _ in range(ncmds):
    c, n = struct.unpack_from("<2I", d, o)
    if c == 2: sym = struct.unpack_from("<4I", d, o + 8)
    o += n
thumb = []
for i in range(sym[1]):
    strx, typ, _, desc, _ = struct.unpack_from("<IBBHI", d, sym[0] + 12 * i)
    if typ & 0xE0 == 0 and typ & 0x0E == 0x0E and desc & 8:
        thumb.append(d[sym[2] + strx:d.index(0, sym[2] + strx)].decode())
if thumb: sys.exit(f"{sys.argv[1]}: {len(thumb)} Thumb functions, e.g. {thumb[:5]}. Build them with -marm.")
