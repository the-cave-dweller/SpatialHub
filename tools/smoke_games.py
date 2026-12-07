#!/usr/bin/env python3
"""smoke_games.py — a local pre-release check: launch installed Steam games one at a time, as a player would, and check that
SpatialHub does not break or slow them (3.0.24; from the launch test of 7 Dec 2026, after Spyro Reignited Trilogy ran at 8 FPS
in the 3D session and nothing said so).

For each game:
  - one copy starts (one Steam reaper for the app id, `spatialhub game` in its launch line when it has one);
  - its window comes up (`spatialhub ctl windows`);
  - its FPS, counted by SpatialHub's layer (/dev/shm/odysseyvk-fg-<pid>), stays above --floor once the window is up;
  - no stall: the count never stops for longer than --stall seconds while the window is up;
  - Smoke's lines ([smoke], capa/feature_guard.h) in the layer log are listed: a feature switched off is a failure
    of this run even if the FPS recovered (it means something in the layer slowed that game).
Then it closes the game by the exact PIDs it started (never anything else) and waits for SpatialHub's session to go back to
how it was.

Safe the same way as the earlier harness: it never clicks anything (no covers, no launcher buttons: a game whose launcher
wants a click is reported as «no window»), it refuses a game that is already running, it takes
/var/tmp/spatialhub-bench.lock only while a game runs, and it never touches Steam's settings or the launch options. Games
without SpatialHub's layer (no ODYSSEYVK=1 in their launch options) are launched and closed, their FPS shows as «n/a».
No sudo, nothing installed.

  tools/smoke_games.py --list                    the installed games it would try
  tools/smoke_games.py 996580 1580790            those games
  tools/smoke_games.py --all [--skip ID,...]     every installed game
  options: --floor FPS (30) · --stall S (2.0) · --watch S (150, until the window has been up --stable S) · --stable S (25)
           · --out DIR (/var/tmp/spatialhub-smoke-<time>)
Exit status: 0 all passed, 1 some failed, 2 could not run.
"""
import argparse, fcntl, glob, json, os, re, signal, struct, subprocess, sys, time

HUB = os.path.expanduser("~/.local/state/odysseyvk/hub")
CAPA = f"/tmp/odysseyvk-capa-{os.getuid()}"
LOCK = "/var/tmp/spatialhub-bench.lock"
NOT_GAMES = re.compile(r"proton|steam linux runtime|steamworks common|steamvr|redistributable|lossless scaling", re.I)


def sh(cmd, timeout=20):
    try:
        return subprocess.run(cmd, shell=True, capture_output=True, text=True, timeout=timeout).stdout
    except Exception:
        return ""


def hub(key):
    try:
        for line in open(HUB):
            if line.startswith(key + " ="):
                return line.split("=", 1)[1].strip()
    except OSError:
        pass
    return None


def libraries():
    roots = set()
    for base in ("~/.local/share/Steam", "~/.steam/steam"):
        vdf = os.path.expanduser(base + "/steamapps/libraryfolders.vdf")
        if os.path.exists(vdf):
            roots.add(os.path.realpath(os.path.expanduser(base)))
            for m in re.finditer(r'"path"\s*"([^"]+)"', open(vdf, errors="replace").read()):
                roots.add(os.path.realpath(m.group(1)))
    return sorted(roots)


def installed():
    games = {}
    for root in libraries():
        for acf in glob.glob(root + "/steamapps/appmanifest_*.acf"):
            t = open(acf, errors="replace").read()
            app = re.search(r'"appid"\s*"(\d+)"', t)
            name = re.search(r'"name"\s*"([^"]*)"', t)
            inst = re.search(r'"installdir"\s*"([^"]*)"', t)
            if not (app and name and inst) or NOT_GAMES.search(name.group(1)):
                continue
            games[app.group(1)] = (name.group(1), root + "/steamapps/common/" + inst.group(1))
    return games


def procs(appid, instdir):
    out = {}
    for d in os.listdir("/proc"):
        if not d.isdigit():
            continue
        try:
            c = open(f"/proc/{d}/cmdline", "rb").read().replace(b"\0", b" ").decode(errors="replace").strip()
        except OSError:
            continue
        if not c or "smoke_games.py" in c or "steamwebhelper" in c:
            continue
        mine = f"AppId={appid} " in c + " " or f"compatdata/{appid}/" in c or instdir in c
        if not mine:   # Proton's processes name the game with a Windows path: Steam marks them with SteamAppId
            try:
                mine = f"\0SteamAppId={appid}\0".encode() in b"\0" + open(f"/proc/{d}/environ", "rb").read()
            except OSError:
                pass
        if mine:
            out[int(d)] = c
    return out


def windows():
    """the desktop's windows, without Steam's own (its «Launching...» box comes up before any game window)"""
    found = {}
    for line in sh("spatialhub ctl windows").splitlines()[1:]:
        p = line.split()
        if p and p[0].startswith("{") and not (len(p) > 1 and p[1].lower() in ("steam", "steamwebhelper")):
            found[p[0]] = line
    return found


def counter(pid):
    try:
        with open(f"/dev/shm/odysseyvk-fg-{pid}", "rb") as f:
            b = f.read(32)
        return max(struct.unpack_from("<Q", b, 16)[0], struct.unpack_from("<Q", b, 24)[0])
    except OSError:
        return None


def close(appid, instdir, say):
    """SIGTERM to the game's own executables, then what is left of this app id (never Steam itself), SIGKILL at the end"""
    def exes():
        game = os.path.basename(instdir.rstrip("/")).lower()
        return [p for p, c in procs(appid, instdir).items()
                if re.search(r"\.exe\b", c, re.I) and (instdir in c or game in c.replace("\\", "/").lower()) and "reaper" not in c]
    for p in exes():
        say("SIGTERM", p)
        try: os.kill(p, signal.SIGTERM)
        except OSError: pass
    for i in range(45):
        time.sleep(2)
        left = {p: c for p, c in procs(appid, instdir).items() if "steamwebhelper" not in c}
        if not left:
            return True
        if i in (5, 20):
            for p, c in left.items():
                if "reaper" in c and i == 5:
                    continue
                say("SIGTERM", p, c[:100])
                try: os.kill(p, signal.SIGTERM)
                except OSError: pass
    for p, c in procs(appid, instdir).items():
        say("SIGKILL", p, c[:100])
        try: os.kill(p, signal.SIGKILL)
        except OSError: pass
    time.sleep(3)
    return not procs(appid, instdir)


def run_one(appid, name, instdir, a, out):
    log = open(f"{out}/{appid}.log", "w", buffering=1)
    def say(*x):
        s = time.strftime("%H:%M:%S ") + " ".join(str(v) for v in x)
        print(f"  {s}", flush=True)
        log.write(s + "\n")
    r = {"appid": appid, "name": name, "ok": False, "problems": []}
    if procs(appid, instdir):
        r["problems"].append("already running: not touched")
        return r
    lock = open(LOCK, "w")
    fcntl.flock(lock, fcntl.LOCK_EX)   # only while this game runs
    try:
        base_session, base_windows = hub("sesion"), windows()
        t0 = time.time()
        sh(f"setsid steam steam://rungameid/{appid} >/dev/null 2>&1 &")
        win_at = None
        reapers = 0
        game_pid = None
        samples = []           # (time, frames) after the window is up
        while time.time() - t0 < a.watch:
            time.sleep(0.5)
            pr = procs(appid, instdir)
            reapers = max(reapers, len([p for p, c in pr.items() if c.split(" ")[0].endswith("/reaper") and f"AppId={appid}" in c]))
            if game_pid is None:
                for p, c in pr.items():
                    if counter(p) is not None:
                        game_pid = p
                        say("game process with SpatialHub's layer:", p, c[:120])
            new = {u: l for u, l in windows().items() if u not in base_windows and "spatialhub" not in l}
            if new and win_at is None:
                win_at = time.time() - t0
                say(f"window up at {win_at:.0f} s:", list(new.values())[0][:160])
            if win_at is not None and game_pid is not None:
                n = counter(game_pid)
                if n is not None:
                    samples.append((time.time(), n))
            if win_at is not None and time.time() - t0 - win_at >= a.stable and (game_pid is not None or time.time() - t0 - win_at >= 2 * a.stable):
                break
            if not pr and time.time() - t0 > 60:
                say("no process of the game after 60 s")
                break
        r["window_s"] = round(win_at, 1) if win_at is not None else None
        r["copies"] = reapers
        r["session"] = hub("sesion")
        if reapers != 1:
            r["problems"].append(f"{reapers} copies started")
        if win_at is None:
            r["problems"].append("no window (a launcher that wants a click is not clicked)")
        if game_pid is None:
            r["fps"] = "n/a (no SpatialHub layer in this game)"
        elif len(samples) >= 4:
            skip = [s for s in samples if s[0] - samples[0][0] >= 5.0] or samples   # its first seconds are loading
            span = skip[-1][0] - skip[0][0]
            fps = (skip[-1][1] - skip[0][1]) / span if span > 0 else 0.0
            worst, last = 0.0, skip[0]
            for s in skip[1:]:
                if s[1] != last[1]:
                    worst = max(worst, s[0] - last[0])
                    last = s
            worst = max(worst, skip[-1][0] - last[0])
            r["fps"], r["longest_still_s"] = round(fps, 1), round(worst, 2)
            if fps < a.floor:
                r["problems"].append(f"{fps:.1f} FPS, under the floor of {a.floor}")
            if worst > a.stall:
                r["problems"].append(f"the frame count stood still for {worst:.1f} s")
        else:
            r["fps"] = "not measured (window up too briefly)"
        if game_pid is not None:
            guard = [l.strip() for l in open(f"{CAPA}/capa-{game_pid}.log", errors="replace") if l.startswith("[smoke]")]
            r["smoke"] = guard
            for l in guard:
                say(l[:200])
            if any(w in l for w in ("SWITCHED OFF", "stays off", "REDUCED", "stays reduced") for l in guard):
                r["problems"].append("Smoke reduced or switched a feature off: something in the layer slowed this game")
        if a.screenshot and win_at is not None:
            sh(f"spectacle -b -n -o {out}/{appid}.png", 30)
        if not close(appid, instdir, say):
            r["problems"].append("could not close every process of the game")
        for _ in range(30):
            if hub("sesion") == base_session:
                break
            time.sleep(2)
        if hub("sesion") != base_session:
            r["problems"].append(f"SpatialHub's session did not go back to «{base_session}» (it is «{hub('sesion')}»)")
    finally:
        fcntl.flock(lock, fcntl.LOCK_UN)
        lock.close()
    r["ok"] = not r["problems"]
    say("RESULT", json.dumps(r, ensure_ascii=False))
    return r


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("appids", nargs="*")
    ap.add_argument("--all", action="store_true")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--skip", default="")
    ap.add_argument("--floor", type=float, default=30.0)
    ap.add_argument("--stall", type=float, default=2.0)
    ap.add_argument("--watch", type=float, default=150.0)
    ap.add_argument("--stable", type=float, default=25.0)
    ap.add_argument("--screenshot", action="store_true")
    ap.add_argument("--out", default=time.strftime("/var/tmp/spatialhub-smoke-%Y%m%d-%H%M%S"))
    a = ap.parse_args()
    games = installed()
    if a.list:
        for app, (name, d) in sorted(games.items(), key=lambda x: x[1][0].lower()):
            print(f"{app:>10}  {name}  ({d})")
        return 0
    todo = list(games) if a.all else a.appids
    todo = [x for x in todo if x not in a.skip.split(",")]
    if not todo:
        ap.print_usage()
        return 2
    unknown = [x for x in todo if x not in games]
    if unknown:
        print("not installed:", ", ".join(unknown))
        return 2
    os.makedirs(a.out, exist_ok=True)
    results = []
    for app in todo:
        name, d = games[app]
        print(f"== {name} ({app})", flush=True)
        results.append(run_one(app, name, d, a, a.out))
    json.dump(results, open(f"{a.out}/results.json", "w"), ensure_ascii=False, indent=1)
    print()
    for r in results:
        print(f"{'PASS' if r['ok'] else 'FAIL'}  {r['name']} ({r['appid']}): window {r.get('window_s')} s · FPS {r.get('fps')}"
              + ("" if r["ok"] else " · " + "; ".join(r["problems"])))
    print(f"\ndetails in {a.out}")
    return 0 if all(r["ok"] for r in results) else 1


if __name__ == "__main__":
    sys.exit(main())
