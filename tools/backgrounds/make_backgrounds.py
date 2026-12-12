#!/usr/bin/env python3
"""Draws the default backgrounds of the scene templates (data/backgrounds/personal.png, tournament.png).

An original abstract design in the colours of a battle screen: a deep navy base with indigo glows, a field of
hexagonal dots that brightens towards the bottom, translucent diagonal bands and a few thin light lines. The
streamer's background is blue and purple; the tournament's is blue on the left and crimson on the right, like the
match card. No game artwork, logo or font is used. Standard library only (zlib), 1920x1080.

Usage: python3 tools/backgrounds/make_backgrounds.py [output-dir]   (default: data/backgrounds)
"""
import math
import os
import struct
import sys
import zlib

W, H = 1920, 1080


def write_png(path, rows):
    raw = b"".join(b"\x00" + bytes(r) for r in rows)

    def chunk(tag, body):
        return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def smooth(e0, e1, x):
    t = min(1.0, max(0.0, (x - e0) / (e1 - e0)))
    return t * t * (3 - 2 * t)


# A soft round glow: centre, radius, colour, strength.
def glow(cx, cy, r, colour, k):
    return (cx, cy, 1.0 / (r * r), colour, k)


# A light line: points (x, y) with x*cos(a) + y*sin(a) = p; colour, core and halo widths in pixels.
def line(angle_deg, through, colour, core=1.2, halo=9.0, strength=1.0):
    a = math.radians(angle_deg)
    c, s = math.cos(a), math.sin(a)
    return (c, s, through[0] * c + through[1] * s, colour, core, halo, strength)


def render(kind):
    tournament = kind == "tournament"
    if tournament:
        glows = [glow(-150, 540, 950, (40, 62, 210), 0.55), glow(2070, 540, 950, (196, 28, 84), 0.55),
                 glow(960, -260, 700, (90, 70, 180), 0.35)]
        # Nearly upright lines in the side margins beside the game, mirrored left (blue) and right (pink).
        lines = [line(3, (110, 0), (120, 170, 255), strength=0.8), line(-3, (1810, 0), (255, 90, 150), strength=0.8),
                 line(-4, (40, 0), (90, 220, 255), core=0.8, halo=6, strength=0.5),
                 line(4, (1880, 0), (255, 120, 190), core=0.8, halo=6, strength=0.5)]
    else:
        glows = [glow(1450, -150, 1050, (96, 52, 200), 0.65), glow(250, 1200, 950, (30, 64, 180), 0.55),
                 glow(1900, 900, 600, (150, 40, 170), 0.30)]
        lines = [line(62, (1180, 0), (255, 80, 190)), line(57, (1420, 0), (90, 225, 255), strength=0.8),
                 line(122, (760, 1080), (255, 110, 210), core=0.8, halo=6, strength=0.5)]
    spacing = 24.0
    row_h = spacing * math.sqrt(3) / 2
    exp, sqrt = math.exp, math.sqrt
    rows = []
    for y in range(H):
        fy = y / (H - 1)
        br, bg_, bb = 14 - 6 * fy, 13 - 5 * fy, 44 - 16 * fy
        dot_level = 0.05 + 0.42 * fy ** 2.2
        r_idx = math.floor(y / row_h)
        dy = y - (r_idx + 0.5) * row_h
        dy2 = dy * dy
        shift = spacing / 2 if r_idx % 2 else 0.0
        vig_y = ((y - 540) / 540) ** 2
        gy = [(cx, (y - cy) ** 2, inv, col, k) for cx, cy, inv, col, k in glows]
        ly = [(c, s * y - p, col, core, halo, st) for c, s, p, col, core, halo, st in lines]
        out = bytearray(W * 3)
        for x in range(W):
            r, g, b = br, bg_, bb
            for cx, ddy, inv, col, k in gy:
                w = exp(-((x - cx) ** 2 + ddy) * inv) * k
                r += col[0] * w
                g += col[1] * w
                b += col[2] * w
            if tournament:
                # Left blue, right crimson, divided by a slanted soft edge through the middle.
                t = smooth(-260, 260, (x - 960) + (y - 540) * 0.35)
                edge = 0.22 * (abs(x - 960) / 960) ** 1.3
                r += (40 + 150 * t) * edge
                g += (60 - 35 * t) * edge
                b += (210 - 130 * t) * edge
            # Translucent diagonal bands.
            if (x * 0.94 + y * 0.34) % 520 < 150:
                r += 5.5
                g += 4.5
                b += 11.5
            # Hexagonal dots.
            dx = (x - shift) % spacing - spacing / 2
            dist = sqrt(dx * dx + dy2)
            if dist < 3.2:
                a = (1 - smooth(1.6, 3.2, dist)) * dot_level
                if tournament:
                    dc = (110, 150, 255) if (x - 960) + (y - 540) * 0.35 < 0 else (255, 110, 160)
                else:
                    dc = (80, 215, 255)
                r += dc[0] * a
                g += dc[1] * a
                b += dc[2] * a
            # Light lines.
            for c, off, col, core, halo, st in ly:
                dl = abs(x * c + off)
                if dl < halo * 3:
                    a = st * (exp(-(dl / core) ** 2) * 0.85 + exp(-(dl / halo) ** 2) * 0.22)
                    r += col[0] * a
                    g += col[1] * a
                    b += col[2] * a
            v = 1 - 0.16 * (((x - 960) / 960) ** 2 + vig_y)
            i = x * 3
            out[i] = min(255, max(0, int(r * v)))
            out[i + 1] = min(255, max(0, int(g * v)))
            out[i + 2] = min(255, max(0, int(b * v)))
        rows.append(out)
    return rows


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    out_dir = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "..", "data", "backgrounds")
    os.makedirs(out_dir, exist_ok=True)
    kinds = sys.argv[2:] or ["personal", "tournament"]
    for kind in kinds:
        path = os.path.join(out_dir, kind + ".png")
        write_png(path, render(kind))
        print(path, os.path.getsize(path))


if __name__ == "__main__":
    main()
