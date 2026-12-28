"""Exercise Guesthouse provisioning against a disposable machine and fake CLI."""
from dataclasses import replace
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import guesthouse_vm as vm


class GuesthouseVMTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory(prefix="neo vm 'test ")
        self.addCleanup(directory.cleanup)
        self.home = Path(directory.name).resolve()
        self.apply(patch.dict(os.environ, {
            "HOME": str(self.home),
            "XDG_DATA_HOME": str(self.home / "data"),
            "XDG_STATE_HOME": str(self.home / "state"),
            "XDG_RUNTIME_DIR": str(self.home / "run"),
        }, clear=True))
        self.apply(patch.object(vm, "host", return_value=(16, 31.6, 8)))
        self.apply(patch.object(vm, "cpu_limit", return_value=8))
        self.apply(patch.object(vm, "cli", return_value=self.home / "guesthouse-vm"))
        self.apply(patch.object(subprocess, "run", side_effect=self.fake_cli))
        self.iso = self.home / "Windows 11.iso"
        self.iso.write_bytes(b"installation media")
        self.folder = self.home / "VM disks"
        self.folder.mkdir()
        self.plan = vm.Plan("spatialhub-windows", 8, 16, 128, self.folder)
        self.config = self.plan.metadata / "machine.json"
        self.calls = []
        self.log = []
        self.fail = None
        self.keep = None
        self.overrides = {}

    def apply(self, mock):
        self.addCleanup(mock.stop)
        return mock.start()

    def fake_cli(self, argv, **kwargs):
        self.assertEqual(argv[0], str(self.home / "guesthouse-vm"))
        args = argv[1:]
        self.calls.append(args)
        action = args[0]
        if action == "install":
            # Guesthouse recreates even an unfinished installation disk.
            fresh = self.plan.disk.with_suffix(".new")
            fresh.write_bytes(b"new virtual disk")
            fresh.replace(self.plan.disk)
        if action == self.fail:
            return subprocess.CompletedProcess(argv, 1, "", "token=private")
        output = ""
        if action == "new":
            name = args[1]
            self.assertEqual(name, self.plan.name)
            folder = Path(args[args.index("--disk-folder") + 1]) if "--disk-folder" in args else vm.machines()
            disk = folder / name / "disk.qcow2"
            self.assertEqual(disk, self.plan.disk)
            self.config.parent.mkdir(parents=True)
            disk.parent.mkdir(parents=True, exist_ok=True)
            disk.touch()
            cfg = {"kind": "windows", "name": name, "disk": str(disk), "installing": True,
                   "cores": int(args[args.index("--cores") + 1]), "ram_gib": int(args[args.index("--ram") + 1]),
                   "iso": args[args.index("--iso") + 1], **self.overrides}
            self.config.write_text(json.dumps(cfg))
            output = f"Next run guesthouse-vm install {name}\n"
        elif action == "install" and self.keep != action:
            cfg = json.loads(self.config.read_text())
            cfg["installing"] = False
            cfg["iso"] = ""
            self.config.write_text(json.dumps(cfg))
        elif action == "remove" and self.keep != action:
            self.plan.disk.unlink()
            self.config.unlink()
            self.config.parent.rmdir()
            if self.plan.disk.parent != self.config.parent:
                self.plan.disk.parent.rmdir()
        else:
            self.assertIn(action, ("setup", "set", "install", "remove"))
        return subprocess.CompletedProcess(argv, 0, output, "")

    def create(self):
        vm.create(self.plan, self.iso, self.log.append)

    def remove(self):
        vm.remove(self.plan.name, self.plan.name, self.log.append)

    def test_suggest_resources(self):
        for ram, expected in [(16, 8), (24, 12), (32, 16), (64, 16)]:
            with self.subTest(ram=ram):
                self.assertEqual(vm.suggest(16, ram), (8, expected))
                self.assertEqual(vm.suggest(12, ram - 0.4), (6, expected))
        self.assertEqual(vm.suggest(2, 8), (2, 4))
        self.assertEqual(vm.suggest(9, 16), (4, 8))

    def test_invalid_plan(self):
        for changes in ({"threads": 1}, {"threads": 17}, {"threads": 9}, {"ram": 3}, {"ram": 30},
                        {"size": 63}, {"folder": Path("relative")}, {"name": "../windows"}):
            with self.subTest(changes=changes), self.assertRaises(ValueError):
                replace(self.plan, **changes).validate()
        self.assertEqual(self.calls, [])

    def test_create_and_remove_custom_disk(self):
        self.create()
        name = self.plan.name
        self.assertEqual([args[0] for args in self.calls], ["setup", "new", "set", "install"])
        args = self.calls[1]
        self.assertNotIn("--skip-scanning", args)
        for flag, value in [("--cores", "8"), ("--ram", "16"), ("--disk", "128"),
                            ("--disk-folder", str(self.folder)), ("--iso", str(self.iso)),
                            ("--remote-desktop", "off"), ("--ssh", "off")]:
            self.assertEqual(args[args.index(flag) + 1], value)
        self.assertEqual(self.calls[2:], [["set", name, "app-windows", "on"], ["install", name]])
        self.assertEqual(dict(vm.managed())[name]["identity"]["disk"], str(self.plan.disk))
        with self.assertRaises(ValueError):
            vm.remove(name, "other", self.log.append)
        self.assertTrue(self.plan.disk.exists())
        self.assertEqual(len(self.calls), 4)
        self.remove()
        self.assertEqual(self.calls[-1], ["remove", name, "--yes"])
        self.assertFalse(self.plan.disk.exists())
        self.assertFalse(vm.record(name).exists())
        self.assertEqual(self.iso.read_bytes(), b"installation media")

    def test_default_disk_without_app_windows(self):
        self.plan = replace(self.plan, folder=vm.machines(), app_windows=False)
        setup = vm.root() / "setup/setup.json"
        setup.parent.mkdir(parents=True)
        setup.write_text("{}")
        self.create()
        self.assertEqual([args[0] for args in self.calls], ["new", "install"])
        self.assertNotIn("--disk-folder", self.calls[0])
        self.assertTrue(self.plan.disk.is_file())

    def test_existing_machine_is_untouched(self):
        self.plan.metadata.mkdir(parents=True)
        self.config.write_text('{"name":"spatialhub-windows"}')
        with self.assertRaises(ValueError):
            self.create()
        with self.assertRaises(RuntimeError):
            self.remove()
        self.assertEqual(self.calls, [])
        self.assertEqual(self.config.read_text(), '{"name":"spatialhub-windows"}')

    def test_create_failure_does_not_claim_machine(self):
        self.fail = "new"
        with self.assertRaises(RuntimeError) as error:
            self.create()
        self.assertNotIn("private", str(error.exception))
        self.assertFalse(vm.record(self.plan.name).exists())
        self.assertEqual([args[0] for args in self.calls], ["setup", "new"])

    def test_mismatched_config_stops_before_install(self):
        self.overrides["cores"] = 2
        with self.assertRaises(RuntimeError):
            self.create()
        self.assertTrue(self.plan.disk.exists())
        self.assertEqual(list(vm.managed()), [])
        self.assertEqual([args[0] for args in self.calls], ["setup", "new"])

    def test_install_failure_can_retry_without_recreating(self):
        self.fail = "install"
        with self.assertRaises(RuntimeError):
            self.create()
        self.assertIn(self.plan.name, dict(vm.managed()))
        self.assertTrue(self.plan.disk.exists())
        self.fail = None
        with vm.exclusive():
            vm.finish(self.plan.name, self.log.append)
        self.assertFalse(vm.read(self.config)["installing"])
        self.assertEqual(sum(args[0] == "new" for args in self.calls), 1)

    def test_incomplete_install_is_reported(self):
        self.keep = "install"
        with self.assertRaises(RuntimeError):
            self.create()
        self.assertTrue(vm.read(self.config)["installing"])
        self.assertIn(self.plan.name, dict(vm.managed()))

    def test_replaced_machine_is_not_removed(self):
        self.create()
        self.plan.metadata.rename(self.home / "original")
        self.plan.metadata.mkdir()
        self.config.write_text((self.home / "original/machine.json").read_text())
        self.assertEqual(list(vm.managed()), [])
        with self.assertRaises(RuntimeError):
            self.remove()
        self.assertTrue(self.plan.disk.exists())
        self.assertNotIn("remove", [args[0] for args in self.calls])

    def test_disk_replaced_after_install_cannot_be_removed(self):
        self.create()
        other = self.folder / "another.qcow2"
        other.write_bytes(b"keep this")
        other.replace(self.plan.disk)
        self.assertEqual(list(vm.managed()), [])
        with self.assertRaises(RuntimeError):
            self.remove()
        self.assertEqual(self.plan.disk.read_bytes(), b"keep this")

    def test_new_disk_parent_during_install_is_not_adopted(self):
        original = self.fake_cli
        def switched(argv, **kwargs):
            if argv[1] == "install":
                self.plan.disk.parent.rename(self.folder / "previous")
                self.plan.disk.parent.mkdir()
            return original(argv, **kwargs)
        with patch.object(subprocess, "run", side_effect=switched), self.assertRaises(RuntimeError):
            self.create()
        self.assertEqual(list(vm.managed()), [])

    def test_incomplete_removal_retains_record(self):
        self.create()
        self.keep = "remove"
        with self.assertRaises(RuntimeError):
            self.remove()
        self.assertTrue(self.plan.disk.exists())
        self.assertIn(self.plan.name, dict(vm.managed()))


if __name__ == "__main__":
    unittest.main()
