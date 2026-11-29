"""Writes DLMFlightBoard/Assets/DLMFlightBoard.ico: a navy tile with a gold aircraft (standard library only)."""
import math
import struct
import sys
import zlib

NAVY = (10, 18, 31)
GOLD = (242, 184, 75)


def plane_polygon():
    def bez(p0, p1, p2, p3, n=8):
        out = []
        for i in range(1, n + 1):
            t = i / n
            a = (1 - t) ** 3
            b = 3 * (1 - t) ** 2 * t
            c = 3 * (1 - t) * t * t
            d = t ** 3
            out.append((a * p0[0] + b * p1[0] + c * p2[0] + d * p3[0], a * p0[1] + b * p1[1] + c * p2[1] + d * p3[1]))
        return out

    right = [(2.1, -4.0), (14.0, 2.2), (14.0, 4.6), (2.1, 1.8), (1.6, 9.2), (5.6, 12.0), (5.6, 13.8), (0.0, 12.6)]
    pts = [(0.0, -15.0)]
    pts += bez((0, -15), (1.3, -15), (2.1, -13.6), (2.1, -11.5))
    pts += right
    pts += [(-x, y) for x, y in reversed(right[:-1])]
    pts.append((-2.1, -11.5))
    pts += bez((-2.1, -11.5), (-2.1, -13.6), (-1.3, -15), (0, -15))
    # rotate 45 degrees (heading north-east)
    a = math.radians(45)
    return [(x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a)) for x, y in pts]


POLY = plane_polygon()


def inside_poly(x, y):
    c = False
    n = len(POLY)
    j = n - 1
    for i in range(n):
        xi, yi = POLY[i]
        xj, yj = POLY[j]
        if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi) + xi:
            c = not c
        j = i
    return c


def inside_rrect(x, y, s, r):
    # rounded square from 0..s
    cx = min(max(x, r), s - r)
    cy = min(max(y, r), s - r)
    return (x - cx) ** 2 + (y - cy) ** 2 <= r * r


def render(size):
    ss = 4
    rows = []
    margin = size * 0.04
    tile = size - 2 * margin
    radius = tile * 0.22
    scale = tile / 40.0
    for py in range(size):
        row = bytearray()
        for px in range(size):
            acc = [0, 0, 0, 0]
            for sy in range(ss):
                for sx in range(ss):
                    x = px + (sx + 0.5) / ss
                    y = py + (sy + 0.5) / ss
                    tx, ty = x - margin, y - margin
                    if 0 <= tx <= tile and 0 <= ty <= tile and inside_rrect(tx, ty, tile, radius):
                        lx, ly = (tx - tile / 2) / scale, (ty - tile / 2) / scale
                        col = GOLD if inside_poly(lx, ly) else NAVY
                        acc[0] += col[0]
                        acc[1] += col[1]
                        acc[2] += col[2]
                        acc[3] += 255
            n = ss * ss
            a = acc[3] / n
            if a > 0:
                row += bytes((int(acc[0] / (acc[3] / 255)), int(acc[1] / (acc[3] / 255)), int(acc[2] / (acc[3] / 255)), int(a)))
            else:
                row += bytes((0, 0, 0, 0))
        rows.append(bytes(row))
    raw = b"".join(b"\x00" + r for r in rows)

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def main(out):
    sizes = [256, 64, 48, 32, 24, 16]
    pngs = [render(s) for s in sizes]
    header = struct.pack("<HHH", 0, 1, len(sizes))
    offset = 6 + 16 * len(sizes)
    entries = b""
    for s, p in zip(sizes, pngs):
        entries += struct.pack("<BBBBHHII", s % 256, s % 256, 0, 0, 1, 32, len(p), offset)
        offset += len(p)
    with open(out, "wb") as f:
        f.write(header + entries + b"".join(pngs))
    print("wrote", out)


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "DLMFlightBoard/Assets/DLMFlightBoard.ico")
