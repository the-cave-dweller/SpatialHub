#!/usr/bin/env python3
"""Portable user settings and separate diagnostic exports for the panel."""
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tarfile
import tempfile
import time

MAX_BYTES = 1024 ** 3
MAX_ENTRIES = 32768
MANIFEST = "SpatialHub/settings-v1.json"
SUFFIX = ".tar.zst"


def roots():
    home = Path.home() / ".config"
    xdg = Path(os.environ.get("XDG_CONFIG_HOME") or home)

    def folder(base):
        current, old = base / "spatialhub", base / "odysseyvk"
        return (old if not current.exists() and old.is_dir() else current).resolve()

    return {"config": folder(home), "xdg": folder(xdg)}


def allowed(name):
    parts = name.split("/")
    if len(parts) < 2 or len(parts) > 48 or parts[0] not in ("config", "xdg"):
        return False
    if any(p in ("", ".", "..") or "\\" in p or len(os.fsencode(p)) > 255 or
           any(ord(c) < 32 for c in p) for p in parts):
        return False
    if parts[1] in ("backups", ".cache") or any(p.startswith(".settings-") for p in parts):
        return False
    leaf = parts[-1].lower()
    return not (leaf.endswith((".tmp", ".lock", ".log", ".bak", ".auterior", ".tar.zst", "~"))
                or ".before-" in leaf or ".tmp." in leaf)


def files():
    paths = roots()
    for area, base in paths.items():
        if not base.is_dir() or (area == "xdg" and base == paths["config"]):
            continue
        def fail(error):
            raise error
        for folder, dirs, names in os.walk(base, onerror=fail):
            parent = Path(folder)
            dirs[:] = [d for d in dirs if not (parent / d).is_symlink() and
                       allowed(area + "/" + str((parent / d).relative_to(base)))]
            for leaf in sorted(names):
                p = parent / leaf
                name = area + "/" + str(p.relative_to(base))
                if allowed(name) and stat.S_ISREG(p.lstat().st_mode):
                    yield name, p


def put(archive, name, data):
    info = tarfile.TarInfo(name)
    info.size, info.mode = len(data), 0o600
    archive.addfile(info, io.BytesIO(data))


class HashedReader:
    def __init__(self, stream):
        self.stream = stream
        self.digest = hashlib.sha256()

    def read(self, count):
        block = self.stream.read(count)
        self.digest.update(block)
        return block


def pack(dest, report=None):
    dest = Path(dest)
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.is_symlink() or (dest.exists() and not dest.is_file()):
        raise ValueError("invalid output")
    with tempfile.NamedTemporaryFile(dir=dest.parent, prefix=".settings-", delete=False) as tmp:
        path = Path(tmp.name)
        try:
            with subprocess.Popen(["zstd", "-q", "-19", "-T2", "-c"], stdin=subprocess.PIPE, stdout=tmp) as proc:
                with proc.stdin, tarfile.open(fileobj=proc.stdin, mode="w|") as archive:
                    if report is not None:
                        put(archive, "SpatialHub/diagnostic.md", report)
                    else:
                        entries, total = {}, 0
                        for name, src in files():
                            with os.fdopen(os.open(src, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK), "rb") as source:
                                info = tarfile.TarInfo(name)
                                info.size, info.mode = os.fstat(source.fileno()).st_size, 0o600
                                total += info.size
                                if total > MAX_BYTES or len(entries) >= MAX_ENTRIES:
                                    raise ValueError("settings exceed archive limit")
                                reader = HashedReader(source)
                                archive.addfile(info, reader)
                                entries[name] = reader.digest.hexdigest()
                        put(archive, MANIFEST, json.dumps(entries, ensure_ascii=True).encode())
                if proc.wait():
                    raise OSError("compression failed")
            os.fsync(tmp.fileno())
            os.replace(path, dest)
        finally:
            path.unlink(missing_ok=True)


def unpack(source, stage):
    # Never extract tar entries into the user's folders. Only regular, hashed
    # files below known roots are accepted. Ignore archive modes and owners.
    if not source.is_file() or source.stat().st_size > MAX_BYTES + 64 * 1024 ** 2:
        raise ValueError("invalid input")
    entries, expected = {}, None
    with tempfile.TemporaryFile(dir=stage) as tmp, source.open("rb") as stream:
        with subprocess.Popen(["zstd", "-q", "-d", "--memory=128MB", "-c"], stdin=stream, stdout=subprocess.PIPE) as proc:
            try:
                size = 0
                while True:
                    block = proc.stdout.read(1024 * 1024)
                    if not block:
                        break
                    size += len(block)
                    if size > MAX_BYTES + 64 * 1024 ** 2:
                        raise ValueError("archive too large")
                    tmp.write(block)
                if proc.wait():
                    raise ValueError("decompression failed")
            finally:
                if proc.poll() is None:
                    proc.kill()
        tmp.seek(0)
        with tarfile.open(fileobj=tmp, mode="r:") as archive:
            total = 0
            for item in archive:
                name = item.name
                if item.type not in (tarfile.REGTYPE, tarfile.AREGTYPE) or item.sparse or item.size < 0:
                    raise ValueError("unsupported entry")
                if name == MANIFEST:
                    if expected is not None or item.size > 16 * 1024 ** 2:
                        raise ValueError("invalid manifest")
                    expected = json.loads(archive.extractfile(item).read())
                    continue
                total += item.size
                if not allowed(name) or name in entries or len(entries) >= MAX_ENTRIES or total > MAX_BYTES:
                    raise ValueError("invalid entry")
                out = stage / name
                out.parent.mkdir(parents=True, exist_ok=True)
                digest = hashlib.sha256()
                with out.open("xb") as f, archive.extractfile(item) as data:
                    while True:
                        block = data.read(1024 * 1024)
                        if not block:
                            break
                        f.write(block)
                        digest.update(block)
                entries[name] = digest.hexdigest()
    if not entries or entries != expected:
        raise ValueError("incomplete settings archive")
    return entries


def target(root, parts):
    path = root
    for part in parts:
        path /= part
        if path.is_symlink():
            raise ValueError("link in destination")
    if path.exists() and not path.is_file():
        raise ValueError("invalid destination")
    return path


def restore(source):
    paths = roots()
    with tempfile.TemporaryDirectory(prefix="spatialhub-settings-") as temp:
        stage = Path(temp)
        entries = unpack(source, stage)
        changes = {}
        separate = any(n.startswith("xdg/") for n in entries)
        for name in sorted(entries):
            area, *parts = name.split("/")
            dest = target(paths[area], parts)
            if dest in changes and entries[changes[dest]] != entries[name]:
                raise ValueError("conflicting config roots")
            changes[dest] = name
            # A conventional single config directory can be restored into
            # separate HOME and XDG locations without losing plugin settings.
            if area == "config" and paths["xdg"] != paths["config"] and not separate:
                changes[target(paths["xdg"], parts)] = name
        if any(parent in changes for p in changes for parent in p.parents):
            raise ValueError("conflicting entries")
        backup = paths["config"] / "backups"
        if backup.is_symlink():
            raise ValueError("invalid backup folder")
        if next(files(), None):
            pack(backup / ("before-import-" + str(time.time_ns()) + SUFFIX))
        # Stage replacements on each target filesystem before committing any.
        prepared, done = [], []
        try:
            for dest, name in changes.items():
                dest.parent.mkdir(parents=True, exist_ok=True)
                folder = Path(tempfile.mkdtemp(prefix=".settings-", dir=dest.parent))
                prepared.append((dest, folder))
                shutil.copyfile(stage / name, folder / "new")
                if dest.exists():
                    os.link(dest, folder / "old", follow_symlinks=False)
            for dest, folder in prepared:
                os.replace(folder / "new", dest)
                done.append((dest, folder))
        except Exception:
            for dest, folder in reversed(done):
                if (folder / "old").exists():
                    os.replace(folder / "old", dest)
                else:
                    dest.unlink(missing_ok=True)
            raise
        finally:
            for _, folder in prepared:
                shutil.rmtree(folder, ignore_errors=True)


def choose(action, title):
    saving = action != "import"
    name = "SpatialHub-" + action + time.strftime("-%Y%m%d-%H%M%S") + SUFFIX
    start = Path.home()
    if shutil.which("xdg-user-dir"):
        xdg = subprocess.run(["xdg-user-dir", "DOWNLOAD"], capture_output=True, text=True)
        if xdg.returncode == 0 and Path(xdg.stdout.strip()).is_dir():
            start = Path(xdg.stdout.strip())
    initial = str(start / name) if saving else str(start) + "/"
    if shutil.which("kdialog"):
        args = ["kdialog", "--title", title, "--getsavefilename" if saving else "--getopenfilename",
                initial, "SpatialHub (*.tar.zst)"]
    elif shutil.which("zenity"):
        args = ["zenity", "--file-selection", "--title=" + title, "--filename=" + initial, "--file-filter=*.tar.zst"]
        if saving:
            args += ["--save", "--confirm-overwrite"]
    else:
        raise FileNotFoundError("no file picker")
    selected = subprocess.run(args, stdout=subprocess.PIPE, text=True)
    if selected.returncode == 1:
        return None
    selected.check_returncode()
    path = selected.stdout.rstrip("\n")
    if not path or not Path(path).is_absolute():
        raise ValueError("no file selected")
    if saving and not path.endswith(SUFFIX):
        path += SUFFIX
        if Path(path).exists():
            raise FileExistsError(path)
    return Path(path)


def main():
    os.umask(0o077)
    action, title, executable = sys.argv[1:]
    if action not in ("import", "settings", "diagnostic"):
        return 1
    if not shutil.which("zstd"):
        return 3
    path = choose(action, title)
    if path is None:
        return 2
    if action == "import":
        restore(path)
    elif action == "diagnostic":
        with tempfile.TemporaryDirectory(prefix="spatialhub-report-") as folder:
            output = Path(folder) / "diagnostic.md"
            subprocess.run([executable, "report", "diagnostic", "--out", str(output)], timeout=100, check=True)
            pack(path, output.read_bytes())
    else:
        pack(path)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except FileNotFoundError as error:
        print("[settings] Missing file or tool:", error, file=sys.stderr)
        sys.exit(3 if error.filename is None else 1)
    except Exception as error:
        print("[settings] Archive operation failed:", error, file=sys.stderr)
        sys.exit(1)
