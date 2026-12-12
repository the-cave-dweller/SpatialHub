#!/usr/bin/env python3
"""Exercise the real panel CLI against a fake KScreen and a private state directory."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time


def kscreen():
    state_path = Path(os.environ["PANEL_FIXTURE"])
    state = json.loads(state_path.read_text())
    arguments = sys.argv[1:]
    outputs = state["outputs"]
    if arguments == ["-o"]:
        for index, (name, display) in enumerate(outputs.items(), 1):
            print(f"Output: {index} {name}")
            print("disabled" if display.get("disabled") else "enabled")
            print("disconnected" if display.get("disconnected") else "connected")
            modes = [f"{number}:{mode}{'*' if number == display['mode'] else ''}"
                     for number, mode in display["modes"].items()]
            print("Modes:", " ".join(modes))
            print("Scale:", display["scale"])
            print("Rotation:", display["rotation"])
            print(f"Geometry: {display['x']},{display['y']} 1280x720")
            print("HDR:", display["hdr"])
            print("Vrr:", display["vrr"])
        if os.environ.get("PANEL_CLIENT") == "snapshot":
            state_path.with_suffix(".snapshot-read").touch()
        return 0

    with state_path.with_suffix(".commands").open("a") as commands:
        print(" ".join(arguments), file=commands)
    if state.pop("pause-apply", False):
        state_path.with_suffix(".ready").touch()
        deadline = time.monotonic() + 5
        while not state_path.with_suffix(".release").exists():
            if time.monotonic() >= deadline:
                return 9
            time.sleep(0.01)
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
    elif case == "ambiguous-mode":
        primary["modes"]["6"] = primary["modes"]["3"]
    elif case == "disabled-output":
        primary["disabled"] = True
    elif case == "disconnected-output":
        primary["disconnected"] = True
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
    elif case in ("renamed-output", "renamed-ambiguous"):
        # The connectors were renumbered at boot: the saved Virtual-1 now shows up as Virtual-3.
        state["outputs"] = {"Virtual-3": primary, "Virtual-2": other}
        if case == "renamed-ambiguous":
            other["modes"]["7"] = primary["modes"]["3"]
        else:
            expected = 0
    elif case == "saved-mode-index":
        primary["mode"] = "3"
        primary["modes"]["1"] = primary["modes"]["3"]
        expected = 0
    fixture.write_text(json.dumps(state))
    env = {"HOME": str(root / "home"), "PATH": f"{root / 'bin'}:/usr/bin:/bin",
           "XDG_STATE_HOME": str(case_dir), "PANEL_FIXTURE": str(fixture), "LC_ALL": "C"}

    def run(command):
        output = next(iter(state["outputs"]))  # the CLI checks --output against the outputs KScreen has now
        return subprocess.run([str(binary), "ctl", "panel", command, "--output", output],
                              env=env, capture_output=True, text=True, timeout=10)

    command = "restore"
    if case == "concurrent-apply":
        check_concurrent_apply(binary, env, snapshot, fixture, primary)
        print(f"PASS {case}")
        return
    if case == "concurrent-snapshot":
        check_concurrent_snapshot(binary, env, snapshot, fixture, state)
        print(f"PASS {case}")
        return
    if case == "mode-only-retry":
        record = SAVED + "restore-geometry=mode\n"
        snapshot.write_text(record)
        state["reject"] = "mode"
        fixture.write_text(json.dumps(state))
        first = run("restore")
        assert first.returncode == 1 and snapshot.read_text() == record, first
        del state["reject"]
        fixture.write_text(json.dumps(state))
        result = run("restore")
        assert result.returncode == 0 and not snapshot.exists(), result
        after = json.loads(fixture.read_text())["outputs"]
        actual = after["Virtual-1"]
        assert (actual["mode"], actual["hdr"], actual["vrr"]) == ("3", "enabled", "Automatic"), actual
        assert (actual["x"], actual["y"], actual["scale"], actual["rotation"]) == (0, 0, 1.25, 1), actual
        assert after["Virtual-2"]["x"] == 1920, after["Virtual-2"]
        print(f"PASS {case}")
        return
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
        actual = after["Virtual-3" if case == "renamed-output" else "Virtual-1"]
        mode = "1" if case == "saved-mode-index" else "3"
        assert (actual["mode"], actual["scale"], actual["rotation"], actual["hdr"], actual["vrr"]) == (
            mode, 1, 2, "enabled", "Automatic"), (case, actual)
        assert (actual["x"], actual["y"]) == (20, 10), (case, actual)
        assert after["Virtual-2"]["x"] == 1280, (case, after["Virtual-2"])
    else:
        assert snapshot.read_text() == SAVED, case
        assert "panel restaurado" not in result.stdout, (case, result.stdout)
    if case in ("unchanged", "pending-apply"):
        assert not fixture.with_suffix(".commands").exists(), case
    print(f"PASS {case}")


def check_concurrent_apply(binary, env, snapshot, fixture, primary):
    snapshot.unlink()
    primary["mode"] = "3"
    fixture.write_text(json.dumps({"outputs": {"Virtual-1": primary}, "pause-apply": True}))
    commands = [str(binary), "ctl", "panel"]
    with subprocess.Popen(commands + ["apply", "--output", "Virtual-1", "--hz", "120"], env=env,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True) as apply:
        try:
            deadline = time.monotonic() + 4
            while not fixture.with_suffix(".ready").exists():
                assert apply.poll() is None and time.monotonic() < deadline
                time.sleep(0.01)
            with subprocess.Popen(commands + ["restore", "--output", "Virtual-1"], env=env,
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True) as restore:
                try:
                    try:
                        restore.wait(timeout=0.2)
                    except subprocess.TimeoutExpired:
                        pass
                    else:
                        raise AssertionError("Restore completed before KScreen accepted the 3D mode")
                    assert snapshot.exists()
                finally:
                    fixture.with_suffix(".release").touch()
                logs, _ = restore.communicate(timeout=10)
                assert restore.returncode == 0, logs
        finally:
            fixture.with_suffix(".release").touch()
        logs, _ = apply.communicate(timeout=10)
        assert apply.returncode == 0, logs
    assert json.loads(fixture.read_text())["outputs"]["Virtual-1"]["mode"] == "3"
    assert not snapshot.exists()


def check_concurrent_snapshot(binary, env, snapshot, fixture, state):
    state["pause-apply"] = True
    fixture.write_text(json.dumps(state))
    commands = [str(binary), "ctl", "panel"]
    with subprocess.Popen(commands + ["restore", "--output", "Virtual-1"], env=env,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True) as restore:
        try:
            deadline = time.monotonic() + 4
            while not fixture.with_suffix(".ready").exists():
                assert restore.poll() is None and time.monotonic() < deadline
                time.sleep(0.01)
            with subprocess.Popen(commands + ["snapshot", "--output", "Virtual-1"],
                                  env={**env, "PANEL_CLIENT": "snapshot"},
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True) as save:
                try:
                    deadline = time.monotonic() + 3
                    while not fixture.with_suffix(".snapshot-read").exists():
                        assert save.poll() is None and time.monotonic() < deadline
                        time.sleep(0.01)
                finally:
                    fixture.with_suffix(".release").touch()
                logs, _ = save.communicate(timeout=10)
                assert save.returncode == 1, logs
        finally:
            fixture.with_suffix(".release").touch()
        logs, _ = restore.communicate(timeout=10)
        assert restore.returncode == 0, logs
    assert json.loads(fixture.read_text())["outputs"]["Virtual-1"]["mode"] == "3"
    assert not snapshot.exists()


def check_own_rate(binary, root):
    """(3.2.20) With no rate asked for, the 3D keeps the mode the monitor's desktop is in; --hz still chooses one."""
    case_dir = root / "own-rate"
    case_dir.mkdir()
    fixture = case_dir / "display.json"
    modes = {"3": "3840x2160@164.98", "4": "3840x2160@119.88", "5": "3840x2160@60.00", "8": "2560x1440@143.97"}
    env = {"HOME": str(root / "home"), "PATH": f"{root / 'bin'}:/usr/bin:/bin",
           "XDG_STATE_HOME": str(case_dir), "PANEL_FIXTURE": str(fixture), "LC_ALL": "C"}

    def target(mode, *options, available=modes):
        primary = dict(mode=mode, modes=available, scale=1.5, rotation=1, x=0, y=0, hdr="disabled", vrr="Never")
        fixture.write_text(json.dumps({"outputs": {"Virtual-1": primary}}))
        result = subprocess.run([str(binary), "ctl", "panel", "status", "--output", "Virtual-1", *options],
                                env=env, text=True, capture_output=True, timeout=10)
        lines = [line for line in result.stdout.splitlines() if "objetivo" in line]
        if result.returncode != 0 or len(lines) != 1:
            raise AssertionError(f"own-rate: status failed: {result.stdout}{result.stderr}")
        return lines[0].split("modo")[1].split(",")[0].strip()

    for said, mode, options, expected in (
            ("a desktop at 164.98 stays at 164.98", "3", (), "3"),
            ("a desktop at 119.88 stays at 119.88", "4", (), "4"),
            ("a desktop at 60 stays at 60", "5", (), "5"),
            ("a desktop in another size goes to the native mode of the nearest rate", "8", (), "3"),
            ("--hz 120 still chooses 119.88", "3", ("--hz", "120"), "4"),
            ("--hz 165 still chooses 164.98", "4", ("--hz", "165"), "3"),
            ("--hz 144 does not go over what was asked", "3", ("--hz", "144"), "4")):
        got = target(mode, *options)
        if got != expected:
            raise AssertionError(f"own-rate: {said}: mode {got}, expected {expected}")
    twin = dict(modes, **{"9": modes["3"]})   # KScreen lists the same mode twice: the one in use is kept, by its index
    if target("9", available=twin) != "9":
        raise AssertionError("own-rate: the mode in use is kept by its index")
    # applying with no rate asked for never sends another mode than the desktop's
    commands = fixture.with_suffix(".commands")
    commands.unlink(missing_ok=True)
    primary = dict(mode="3", modes=modes, scale=1.5, rotation=1, x=0, y=0, hdr="disabled", vrr="Never")
    fixture.write_text(json.dumps({"outputs": {"Virtual-1": primary}}))
    result = subprocess.run([str(binary), "ctl", "panel", "apply", "--output", "Virtual-1"], env=env, text=True,
                            capture_output=True, timeout=10)
    sent = commands.read_text() if commands.exists() else ""
    if result.returncode != 0 or ".mode.4" in sent or ".mode.5" in sent:
        raise AssertionError(f"own-rate: apply changed the rate: {sent}{result.stdout}{result.stderr}")
    subprocess.run([str(binary), "ctl", "panel", "restore", "--output", "Virtual-1"], env=env, text=True,
                   capture_output=True, timeout=10)
    print("PASS own-rate")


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
        for case in ("restored", "unchanged", "missing-mode", "ambiguous-mode", "saved-mode-index",
                     "disabled-output", "disconnected-output", "missing-output", "rejected-mode",
                     "rejected-hdr", "rejected-vrr", "unconfirmed-mode", "retry", "pending-apply",
                     "concurrent-apply", "concurrent-snapshot", "mode-only-retry", "renamed-output",
                     "renamed-ambiguous"):
            check(binary, scratch, case)
        check_own_rate(binary, scratch)
    return 0


if __name__ == "__main__":
    sys.exit(main())
