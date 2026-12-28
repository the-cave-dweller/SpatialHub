#!/usr/bin/env python3
"""Build the Linux Hello panel with the local SDK and write a reproducible ZIP."""
import argparse
import hashlib
import os
from pathlib import Path
import platform
import shlex
import subprocess
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", nargs="?", type=Path, default=Path("build/plugins"))
    out = parser.parse_args().output
    out.mkdir(parents=True, exist_ok=True)
    source = Path(__file__).resolve().parent
    manifest = (source / "plugin.conf").read_text(encoding="utf-8")
    fields = {}
    for line in manifest.splitlines():
        key, sep, value = line.partition("#")[0].partition("=")
        if sep:
            fields[key.strip()] = value.strip()
    filename = f"hello-{fields['version']}-{platform.machine()}.zip"
    compiler = shlex.split(os.environ.get("CC", "cc"))
    with tempfile.TemporaryDirectory(dir=out) as temp:
        panel = Path(temp) / "panel.so"
        subprocess.run(compiler + ["-std=c11", "-O2", "-Wall", "-Wextra", "-shared", "-fPIC",
                                   "-I", str(source.parents[1] / "include"), str(source / "panel.c"),
                                   "-o", str(panel)], check=True)
        archive = Path(temp) / filename
        with ZipFile(archive, "w") as package:
            for name in ("LICENSE", "LICENSES/MIT-origins.txt", "panel.so", "plugin.conf"):
                path = panel if name == "panel.so" else source / name
                entry = ZipInfo("hello/" + name, (1980, 1, 1, 0, 0, 0))
                entry.create_system = 3
                entry.external_attr = 0o100644 << 16
                package.writestr(entry, path.read_bytes(), ZIP_DEFLATED, compresslevel=9)
        digest = hashlib.sha256(archive.read_bytes()).hexdigest()
        checksum = Path(temp) / (filename + ".sha256")
        checksum.write_text(f"{digest}  {filename}\n", encoding="ascii")
        archive.replace(out / filename)
        checksum.replace(out / checksum.name)
    print(out / filename)


if __name__ == "__main__":
    main()
