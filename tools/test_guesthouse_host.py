"""Run the terminal relay with disposable programs, user folders and downloads."""
import hashlib
import io
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import call, patch

import guesthouse_host as host


def metadata(version, payload, source):
    return (f'RELEASE_VERSION="{version}"\nPAYLOAD_SHA256="{payload * 64}"\n'
            f'SOURCE_SHA256="{source * 64}"\n').encode()


LATEST = metadata("0.22.0", "b", "c") + b"exit 13\n"
INSTALL = metadata("0.21.0", "0", "1") + b'''set -eu
[ "$#" = 1 ] && [ "$1" = --os=linux ] || exit 11
root="$HOME/.local/lib/guesthouse"
mkdir -p "$root/1"
ln -s 1 "$root/current"
echo "version=$RELEASE_VERSION" > "$root/current/RELEASE"
for name in guesthouse guesthouse-vm; do
    touch "$root/1/$name"
    chmod +x "$root/1/$name"
done
'''
REMOVE = b'''set -eu
[ "$#" = 0 ] || exit 12
cd "$HOME/.local/lib/guesthouse"
rm current manifest
'''


class GuesthouseHostTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory(prefix="neo host 'test ")
        self.addCleanup(folder.cleanup)
        self.home = Path(folder.name)
        self.root = self.home / ".local/lib/guesthouse"
        self.terminal = self.home / "konsole"
        # Ignore the child's status as a real terminal may do.
        self.terminal.write_text('''#!/bin/sh
[ "$1" = --separate ] && [ "$2" = -e ] || exit 2
shift 2
"$@" </dev/null >/dev/null
exit 0
''')
        self.terminal.chmod(0o700)
        self.apply(patch.dict(os.environ, {"HOME": str(self.home), "PATH": "/usr/bin:/bin",
                                          "XDG_RUNTIME_DIR": str(self.home / "run"),
                                          "XDG_STATE_HOME": str(self.home / "state")}, clear=True))
        self.apply(patch.object(host, "_SYSTEM_BINS", (self.home / "system",)))
        self.which = self.apply(patch.object(host.shutil, "which", return_value=str(self.terminal)))
        self.contents = {host.INSTALLER: INSTALL, host.LATEST: LATEST}
        self.fetch = self.apply(patch.object(host.urllib.request, "urlopen", side_effect=self.download))
        self.apply(patch.object(host, "SHA256", hashlib.sha256(INSTALL).hexdigest()))
        self.log = []

    def apply(self, mock):
        self.addCleanup(mock.stop)
        return mock.start()

    def download(self, url, timeout):
        response = io.BytesIO(self.contents[url])
        response.geturl = lambda: url
        return response

    def fixture(self, content=REMOVE):
        host.install(self.log.append)
        script = self.root / "1/uninstall.sh"
        script.write_bytes(content)
        digest = hashlib.sha256(content).hexdigest()
        (self.root / "manifest").write_text(f"file\t{digest}\t{script}\n")
        return script

    def test_install_and_remove(self):
        disk = self.home / ".local/share/guesthouse/machines/windows/disk"
        disk.parent.mkdir(parents=True)
        disk.write_bytes(b"keep")
        self.assertFalse(host.installed())
        self.fixture()
        self.assertTrue(host.installed())
        host.uninstall(self.log.append)
        self.assertFalse(host.installed())
        self.assertEqual(disk.read_bytes(), b"keep")
        self.assertEqual(self.fetch.call_args_list, [call(host.INSTALLER, timeout=30),
                                                    call(host.LATEST, timeout=30)])

    def test_no_overwrite(self):
        self.fixture()
        with self.assertRaisesRegex(RuntimeError, "existing"):
            host.install(self.log.append)
        self.assertEqual(self.fetch.call_count, 2)

    def test_damaged_installation(self):
        self.root.mkdir(parents=True)
        (self.root / "current").symlink_to("missing")
        with self.assertRaisesRegex(RuntimeError, "existing"):
            host.install(self.log.append)
        with self.assertRaisesRegex(RuntimeError, "missing"):
            host.uninstall(self.log.append)
        self.fetch.assert_not_called()

    def test_wrong_digest(self):
        self.contents[host.INSTALLER] = b"exit 1"
        with self.assertRaisesRegex(RuntimeError, "verification failed"):
            host.install(self.log.append)
        self.assertFalse(self.root.exists())
        self.fetch.assert_called_once()

    def test_only_release_constants_change(self):
        self.contents[host.LATEST] = metadata("1.0.2", "e", "f") + b"exit 43\n"
        script, version = host._installer()
        self.assertEqual(version, "1.0.2")
        self.assertEqual(script, INSTALL.replace(metadata("0.21.0", "0", "1"), metadata("1.0.2", "e", "f")))

    def test_old_version(self):
        self.contents[host.LATEST] = metadata("0.21.99", "e", "f")
        with self.assertRaisesRegex(RuntimeError, "0.22.0"):
            host.install(self.log.append)

    def test_bad_metadata(self):
        for data in (LATEST + LATEST, b"", LATEST.replace(b"SOURCE_SHA256", b"OTHER"),
                     metadata("0.22.0-rc1", "b", "c"), metadata("1.0.2$(id)", "a", "b"),
                     metadata("0.22.1", "z", "b"), metadata("0.22.1", "a", "$"),
                     LATEST.replace(b'"0.22.0"', b'"0.22.0"; exit 1')):
            with self.subTest(data=data), self.assertRaisesRegex(RuntimeError, "metadata"):
                self.contents[host.LATEST] = data
                host.install(self.log.append)
        self.assertFalse(self.root.exists())

    def test_oversized_metadata(self):
        self.contents[host.LATEST] = LATEST + b" " * host._LIMIT
        with self.assertRaisesRegex(RuntimeError, "size limit"):
            host.install(self.log.append)

    def test_redirect(self):
        self.fetch.side_effect = lambda url, timeout: self.download(host.LATEST, timeout)
        with self.assertRaisesRegex(RuntimeError, "redirect"):
            host.install(self.log.append)

    def test_changed_uninstaller(self):
        self.fixture().write_bytes(REMOVE + b"\n")
        with self.assertRaisesRegex(RuntimeError, "manifest"):
            host.uninstall(self.log.append)
        self.assertTrue(host.installed())

    def test_refusal(self):
        self.fixture(b"exit 1")
        with self.assertRaisesRegex(RuntimeError, "cancelled"):
            host.uninstall(self.log.append)
        self.assertTrue(host.installed())

    def test_incomplete_removal(self):
        self.fixture(b"exit 0")
        with self.assertRaisesRegex(RuntimeError, "incomplete"):
            host.uninstall(self.log.append)

    def test_terminal_closed(self):
        self.terminal.write_text("#!/bin/sh\nexit 0\n")
        with self.assertRaisesRegex(RuntimeError, "cancelled"):
            host.install(self.log.append)

    def test_terminal_missing(self):
        self.which.return_value = None
        with self.assertRaisesRegex(RuntimeError, "Konsole"):
            host.install(self.log.append)
        self.fetch.assert_not_called()

    def test_download_error(self):
        self.fetch.side_effect = TimeoutError("network timeout")
        with self.assertRaisesRegex(RuntimeError, "network timeout"):
            host.install(self.log.append)


if __name__ == "__main__":
    unittest.main()
