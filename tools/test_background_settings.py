"""Run the linked test_background_settings.cpp executable on two private, software-rendered KWin outputs."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time


def session(missing):
    import dbus.service
    from dbus.mainloop.glib import DBusGMainLoop
    from gi.repository import GLib

    DBusGMainLoop(set_as_default=True)
    bus = dbus.SessionBus()
    changes = []

    class Plasma(dbus.service.Object):
        @dbus.service.method("org.kde.PlasmaShell", in_signature="s", out_signature="s")
        def evaluateScript(self, script):
            if "writeConfig(" in script and "writeConfig('File'" not in script:
                changes.append(str(script))
            return "org.kde.image;" if "readConfig" in script else "ok"

    plasma = Plasma(dbus.service.BusName("org.kde.plasmashell", bus), "/PlasmaShell")
    kwin = subprocess.Popen(["kwin_wayland", "--virtual", "--output-count", "2", "--width", "800", "--height", "600",
                             "--no-lockscreen", "--no-global-shortcuts", "--no-kactivities", "--socket", "background-ui-test"])
    try:
        deadline = time.monotonic() + 10
        while not bus.name_has_owner("org.kde.KWin") or not Path("/fixture/run/background-ui-test").exists():
            if kwin.poll() is not None or time.monotonic() >= deadline:
                raise RuntimeError("virtual KWin did not start")
            time.sleep(.05)
        for name, source in [("first", "color=c=green:s=80x60:r=2:d=1"), ("sample", "testsrc2=size=320x180:rate=12:duration=3")]:
            clip = Path("/fixture", name + ".mp4")
            if not clip.exists():
                subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-f", "lavfi", "-i", source, "-threads", "1", str(clip)], check=True)
        with subprocess.Popen(["/fixture/test"] + (["--missing-multimedia"] if missing else [])) as trial:
            try:
                context = GLib.MainContext.default()
                deadline = time.monotonic() + 60
                while trial.poll() is None and time.monotonic() < deadline:
                    while context.pending():
                        context.iteration(False)
                    time.sleep(.003)
                if trial.poll() != 0:
                    raise RuntimeError(f"HUD test failed or timed out (status {trial.poll()})")
            finally:
                if trial.poll() is None:
                    trial.kill()
        assert len(changes) == (0 if missing else 4), changes
        # The sound comes on at the starting level; the slider only shows with it, and sets 83.
        assert all("writeConfig('Sound'," in s for s in changes), changes
        assert ["writeConfig('Volume', 83)" in s for s in changes] == [False, True, True, True][:len(changes)], changes
        print(f"PlasmaShell received {len(changes)} audio-only updates.")
    finally:
        plasma.remove_from_connection()
        kwin.terminate()
        try:
            kwin.wait(timeout=3)
        except subprocess.TimeoutExpired:
            kwin.kill()
            kwin.wait()


def isolated(args, missing):
    repo = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory(prefix="spatialhub-background-settings-") as directory:
        work = Path(directory)
        for sub in ("run", "home", "share/plasma/wallpapers", "share/odysseyvk/plugins/lock"):
            (work / sub).mkdir(mode=0o700, parents=True)
        plugin = "org.spatialhub.lockscreen"
        (work / "share/odysseyvk/plugins/lock" / plugin).symlink_to("/src/plasma/" + plugin)
        (work / "share/plasma/wallpapers" / plugin).symlink_to("../../odysseyvk/plugins/lock/" + plugin)
        (work / "bus.conf").write_text('<busconfig><type>session</type><listen>unix:tmpdir=/tmp</listen><auth>EXTERNAL</auth>'
                                       '<policy context="default"><allow send_destination="*"/><allow receive_sender="*"/>'
                                       '<allow own="*"/></policy></busconfig>')
        if args.clip:
            shutil.copyfile(args.clip, work / "sample.mp4")
        env = dict(PATH="/usr/bin:/bin", HOME="/fixture/home", XDG_RUNTIME_DIR="/fixture/run", XDG_CONFIG_HOME="/fixture/home/config",
                   XDG_DATA_DIRS="/fixture/share:/usr/share", XDG_CURRENT_DESKTOP="KDE", XDG_SESSION_TYPE="wayland",
                   WAYLAND_DISPLAY="background-ui-test", QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
                   KWIN_COMPOSE="Q", KWIN_RENDER_NODES="", LIBGL_ALWAYS_SOFTWARE="1", GALLIUM_DRIVER="llvmpipe", LP_NUM_THREADS="2",
                   ODYSSEYVK_PLASMA_DIR="/src/plasma", ODYSSEYVK_IDIOMA=args.language, LANG="C.UTF-8", PYTHONDONTWRITEBYTECODE="1")
        if args.render and not missing:
            env["BACKGROUND_UI_RENDER"] = "/fixture/column.png"
        if args.render_dir and not missing:
            (work / "tabs").mkdir()
            env["BACKGROUND_UI_RENDER_DIR"] = "/fixture/tabs"
        command = ["bwrap", "--unshare-all", "--die-with-parent", "--ro-bind", "/usr", "/usr",
                   "--ro-bind", "/etc", "/etc", "--dev", "/dev", "--dir", "/sys", "--proc", "/proc", "--tmpfs", "/tmp", "--tmpfs", "/run"]
        for name in ("/bin", "/lib", "/lib64"):
            if Path(name).exists():
                command += ["--ro-bind", name, name]
        if missing:
            # Match the paths tested by wallpaper::canPlay(), including unmerged /usr layouts.
            for lib in ("/usr/lib", "/usr/lib64", "/usr/lib/x86_64-linux-gnu", "/usr/lib/aarch64-linux-gnu", "/usr/local/lib"):
                qml = Path(lib, "qt6/qml/QtMultimedia")
                if qml.is_dir():
                    command += ["--tmpfs", str(qml)]
        command += ["--ro-bind", str(repo), "/src", "--bind", str(work), "/fixture", "--ro-bind", str(args.binary.resolve()), "/fixture/test",
                    "--chdir", "/src", "dbus-run-session", "--config-file=/fixture/bus.conf", "--", "python3",
                    "/src/tools/test_background_settings.py", "--inside"]
        subprocess.run(command + (["missing"] if missing else []), env=env, check=True)
        if args.render and not missing:
            shutil.copyfile(work / "column.png", args.render)
        if args.render_dir and not missing:
            args.render_dir.mkdir(parents=True, exist_ok=True)
            for picture in sorted((work / "tabs").glob("*.png")):
                shutil.copyfile(picture, args.render_dir / picture.name)


if __name__ == "__main__":
    if sys.argv[1:2] == ["--inside"]:
        session(sys.argv[2:] == ["missing"])
    else:
        parser = argparse.ArgumentParser(description=__doc__)
        parser.add_argument("binary", type=Path, help="the test linked in place of panel_main.cpp")
        parser.add_argument("--clip", type=Path, help="use a real local RGB video as the second clip")
        parser.add_argument("--render", type=Path, help="write the integrated CPU-rendered column")
        parser.add_argument("--render-dir", type=Path, help="write a CPU-rendered picture of each tab into this folder")
        parser.add_argument("--language", default="es")
        args = parser.parse_args()
        isolated(args, False)
        isolated(args, True)
