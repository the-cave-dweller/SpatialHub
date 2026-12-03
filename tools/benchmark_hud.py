#!/usr/bin/env python3
"""Compare CPU HUD rendering with isolated settings and no test windows."""

import argparse
import hashlib
import itertools
import math
from pathlib import Path
import re
import statistics
import subprocess
import tempfile


CASES = {
    "settings": {"ODYSSEYVK_HUD_PANEL": "0"},
    "desktop-effects": {"ODYSSEYVK_HUD_PANEL": "5", "ODYSSEYVK_HUD_EFECTOS": "desktop"},
    "launcher": {"ODYSSEYVK_HUD_PAD_LAUNCHER": "placement"},
    "guide": {"ODYSSEYVK_HUD_MANDO_ESCRITORIO": "1"},
    "folded-guide": {"ODYSSEYVK_HUD_MANDO_ESCRITORIO": "5"},
    "window-frame": {"ODYSSEYVK_HUD_PAD_WINDOW_FRAME": "1"},
}
PAINT_TIME = re.compile(r"pintado en CPU de \d+x\d+: (\d+(?:\.\d+)?) ms")


def dimensions(text):
    try:
        width, height = map(int, text.split("x"))
    except ValueError:
        raise argparse.ArgumentTypeError("expected WIDTHxHEIGHT") from None
    if width <= 0 or height <= 0:
        raise argparse.ArgumentTypeError("width and height must be positive")
    return width, height


def sandbox(root):
    paths = {
        "HOME": root / "home",
        "XDG_CONFIG_HOME": root / "config",
        "XDG_DATA_HOME": root / "data",
        "XDG_RUNTIME_DIR": root / "runtime",
        "XDG_STATE_HOME": root / "state",
    }
    for path in paths.values():
        path.mkdir(parents=True, mode=0o700)
    return {
        "PATH": "/usr/bin:/bin",
        "ODYSSEYVK_PANTALLAS_PRUEBA": "DP-4|SAM|Odyssey G90XF|3840x2160",
        **{key: str(path) for key, path in paths.items()},
    }


def sample(binary, environment, case, size, image):
    start = [str(binary), "ctl", "hud", "--w", str(size[0]), "--h", str(size[1])]
    result = subprocess.run(
        start, text=True, capture_output=True, timeout=20,
        env={**environment, **CASES[case], "ODYSSEYVK_HUD_PNG": str(image)},
    )
    timing = PAINT_TIME.search(result.stdout)
    if result.returncode or not timing or not image.is_file():
        raise RuntimeError(f"{binary} failed to render {case}\n{result.stderr or result.stdout}")
    digest = hashlib.sha256(image.read_bytes()).digest()
    image.unlink()
    return float(timing.group(1)), digest


def summary(samples):
    times = sorted(duration for duration, _ in samples)
    return statistics.median(times), times[math.ceil(0.95 * len(times)) - 1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path, help="reference SpatialHub executable")
    parser.add_argument("candidate", type=Path, nargs="?", help="candidate SpatialHub executable")
    parser.add_argument("--size", type=dimensions, action="append", help="resolution to test (repeatable)")
    parser.add_argument("--case", choices=CASES, action="append", help="screen to test (repeatable)")
    parser.add_argument("--samples", type=int, default=7, help="number of runs for each combination")
    parser.add_argument("--require-identical", action="store_true", help="fail if a saved PNG differs between runs")
    args = parser.parse_args()
    if args.samples <= 0:
        parser.error("--samples must be positive")
    binaries = [args.baseline.resolve()]
    if args.candidate:
        binaries.append(args.candidate.resolve())
    cases = tuple(itertools.product(args.case or CASES, args.size or [(1920, 1080), (3840, 2160)]))
    scratch = "/dev/shm" if Path("/dev/shm").is_dir() else None
    same = True
    print("Initial CPU painting time, excluding PNG encoding. Times in ms.")
    with tempfile.TemporaryDirectory(prefix="spatialhub-ui-", dir=scratch) as temporary:
        root = Path(temporary)
        environments = [sandbox(root / str(index)) for index in range(len(binaries))]
        for case, size in cases:
            samples = [[] for _ in binaries]
            for run in range(args.samples):
                # Alternate order so each binary experiences similar background load.
                for index in sorted(range(len(binaries)), reverse=bool(run % 2)):
                    samples[index].append(sample(binaries[index], environments[index], case, size, root / "hud.png"))
            digests = {digest for series in samples for _, digest in series}
            same = same and len(digests) == 1
            base_median, base_p95 = summary(samples[0])
            row = f"{case:16} {size[0]}x{size[1]}  reference {base_median:5.1f} / {base_p95:5.1f}"
            if len(binaries) > 1:
                new_median, new_p95 = summary(samples[1])
                row += f"  candidate {new_median:5.1f} / {new_p95:5.1f}"
            print(row + ("  same PNG" if len(digests) == 1 else "  PNG differs"), flush=True)
    print("Columns show median / 95th percentile.")
    return 1 if args.require_identical and not same else 0


if __name__ == "__main__":
    raise SystemExit(main())
