#!/usr/bin/env python3
"""Test the image-only Weft path across rapid horizontal turns.

Run with the path to weft_test. Set CARD=llvmpipe and point VK_DRIVER_FILES
at Lavapipe for a CPU-only run. The pre-rendered sequence includes the true
quarter frames, a stationary foreground and a HUD, but no motion or depth.
"""
import math
from pathlib import Path
import re
import subprocess
import sys
import tempfile


def samples(directory):
    width, height = 800, 450
    wall = []
    for y in range(height):
        row = bytearray()
        for x in range(width + 400):
            light = 46 + 8 * math.sin(x * 0.023 + y * 0.014) + 8 * math.sin(x * 0.061 - y * 0.079)
            light += 12 * math.sin(x * 0.012 + (y * 0.011) ** 2)
            if (x + (y // 64) * 52) % 101 < 3 or y % 64 < 2:
                light *= 0.68
            if any(start <= x < start + 32 for start in (86, 343, 736, 811, 993)):
                light *= 0.42
            if (x - 440) ** 2 + (y - 220) ** 2 < 72**2 or (x - 789) ** 2 + (y - 55) ** 2 < 105**2:
                light += 75
            v = int(light)
            row.extend((v + 4, v, v - 3, 255))
        wall.append(row)

    # Four real intervals before the coarse search limit and four beyond it.
    # At 800 px wide, each percent of motion is two pixels per quarter frame.
    offset = 125
    for turn, percent in enumerate([2, -8, 13, -16, 20, -22, 24, -25]):
        for step in range(5):
            start = 4 * (offset + step * percent * 2)
            frame = bytearray()
            for y, line in enumerate(wall):
                row = line[start:start + width * 4]
                if y > 98:
                    radius = 38 if y < 211 else 60
                    row[4 * (400 - radius):4 * (400 + radius)] = bytes([19, 18, 24, 255]) * (2 * radius)
                if 30 < y < 40:
                    row[88:488] = bytes([230, 226, 222, 255]) * 100
                frame.extend(row)
            (directory / f"{turn * 4 + step + 1:03d}.rgba").write_bytes(frame)
        offset += percent * 8


def main(binary):
    with tempfile.TemporaryDirectory() as directory:
        samples(Path(directory))
        # A fast pan exposes background, but even there the tracked frames
        # should beat the stationary blend over the four pairs together.
        for begin, end, margin in [(1, 17, 4.0), (17, 33, 0.1)]:
            result = subprocess.check_output([binary, "replaymult", directory, "800", "450", "4", str(begin), str(end)], text=True)
            print(result, end="")
            match = re.search(r"x4 over 4 pairs: Weft ([\d.]+) dB .* plain blend ([\d.]+) dB", result)
            if not match or float(match[1]) < float(match[2]) + margin:
                raise SystemExit("Lost the horizontal turn without motion vectors")


if __name__ == "__main__":
    main(sys.argv[1])
