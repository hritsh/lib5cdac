#!/usr/bin/env python3
"""Print an Apple PacketLogger capture. Addresses may appear: do not publish the output."""
import struct, sys
d = open(sys.argv[1], "rb").read(); i = 0; t0 = None
N = {0: "CMD >", 1: "EVT <", 2: "ACL >", 3: "ACL <", 0xFC: "LOG"}
while i + 13 <= len(d):
    n, s, us, k = struct.unpack(">IIIB", d[i:i+13]); p = d[i+13:i+4+n]; i += 4 + n
    t = s + us / 1e6; t0 = t0 or t
    print(f"{t-t0:8.3f} {N.get(k, hex(k))} ", p.decode(errors='replace').strip() if k == 0xFC else p[:48].hex(" "))
