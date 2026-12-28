#!/usr/bin/env python3
"""Inspect packaged Plasma Login input components without contacting the greeter."""
import argparse
from pathlib import Path
import shlex
import xml.etree.ElementTree as xml


def inspect(root):
    unit = root / "etc/systemd/system/display-manager.service"
    if unit.is_symlink():
        manager = unit.readlink().name
    else:
        manager = "unknown"
    print("Display manager unit", manager)
    if manager != "plasmalogin.service":
        print("Plasma Login Manager was not identified. Check your display manager separately.")
        return
    locations = [root / "usr/lib", root / "usr/lib64", root / "lib"]
    units = [base / "systemd/user/plasma-login-kwin_wayland.service" for base in locations]
    unit = next((p for p in units if p.is_file()), None)
    command = []
    if unit:
        for line in unit.read_text().splitlines():
            if line.startswith("ExecStart="):
                command = shlex.split(line.split("=", 1)[1])
    keyboard = "unknown"
    for i, arg in enumerate(command):
        if arg == "--inputmethod" and i + 1 < len(command):
            keyboard = command[i + 1]
        elif arg.startswith("--inputmethod="):
            keyboard = arg.split("=", 1)[1]
    print("Packaged greeter input method", keyboard)
    installed = any((root / folder / "plasma-keyboard").is_file()
                    for folder in ("usr/bin", "bin", "usr/libexec", "usr/lib"))
    print("Plasma Keyboard executable", "found" if installed else "not found in standard locations")
    plugin = any(any(base.glob(pattern)) for base in locations
                 for pattern in ("qt6/plugins/kwin/plugins/gamecontroller.so", "*/qt6/plugins/kwin/plugins/gamecontroller.so"))
    print("KWin game controller plugin", "found" if plugin else "not found in standard locations")
    schema = root / "usr/share/config.kcfg/gamecontrolleremulationsettings.kcfg"
    default = "unknown"
    if schema.is_file():
        node = xml.parse(schema).find(".//{*}entry[@name='gamecontrollerEnabled']/{*}default")
        if node is not None and node.text in ("true", "false"):
            default = node.text
    print("Controller emulation settings schema default", default)
    print("Package inventory only. Effective greeter settings, device access and unlock behavior remain unverified.")


if __name__ == "__main__":
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("--root", type=Path, default=Path("/"), help="Use an offline filesystem fixture")
    inspect(args.parse_args().root)
