#!/usr/bin/env python3
"""Draws the Stream Deck plugin's icons (PNG, no image library needed).

    python3 make_icons.py <plugin>.sdPlugin

Motif: the opponent's six as a 2x3 grid of cards; marked cards are yellow (as on the keys the OBS plugin draws).
"""
import os
import struct
import sys
import zlib

BACK = (20, 26, 36, 255)
CARD = (70, 82, 100, 255)
MARK = (255, 200, 61, 255)
WHITE = (255, 255, 255, 255)
CLEAR = (0, 0, 0, 0)


def png(path, w, h, px):
    raw = b"".join(b"\x00" + bytes(c for x in range(w) for c in px[y * w + x]) for y in range(h))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    data = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    data += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(data)


def render(size, shapes, back):
    """shapes: callables (u, v) -> colour or None, u/v in 0..1. 4x4 supersampling."""
    ss = 4
    out = []
    for y in range(size):
        for x in range(size):
            acc = [0.0, 0.0, 0.0, 0.0]
            for sy in range(ss):
                for sx in range(ss):
                    u, v = (x + (sx + 0.5) / ss) / size, (y + (sy + 0.5) / ss) / size
                    c = back
                    for s in shapes:
                        r = s(u, v)
                        if r is not None:
                            c = r
                    a = c[3] / 255.0
                    for k in range(3):
                        acc[k] += c[k] * a
                    acc[3] += a
            n = ss * ss
            alpha = acc[3] / n
            out.append(tuple(int(round(acc[k] / acc[3])) if acc[3] else 0 for k in range(3)) + (int(round(alpha * 255)),))
    return out


def rrect(x0, y0, x1, y1, r, col):
    def f(u, v):
        if not (x0 <= u <= x1 and y0 <= v <= y1):
            return None
        cx, cy = min(max(u, x0 + r), x1 - r), min(max(v, y0 + r), y1 - r)
        return col if (u - cx) ** 2 + (v - cy) ** 2 <= r * r else None
    return f


def ring(cx, cy, r0, r1, col):
    return lambda u, v: col if r0 * r0 <= (u - cx) ** 2 + (v - cy) ** 2 <= r1 * r1 else None


def bar(cx, cy, length, width, slope, col):
    # a line through (cx, cy) with direction (1, slope), clipped to `length`
    import math
    d = math.hypot(1, slope)
    dx, dy = 1 / d, slope / d

    def f(u, v):
        t = (u - cx) * dx + (v - cy) * dy
        n = abs((u - cx) * -dy + (v - cy) * dx)
        return col if abs(t) <= length / 2 and n <= width / 2 else None
    return f


def tri(points, col):
    (ax, ay), (bx, by), (cx, cy) = points

    def side(px, py, x1, y1, x2, y2):
        return (px - x2) * (y1 - y2) - (x1 - x2) * (py - y2)

    def f(u, v):
        d1, d2, d3 = side(u, v, ax, ay, bx, by), side(u, v, bx, by, cx, cy), side(u, v, cx, cy, ax, ay)
        neg, pos = d1 < 0 or d2 < 0 or d3 < 0, d1 > 0 or d2 > 0 or d3 > 0
        return col if not (neg and pos) else None
    return f


def arc(cx, cy, r0, r1, col, a0, a1):
    import math

    def f(u, v):
        d = (u - cx) ** 2 + (v - cy) ** 2
        if not (r0 * r0 <= d <= r1 * r1):
            return None
        a = math.degrees(math.atan2(v - cy, u - cx)) % 360
        return col if (a0 <= a <= a1 if a0 <= a1 else a >= a0 or a <= a1) else None
    return f


TOURNAMENT = {
    # +1: a plus sign
    "score": lambda c: [rrect(0.2, 0.44, 0.8, 0.56, 0.03, c), rrect(0.44, 0.2, 0.56, 0.8, 0.03, c)],
    # undo: an open circle with an arrow head
    "undo": lambda c: [arc(0.52, 0.55, 0.2, 0.3, c, 200, 160), tri([(0.12, 0.36), (0.4, 0.36), (0.26, 0.6)], c)],
    # next: play then a bar
    "next": lambda c: [tri([(0.2, 0.2), (0.2, 0.8), (0.66, 0.5)], c), rrect(0.68, 0.2, 0.8, 0.8, 0.02, c)],
    # feed: a screen on a stand
    "feed": lambda c: [rrect(0.12, 0.2, 0.88, 0.66, 0.05, c), rrect(0.44, 0.66, 0.56, 0.78, 0.0, c),
                       rrect(0.3, 0.76, 0.7, 0.84, 0.02, c)],
    # 個人配信
    # name mosaic: a checkered bar
    "namemask": lambda c: [rrect(0.14 + 0.18 * i, 0.32 + 0.18 * (i % 2), 0.3 + 0.18 * i, 0.5 + 0.18 * (i % 2), 0.02, c)
                           for i in range(4)],
    # selection cover: a frame with its lower part covered
    "cover": lambda c: [rrect(0.14, 0.18, 0.86, 0.26, 0.02, c), rrect(0.14, 0.18, 0.22, 0.82, 0.02, c),
                        rrect(0.78, 0.18, 0.86, 0.82, 0.02, c), rrect(0.14, 0.46, 0.86, 0.82, 0.04, c)],
    # highlight: a flag
    "marker": lambda c: [rrect(0.24, 0.16, 0.32, 0.86, 0.02, c), tri([(0.32, 0.18), (0.32, 0.56), (0.8, 0.37)], c)],
    # counter: a plus in a ring
    "counter": lambda c: [ring(0.5, 0.5, 0.34, 0.43, c), rrect(0.3, 0.45, 0.7, 0.55, 0.02, c),
                          rrect(0.45, 0.3, 0.55, 0.7, 0.02, c)],
    # clear lists: three lines struck through
    "clearlists": lambda c: [rrect(0.18, 0.24 + 0.2 * i, 0.82, 0.34 + 0.2 * i, 0.03, c) for i in range(3)]
                            + [bar(0.5, 0.5, 0.9, 0.08, 1, c)],
    # today's record: a check mark
    "record": lambda c: [bar(0.36, 0.6, 0.3, 0.12, 1, c), bar(0.6, 0.48, 0.56, 0.12, -1.1, c)],
}


def grid(marked, card, mark, margin=0.14, gap=0.06):
    shapes = []
    cw = (1 - 2 * margin - gap) / 2
    ch = (1 - 2 * margin - 2 * gap) / 3
    for i in range(6):
        c, r = i % 2, i // 2
        x0, y0 = margin + c * (cw + gap), margin + r * (ch + gap)
        shapes.append(rrect(x0, y0, x0 + cw, y0 + ch, min(cw, ch) * 0.25, mark if i in marked else card))
    return shapes


def main(out):
    img = os.path.join(out, "imgs")
    os.makedirs(img, exist_ok=True)
    for name, size, shapes, back in [
        ("plugin", 256, grid({0, 3, 4}, CARD, MARK), BACK),
        ("plugin@2x", 512, grid({0, 3, 4}, CARD, MARK), BACK),
        ("category", 28, grid(set(), WHITE, WHITE, 0.1, 0.1), CLEAR),
        ("category@2x", 56, grid(set(), WHITE, WHITE, 0.1, 0.1), CLEAR),
        ("action-slot", 20, grid({0}, (255, 255, 255, 110), WHITE, 0.08, 0.1), CLEAR),
        ("action-slot@2x", 40, grid({0}, (255, 255, 255, 110), WHITE, 0.08, 0.1), CLEAR),
        ("key-slot", 72, grid({0}, CARD, MARK, 0.2, 0.06), BACK),
        ("key-slot@2x", 144, grid({0}, CARD, MARK, 0.2, 0.06), BACK),
    ]:
        png(os.path.join(img, name + ".png"), size, size, render(size, shapes, back))
    for name, shapes in TOURNAMENT.items():
        for suffix, size, col, back in [("", 20, WHITE, CLEAR), ("@2x", 40, WHITE, CLEAR)]:
            png(os.path.join(img, f"action-{name}{suffix}.png"), size, size, render(size, shapes(col), back))
        key_col = MARK
        for suffix, size in [("", 72), ("@2x", 144)]:
            png(os.path.join(img, f"key-{name}{suffix}.png"), size, size, render(size, shapes(key_col), BACK))
    cross = lambda col: [ring(0.5, 0.5, 0.33, 0.43, col), bar(0.5, 0.5, 0.42, 0.1, 1, col), bar(0.5, 0.5, 0.42, 0.1, -1, col)]
    for name, size, col, back in [("action-clear", 20, WHITE, CLEAR), ("action-clear@2x", 40, WHITE, CLEAR),
                                  ("key-clear", 72, MARK, BACK), ("key-clear@2x", 144, MARK, BACK)]:
        png(os.path.join(img, name + ".png"), size, size, render(size, cross(col), back))


if __name__ == "__main__":
    main(sys.argv[1])
