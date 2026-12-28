"""Simulate publication with a local GitHub API substitute and no network."""
import os
from pathlib import Path
import runpy
import tempfile
import unittest
from unittest.mock import patch

tool = runpy.run_path(str(Path(__file__).resolve().parents[1] / "publish-linux.py"))
promote = tool["promote"]
sha = "a" * 40


class Promotion(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.addCleanup(os.chdir, os.getcwd())
        os.chdir(tmp.name)
        self.notes = Path("docs/releases/v4.0.md")
        self.notes.parent.mkdir(parents=True)
        self.notes.write_text("Release notes")
        self.files = {name: Path(name) for name in ("app.deb", "app.deb.sha256")}
        for name, path in self.files.items():
            path.write_bytes(name.encode())
        self.head = sha
        self.latest = "v3.5"
        self.tags = []
        self.drafts = []
        self.published = False
        self.corrupt = False
        self.move_head = False

    def api(self, path, *args):
        if path == "commits/main":
            return {"sha": self.head}
        if path == "releases/latest":
            return {"tag_name": self.latest}
        if path.startswith("git/matching-refs/"):
            return self.tags
        if path == "releases?per_page=100":
            return self.drafts
        if path == "releases":
            self.assertIn("draft=true", args)
            self.assertIn("target_commitish=" + sha, args)
            self.drafts.append(dict(id=12, name="SpatialHub 4.0", html_url="local", draft=True, target_commitish=sha,
                                    tag_name="v4.0", assets=[], body=self.notes.read_text()))
            return self.drafts[0]
        if path == "releases/12":
            if args:
                self.assertIn("draft=false", args)
                self.assertIn("make_latest=true", args)
                self.published = True
                self.drafts[0]["draft"] = False
            return self.drafts[0]
        if path == "git/ref/tags/v4.0":
            return {"object": {"sha": sha}}
        self.fail(path)

    def upload(self, cmd, check):
        self.assertEqual(cmd[:4], ["gh", "release", "upload", "v4.0"])
        self.assertTrue(check)
        for file in cmd[4:-2]:
            digest = "sha256:" + tool["digest"](file)
            self.drafts[0]["assets"].append(dict(name=file.name, digest="bad" if self.corrupt else digest,
                                                  state="uploaded"))
        if self.move_head:
            self.head = "b" * 40

    def release(self):
        with patch.dict(promote.__globals__, api=self.api), patch("subprocess.run", self.upload):
            promote(self.files, sha, "4.0")

    def test_complete(self):
        self.release()
        self.assertTrue(self.published)

    def test_archive_only(self):
        self.notes.unlink()
        self.release()
        self.assertFalse(self.drafts)

    def test_no_republication_or_downgrade(self):
        for self.latest in ("v4.0", "v4.0.2", "v10.1"):
            self.release()
            self.assertFalse(self.drafts)

    def test_existing_tag(self):
        self.tags = [{"ref": "refs/tags/v4.0"}]
        with self.assertRaisesRegex(ValueError, "tag already"):
            self.release()
        self.assertFalse(self.drafts)

    def test_changed_head(self):
        self.move_head = True
        with self.assertRaisesRegex(ValueError, "advanced"):
            self.release()
        self.assertFalse(self.published)

    def test_incorrect_digest(self):
        self.corrupt = True
        with self.assertRaisesRegex(ValueError, "mismatch"):
            self.release()
        self.assertFalse(self.published)

    def test_resumes_only_matching_draft(self):
        self.api("releases", "draft=true", "target_commitish=" + sha)
        self.drafts[0]["target_commitish"] = "b" * 40
        with self.assertRaisesRegex(ValueError, "conflicting"):
            self.release()
        self.drafts[0]["target_commitish"] = sha
        self.upload(["gh", "release", "upload", "v4.0", self.files["app.deb"], "--repo", tool["repo"]], True)
        self.release()
        self.assertTrue(self.published)


if __name__ == "__main__":
    unittest.main()
