#!/usr/bin/env python3
"""screensavers.py -- compiles the screen savers' drawings (screensavers/NAME.frag, with head.glsl before) into screensavers/1/NAME.spv, which is what the
program takes: the elegant ones go inside it, and the rest are downloaded from there. 1 is the version of what head.glsl gives them (screensavers::kAbi).

    python3 tools/screensavers.py        with glslangValidator at hand
    python3 tools/screensavers.py -n     without writing: only says whether they are as they should be
"""
import hashlib
import os
import subprocess
import sys
import tempfile

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
DIR = os.path.join(ROOT, "screensavers")
ABI = "1"


def main():
    dry = "-n" in sys.argv
    head = open(os.path.join(DIR, "head.glsl"), encoding="utf-8").read()
    out = os.path.join(DIR, ABI)
    os.makedirs(out, exist_ok=True)
    path = os.path.join(out, "index")          # each one: its name, bytes and SHA-256, and the SHA-256 of what it was compiled from
    before = {}
    if os.path.exists(path):
        before = {l.split()[0]: l.split() for l in open(path) if len(l.split()) == 4}
    index, wrong = [], []
    for name in sorted(f[:-5] for f in os.listdir(DIR) if f.endswith(".frag")):
        text = head + open(os.path.join(DIR, name + ".frag"), encoding="utf-8").read()
        source = hashlib.sha256(text.encode()).hexdigest()
        spv, had = os.path.join(out, name + ".spv"), before.get(name)
        fresh = had and os.path.exists(spv) and had[3] == source and hashlib.sha256(open(spv, "rb").read()).hexdigest() == had[2]
        if not fresh and dry:
            wrong.append(name)
            continue
        if not fresh:
            with tempfile.TemporaryDirectory() as tmp:
                frag = os.path.join(tmp, name + ".frag")
                open(frag, "w", encoding="utf-8").write(text)
                if subprocess.call(["glslangValidator", "-V", "-Os", "-g0", frag, "-o", spv]) != 0:
                    return 1
        data = open(spv, "rb").read()
        index.append("%s %d %s %s" % (name, len(data), hashlib.sha256(data).hexdigest(), source))
    for name in sorted(f for f in os.listdir(out) if f.endswith(".mesh")):   # the solids (screensaver_toasters.py)
        data = open(os.path.join(out, name), "rb").read()
        line = "%s %d %s" % (name, len(data), hashlib.sha256(data).hexdigest())
        index.append(line)
        if dry and line not in open(path).read().split("\n"):
            wrong.append(name)
    if dry:
        print("the screen savers are as they should be" if not wrong else "to write again (python3 tools/screensavers.py): " + " ".join(wrong))
        return 1 if wrong else 0
    open(path, "w").write("\n".join(index) + "\n")
    return 0


sys.exit(main())
