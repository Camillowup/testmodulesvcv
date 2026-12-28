# SPDX-License-Identifier: GPL-3.0-only
"""ppf.py <genra-play_p0_0xb1000.ppf> <PolyendPlay_GENRA.ppf>
The image the way Polyend's own files hold the one for Rev 1: Intel HEX, 16 bytes a line, a segment record (type 02) at
every 64 KB, no start record, CR LF. The Play's update menu lists only files whose names begin with "PolyendPlay"."""
import sys
WIN = 0xB1000
def read(path):
    m, ext, end, seen = bytearray(b"\xff" * WIN), 0, False, 0
    for l in open(path, newline=None):
        b = bytes.fromhex(l.strip()[1:])
        assert not end and l[0] == ":" and sum(b) & 255 == 0 and len(b) == b[0] + 5
        a, t, d = b[1] << 8 | b[2], b[3], b[4:-1]
        if t == 0:
            assert ext + a + len(d) <= WIN
            m[ext + a:ext + a + len(d)] = d; seen += len(d)
        elif t == 2: ext = int.from_bytes(d, "big") << 4
        elif t == 4: ext = int.from_bytes(d, "big") << 16
        elif t == 1: end = True
    assert end and seen == WIN
    return bytes(m)
def rec(t, a, d):
    b = bytes([len(d), a >> 8, a & 255, t]) + d
    return ":" + (b + bytes([-sum(b) & 255])).hex().upper() + "\r\n"
m = read(sys.argv[1])
assert m[0x400:0x410].hex() == "ffffffffffffffffffffffffdef9ffff" # anything else could lock the chip
with open(sys.argv[2], "w", newline="") as f:
    for a in range(0, WIN, 16):
        if a and not a & 0xFFFF: f.write(rec(2, 0, (a >> 4).to_bytes(2, "big")))
        f.write(rec(0, a & 0xFFFF, m[a:a + 16]))
    f.write(rec(1, 0, b""))
assert read(sys.argv[2]) == m
print("same", len(m), "bytes in", sys.argv[2])
