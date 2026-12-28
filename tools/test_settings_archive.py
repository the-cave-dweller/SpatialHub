#!/usr/bin/env python3
"""Exercise a complete archive round trip without accessing the user's files."""
import io
import os
from pathlib import Path
import subprocess
import tarfile
import tempfile
from unittest import mock
import unittest

import settings_archive as archive


class Archives(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.home = Path(folder.name)
        self.config = self.home / ".config/spatialhub"
        self.config.mkdir(parents=True)
        (self.config.parent / "odysseyvk").symlink_to("spatialhub")
        patch = mock.patch.dict(os.environ, HOME=str(self.home), XDG_CONFIG_HOME=str(self.config.parent),
                                XDG_STATE_HOME=str(self.home / "state"))
        patch.start()
        self.addCleanup(patch.stop)
        self.dest = self.home / "Saved settings á.tar.zst"
        self.data = {"serve.conf": b"key = value\n", "offload": b"test", "plugins/neural.conf": b"passes = 2",
                     "plugins/neural/profiles/viewer/default/My profile.conf": b"preset = remix",
                     "reshade/Shaders/test.fx": b"example", "calib/display.bin": bytes(range(256))}
        for name, raw in self.data.items():
            p = self.config / name
            p.parent.mkdir(exist_ok=True, parents=True)
            p.write_bytes(raw)

    def test_roundtrip(self):
        (self.config / "serve.conf.lock").touch()
        (self.config / "other").symlink_to(self.home)
        (self.config / "backups").mkdir()
        (self.config / "backups/manual.conf").write_text("keep")
        archive.pack(self.dest)
        names = subprocess.check_output(["tar", "--zstd", "-tf", self.dest], text=True).splitlines()
        self.assertEqual(set(names), {"config/" + name for name in self.data} | {archive.MANIFEST})
        before = self.config / "serve.conf"
        before.write_text("prior settings")
        for f in list(self.data)[1:]:
            (self.config / f).unlink()
        archive.restore(self.dest)
        for name, raw in self.data.items():
            self.assertEqual((self.config / name).read_bytes(), raw)
        self.assertEqual((self.config / "backups/manual.conf").read_text(), "keep")
        backup, = (self.config / "backups").glob("before-import-*")
        self.assertEqual(subprocess.check_output(["tar", "--zstd", "-xOf", backup, "config/serve.conf"]), b"prior settings")

    def test_diagnostic_is_not_settings(self):
        archive.pack(self.dest, b"report")
        self.assertEqual(subprocess.check_output(["tar", "--zstd", "-tf", self.dest], text=True).strip(), "SpatialHub/diagnostic.md")
        with self.assertRaises(ValueError):
            archive.restore(self.dest)

    def test_partial_and_bad_paths(self):
        for path in ["config/../escape", "/config/absolute", "state/ajuste", "config/backups/edit", "config/foo.lock"]:
            self.assertFalse(archive.allowed(path))
        for mode in ["path", "link", "digest", "duplicate"]:
            tar = io.BytesIO()
            with tarfile.open(fileobj=tar, mode="w") as out:
                if mode == "link":
                    item = tarfile.TarInfo("config/serve.conf")
                    item.type, item.linkname = tarfile.SYMTYPE, "/tmp/escape"
                    out.addfile(item)
                else:
                    archive.put(out, "config/../escape" if mode == "path" else "config/serve.conf", b"bad")
                if mode == "duplicate":
                    archive.put(out, "config/serve.conf", b"again")
                archive.put(out, archive.MANIFEST, b'{"config/serve.conf": "invalid"}')
            self.dest.write_bytes(subprocess.check_output(["zstd", "-qc"], input=tar.getvalue()))
            with self.assertRaises(ValueError):
                archive.restore(self.dest)
            self.assertEqual((self.config / "serve.conf").read_bytes(), self.data["serve.conf"])

    def test_destination_link(self):
        archive.pack(self.dest)
        (self.config / "calib").rename(self.home / "elsewhere")
        (self.config / "calib").symlink_to(self.home / "elsewhere")
        with self.assertRaises(ValueError):
            archive.restore(self.dest)

    def test_failed_commit_rolls_back(self):
        archive.pack(self.dest)
        for f in self.data:
            (self.config / f).write_text("before")
        original = os.replace
        count = 0

        def replace(src, dst):
            nonlocal count
            if Path(src).name == "new":
                count += 1
                if count == 3:
                    raise OSError("simulated write failure")
            return original(src, dst)

        with mock.patch.object(os, "replace", replace), self.assertRaises(OSError):
            archive.restore(self.dest)
        self.assertEqual(count, 3)
        for f in self.data:
            self.assertEqual((self.config / f).read_text(), "before")

    def test_split_config(self):
        xdg = self.home / "separate"
        os.environ["XDG_CONFIG_HOME"] = str(xdg)
        neural = xdg / "spatialhub/plugins/neural.conf"
        neural.parent.mkdir(parents=True)
        neural.write_text("different")
        archive.pack(self.dest)
        neural.unlink()
        archive.restore(self.dest)
        self.assertEqual(neural.read_text(), "different")
        self.assertEqual((self.config / "plugins/neural.conf").read_bytes(), self.data["plugins/neural.conf"])


if __name__ == "__main__":
    unittest.main()
