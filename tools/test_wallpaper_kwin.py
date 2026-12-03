"""Run with python3 tools/test_wallpaper_kwin.py on Linux with Plasma 6 and PySide6."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time


def isolated_run():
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
        # Supply only the configuration normally provided by the Plasma containment.
        main = work / "ui/main.qml"
        main.write_text(main.read_text().replace("import org.kde.plasma.plasmoid\n", ""))
        (work / "ui/WallpaperItem.qml").write_text('''import QtQuick
Item {
    readonly property var configuration: ({File: "/work/motion.mp4", Loop: true,
                                            Stereo: false, Full3D: false, Depth: false})
}''')
        (work / "ui/Source.qml").write_text('import QtQuick\nVideo { file: "/work/motion.mp4" }\n')
        env = dict(PATH="/usr/bin:/bin", HOME="/work/home", XDG_RUNTIME_DIR="/work/run",
                   XDG_CURRENT_DESKTOP="KDE", XDG_SESSION_TYPE="wayland", WAYLAND_DISPLAY="wall-test",
                   QT_QUICK_BACKEND="software", KWIN_COMPOSE="Q", LIBGL_ALWAYS_SOFTWARE="1",
                   GALLIUM_DRIVER="llvmpipe", QT_MEDIA_BACKEND="ffmpeg", QT_FFMPEG_DECODING_HW_DEVICE_TYPES=",",
                   XDG_CONFIG_HOME="/work/home/config", XDG_DATA_HOME="/work/home/data", LANG="C.UTF-8")
        command = ["bwrap", "--die-with-parent", "--unshare-all", "--ro-bind", "/usr", "/usr",
                   "--ro-bind", "/etc", "/etc", "--symlink", "usr/bin", "/bin", "--symlink", "usr/lib", "/lib",
                   "--symlink", "usr/lib", "/lib64", "--dev", "/dev", "--proc", "/proc", "--dir", "/sys",
                   "--tmpfs", "/run", "--tmpfs", "/tmp", "--bind", tmp, "/work", "--chdir", "/work", "--clearenv"]
        for key, value in env.items():
            command.extend(["--setenv", key, value])
        subprocess.run(command + ["dbus-run-session", "--", "python3", "-B", "/work/test.py", "--inside"],
                       check=True, timeout=65)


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

    def verify(label, covered, paused):
        def state():
            return (tuple(w.rootObject().property("covered") for w in walls),
                    tuple(w.rootObject().property("still") for w in walls),
                    tuple(p.playbackState().name for p in players))
        assert all(models[i].property("screenGeometry") == screens[i].geometry() and
                   walls[i].screen() == screens[i] for i in range(2)), "wallpaper host moved off its assigned output"
        expected = (covered, paused, tuple("PausedState" if p else "PlayingState" for p in paused))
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
    video = view("Fullscreen source", "Source.qml")
    move(video.title(), 0)
    wait(lambda: video.screen() == screens[0], "source on first output")
    video.showFullScreen()
    verify("Fullscreen on first output", (True, False), (True, False))
    move(video.title(), 1)
    wait(lambda: video.screen() == screens[1], "fullscreen move to second output")
    verify("Same fullscreen window on second output", (False, True), (False, True))

    def own_game():
        owner = dbus.bus.BusConnection(os.environ["DBUS_SESSION_BUS_ADDRESS"])
        assert owner.request_name("org.spatialhub.GameActive") == dbus.bus.REQUEST_NAME_REPLY_PRIMARY_OWNER
        return owner

    owner = own_game()
    verify("Game owns name over fullscreen video", (False, True), (True, True))
    owner.close()
    verify("Game owner exited, video remains", (False, True), (False, True))
    video.showNormal()
    verify("Video leaves fullscreen", clear, clear)
    owner = own_game()
    verify("Game alone", clear, (True, True))
    owner.close()
    verify("Game exits", clear, clear)
    video.close()
    for wall in walls:
        wall.close()
    assert not failures, "\n".join(failures)


def inside():
    assert not Path("/dev/dri").exists() and not Path("/dev/input").exists()
    subprocess.run(["ffmpeg", "-nostdin", "-loglevel", "error", "-f", "lavfi", "-i",
                    "testsrc2=size=160x96:rate=20", "-t", "4", "-c:v", "libx264", "-threads", "1",
                    "/work/motion.mp4"], check=True)
    with open("/work/kwin.log", "w") as log:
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
    inside() if sys.argv[1:] == ["--inside"] else isolated_run()
