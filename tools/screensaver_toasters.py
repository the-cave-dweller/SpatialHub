#!/usr/bin/env python3
"""screensaver_toasters.py -- makes screensavers/2/toast.mesh (meshes.h says how it is) out of XScreenSaver's sources: the models by Baconmonkey and the
pictures of its «FlyingToasters», by Jamie Zawinski, whose terms let it be used with their notice, which goes inside (and in screensavers/COPYING.toasters).

    python3 -I tools/screensaver_toasters.py FOLDER      with toaster*.c, toast*.c, chromesphere.png and toast.png in it
"""
import os
import re
import struct
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))   # also under python3 -I
from scenes_dir import scenes_dir   # (2.8.2) the plugins repository's backgrounds/scenes
PARTS = ["toaster", "toaster_base", "toaster_handle", "toaster_handle2", "toaster_jet", "toaster_knob", "toaster_slots", "toaster_wing", "toast", "toast2"]


def main():
    here = sys.argv[1]
    notice = open(os.path.join(scenes_dir(), "COPYING.toasters"), encoding="utf-8").read()
    parts, verts = [], []
    for name in PARTS:
        text = open(os.path.join(here, name + ".c"), encoding="utf-8").read()
        body = text[text.index("_data[] = {") + len("_data[] = {"):text.index("};")]
        numbers = [float(n) for n in re.findall(r"-?\d+(?:\.\d+)?(?:e-?\d+)?", body)]
        assert len(numbers) % 18 == 0, name          # triangles, with three numbers of the normal and three of the place
        assert int(re.search(r"GL_TRIANGLES, (\d+),", text).group(1)) * 6 == len(numbers), name
        parts.append((name, len(verts) // 6, len(numbers) // 6))
        for k in range(0, len(numbers), 6):
            verts += numbers[k + 3:k + 6] + numbers[k:k + 3]
    out = b"SHMESH1\n" + notice.encode() + b"\0"
    out += struct.pack("<I", len(parts))
    for name, first, n in parts:
        out += name.encode().ljust(16, b"\0") + struct.pack("<II", first, n)
    out += struct.pack("<I", len(verts) // 6) + struct.pack("<%df" % len(verts), *verts)
    pictures = [Image.open(os.path.join(here, f)).convert("RGB").resize((128, 128), Image.LANCZOS) for f in ("chromesphere.png", "toast.png")]
    out += struct.pack("<I", len(pictures))
    for p in pictures:
        out += struct.pack("<II", *p.size) + p.tobytes()
    path = os.path.join(scenes_dir(), "2", "toast.mesh")
    open(path, "wb").write(out)
    print(path, len(out), "bytes")


main()
