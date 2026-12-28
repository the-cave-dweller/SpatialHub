"""Provision only the reviewed plugins approved for a newly installed SpatialHub VM."""
import hashlib
import json
import os
from pathlib import Path
import stat
import subprocess
import sys
import tempfile

import guesthouse_vm as vm


LABELS = {
    "app-fit-v1": "Windows to Plasma 0.1.145 (or installed 0.1.142) · events",
    "shared-cpu-v1": "Windows CPU Placement 0.2.10 · events, move-vcpus",
}
_ZIPS = {
    "app-fit-v1": "abf2cea15c7e73c4b0657409da73db7a8dfe791535a4184016d115a8b89c607d",
    "shared-cpu-v1": "4a7431da0cccbb157ea49fc8af25eccbad969bf1926e0229a45bfe8f16b57244",
}
# The first entry is the bundled version. Older builds are for verified reuse only.
_TREES = {
    "app-fit-v1": {
        "0.1.145": "9b5bbb0bf37923a5312158579cf5d0a7b11a1d06eff5598abcdf2677353ae9fb",
        "0.1.142": "e561975f12f372f1587d2f73d0fabfb42356b45d10fcb620118565e7e6ebfb99",
    },
    "shared-cpu-v1": {
        "0.2.10": "6f0041b2a731f20a7ce3d808d86d43b559808ca5d6ece11d8a2ee95dde0bab65",
    },
}


def _digest(folder):
    """Guesthouse folder_sha256 covers each relative path, execute bit, size and contents."""
    if not folder.is_absolute() or folder.resolve(strict=True) != folder:
        raise RuntimeError("Cannot verify a linked plugin folder.")
    files = []
    total = 0

    def walk(directory, depth):
        nonlocal total
        if depth > 16:
            raise RuntimeError("Plugin folder is too deep.")
        for path in directory.iterdir():
            info = path.lstat()
            if stat.S_ISDIR(info.st_mode):
                walk(path, depth + 1)
            elif stat.S_ISREG(info.st_mode):
                total += info.st_size
                if total > 512 << 20 or len(files) >= 4096:
                    raise RuntimeError("Plugin folder is too large.")
                files.append((path.relative_to(folder).as_posix(), info))
            else:
                raise RuntimeError("Cannot verify a plugin with links or special files.")

    walk(folder, 0)
    digest = hashlib.sha256()
    for relative, info in sorted(files):
        digest.update(relative.encode())
        digest.update(bytes((0, bool(info.st_mode & 0o111))))
        digest.update(info.st_size.to_bytes(8, "little"))
        with (folder / relative).open("rb") as stream:
            remaining = info.st_size
            while remaining:
                chunk = stream.read(min(remaining, 65536))
                if not chunk:
                    raise RuntimeError("Plugin changed during verification.")
                remaining -= len(chunk)
                digest.update(chunk)
            if stream.read(1):
                raise RuntimeError("Plugin changed during verification.")
    return digest.hexdigest()


def _stage(plugin, temp):
    # Guesthouse's regular import replaces existing copies. Import privately first.
    archive = Path(sys.argv[0]).resolve().parent / "windows-plugins" / (plugin + ".zip")
    if not archive.is_file() or archive.stat().st_size > 16 << 20:
        raise RuntimeError(f"Missing or invalid package for {plugin}.")
    data = archive.read_bytes()
    if hashlib.sha256(data).hexdigest() != _ZIPS[plugin]:
        raise RuntimeError(f"Package verification failed for {plugin}.")
    snapshot = temp / (plugin + ".zip")
    snapshot.write_bytes(data)
    result = subprocess.run([str(vm.cli()), "plugins", "install", str(snapshot)],
                            env=dict(os.environ, XDG_CONFIG_HOME=str(temp)),
                            stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    folder = temp / "guesthouse/plugins" / plugin
    if result.returncode or _digest(folder) != next(iter(_TREES[plugin].values())):
        raise RuntimeError(f"Guesthouse could not import the verified package for {plugin}.")
    return folder


def _listing(name, progress):
    result = json.loads(vm.run(["plugins", "list", name, "--json"], progress))
    if result.get("problems") or not isinstance(result.get("plugins"), list):
        raise RuntimeError("Review the plugin list in Guesthouse before continuing.")
    return {entry["id"]: entry for entry in result["plugins"]}


def _verified(entry, target):
    plugin = target.name
    expected = _TREES[plugin].get(entry.get("version"))
    if (not expected or entry.get("folder") != str(target) or entry.get("source") != "yours"
            or _digest(target) != expected):
        raise RuntimeError(f"Existing {plugin} differs from the reviewed files. Review it in Guesthouse.")
    return expected


def _ready(name):
    vm.owned(name)
    if vm.read(vm.machines() / name / "machine.json").get("installing") is not False:
        raise RuntimeError("Finish Windows installation before enabling plugins.")


def provision(name, selected, progress):
    """The setup caller holds vm.exclusive() and supplies the explicitly approved IDs."""
    if not selected:
        return
    if any(key not in LABELS for key in selected) or len(set(selected)) != len(selected):
        raise ValueError("Invalid plugin selection.")
    _ready(name)
    root = vm.xdg("XDG_CONFIG_HOME", ".config") / "guesthouse/plugins"
    if root.resolve() != root:
        raise RuntimeError("Cannot import into a linked plugin folder.")
    existing = _listing(name, progress)
    root.mkdir(mode=0o700, parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=root, prefix=".spatialhub-") as temp:
        staged = {}
        for key in selected:
            progress("Checking " + LABELS[key])
            if key in existing:
                _verified(existing[key], root / key)
            elif os.path.lexists(root / key):
                raise RuntimeError(f"An unrecognized copy of {key} already exists.")
            else:
                staged[key] = _stage(key, Path(temp))
        _ready(name)
        for key, folder in staged.items():
            target = root / key
            if os.path.lexists(target):
                raise RuntimeError(f"Another copy of {key} appeared during setup.")
            # Same filesystem. A concurrent nonempty plugin directory cannot be replaced.
            folder.rename(target)

    listing = _listing(name, progress)
    for key in selected:
        progress("Enabling " + LABELS[key])
        _ready(name)
        digest = _verified(listing.get(key, {}), root / key)
        vm.run(["plugins", "enable", name, key, "--yes", "--sha256", digest], progress)
    final = _listing(name, progress)
    for key in selected:
        entry = final.get(key, {})
        _verified(entry, root / key)
        state = entry.get("machine", {})
        if state.get("enabled") is not True or state.get("waits") or state.get("unfit"):
            raise RuntimeError(f"Review {key} in Guesthouse. It is not ready for this machine.")
