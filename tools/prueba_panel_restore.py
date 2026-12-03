#!/usr/bin/env python3
"""Exercise the real panel CLI against a fake KScreen and a private state directory."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def kscreen():
    state_path = Path(os.environ["PANEL_FIXTURE"])
    state = json.loads(state_path.read_text())
    arguments = sys.argv[1:]
    outputs = state["outputs"]
    if arguments == ["-o"]:
        for index, (name, display) in enumerate(outputs.items(), 1):
            print(f"Output: {index} {name} connected enabled")
            modes = [f"{number}:{mode}{'*' if number == display['mode'] else ''}"
                     for number, mode in display["modes"].items()]
            print("Modes:", " ".join(modes))
            print("Scale:", display["scale"])
            print("Rotation:", display["rotation"])
            print(f"Geometry: {display['x']},{display['y']} 1280x720")
            print("HDR:", display["hdr"])
            print("Vrr:", display["vrr"])
        return 0

    with state_path.with_suffix(".commands").open("a") as commands:
        print(" ".join(arguments), file=commands)
    for argument in arguments:
        _, name, setting, value = argument.split(".", 3)
        if state.get("reject") == setting:
            print("Compositor refused to apply the configuration", file=sys.stderr)
            return 9
        if state.get("ignore") == setting:
            continue
        display = outputs[name]
        if setting == "mode":
            display["mode"] = value
        elif setting == "scale":
            display["scale"] = float(value)
        elif setting == "rotation":
            display["rotation"] = {"none": 1, "left": 2, "inverted": 4, "right": 8}[value]
        elif setting == "position":
            display["x"], display["y"] = map(int, value.split(","))
        elif setting == "hdr":
            display["hdr"] = {"enable": "enabled", "disable": "disabled"}[value]
        elif setting == "vrrpolicy":
            display["vrr"] = value.capitalize()
        else:
            raise AssertionError(argument)
    state_path.write_text(json.dumps(state))
    return 0


SAVED = """output=Virtual-1
mode=1 3840x2160@165.00
scale=1
rotation=2
vrr=Automatic
hdr=1
geometry=20,10 1280x720
otra=Virtual-2 1280,40
"""


def check(binary, root, case):
    case_dir = root / case
    fixture = case_dir / "display.json"
    snapshot = case_dir / "odysseyvk" / "panel.state"
    snapshot.parent.mkdir(parents=True)
    snapshot.write_text(SAVED)
    primary = dict(mode="4", modes={"3": "3840x2160@165.00", "4": "3840x2160@120.00"},
                   scale=1.25, rotation=1, x=0, y=0, hdr="disabled", vrr="Never")
    other = dict(mode="5", modes={"5": "1920x1080@60.00"}, scale=1, rotation=1,
                 x=1920, y=40, hdr="incapable", vrr="incapable")
    state = {"outputs": {"Virtual-1": primary, "Virtual-2": other}}
    expected = 1
    if case == "missing-mode":
        del primary["modes"]["3"]
    elif case == "missing-output":
        del state["outputs"]["Virtual-2"]
    elif case == "rejected-mode":
        state["reject"] = "mode"
    elif case == "rejected-hdr":
        state["reject"] = "hdr"
    elif case == "rejected-vrr":
        state["reject"] = "vrrpolicy"
    elif case == "unconfirmed-mode":
        state["ignore"] = "mode"
    elif case == "unchanged":
        primary.update(mode="3", scale=1, rotation=2, x=20, y=10, hdr="enabled", vrr="Automatic")
        other.update(x=1280)
        expected = 0
    elif case in ("restored", "retry"):
        expected = 0
    fixture.write_text(json.dumps(state))
    env = {"HOME": str(root / "home"), "PATH": f"{root / 'bin'}:/usr/bin:/bin",
           "XDG_STATE_HOME": str(case_dir), "PANEL_FIXTURE": str(fixture), "LC_ALL": "C"}

    def run(command):
        return subprocess.run([str(binary), "ctl", "panel", command, "--output", "Virtual-1"],
                              env=env, capture_output=True, text=True, timeout=10)

    command = "restore"
    if case == "retry":
        state["reject"] = "hdr"
        fixture.write_text(json.dumps(state))
        first = run("restore")
        assert first.returncode == 1 and snapshot.read_text() == SAVED, first
        state = json.loads(fixture.read_text())
        del state["reject"]
        fixture.write_text(json.dumps(state))
    elif case == "pending-apply":
        command = "apply"

    result = run(command)
    assert result.returncode == expected, (case, result)
    if expected == 0:
        assert not snapshot.exists(), case
        after = json.loads(fixture.read_text())["outputs"]
        actual = after["Virtual-1"]
        assert (actual["mode"], actual["scale"], actual["rotation"], actual["hdr"], actual["vrr"]) == (
            "3", 1, 2, "enabled", "Automatic"), (case, actual)
        assert (actual["x"], actual["y"]) == (20, 10), (case, actual)
        assert after["Virtual-2"]["x"] == 1280, (case, after["Virtual-2"])
    else:
        assert snapshot.read_text() == SAVED, case
        assert "panel restaurado" not in result.stdout, (case, result.stdout)
    if case in ("unchanged", "pending-apply"):
        assert not fixture.with_suffix(".commands").exists(), case
    print(f"PASS {case}")


def main():
    if Path(sys.argv[0]).name == "kscreen-doctor":
        return kscreen()
    if len(sys.argv) != 2:
        print(f"Usage: {sys.argv[0]} /path/to/spatialhub", file=sys.stderr)
        return 2
    binary = Path(sys.argv[1]).resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="spatialhub-test-restore-") as temporary:
        scratch = Path(temporary)
        (scratch / "home").mkdir()
        (scratch / "bin").mkdir()
        fake = scratch / "bin" / "kscreen-doctor"
        shutil.copyfile(__file__, fake)
        fake.chmod(0o700)
        for case in ("restored", "unchanged", "missing-mode", "missing-output", "rejected-mode",
                     "rejected-hdr", "rejected-vrr", "unconfirmed-mode", "retry", "pending-apply"):
            check(binary, scratch, case)
    return 0


if __name__ == "__main__":
    sys.exit(main())
