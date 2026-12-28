"""Interactive per-user Guesthouse installation and program-only removal."""
import hashlib
import http.client
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import urllib.request

import guesthouse_vm as vm


# Pin the installer code separately from the release data, as in read_latest_release().
UPSTREAM = "https://raw.githubusercontent.com/ruxnlabs/guesthouse/"
INSTALLER = UPSTREAM + "bfcf68c3169d94033f3b4f4c3a827ae26b5d8cc2/install.sh"
LATEST = UPSTREAM + "main/install.sh"
SHA256 = "5d6f82c84df8494844b9284ab8475e870f2e1533e8d3647779a3bd90a82dd63b"
_LIMIT = 256 * 1024


def _download(url):
    with urllib.request.urlopen(url, timeout=30) as response:
        if response.geturl() != url:
            raise RuntimeError("Unexpected Guesthouse download redirect.")
        content = response.read(_LIMIT + 1)
        if len(content) > _LIMIT:
            raise RuntimeError("Guesthouse installer download exceeds the size limit.")
        return content


def _installer():
    content = _download(INSTALLER)
    if hashlib.sha256(content).hexdigest() != SHA256:
        raise RuntimeError("Guesthouse installer verification failed. Nothing was run.")
    # Never source the script from main. Accept just one stable version and
    # two lowercase hex digests. The pinned installer verifies the payload.
    data = _download(LATEST)
    fields = {}
    for key in (b"RELEASE_VERSION", b"PAYLOAD_SHA256", b"SOURCE_SHA256"):
        lines = re.findall(b"^" + key + b"=(.*)$", data, re.MULTILINE)
        pattern = rb'"[0-9]{1,8}\.[0-9]{1,8}\.[0-9]{1,8}"' if key == b"RELEASE_VERSION" else rb'"[0-9a-f]{64}"'
        if len(lines) != 1 or not re.fullmatch(pattern, lines[0]):
            raise RuntimeError("Invalid Guesthouse release metadata. Nothing was run.")
        fields[key] = lines[0]
    version = fields[b"RELEASE_VERSION"].strip(b'"').decode("ascii")
    if tuple(map(int, version.split("."))) < (0, 22, 0):
        raise RuntimeError("Windows Support requires Guesthouse 0.22.0 or later.")
    for key, value in fields.items():
        content, count = re.subn(b"^" + key + b"=.*$", key + b"=" + value, content, flags=re.MULTILINE)
        if count != 1:
            raise RuntimeError("Unexpected Guesthouse installer format.")
    return content, version


def _root():
    return Path.home() / ".local/lib/guesthouse"


def installed():
    current = _root() / "current"
    return all(path.is_file() and os.access(path, os.X_OK)
               for path in (current / "guesthouse", current / "guesthouse-vm"))


_SYSTEM_BINS = (Path("/usr/local/bin"), Path("/usr/bin"))


def _occupied():
    # Include incomplete installations and broken links. Never repair or update in place.
    if any(os.path.lexists(_root() / name) for name in ("current", "manifest")):
        return True
    return any(os.path.lexists(folder / name)
               for folder in (Path.home() / ".local/bin", *_SYSTEM_BINS)
               for name in ("guesthouse", "guesthouse-vm"))


def _uninstaller():
    root = _root()
    script = root / "current/uninstall.sh"
    manifest = root / "manifest"
    if not script.is_file() or not manifest.is_file():
        raise RuntimeError("Guesthouse's uninstaller or manifest is missing.")
    target = script.resolve(strict=True)
    if script.is_symlink() or target.parent.parent != root.resolve():
        raise RuntimeError("Guesthouse's uninstaller is outside its installation folder.")
    digest = hashlib.sha256(script.read_bytes()).hexdigest()
    entry = f"file\t{digest}\t{target}"
    if entry not in manifest.read_text(errors="replace").splitlines():
        raise RuntimeError("Guesthouse's uninstaller does not match its installation manifest.")
    return script


# Konsole's exit code is not the child process's exit code. Keep its output
# visible for review and record the result privately before the window closes.
_RUN = r'''
result=$1
shift
/bin/sh "$@"
code=$?
printf '%s\n' "$code" > "$result"
printf '\nPress Enter to return to SpatialHub. '
read -r reply
'''


def _change(remove, progress):
    terminal = shutil.which("konsole")
    if not terminal:
        raise RuntimeError("Install Konsole to review Guesthouse setup in a terminal.")
    with vm.exclusive(), tempfile.TemporaryDirectory(prefix="spatialhub-guesthouse-") as work:
        result = Path(work) / "status"
        if remove:
            args = [_uninstaller()]
            progress("Review removal in Konsole. Guesthouse will keep your machines and disks.")
        else:
            if _occupied():
                raise RuntimeError("An existing Guesthouse installation was found. Use Guesthouse to update it.")
            progress("Downloading the official Guesthouse installer for Linux…")
            content, version = _installer()
            script = Path(work) / "install.sh"
            script.write_bytes(content)
            args = [script, "--os=linux"]
            progress(f"Installer verified. Review Guesthouse {version} and confirm in Konsole.")
        process = subprocess.run([terminal, "--separate", "-e", "/bin/sh", "-c", _RUN,
                                  "guesthouse-setup", result, *args])
        if process.returncode or not result.is_file() or result.read_bytes() != b"0\n":
            raise RuntimeError("Guesthouse setup was cancelled or failed in Konsole.")
        if remove:
            if os.path.lexists(_root() / "current") or (_root() / "manifest").exists():
                raise RuntimeError("Guesthouse removal was incomplete. Review the installation folder.")
            progress("Guesthouse removed. Your machines and disks were kept.")
        else:
            if not installed():
                raise RuntimeError("Guesthouse setup ended without installing the required programs.")
            release = (_root() / "current/RELEASE").read_bytes().splitlines()
            if f"version={version}".encode() not in release:
                raise RuntimeError("The installed Guesthouse version differs from the selected release.")
            progress("Guesthouse installed. Sign out and back in if the installer requested it.")


def _run(remove, progress):
    try:
        _change(remove, progress)
    except (OSError, http.client.HTTPException) as exc:
        raise RuntimeError(f"Guesthouse setup failed. {exc}") from exc


def install(progress):
    _run(False, progress)


def uninstall(progress):
    _run(True, progress)
