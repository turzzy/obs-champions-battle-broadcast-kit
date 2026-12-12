#!/usr/bin/env python3
"""Render two original, silent selection covers. Requires Python and FFmpeg with libx264."""
import argparse
from functools import lru_cache
import math
from pathlib import Path
import subprocess


FPS = 30
LOOP_SECONDS = 10
LIME = (223, 247, 133)
LAVENDER = (220, 203, 255)
VIOLET = (94, 74, 244)
INDIGO = (70, 52, 198)


def smooth(start, finish, time):
    amount = max(0.0, min(1.0, (time - start) / (finish - start)))
    return amount * amount * (3.0 - 2.0 * amount)


@lru_cache(maxsize=1024)
def blend_table(value, alpha):
    return bytes((pixel * (255 - alpha) + value * alpha + 127) // 255 for pixel in range(256))


class Canvas:
    def __init__(self, width, height, pixels=None):
        self.width = width
        self.height = height
        self.pixels = bytearray(width * height * 3) if pixels is None else bytearray(pixels)

    def polygon(self, points, color, opacity):
        points = [(x * self.width, y * self.height) for x, y in points]
        amount = round(opacity * 255)
        if amount == 0:
            return
        edges = list(zip(points, points[1:] + points[:1]))
        top = max(0, math.floor(min(y for _, y in points)))
        bottom = min(self.height, math.ceil(max(y for _, y in points)))
        tables = [blend_table(value, amount) for value in color]
        for y in range(top, bottom):
            center = y + 0.5
            intersections = sorted(
                x0 + (center - y0) * (x1 - x0) / (y1 - y0)
                for (x0, y0), (x1, y1) in edges
                if min(y0, y1) <= center < max(y0, y1)
            )
            for left, right in zip(intersections[::2], intersections[1::2]):
                start = (y * self.width + max(0, math.ceil(left - 0.5))) * 3
                end = (y * self.width + min(self.width, math.ceil(right - 0.5))) * 3
                if end > start:
                    for channel, table in enumerate(tables):
                        self.pixels[start + channel:end + channel:3] = (
                            self.pixels[start + channel:end + channel:3].translate(table)
                        )

    def stroke(self, start, end, width, color, opacity):
        x, y = start
        dx, dy = (end[0] - x) * self.width, (end[1] - y) * self.height
        length = math.hypot(dx, dy)
        if length == 0:
            return
        ox = -dy / length * width / (2 * self.width)
        oy = dx / length * width / (2 * self.height)
        self.polygon([(x + ox, y + oy), (end[0] + ox, end[1] + oy),
                      (end[0] - ox, end[1] - oy), (x - ox, y - oy)], color, opacity)


def arena(width, height):
    canvas = Canvas(width, height)
    for y in range(height):
        v = y / height
        for x in range(width):
            u = x / width
            light = math.exp(-4.6 * ((u - .16) ** 2 + (v - .08) ** 2))
            edge = math.exp(-8.0 * ((u - .87) ** 2 + (v - .98) ** 2))
            i = (y * width + x) * 3
            canvas.pixels[i:i + 3] = bytes((
                round(23 + 25 * light + 19 * edge),
                round(16 + 18 * light + 11 * edge),
                round(57 + 52 * light + 41 * edge),
            ))

    # Leave the center open for the caption rendered by OBS.
    canvas.polygon([(-.06, 0), (.31, 0), (.06, 1), (-.31, 1)], VIOLET, .23)
    canvas.polygon([(.94, 0), (1.25, 0), (1, 1), (.69, 1)], VIOLET, .22)
    canvas.stroke((.31, 0), (.06, 1), height * .002, LAVENDER, .18)
    canvas.stroke((.94, 0), (.69, 1), height * .002, LAVENDER, .18)
    return canvas.pixels


def draw_wipe(canvas, time, compact):
    progress = smooth(.30, 5.30, time)
    if not 0.0 < progress < 1.0:
        return
    front = -.27 + 2.62 * progress
    tilt = .25 if compact else .34

    def band(left, right, top, bottom, color, opacity):
        canvas.polygon([
            (front + left - tilt * top, top),
            (front + right - tilt * top, top),
            (front + right - tilt * bottom, bottom),
            (front + left - tilt * bottom, bottom),
        ], color, opacity)

    # Successive panels ride a shared diagonal edge across the whole frame.
    band(-.94, -.55, 0, 1, INDIGO, .35)
    band(-.69, -.31, 0, 1, INDIGO, .8)
    band(-.35, -.058, 0, 1, VIOLET, .89)
    band(-.058, 0, 0, 1, LAVENDER, .42)
    band(-.012, 0, .14, .37, LIME, .94)
    band(-.012, 0, .68, .86, LIME, .82)
    band(.058, .066, .36, .68, LAVENDER, .45)


def render(output, width, height, compact=False):
    base = arena(width, height)
    args = ["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24",
            "-s", f"{width}x{height}", "-r", str(FPS), "-i", "pipe:0", "-an", "-c:v", "libx264",
            "-crf", "18", "-pix_fmt", "yuv420p", "-movflags", "+faststart", str(output)]
    with subprocess.Popen(args, stdin=subprocess.PIPE) as encoder:
        for index in range(LOOP_SECONDS * FPS):
            canvas = Canvas(width, height, base)
            time = index / FPS
            draw_wipe(canvas, time, compact)
            encoder.stdin.write(canvas.pixels)
        encoder.stdin.close()
        if encoder.wait():
            raise RuntimeError(f"FFmpeg could not encode {output}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, nargs="?", default=Path("data/covers"))
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    render(args.output / "full.mp4", 1280, 720)
    render(args.output / "moves.mp4", 960, 540, compact=True)


if __name__ == "__main__":
    main()
