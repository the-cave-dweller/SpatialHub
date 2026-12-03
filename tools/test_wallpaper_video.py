"""Run with python3 -B tools/test_wallpaper_video.py (PySide6 and FFmpeg with libx264)."""
import os
from pathlib import Path
import subprocess
import tempfile
import time
import unittest

os.environ.update(QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
                  QT_MEDIA_BACKEND="ffmpeg", QT_FFMPEG_DECODING_HW_DEVICE_TYPES=",")

from PySide6.QtCore import QCoreApplication, QEvent, QUrl
from PySide6.QtGui import QGuiApplication
from PySide6.QtMultimedia import QMediaPlayer
from PySide6.QtQml import QQmlComponent, QQmlEngine

VIDEO = Path(__file__).resolve().parents[1] / "plasma/org.spatialhub.wallpaper/contents/ui/Video.qml"
STATE = QMediaPlayer.PlaybackState
STATUS = QMediaPlayer.MediaStatus


class WallpaperVideo(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = QGuiApplication([])
        cls.engine = QQmlEngine()
        cls.component = QQmlComponent(cls.engine, QUrl.fromLocalFile(str(VIDEO)))
        cls.scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.scratch.cleanup)
        cls.clip = Path(cls.scratch.name) / "Motion #1.mp4"
        subprocess.run(["ffmpeg", "-nostdin", "-loglevel", "error", "-f", "lavfi", "-i",
                        "testsrc2=size=160x96:rate=20", "-t", "1.2", "-c:v", "libx264",
                        "-threads", "1", "-pix_fmt", "yuv420p", str(cls.clip)], check=True)

    def setUp(self):
        self.root = self.component.create()
        self.assertIsNotNone(self.root, self.component.errorString())
        self.player = self.root.findChild(QMediaPlayer)
        self.frames = []
        self.statuses = []
        self.player.mediaStatusChanged.connect(self.statuses.append)
        self.player.videoSink().videoFrameChanged.connect(
            lambda frame: self.frames.append(frame.startTime()) if frame.isValid() else None)

    def tearDown(self):
        self.root.deleteLater()
        QCoreApplication.sendPostedEvents(None, QEvent.Type.DeferredDelete)

    def wait(self, predicate, seconds=3):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            self.app.processEvents()
            if predicate():
                return True
            time.sleep(0.005)
        return False

    def start(self, loop=True):
        self.root.setProperty("loop", loop)
        self.root.setProperty("file", str(self.clip))
        self.assertTrue(self.wait(lambda: len(set(self.frames)) >= 4), "no advancing frames")

    def assert_advances(self):
        count = len(self.frames)
        self.assertTrue(self.wait(lambda: len(set(self.frames[count:])) >= 4),
                        f"frames stopped at {count}, {self.player.playbackState().name}")

    def assert_holds(self):
        frame = self.frames[-1]
        self.assertFalse(self.wait(lambda: self.frames[-1] != frame, 0.25), "unexpected new frame")

    def test_visible_backend_pause_recovers_but_coverage_still_pauses(self):
        self.start()
        self.player.pause()
        self.assertEqual(self.player.playbackState(), STATE.PausedState)
        self.assert_advances()

        self.root.setProperty("still", True)
        self.assertTrue(self.wait(lambda: self.player.playbackState() == STATE.PausedState))
        self.assert_holds()
        self.root.setProperty("still", False)
        self.assert_advances()

    def test_nonlooping_end_holds_then_same_source_can_loop(self):
        self.start(loop=False)
        self.assertTrue(self.wait(lambda: self.player.mediaStatus() == STATUS.EndOfMedia))
        self.assertIn(STATUS.EndOfMedia, self.statuses)
        self.root.setProperty("still", True)
        self.app.processEvents()
        self.root.setProperty("still", False)
        self.assert_holds()
        self.assertEqual(self.player.mediaStatus(), STATUS.EndOfMedia)

        self.root.setProperty("loop", True)
        self.assert_advances()

    def test_backend_end_restarts_only_when_loop_requested(self):
        # Make the backend finish once, independently of the wallpaper's loop preference.
        self.player.setLoops(1)
        self.assertTrue(self.root.property("loop"))
        self.start()
        self.assertTrue(self.wait(lambda: STATUS.EndOfMedia in self.statuses))
        self.assert_advances()


if __name__ == "__main__":
    unittest.main(verbosity=2)
