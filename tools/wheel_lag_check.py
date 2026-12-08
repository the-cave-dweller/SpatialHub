#!/usr/bin/env python3
"""(3.0.50, 3.1.2) The controller wheel's input-to-screen pace, live, from SPATIALHUB_PAINT_TRACE files written by tools/wheel_lag_pad.cpp.

Rule (docs/RUNTIME-UI.md, «Moving UI above the viewer»): over the Full 3D desktop the wheel must move as on the plain desktop, within one
refresh plus a few milliseconds. It fails when, while the stick moves:
  - the 95th percentile between two repaints passes one refresh plus 4 ms, or
  - the compositor's frame callbacks take more than one refresh plus 4 ms at the median (the paint path waits on them), or
  - a stick step waits more than one refresh plus 4 ms for its repaint (95th percentile), or
  - (3.1.2) the wheel opened in a 3D session whose viewer may show a capture of the screen (Full 3D, or a game or a video, whose
    viewer falls back to the monitor stream) and was not kept out of that capture after its window existed (wheel_capture.h).
    Over a game the trail was the depth map flattened under the wheel, late; that one is held by tools/test_wheel_capture.cpp.

    flock /var/tmp/spatialhub-bench.lock /tmp/wheel_lag_pad build/spatialhub-panel /tmp/full3d.trace          # the 3D monitor
    flock /var/tmp/spatialhub-bench.lock /tmp/wheel_lag_pad build/spatialhub-panel /tmp/plain.trace DP-7     # a plain one
    tools/wheel_lag_check.py --hz 165 /tmp/full3d.trace /tmp/plain.trace
  The game route: the same pad with `sesion = video` in the hub state (a game or a video in 3D, or a stand-in Vulkan window on a
  virtual KWin) gives a third trace for the same check.
"""
import statistics, sys


def load(path):
    out = []
    for line in open(path):
        w = line.split()
        if len(w) >= 2:
            out.append((float(w[0]), w[1], w[2:]))
    return out


def q(values, p):
    s = sorted(values)
    return s[min(len(s) - 1, int(p * len(s)))]


def main():
    args = sys.argv[1:]
    hz = 165.0
    if args[:1] == ["--hz"]:
        hz, args = float(args[1]), args[2:]
    budget = 1000.0 / hz + 4.0
    bad = 0
    for path in args:
        ev = load(path)
        sticks = [t for t, k, _ in ev if k == "stick"]
        if len(sticks) < 10:
            print(f"BAD  {path}: the stick never moved the wheel")
            bad += 1
            continue
        t0, t1 = sticks[0], sticks[-1] + 0.2
        commits = [t for t, k, _ in ev if k == "commit" and t0 <= t <= t1]
        callbacks = [float(a[0]) for t, k, a in ev if k == "callback" and t0 <= t <= t1]
        gaps = [(b - a) * 1000.0 for a, b in zip(commits, commits[1:])]
        latency, i = [], 0
        for s in sticks:
            while i < len(commits) and commits[i] < s:
                i += 1
            if i < len(commits):
                latency.append((commits[i] - s) * 1000.0)
        sessions = [a[0] for _, k, a in ev if k == "session" and a]
        asks = [int(a[0]) for _, k, a in ev if k == "uncaptured" and a and a[0].isdigit()]
        if sessions and sessions[-1] in ("full3d", "video"):
            ok = any(n >= 2 for n in asks)   # the first ask comes before KWin has made the wheel's window
            bad += not ok
            print(f"{'ok  ' if ok else 'BAD '} {path}: session {sessions[-1]}, the wheel {'kept out of' if ok else 'NOT kept out of'} the capture "
                  f"({len(asks)} asks)")
        checks = [("repaint interval p95", q(gaps, 0.95) if gaps else 1e9), ("frame callback median", statistics.median(callbacks) if callbacks else 0.0),
                  ("stick to repaint p95", q(latency, 0.95) if latency else 1e9)]
        for name, value in checks:
            ok = value <= budget
            bad += not ok
            print(f"{'ok  ' if ok else 'BAD '} {path}: {name} {value:.1f} ms (budget {budget:.1f})")
        print(f"     {len(commits) / (t1 - t0):.0f} repaints/s, {sum(1 for _, k, _ in ev if k == 'buffer-wait')} buffer waits")
    print("all right" if not bad else "FAILED")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
