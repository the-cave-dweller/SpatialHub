#!/usr/bin/env python3
"""Exercise the native updater with a simulated release and no package installation."""

import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


FORMATS = {
    "arch": "pkg.tar.zst",
    "debian-13": "deb",
    "ubuntu-24.04": "deb",
    "ubuntu-26.04": "deb",
    "fedora-44": "rpm",
    "fedora-45": "rpm",
    "opensuse-tumbleweed": "rpm",
}
VERSION = "99.1"
TAG = f"v{VERSION}"
COMMIT = "123456789abc"
PAYLOAD = b"Native download fixture\n"
CHECKSUM = hashlib.sha256(PAYLOAD).hexdigest()
REPOSITORY = "https://github.com/the-cave-dweller/SpatialHub"
LATEST = "https://api.github.com/repos/the-cave-dweller/SpatialHub/releases/latest"


def simulate_download():
    url = sys.argv[-1]
    with open(os.environ["NATIVE_URLS"], "a", encoding="utf-8") as urls:
        urls.write(url + "\n")
    if url == LATEST:
        print(Path(os.environ["NATIVE_RELEASE"]).read_text())
        return 0
    expected = f"{REPOSITORY}/releases/download/{TAG}/{os.environ['NATIVE_ASSET']}"
    if url != expected or "-o" not in sys.argv:
        return 22
    path = Path(sys.argv[sys.argv.index("-o") + 1])
    path.write_bytes(PAYLOAD)
    return 0


def check(runtime, scratch, distro, variant):
    machine = os.uname().machine
    assets = {
        name: f"spatialhub-{VERSION}-{COMMIT}-{name}-{machine}.{extension}"
        for name, extension in FORMATS.items()
    }
    asset = assets[distro]
    contents = [{"name": name, "digest": f"sha256:{CHECKSUM}"} for name in assets.values()]
    # All of these are close enough to expose overbroad asset matching.
    contents += [
        {"name": asset.replace(machine, "wrong-machine"), "digest": f"sha256:{CHECKSUM}"},
        {"name": asset + ".sha256", "digest": f"sha256:{CHECKSUM}"},
    ]
    if variant == "missing":
        contents = [item for item in contents if item["name"] != asset]
    elif variant == "duplicate":
        contents.append({"name": asset.replace(COMMIT, "cccccccccccc"), "digest": f"sha256:{CHECKSUM}"})
    elif variant in ("checksum", "no-digest"):
        target = next(item for item in contents if item["name"] == asset)
        if variant == "checksum":
            target["digest"] = "sha256:" + "0" * 64
        else:
            del target["digest"]

    folder = scratch / f"{distro}-{variant}"
    folder.mkdir()
    release = folder / "release.json"
    release.write_text(json.dumps({"tag_name": TAG, "assets": contents}))
    urls = folder / "urls"
    result = subprocess.run(
        [str(runtime), "update", "--download-only"], capture_output=True, text=True, timeout=15,
        env={
            "PATH": f"{scratch / 'bin'}:/usr/bin:/bin",
            "HOME": str(folder),
            "XDG_STATE_HOME": str(folder / "state"),
            "TMPDIR": str(folder),
            "LC_ALL": "C",
            "ODYSSEYVK_DISTRO": distro,
            "NATIVE_RELEASE": str(release),
            "NATIVE_URLS": str(urls),
            "NATIVE_ASSET": asset,
        },
    )
    log = (folder / "state" / "odysseyvk" / "actualizar.log").read_text()
    expected_urls = [LATEST]
    if variant in ("success", "checksum"):
        expected_urls.append(f"{REPOSITORY}/releases/download/{TAG}/{asset}")
    assert urls.read_text().splitlines() == expected_urls, (distro, variant, log)
    if variant == "success":
        assert result.returncode == 0 and f"[update] verified {asset}" in log, log
    else:
        assert result.returncode == 1 and "verified" not in log, log
    print(f"PASS {distro} {variant}")


def main():
    if Path(sys.argv[0]).name == "curl":
        return simulate_download()
    if len(sys.argv) != 2:
        print(f"Usage: {sys.argv[0]} /path/to/spatialhub", file=sys.stderr)
        return 2
    binary = Path(sys.argv[1]).resolve(strict=True)
    tools = Path(__file__).resolve().parent
    with tempfile.TemporaryDirectory(prefix="spatialhub-test-native-update-") as temporary:
        scratch = Path(temporary)
        prefix = scratch / "prefix"
        runtime = prefix / "bin" / "spatialhub"
        runtime.parent.mkdir(parents=True)
        shutil.copy2(binary, runtime)
        marker = prefix / "share" / "odysseyvk" / "native-package"
        marker.parent.mkdir(parents=True)
        marker.touch()
        installer = prefix / "lib" / "odysseyvk"
        installer.mkdir(parents=True)
        for name in ("install-native.sh", "distro-tag.sh"):
            shutil.copy2(tools / name, installer)
        fake_curl = scratch / "bin" / "curl"
        fake_curl.parent.mkdir()
        shutil.copyfile(__file__, fake_curl)
        fake_curl.chmod(0o700)
        for distro in FORMATS:
            check(runtime, scratch, distro, "success")
        for variant in ("missing", "duplicate", "checksum", "no-digest"):
            check(runtime, scratch, "arch", variant)
    return 0


if __name__ == "__main__":
    sys.exit(main())
