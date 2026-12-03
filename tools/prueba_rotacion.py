#!/usr/bin/env python3
"""prueba_rotacion.py — regression test of the rotation table.

kscreen-doctor numbers the rotation with KScreen's enum (none=1, left=2, inverted=4, right=8), not with
Wayland's transform (where 1 = 90°). The port used to interpret 1 as "left" and on restoring the panel it
put the monitor in portrait.

Writes synthetic snapshots in ~/.local/state/odysseyvk/panel.state and checks that
`ctl panel restore --dry` generates the right word. It does not touch the display.
"""
import os
import subprocess
import sys

BIN = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "spatialhub")
STATE = os.path.expanduser("~/.local/state/odysseyvk/panel.state")

CASOS = [(1, "none"), (2, "left"), (4, "inverted"), (8, "right"), (0, None)]


def run(args):
    r = subprocess.run([BIN] + args, capture_output=True, text=True)
    return r.stdout + r.stderr


def main():
    os.makedirs(os.path.dirname(STATE), exist_ok=True)
    fallos = 0
    for num, esperado in CASOS:
        with open(STATE, "w") as f:
            f.write(f"output=DP-4\nmode=2 3840x2160@164.98\nscale=1.5\nrotation={num}\nvrr=Always\nhdr=1\n")
        salida = run(["ctl", "panel", "restore", "--dry"])
        linea = next((l for l in salida.splitlines() if "kscreen-doctor" in l), "")
        token = None
        for tok in linea.split():
            if ".rotation." in tok:
                token = tok.split(".rotation.")[-1]
        if token != esperado:
            fallos += 1
            print(f"  mal: rotation={num} -> {token!r}  (esperado {esperado!r})   [{linea}]")
        else:
            print(f"  ok : rotation={num} -> {token!r}")
    os.remove(STATE)
    print("TODO OK" if not fallos else f"{fallos} CASOS FALLOS")
    return 1 if fallos else 0


if __name__ == "__main__":
    sys.exit(main())
