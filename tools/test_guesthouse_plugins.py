"""Simulate Guesthouse CLI imports, consent and state reporting in a private home."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import guesthouse_plugins as plugins
import guesthouse_vm as vm


FIT = "app-fit-v1"
CPU = "shared-cpu-v1"
NAME = "spatialhub-windows"


def fixture_hash(data):
    # Guesthouse encodes the executable flag and a little-endian u64 length.
    return hashlib.sha256(b"bin/host\0\1" + len(data).to_bytes(8, "little") + data).hexdigest()


class GuesthousePluginsTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory(prefix="neo plugins 'test ")
        self.addCleanup(directory.cleanup)
        self.home = Path(directory.name).resolve()
        self.apply(patch.dict(os.environ, {
            "HOME": str(self.home),
            "XDG_CONFIG_HOME": str(self.home / "config"),
            "XDG_DATA_HOME": str(self.home / "data"),
            "XDG_RUNTIME_DIR": str(self.home / "run"),
            "XDG_STATE_HOME": str(self.home / "state"),
        }, clear=True))
        self.apply(patch.object(sys, "argv", [str(self.home / "setup.pyz")]))
        self.apply(patch.object(vm, "cli", return_value=self.home / "guesthouse-vm"))
        self.cli = self.apply(patch.object(subprocess, "run", side_effect=self.fake_cli))
        self.root = self.home / "config/guesthouse/plugins"
        self.bundle = self.home / "windows-plugins"
        self.bundle.mkdir()
        self.versions = {FIT: "0.1.145", CPU: "0.2.10"}
        self.pins = {}
        archives = {}
        for key, version in self.versions.items():
            data = key.encode()
            archive = self.bundle / (key + ".zip")
            with zipfile.ZipFile(archive, "w") as package:
                package.writestr(key + "/bin/host", data)
            archives[key] = hashlib.sha256(archive.read_bytes()).hexdigest()
            self.pins[key] = {version: fixture_hash(data)}
        self.pins[FIT]["0.1.142"] = fixture_hash(b"previous")
        self.apply(patch.object(plugins, "_ZIPS", archives))
        self.apply(patch.object(plugins, "_TREES", self.pins))
        machine = vm.machines() / NAME
        machine.mkdir(parents=True)
        disk = machine / "disk.qcow2"
        disk.touch()
        self.config = machine / "machine.json"
        self.config.write_text(json.dumps({"name": NAME, "kind": "windows", "disk": str(disk),
                                           "installing": False}))
        vm.registry().mkdir(parents=True)
        vm.record(NAME).write_text(json.dumps({"identity": vm.identity(NAME)}))
        self.imported = []
        self.enabled = []
        self.problems = []
        self.log = []
        self.waits = None
        self.corrupt = False
        self.concurrent = False

    def apply(self, mock):
        self.addCleanup(mock.stop)
        return mock.start()

    def put(self, root, key, data):
        host = root / key / "bin/host"
        host.parent.mkdir(parents=True)
        host.write_bytes(data)
        host.chmod(0o700)
        return host

    def fake_cli(self, argv, **kwargs):
        self.assertEqual(argv[:2], [str(self.home / "guesthouse-vm"), "plugins"])
        action = argv[2]
        output = ""
        if action == "install":
            self.assertEqual(len(argv), 4)
            temp = Path(kwargs["env"]["XDG_CONFIG_HOME"])
            self.assertEqual(temp.parent, self.root)
            snapshot = Path(argv[3])
            self.assertEqual(snapshot.parent, temp)
            key = snapshot.stem
            with zipfile.ZipFile(snapshot) as archive:
                data = archive.read(key + "/bin/host")
            self.put(temp / "guesthouse/plugins", key, b"changed" if self.corrupt else data)
            self.imported.append(key)
            if self.concurrent:
                self.put(self.root, key, b"other version")
        elif action == "list":
            self.assertEqual(argv[3:], [NAME, "--json"])
            entries = []
            for key, version in self.versions.items():
                folder = self.root / key
                if (folder / "bin/host").is_file():
                    entries.append({"id": key, "version": version, "folder": str(folder),
                                    "source": "yours", "machine": {"enabled": key in self.enabled,
                                    "waits": self.waits, "unfit": None}})
            output = json.dumps({"plugins": entries, "problems": self.problems})
        else:
            self.assertEqual(action, "enable")
            key = argv[4]
            expected = self.pins[key][self.versions[key]]
            self.assertEqual(argv[3:], [NAME, key, "--yes", "--sha256", expected])
            self.enabled.append(key)
        return subprocess.CompletedProcess(argv, 0, output, "")

    def provision(self, *selected):
        with vm.exclusive():
            plugins.provision(NAME, list(selected), self.log.append)

    def test_only_approved_plugins(self):
        self.provision()
        for selection in (["machine-identity"], [FIT, FIT], [CPU, "unknown"]):
            with self.assertRaises(ValueError):
                self.provision(*selection)
        self.cli.assert_not_called()

    def test_new_plugins_use_private_staging_and_exact_consent(self):
        self.provision(FIT, CPU)
        self.assertEqual(self.imported, [FIT, CPU])
        self.assertEqual(self.enabled, [FIT, CPU])
        self.assertEqual(sorted(p.name for p in self.root.iterdir()), [FIT, CPU])

    def test_verified_installed_version_is_reused(self):
        self.versions[FIT] = "0.1.142"
        host = self.put(self.root, FIT, b"previous")
        inode = host.stat().st_ino
        self.provision(FIT)
        self.assertEqual(self.imported, [])
        self.assertEqual(self.enabled, [FIT])
        self.assertEqual(host.stat().st_ino, inode)
        self.assertEqual(host.read_bytes(), b"previous")

    def test_unmanaged_or_installing_machine(self):
        self.config.write_text(json.dumps(dict(vm.read(self.config), installing=True)))
        with self.assertRaises(RuntimeError):
            self.provision(CPU)
        vm.record(NAME).unlink()
        with self.assertRaises(RuntimeError):
            self.provision(CPU)
        self.cli.assert_not_called()

    def test_changed_plugin_blocks_entire_selection(self):
        host = self.put(self.root, CPU, b"unreviewed")
        with self.assertRaises(RuntimeError):
            self.provision(FIT, CPU)
        self.assertEqual(host.read_bytes(), b"unreviewed")
        self.assertFalse((self.root / FIT).exists())
        self.assertEqual(self.enabled, [])

    def test_links_extra_files_and_executable_bit_are_checked(self):
        host = self.put(self.root, FIT, FIT.encode())
        host.chmod(0o600)
        with self.assertRaises(RuntimeError):
            self.provision(FIT)
        host.chmod(0o700)
        extra = host.parent / "extra"
        extra.touch()
        with self.assertRaises(RuntimeError):
            self.provision(FIT)
        extra.unlink()
        extra.symlink_to(host)
        with self.assertRaises(RuntimeError):
            self.provision(FIT)
        self.assertEqual(self.enabled, [])
        self.assertEqual(self.imported, [])

    def test_invalid_archive_and_changed_import(self):
        archive = self.bundle / (CPU + ".zip")
        original = archive.read_bytes()
        archive.write_bytes(b"changed")
        with self.assertRaises(RuntimeError):
            self.provision(CPU)
        self.assertEqual(self.imported, [])
        archive.write_bytes(original)
        self.corrupt = True
        with self.assertRaises(RuntimeError):
            self.provision(CPU)
        self.assertFalse((self.root / CPU).exists())
        self.assertEqual(self.enabled, [])

    def test_concurrent_import_is_preserved(self):
        self.concurrent = True
        with self.assertRaises(RuntimeError):
            self.provision(CPU)
        self.assertEqual((self.root / CPU / "bin/host").read_bytes(), b"other version")
        self.assertEqual(self.enabled, [])

    def test_unlisted_plugin_is_preserved(self):
        (self.root / FIT).mkdir(parents=True)
        with self.assertRaises(RuntimeError):
            self.provision(FIT)
        self.assertEqual(self.imported, [])
        self.assertEqual(self.enabled, [])

    def test_cli_reports_problem_or_pending_consent(self):
        self.problems = ["unreadable plugin"]
        with self.assertRaises(RuntimeError):
            self.provision(CPU)
        self.assertEqual(self.imported, [])
        self.problems.clear()
        self.waits = "Changed after consent"
        with self.assertRaises(RuntimeError):
            self.provision(CPU)


if __name__ == "__main__":
    unittest.main()
