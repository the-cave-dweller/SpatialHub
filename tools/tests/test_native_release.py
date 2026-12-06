"""Offline command-line fixtures for verify-native-release.py."""

import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


TOOL = Path(__file__).resolve().parents[1] / "verify-native-release.py"
REPO = "the-cave-dweller/SpatialHub"
NAMES = ("arch-x86_64.pkg.tar.zst", "fedora-47-x86_64.rpm", "fedora-44-x86_64.rpm",
         "debian-13-x86_64.deb", "ubuntu-26.04-x86_64.deb", "ubuntu-24.04-x86_64.deb",
         "opensuse-tumbleweed-x86_64.rpm")


class NativeRelease(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.env = {"PATH": f"{self.root}:/usr/bin:/bin", "HOME": temp.name,
                    "GIT_CONFIG_NOSYSTEM": "1"}
        self.git("init", "-q")
        (self.root / "VERSION").write_text("2.6\n")
        self.git("add", "VERSION")
        self.git("-c", "user.name=Test", "-c", "user.email=test@example.org",
                 "commit", "-qm", "Fixture")
        self.sha = self.git("rev-parse", "HEAD")
        self.git("tag", "v2.6")
        self.cache = self.root / "source"
        self.cache.mkdir()
        self.run_info = {"id": 123, "head_sha": self.sha, "head_branch": "main",
                         "path": ".github/workflows/distros.yml", "status": "completed",
                         "conclusion": "success", "repository": {"full_name": REPO},
                         "head_repository": {"full_name": REPO}, "event": "push"}
        self.save_run()
        self.paths = []
        self.assets = []
        for i, suffix in enumerate(NAMES):
            directory = self.cache / f"native-{i}"
            directory.mkdir()
            path = directory / f"spatialhub-2.6-{self.sha[:12]}-{suffix}"
            path.write_bytes(path.name.encode())
            digest = hashlib.sha256(path.read_bytes()).hexdigest()
            (directory / (path.name + ".sha256")).write_text(f"{digest}  {path.name}\n")
            self.paths.append(path)
            self.assets.append({"name": path.name, "state": "uploaded", "digest": f"sha256:{digest}"})
        gh = self.root / "gh"
        gh.write_text(f"""#!/bin/sh
echo "$*" >> "$HOME/calls"
if [ "$*" = 'api --hostname github.com repos/{REPO}/actions/runs/123' ]; then
    cat "$HOME/source/run.json"
elif [ "$#" = 9 ] && [ "$1 $2 $3 $4 $5 $6 $7 $8" = 'run download 123 --repo github.com/{REPO} --pattern native-* --dir' ]; then
    cp -R "$HOME/source"/native-* "$9/"
else
    exit 99
fi
""")
        gh.chmod(0o755)

    def git(self, *args):
        return subprocess.check_output(["git", *args], cwd=self.root, env=self.env, text=True).strip()

    def save_run(self):
        (self.cache / "run.json").write_text(json.dumps(self.run_info))

    def verify(self, *args, directory=None, error=None):
        result = subprocess.run([sys.executable, TOOL, directory or self.cache, "--run-id", "123",
                                 "--sha", self.sha, *args], cwd=self.root, env=self.env,
                                capture_output=True, text=True)
        if error is None:
            self.assertEqual(result.returncode, 0, result.stderr)
            return json.loads(result.stdout)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(error, result.stderr)
        self.assertEqual(result.stdout, "")

    def test_download_and_offline_replay(self):
        destination = self.root / "download"
        manifest = self.verify("--download", directory=destination)
        self.assertEqual([p["name"] for p in manifest["packages"]], [p.name for p in self.paths])
        self.assertEqual([p["digest"] for p in manifest["packages"]], [a["digest"] for a in self.assets])
        self.assertEqual(manifest["commit"], self.sha)
        self.assertEqual(manifest["release_url"], f"https://github.com/{REPO}/releases/tag/v2.6")
        self.assertEqual(manifest, self.verify(directory=destination))
        self.assertEqual(len((self.root / "calls").read_text().splitlines()), 2)

    def test_missing_then_retry(self):
        empty = self.cache / "native-3"
        empty.rename(self.root / "saved")
        destination = self.root / "download"
        self.verify("--download", directory=destination, error="missing ['native-3']")
        self.assertFalse(destination.exists())
        (self.root / "saved").rename(empty)
        self.verify("--download", directory=destination)

    def test_duplicate(self):
        path = self.paths[0]
        shutil.copy(path, path.with_name("duplicate.pkg.tar.zst"))
        self.verify(error="expected the package")

    def add_workshop(self, index):
        package = self.paths[index]
        path = package.with_name(package.name.replace("spatialhub-", "spatialhub-workshop-", 1))
        path.write_bytes(path.name.encode())
        digest = hashlib.sha256(path.read_bytes()).hexdigest()
        path.with_name(path.name + ".sha256").write_text(f"{digest}  {path.name}\n")
        return path

    def test_workshop_packages(self):
        workshops = [self.add_workshop(0), self.add_workshop(3)]
        manifest = self.verify()
        names = [p["name"] for p in manifest["packages"]]
        self.assertEqual(len(names), len(NAMES) + 2)
        for path in workshops:
            self.assertIn(path.name, names)
        self.assertEqual({p["package"] for p in manifest["packages"]}, {"spatialhub", "spatialhub-workshop"})

    def test_workshop_without_core(self):
        self.add_workshop(5)
        self.paths[5].unlink()
        self.paths[5].with_name(self.paths[5].name + ".sha256").unlink()
        self.verify(error="spatialhub package is missing")

    def test_workshop_of_another_distribution(self):
        workshop = self.add_workshop(4)
        other = workshop.with_name(workshop.name.replace("ubuntu-26.04", "ubuntu-24.04"))
        workshop.rename(other)
        checksum = workshop.with_name(workshop.name + ".sha256")
        digest = hashlib.sha256(other.read_bytes()).hexdigest()
        checksum.unlink()
        other.with_name(other.name + ".sha256").write_text(f"{digest}  {other.name}\n")
        self.verify(error="unexpected package name")

    def test_wrong_full_sha_with_same_prefix(self):
        self.run_info["head_sha"] = self.sha[:12] + "0" * 28
        self.save_run()
        self.verify("--download", directory=self.root / "wrong", error="head_sha")
        self.assertEqual(len((self.root / "calls").read_text().splitlines()), 1)

    def test_corruption(self):
        self.paths[4].write_bytes(b"corrupt")
        self.verify(error="checksum mismatch")

    def test_missing_package(self):
        self.paths[0].unlink()
        self.verify(error="expected the package")

    def test_wrong_checksum_filename(self):
        checksum = self.paths[2].with_name(self.paths[2].name + ".sha256")
        checksum.write_text(checksum.read_text().replace(self.paths[2].name, self.paths[3].name))
        self.verify(error="checksum mismatch")

    def test_run_from_another_workflow(self):
        self.run_info["path"] = ".github/workflows/other.yml"
        self.save_run()
        self.verify(error="run path")

    def test_wrong_matrix_slot(self):
        first, second = self.cache / "native-4", self.cache / "native-5"
        first.rename(self.root / "swap")
        second.rename(first)
        (self.root / "swap").rename(second)
        self.verify(error="unexpected package name")

    def test_fedora_latest_collides(self):
        shutil.rmtree(self.cache / "native-1")
        shutil.copytree(self.cache / "native-2", self.cache / "native-1")
        self.verify(error="duplicate distribution")

    def test_draft_snapshot(self):
        snapshot = self.root / "draft.json"
        draft = {"tag_name": "v2.6", "draft": True, "assets": self.assets,
                 "url": f"https://api.github.com/repos/{REPO}/releases/12345"}
        snapshot.write_text(json.dumps(draft))
        self.verify("--draft-json", snapshot)
        self.assets[1]["digest"] = "sha256:" + "0" * 64
        snapshot.write_text(json.dumps(draft))
        self.verify("--draft-json", snapshot, error="digest mismatch")
        draft["draft"] = False
        snapshot.write_text(json.dumps(draft))
        self.verify("--draft-json", snapshot, error="expected a draft")

    def test_tag_points_elsewhere(self):
        self.git("-c", "user.name=Test", "-c", "user.email=test@example.org",
                 "commit", "--allow-empty", "-qm", "Another commit")
        self.git("tag", "-f", "v2.6")
        snapshot = self.root / "draft.json"
        snapshot.write_text("{}")
        self.verify("--draft-json", snapshot, error="different commit")


if __name__ == "__main__":
    unittest.main()
