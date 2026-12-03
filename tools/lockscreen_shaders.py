#!/usr/bin/env python3
"""Bake the built-in lock-screen shaders using Qt Shader Tools (qsb)."""

import argparse
from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[1]
UI = ROOT / "plasma/org.spatialhub.lockscreen/contents/ui"
SCENES = ("bubbles", "snow", "stars", "lights", "ball")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qsb", default="qsb", help="path to the Qt Shader Baker")
    parser.add_argument("--output", type=Path, default=UI / "shaders")
    args = parser.parse_args()

    adapter = (UI / "LockScene.glsl").read_text(encoding="utf-8")
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as scratch:
        for name in SCENES:
            body = (ROOT / "screensavers" / (name + ".frag")).read_text(encoding="utf-8")
            source = Path(scratch) / (name + ".frag")
            source.write_text(adapter + "\n" + body, encoding="utf-8")
            subprocess.run([args.qsb, "--qsbversion", "64", "--glsl", "300 es,150",
                            "-o", str(args.output / (name + ".frag.qsb")), str(source)], check=True)


if __name__ == "__main__":
    main()
