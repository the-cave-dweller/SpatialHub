"""Virtual KWin/Qt/PipeWire playback test. Pass --saver /path/to/spatialhub to also exercise libmpv."""
import argparse
import math
import os
from array import array
from contextlib import ExitStack
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time


def isolated_run(saver=None, lavapipe=None):
    source = Path(__file__).resolve().parents[1] / "plasma/org.spatialhub.wallpaper/contents/ui"
    with tempfile.TemporaryDirectory(prefix="spatialhub-wallpaper-kwin-") as tmp:
        work = Path(tmp)
        (work / "run").mkdir(mode=0o700)
        (work / "home").mkdir()
        config = work / "home/config"
        config.mkdir()
        # Plasma pins each containment to an output. Pin the two test hosts
        # likewise, including across new-window placement and focus changes.
        rules = "[General]\nrules=wallA,wallB\n"
        for name, position in [("A", "60,80"), ("B", "860,200")]:
            rules += (f"[wall{name}]\nDescription=Wallpaper fixture {name}\n"
                      f"title=Wallpaper {name}\ntitlematch=2\nposition={position}\npositionrule=2\n")
        (config / "kwinrulesrc").write_text(rules)
        shutil.copytree(source, work / "ui")
        shutil.copyfile(__file__, work / "test.py")
        repo = Path(__file__).resolve().parents[1]
        for path in ("src/wallvideo.h", "src/wallvideo.cpp", "tools/test_wallvideo_player.cpp"):
            shutil.copy2(repo / path, work)
        if saver:
            shutil.copy2(saver, work / "spatialhub")
        if lavapipe:
            shutil.copy2(lavapipe, work / "libvulkan_lvp.so")
            (work / "lvp.json").write_text('{"file_format_version":"1.0.0","ICD":'
                                          '{"library_path":"/work/libvulkan_lvp.so","api_version":"1.3.0"}}')
        # Supply only the configuration normally provided by the Plasma containment.
        main = work / "ui/main.qml"
        main.write_text(main.read_text().replace("import org.kde.plasma.plasmoid\n", ""))
        (work / "ui/WallpaperItem.qml").write_text('''import QtQuick
Item {
    property int testVolume: 50
    readonly property var configuration: ({File: "/work/desktop.mp4", Loop: true, Sound: true, Volume: testVolume,
                                            Stereo: false, Full3D: false, Depth: false})
}''')
        (work / "ui/Source.qml").write_text('import QtQuick\nVideo { file: "/work/motion.mp4" }\n')
        env = dict(PATH="/usr/bin:/bin", HOME="/work/home", XDG_RUNTIME_DIR="/work/run",
                   XDG_CURRENT_DESKTOP="KDE", XDG_SESSION_TYPE="wayland", WAYLAND_DISPLAY="wall-test",
                   QT_QUICK_BACKEND="software", KWIN_COMPOSE="Q", LIBGL_ALWAYS_SOFTWARE="1",
                   GALLIUM_DRIVER="llvmpipe", QT_MEDIA_BACKEND="ffmpeg", QT_FFMPEG_DECODING_HW_DEVICE_TYPES=",",
                   XDG_CONFIG_HOME="/work/home/config", XDG_DATA_HOME="/work/home/data", LANG="C.UTF-8")
        if lavapipe:
            env["VK_DRIVER_FILES"] = "/work/lvp.json"
        command = ["bwrap", "--die-with-parent", "--unshare-all", "--ro-bind", "/usr", "/usr",
                   "--ro-bind", "/etc", "/etc", "--symlink", "usr/bin", "/bin", "--symlink", "usr/lib", "/lib",
                   "--symlink", "usr/lib", "/lib64", "--dev", "/dev", "--proc", "/proc", "--dir", "/sys",
                   "--tmpfs", "/run", "--tmpfs", "/tmp", "--bind", tmp, "/work", "--chdir", "/work", "--clearenv"]
        for key, value in env.items():
            command.extend(["--setenv", key, value])
        subprocess.run(command + ["dbus-run-session", "--", "python3", "-B", "/work/test.py", "--inside"],
                       check=True, timeout=90)


def check_windows():
    import dbus
    from PySide6.QtCore import QObject, QUrl
    from PySide6.QtGui import QGuiApplication
    from PySide6.QtMultimedia import QMediaPlayer
    from PySide6.QtQuick import QQuickView

    app = QGuiApplication([])
    app.setDesktopFileName("org.spatialhub.WallpaperTest")
    screens = sorted(app.screens(), key=lambda screen: screen.geometry().x())
    print("Outputs:", [(s.name(), s.geometry().getRect()) for s in screens], flush=True)
    assert [s.geometry().getRect() for s in screens] == [(0, 0, 800, 600), (800, 120, 800, 600)]
    session = dbus.SessionBus()
    scripts = dbus.Interface(session.get_object("org.kde.KWin", "/Scripting"), "org.kde.kwin.Scripting")
    script_count = 0

    def move(title, index):
        nonlocal script_count
        script_count += 1
        path = Path(f"/work/move-{script_count}.js")
        path.write_text(f'''const w = workspace.windowList().find(w => w.caption.startsWith("{title}"));
const target = workspace.screens.find(s => s.name === "{screens[index].name()}");
if (!w || !target) throw new Error("window or output missing");
workspace.sendClientToScreen(w, target);''')
        ident = scripts.loadScript(str(path))
        script = session.get_object("org.kde.KWin", f"/Scripting/Script{ident}")
        dbus.Interface(script, "org.kde.kwin.Script").run()

    def spin(seconds):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            app.processEvents()
            time.sleep(0.005)

    def measure():
        # Let the backend drain samples submitted before the most recent mute.
        spin(0.4)
        record = subprocess.Popen(["parec", "--raw", "--device=wall-test.monitor", "--rate=16000",
                                   "--channels=1", "--format=s16le", "--latency-msec=40"], stdout=subprocess.PIPE)
        try:
            data = record.stdout.read(6400)
            assert len(data) == 6400, "incomplete virtual sink capture"
            samples = array("h", data)
            return max(map(abs, samples)), math.sqrt(sum(x * x for x in samples) / len(samples))
        finally:
            record.terminate()
            record.wait(timeout=3)
            record.stdout.close()

    def peak():
        return measure()[0]

    def wait(check, label):
        end = time.monotonic() + 5
        while time.monotonic() < end:
            app.processEvents()
            if check():
                return
            time.sleep(0.01)
        raise AssertionError(label)

    def view(title, component):
        window = QQuickView()
        window.setTitle(title)
        window.setResizeMode(QQuickView.ResizeMode.SizeRootObjectToView)
        window.setSource(QUrl.fromLocalFile("/work/ui/" + component))
        assert window.rootObject(), [error.toString() for error in window.errors()]
        window.resize(320, 200)
        window.show()
        wait(window.isExposed, title + " was not mapped")
        return window

    walls = [view("Wallpaper A", "main.qml"), view("Wallpaper B", "main.qml")]
    frames = [[], []]
    players = []
    models = []
    for i, wall in enumerate(walls):
        player = wall.rootObject().findChild(QMediaPlayer)
        assert player and player.videoSink()
        players.append(player)
        player.videoSink().videoFrameChanged.connect(
            lambda frame, n=i: frames[n].append(frame.startTime()) if frame.isValid() else None)
        models.append(next(obj for obj in wall.rootObject().findChildren(QObject)
                           if obj.metaObject().indexOfProperty("filterByScreen") >= 0))
    wait(lambda: all(models[i].property("screenGeometry") == screens[i].geometry() for i in range(2)),
         "TasksModel screenGeometry did not match both Qt screens")
    failures = []

    def task_rows(model):
        roles = {key: bytes(value).decode() for key, value in model.roleNames().items()}
        keep = {"display", "Geometry", "ScreenGeometry", "IsFullScreen"}
        return [{name: str(model.data(model.index(row, 0), key)) for key, name in roles.items() if name in keep}
                for row in range(model.rowCount())]

    def verify(label, covered, paused, silenced=(False, False)):
        def state():
            return (tuple(w.rootObject().property("covered") for w in walls),
                    tuple(w.rootObject().property("still") for w in walls),
                    tuple(p.playbackState().name for p in players),
                    tuple(p.audioOutput() is None and p.activeAudioTrack() == -1 for p in players))
        assert all(models[i].property("screenGeometry") == screens[i].geometry() and
                   walls[i].screen() == screens[i] for i in range(2)), "wallpaper host moved off its assigned output"
        expected = (covered, paused, tuple("PausedState" if p else "PlayingState" for p in paused),
                    tuple(p or s for p, s in zip(paused, silenced)))
        try:
            wait(lambda: state() == expected, label)
        except AssertionError:
            failures.append(f"{label}: expected {expected}, observed {state()}")
            for m in models:
                print("TasksModel", m.property("screenGeometry").getRect(), task_rows(m), flush=True)
            print(failures[-1], flush=True)
            return
        spin(0.15)
        before = list(map(len, frames))
        spin(0.45)
        changes = [len(set(row[start:])) for row, start in zip(frames, before)]
        assert all(n == 0 if stopped else n >= 3 for n, stopped in zip(changes, paused)), (label, changes)
        print(f"{label}: covered={covered}, paused={paused}, new frames={changes}", flush=True)

    clear = (False, False)
    verify("Both exposed", clear, clear)
    assert all(p.hasAudio() and p.activeAudioTrack() >= 0 for p in players)
    Path("/work/desktop.mp4").unlink()  # Mute, resume and gain changes must retain the open media.
    def activity_name(connector):
        return "org.spatialhub.ScreenSaver.o" + connector.encode("utf-8").hex() if connector else ""

    for connector in ["", "HDMI-A-1", "DP-7", "Virtual-0", "Écran % #2"]:
        assert walls[0].rootObject().saverActivityName(connector) == activity_name(connector)

    def own_name(name):
        owner = dbus.bus.BusConnection(os.environ["DBUS_SESSION_BUS_ADDRESS"])
        assert owner.request_name(name) == dbus.bus.REQUEST_NAME_REPLY_PRIMARY_OWNER
        return owner

    first = own_name(activity_name(screens[0].name()))
    verify("Saver on first output", clear, clear, (True, False))
    qt_half, qt_rms = measure()
    walls[1].rootObject().setProperty("testVolume", 100)
    qt_full = peak()
    walls[1].rootObject().setProperty("testVolume", 50)
    print(f"Qt sink peaks at 50/100: {qt_half}/{qt_full}", flush=True)
    assert 2 < qt_half < qt_full * 0.8, "wallpaper gain did not change live"
    second = own_name(activity_name(screens[1].name()))
    verify("One saver per output", clear, clear, (True, True))
    assert peak() <= 2, "covered wallpapers leaked audio"
    clip = Path("/work/opened-once.mp4")
    os.link("/work/motion.mp4", clip)
    with subprocess.Popen(["/work/test-player", clip], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True) as native:
        def gain(value):
            native.stdin.write(f"{value}\n")
            native.stdin.flush()
            return native.stdout.readline().strip() == "1"

        def streams():
            return subprocess.check_output(["pactl", "list", "short", "sink-inputs"], text=True).splitlines()

        wait(lambda: gain(0), "mpv did not produce video while muted")
        clip.unlink()  # Later track and gain changes must reuse the open file.
        assert not streams() and peak() <= 2, "silent playback kept an audio stream"
        gain(100)
        spin(0.6)
        native_full = peak()
        gain(50)
        native_half, native_rms = measure()
        print(f"libmpv sink peaks at 50/100: {native_half}/{native_full}", flush=True)
        assert abs(native_half - qt_half) < qt_half * 0.05, "50% gain changed across player handoff"
        assert abs(native_full - qt_full) < qt_full * 0.05, "full gain changed across player handoff"
        difference = 20 * math.log10(native_rms / qt_rms)
        print(f"50% Qt to libmpv RMS change: {difference:+.2f} dB", flush=True)
        assert abs(difference) < 0.5
        gain(-2)  # Change only the guard, as when the compositor withholds frames.
        wait(lambda: not streams(), "audio guard depended on a presentation update")
        assert peak() <= 2
        gain(-3)
        spin(0.6)
        assert abs(peak() - native_half) < native_half * 0.08
        gain(-1)
        wait(lambda: not streams(), "mpv did not release its audio stream")
        assert peak() <= 2 and gain(-1), "muting stopped video or leaked audio"
        for value in (80, -1, 30, 0, 20, -1, 50):
            gain(value)
        spin(0.6)
        assert abs(peak() - native_half) < native_half * 0.08, "final gain lost after rapid changes"
        native.stdin.close()
        assert native.wait(timeout=4) == 0
    first.close()
    verify("First saver exits", clear, clear, (False, True))
    assert peak() > 100, "first wallpaper did not recover audio"
    game = own_name("org.spatialhub.GameActive")
    verify("Game over second saver", clear, (True, True))
    assert peak() <= 2, "game did not silence both wallpapers"
    game.close()
    verify("Game exit preserves second saver", clear, clear, (False, True))
    second.close()
    verify("Second saver exits", clear, clear)
    if Path("/work/spatialhub").exists():
        # Silence the other output so a peak measures only the saver/desktop pair.
        other = own_name(activity_name(screens[1].name()))
        connector = screens[0].name()
        name = activity_name(connector)
        config = Path.home() / ".config/spatialhub"
        config.mkdir(parents=True, exist_ok=True)
        (config / "wallpaper").write_text(
            f"{connector}\t1\tvideo\t/work/motion.mp4\t1\t2\t\t0\t10\n")

        def choose(mode, sound, volume):
            temp = config / "screensaver.tmp"
            temp.write_text(f"{connector}\t1\t5\t{mode}\t/work/motion.mp4\t1\t100\t100\t0\t\t\t{int(sound)}\t{volume}\n")
            temp.replace(config / "screensaver")

        for mode in ("video", "wallpaper", "bubbles"):
            choose(mode, False, 50)
            proc = subprocess.Popen(["/work/spatialhub", "screensaver", "--output", connector, "--preview"])
            try:
                wait(lambda: session.name_has_owner(name), "external saver did not appear: " + mode)
                owner = session.get_name_owner(name)
                verify("External " + mode, clear, clear, (True, True))
                assert peak() <= 2, "muted saver leaked audio"
                choose(mode, True, 100)
                spin(0.45)
                loud = peak()
                if mode == "bubbles":
                    assert loud <= 2, "scene without media emitted audio"
                else:
                    assert loud > 200, (mode, "enabled saver was inaudible", loud)
                    choose(mode, True, 50)
                    spin(0.45)
                    quiet = peak()
                    print(f"{mode} mpv sink peaks at 50/100: {quiet}/{loud}", flush=True)
                    assert abs(quiet - qt_half) < qt_half * 0.05, (mode, quiet, qt_half)
                    game = own_name("org.spatialhub.GameActive")
                    verify("Game over external " + mode, clear, (True, True), (True, True))
                    assert peak() <= 2, "external saver leaked during game"
                    game.close()
                    verify("Game exits during " + mode, clear, clear, (True, True))
                    assert peak() > 2, "external saver stayed muted after game"
                assert session.get_name_owner(name) == owner, "volume change recreated the saver"
            finally:
                proc.terminate()
                proc.wait(timeout=6)
            verify("External saver exits", clear, clear, (False, True))
            assert peak() > 100, "desktop failed to reclaim audio"
        other.close()
    video = view("Fullscreen source", "Source.qml")
    move(video.title(), 0)
    wait(lambda: video.screen() == screens[0], "source on first output")
    video.showFullScreen()
    verify("Fullscreen on first output", (True, False), (True, False))
    move(video.title(), 1)
    wait(lambda: video.screen() == screens[1], "fullscreen move to second output")
    verify("Same fullscreen window on second output", (False, True), (False, True))

    owner = own_name("org.spatialhub.GameActive")
    verify("Game owns name over fullscreen video", (False, True), (True, True))
    owner.close()
    verify("Game owner exited, video remains", (False, True), (False, True))
    video.showNormal()
    verify("Video leaves fullscreen", clear, clear)
    owner = own_name("org.spatialhub.GameActive")
    verify("Game alone", clear, (True, True))
    owner.close()
    verify("Game exits", clear, clear)
    video.close()
    for wall in walls:
        wall.close()
    assert not failures, "\n".join(failures)


def inside():
    assert all(not Path("/dev", dev).exists() for dev in ("dri", "input", "snd"))
    subprocess.run(["c++", "-std=c++17", "-DHAVE_MPV", "wallvideo.cpp", "test_wallvideo_player.cpp",
                    "-lmpv", "-pthread", "-o", "test-player"], check=True)
    subprocess.run(["ffmpeg", "-nostdin", "-loglevel", "error", "-f", "lavfi", "-i",
                    "testsrc2=size=160x96:rate=20", "-f", "lavfi", "-i", "sine=frequency=660",
                    "-t", "4", "-c:v", "libx264", "-threads", "1",
                    "/work/motion.mp4"], check=True)
    os.link("/work/motion.mp4", "/work/desktop.mp4")
    with open("/work/kwin.log", "w") as log, ExitStack() as audio:
        for command in ["pipewire", "wireplumber", "pipewire-pulse"]:
            proc = subprocess.Popen([command], stdout=log, stderr=log)
            audio.callback(proc.wait, timeout=5)
            audio.callback(proc.terminate)
        for _ in range(100):
            if subprocess.run(["pactl", "info"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0:
                break
            time.sleep(0.05)
        subprocess.run(["pactl", "load-module", "module-null-sink", "sink_name=wall-test"], check=True)
        for _ in range(100):
            if subprocess.run(["pactl", "set-default-sink", "wall-test"], stderr=subprocess.DEVNULL).returncode == 0:
                break
            time.sleep(0.05)
        else:
            raise RuntimeError("virtual sink did not become available")
        kwin = subprocess.Popen(["kwin_wayland", "--virtual", "--output-count", "2", "--width", "800",
                                 "--height", "600", "--no-lockscreen", "--no-global-shortcuts", "-s", "wall-test"],
                                stdout=log, stderr=log)
        try:
            for _ in range(100):
                if Path("/work/run/wall-test").is_socket():
                    break
                if kwin.poll() is not None:
                    raise RuntimeError("virtual KWin exited")
                time.sleep(0.05)
            subprocess.run(["kscreen-doctor", "output.Virtual-1.position.800,120"], check=True)
            check_windows()
        except BaseException:
            print(Path("/work/kwin.log").read_text()[-5000:], file=sys.stderr)
            raise
        finally:
            if kwin.poll() is None:
                kwin.terminate()
            kwin.wait(timeout=5)


if __name__ == "__main__":
    if sys.argv[1:] == ["--inside"]:
        inside()
    else:
        parser = argparse.ArgumentParser(description=__doc__)
        parser.add_argument("--saver", type=Path)
        parser.add_argument("--lavapipe", type=Path, help="optional software Vulkan driver shared library")
        args = parser.parse_args()
        isolated_run(args.saver, args.lavapipe)
