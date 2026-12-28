#!/usr/bin/env python3
"""Record one observed YouTube-to-Full-3D transition from the user journal."""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import subprocess
import time


OBSERVATION_SECONDS = 20

EVENTS = (
    ("video exit", r"[ventana] playback ended"),
    ("video exit", r"la ventana del video salio de pantalla completa"),
    ("video exit", r"el navegador dice"),
    ("video exit", r"[tecla] ESC: el video sale"),
    ("desktop switch started", r"switching YouTube to the desktop in the same viewer"),
    ("service kept the viewer", r"continuing in the same viewer on"),
    ("desktop frame in same viewer", r"first desktop frame in the same viewer"),
    ("returned through fallback", r"returning through the monitor handoff"),
    ("handoff requested", r"Full 3D requested the panel"),
    ("video viewer exited", r"[serve] sesion 3D terminada"),
    ("Full 3D launched", r"[full3d] on, over the desktop of"),
    ("3D mode kept", r"[full3d] keeping the active 3D mode on"),
    ("Full 3D handoff failed", r"could not take over the"),
    ("scaler off", r"modo 3D apagado"),
    ("scaler off", r"[scaler] 3D mode off"),
    ("scaler on", r"modo 3D activado"),
    ("lens off", r"devuelta a 2D"),
    ("lens off", r"[lente] Returned to 2D"),
    ("lens on", r"[lente] estado: 3D"),
    ("display restored", r"[panel] restaurado"),
    ("refresh changed", r"[pelicula] el monitor"),
    ("window remapped", r"shown again at"),
    ("desktop capture requested", r"requested capture of"),
    ("first 3D frame", r"primer cuadro en 3D"),
)


def service_pid(unit):
    result = subprocess.run(
        ["systemctl", "--user", "show", unit, "--property=MainPID", "--value"],
        check=True, capture_output=True, text=True, timeout=5,
    )
    pid = int(result.stdout)
    if pid <= 0:
        raise ValueError(f"Inactive service: {unit}")
    return pid


def read_state(directory, name):
    path = directory / name
    try:
        lines = path.read_text().splitlines()
    except FileNotFoundError:
        return {}
    return {
        key.strip(): value.strip()
        for line in lines
        if not line.lstrip().startswith("#")
        for key, sep, value in (line.partition("="),)
        if sep
    }


def journal_events(unit, start, end):
    result = subprocess.run(
        ["journalctl", "--user", "--boot", "--unit", unit, "--no-pager", "--output=json",
         f"--since=@{start // 1_000_000}", f"--until=@{end // 1_000_000 + 1}"],
        check=True, capture_output=True, text=True, timeout=10,
    )
    for line in result.stdout.splitlines():
        entry = json.loads(line)
        when = int(entry["__REALTIME_TIMESTAMP"])
        message = entry.get("MESSAGE")
        if not start <= when <= end or not isinstance(message, str):
            continue
        event = next((label for label, marker in EVENTS if marker in message), None)
        if event:
            yield when, entry.get("_PID", "?"), event, message.strip()


def print_timeline(events, start):
    # Anchor to the observed software exit when possible. Manual input has reaction time.
    anchor = next((when for when, _, event, _ in events if event == "video exit"), start)
    print(f"Timeline relative to {'logged video exit' if anchor != start else 'keyboard marker'}")
    for when, pid, event, message in events:
        elapsed = (when - anchor) / 1_000_000
        print(f"{elapsed:+8.3f} s  [{pid}] {event} | {message}")


def now_us():
    return time.time_ns() // 1000


def observe(prompt):
    observation = input(prompt).strip().lower()
    return observation if observation in {"y", "n"} else "?"


def main():
    default_state = Path(os.getenv("XDG_STATE_HOME") or Path.home() / ".local/state") / "odysseyvk"
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--unit", default="odysseyvk-serve.service")
    parser.add_argument("--state-dir", default=default_state, type=Path)
    parser.add_argument("--binary", type=Path, help="Check that the service is running this exact build")
    parser.add_argument("--check", action="store_true", help="Check the running service and exit")
    args = parser.parse_args()
    pid = service_pid(args.unit)
    executable = Path(f"/proc/{pid}/exe")
    print(f"Service: {args.unit} · PID {pid} · {executable.readlink()}", flush=True)
    if args.binary is not None:
        if sha256(args.binary.read_bytes()).digest() != sha256(executable.read_bytes()).digest():
            raise ValueError(f"The service is running a different build from {args.binary}")
        print("The running binary matches the test build.")
    if args.check:
        return

    before = read_state(args.state_dir, "hub")
    activity = before.get("runtime_activity", before.get("sesion", "unknown"))
    if activity != "video":
        raise ValueError(f"Expected an active video viewer, found {activity}")
    viewer = read_state(args.state_dir, "estado")
    profile = viewer.get("video_profile", "unknown")
    if before.get("runtime_viewer_pid") != viewer.get("viewer_pid"):
        profile = "unknown"
    print(f"Before exit: {activity} · {before.get('runtime_output', 'unknown output')} · {profile}")
    method = input("Exit to test [Esc / leave tab]: ").strip()
    input(f"Press Enter, then leave the video immediately and watch the Odyssey for at least {OBSERVATION_SECONDS} seconds. ")
    start = now_us()
    flash = observe("Did the whole panel flash? [y/n/?]: ")
    end = now_us()
    relief = observe("Did the desktop relief return? [y/n/?]: ")
    delay = input("Approximate seconds from leaving to flash, if known: ").strip() if flash == "y" else ""
    end_state = read_state(args.state_dir, "hub")
    final_activity = end_state.get("runtime_activity", end_state.get("sesion", "unknown"))
    before_viewer = before.get("runtime_viewer_pid")
    after_viewer = end_state.get("runtime_viewer_pid")
    print(f"Observation: {method or 'unspecified exit'} · flash {flash} · desktop relief {relief}" +
          (f" · flash about {delay} s after exit" if delay else ""))
    print(f"After exit: {final_activity} · {end_state.get('runtime_output', 'unknown output')}")
    print(f"Viewer PID: {before_viewer or '?'} → {after_viewer or '?'}")
    if service_pid(args.unit) != pid or end - start < OBSERVATION_SECONDS * 1_000_000:
        print(f"Repeat the trial: the service restarted or the observation lasted less than {OBSERVATION_SECONDS} seconds.")
    elif flash == "?" or relief == "?":
        print("Visual result: inconclusive")
    elif flash == "n" and relief == "y" and final_activity == "full3d":
        print("Visual result: Full 3D returned without a visible flash")
    else:
        print("Visual result: a flash was observed or Full 3D did not resume")
    events = list(journal_events(args.unit, start, end))
    if final_activity == "full3d" and before_viewer and before_viewer == after_viewer and any(
        event == "desktop frame in same viewer" and event_pid == before_viewer for _, event_pid, event, _ in events
    ):
        print("Runtime result: a desktop frame was presented in the same viewer.")
    else:
        print("Runtime result: same-viewer transition was not confirmed.")
    if events:
        print_timeline(events, start)
    else:
        print("No matching journal events. Check the unit and repeat the observation.")


if __name__ == "__main__":
    try:
        main()
    except (EOFError, KeyboardInterrupt):
        raise SystemExit("\nTrial cancelled.")
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        raise SystemExit(str(error)) from error
