#!/usr/bin/env python3
"""Exercise the Linux ZIP reader and installer without loading plugin code.

Run with python3 tools/test_plugin_zip.py [path/to/optional/example.zip].
All installs use temporary XDG directories. No network access is needed.
"""
import fcntl
import mmap
import os
from pathlib import Path
import stat
import struct
import subprocess
import sys
import tempfile
import warnings
import zipfile


REPO = Path(__file__).resolve().parents[1]
DRIVER = r"""
#include "plugin_zip.h"
#include <iostream>
int main(int argc, char **argv) {
  std::string id, error;
  bool ok = false;
  const std::string cmd = argv[1];
  if (cmd == "prepare" && argc == 6)
    ok = pluginzip::prepare(argv[2], argv[3], argv[4], argv[5], pluginzip::hostVersion, &error);
  else if (cmd == "install" && argc == 3)
    ok = pluginzip::install(argv[2], &id, &error);
  else if (cmd == "rollback" && argc == 3)
    ok = pluginupdates::rollback(argv[2], plugins::userRoot() + "/" + argv[2], &error);
  else return 2;
  if (!ok) std::cerr << error << '\n';
  else std::cout << id << '\n';
  return ok ? 0 : 1;
}
"""

with tempfile.TemporaryDirectory(prefix="spatialhub-zip-") as scratch:
    root = Path(scratch)
    binary = root / "test-installer"
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O1", "-Wall", "-Wextra", "-Isrc",
                    "-x", "c++", "-", "-ldl", "-o", binary],
                   cwd=REPO, text=True, input=DRIVER, check=True)
    env = dict(HOME=root, XDG_DATA_HOME=root/"data", XDG_STATE_HOME=root/"state",
               XDG_CONFIG_HOME=root/"cfg", SPATIALHUB_PLUGIN_PATH=root/"other")
    base = root/"data"/"spatialhub"
    current = base/"plugins"/"zip-demo"
    previous = base/"plugin-previous"/"zip-demo"
    state = root/"state"/"spatialhub"/"plugins"
    archive = root/"example's ; $(touch marker).zip"
    stage = root/"scratch"/"ready"

    def run(*args, ok=True):
        result = subprocess.run([binary, *args], cwd=root, env=env, capture_output=True, timeout=30)
        assert result.returncode == (0 if ok else 1), (args, result.returncode, result.stderr)
        assert ok or result.stderr.strip(), "missing error message"
        assert not list((base/"plugins").glob(".plugin-*"))
        assert not list(stage.parent.glob(".plugin-*"))
        return result.stdout.strip() if ok else result.stderr.strip()

    def package(entries, compression=zipfile.ZIP_DEFLATED):
        with zipfile.ZipFile(archive, "w", compression) as z, warnings.catch_warnings():
            warnings.simplefilter("ignore", UserWarning)
            for name, value in entries:
                z.writestr(name, value)

    def reject(entries):
        package(entries)
        try:
            run("prepare", archive, stage, "", "", ok=False)
        except AssertionError as error:
            raise AssertionError(str(entries)[:120]) from error
        assert not stage.exists()

    def special(name, mode):
        item = zipfile.ZipInfo(name)
        item.create_system = 3
        item.external_attr = (mode | 0o755) << 16
        return item

    conf = "id=zip-demo\nabi=1\nversion=1.0.0\n"
    manifest = [("plugin.conf", conf)]
    for invalid in ("../escape", "a/../b", "/absolute", "C:/test", r"nested\escape",
                    "a//b", "a/./b", "x\nb", "a/"*33 + "test", "x"*256):
        reject(manifest + [(invalid, "data")])
    for mode in (stat.S_IFLNK, stat.S_IFIFO, stat.S_IFSOCK, stat.S_IFBLK, stat.S_IFCHR):
        reject(manifest + [(special("link", mode), "../../outside")])
    reject(manifest + [("same", "1"), ("same", "2")])
    reject(manifest + [("conflict/", ""), ("conflict", "")])
    reject(manifest + [("conflict", ""), ("conflict/child", "")])
    reject(manifest + [("other/plugin.conf", conf)])
    reject([("wrapper/plugin.conf", conf), ("sibling", "extra")])
    reject([("folder/sub/plugin.conf", conf)])
    reject([("plugin/plugin.conf", conf), ("install.sh", "min_host=99.0\n")])
    reject([("plugin/plugin.conf", conf), ("plugin/tools/test", ""), ("tools/test", "")])
    reject([("plugin.conf", conf + "#"*65536)])
    reject([("no-manifest", "")])
    reject(manifest + [(str(n), "") for n in range(4096)])
    assert not (root/"escape").exists()
    print("PASS paths, links, special files, duplicate entries, layouts and size limits")

    for invalid in ("../escape", "updates", "weft", "effects", "workshop", "bad id", ".hidden",
                    "updates.lock", "a..b", "x"*65, "name;test", ""):
        reject([("plugin.conf", conf.replace("zip-demo", invalid))])
    for key, value in (("abi", "1unsafe"), ("abi", "2"), ("abi", "4294967297"), ("version", "latest"),
                       ("version", "1..0"), ("version", ""), ("version", "1.0.1\0")):
        reject([("plugin.conf", "".join(f"{key}={value}\n" if line.startswith(key+"=") else line
                                       for line in conf.splitlines(True)))])
    for bad in ("abi=1", "id=zip-demo", "version=1.1", "min_neo=4.0.1", "min_spatialhub=4.0.1",
                "min_neo=any", "min_spatialhub=1..1", "license_file=../LICENSE", "license_file=missing",
                "keep=.", "keep=../escape", "viewer=/absolute.so", "service=missing"):
        reject([("plugin.conf", conf + bad + "\n")])
    package(manifest)
    run("prepare", archive, stage, "wrong", "", ok=False)
    run("prepare", archive, stage, "zip-demo", "1.0.1", ok=False)
    assert not stage.exists()
    print("PASS required fields, reserved IDs, ABI, release identity and host versions")

    package(manifest, zipfile.ZIP_STORED)
    original = archive.read_bytes()
    for broken in (b"not a zip", original[:-8], original.replace(b"zip-demo", b"zip-dem0")):
        archive.write_bytes(broken)
        run("prepare", archive, stage, "", "", ok=False)
    # Simulate oversized and encrypted members without decompressing large data.
    for offset, central, fmt, val in ((22, 24, "<I", 536870913), (6, 8, "<H", 1)):
        broken = bytearray(original)
        struct.pack_into(fmt, broken, offset, val)
        struct.pack_into(fmt, broken, broken.index(b"PK\x01\x02") + central, val)
        archive.write_bytes(broken)
        run("prepare", archive, stage, "", "", ok=False)
    assert not stage.exists()
    print("PASS truncated, corrupt, encrypted and oversized archives")

    archive.write_bytes(original)
    source_link = root/"link.zip"
    source_link.symlink_to(archive)
    run("prepare", source_link, stage, "", "", ok=False)
    stage.symlink_to(root)
    run("prepare", archive, stage, "", "", ok=False)
    stage.unlink()
    run("prepare", archive, stage, "zip-demo", "1.0.0")
    run("prepare", archive, stage, "", "", ok=False)
    assert (stage/"plugin"/"plugin.conf").read_text() == conf
    print("PASS source and staging links, flat archive, existing destination unchanged")

    v1 = conf + "min_neo=1.0.0\nmin_spatialhub=3.7.2\nlicense=Example\nlicense_file=LICENSE\nviewer=viewer.so\n"
    package([("zip-demo/plugin.conf", v1), ("zip-demo/LICENSE", "license"), ("zip-demo/viewer.so", "v1")])
    assert run("install", archive) == b"zip-demo"
    assert (current/"viewer.so").read_text() == "v1" and not previous.exists()
    (current/"models").mkdir()
    (current/"models"/"local.bin").write_text("user data")
    (current/"profiles").mkdir()
    (current/"profiles"/"local").write_text("custom data")
    v2 = conf.replace("1.0.0", "1.0.1") + "keep=models profiles\nviewer=viewer.so\n"
    package([("release/plugin/plugin.conf", v2), ("release/plugin/viewer.so", "v2"),
             ("release/plugin/models/index", "package data"),
             ("release/install.sh", "#!/bin/sh\nmin_host='3.7.2'\ntouch marker\n"),
             (special("release/tools/helper", stat.S_IFREG), "test")])
    with (state/"updates.lock").open("rb") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        assert b"lock" in run("install", archive, ok=False)
    with (current/"viewer.so").open("rb") as module, mmap.mmap(module.fileno(), 0, access=mmap.ACCESS_READ):
        assert b"in use" in run("install", archive, ok=False)
    for link in (current/"models"/"unsafe", previous, current.parent/".zip-demo.new", state/"zip-demo"/"update.conf.tmp"):
        link.parent.mkdir(exist_ok=True, parents=True)
        link.symlink_to(root)
        run("install", archive, ok=False)
        link.unlink()
    conflict = root/"other"/"zip-demo"
    conflict.mkdir(parents=True)
    run("install", archive, ok=False)
    conflict.rmdir()
    assert (current/"viewer.so").read_text() == "v1" and not previous.exists()
    print("PASS user install, updater lock, loaded module, unsafe paths and external plugin conflict")

    (state/"zip-demo"/"update.conf").write_text("pending = 1\nstaged = /stale\n")
    assert run("install", archive) == b"zip-demo"
    assert (current/"viewer.so").read_text() == "v2"
    assert (current/"tools"/"helper").stat().st_mode & stat.S_IXUSR
    assert (current/"install.sh").is_file() and not (root/"marker").exists()
    assert (current/"models"/"local.bin").read_text() == "user data"
    assert (current/"profiles"/"local").read_text() == "custom data"
    assert (previous/"viewer.so").read_text() == "v1"
    assert "pending" not in (state/"zip-demo"/"update.conf").read_text()
    run("rollback", "zip-demo")
    assert (current/"viewer.so").read_text() == "v1"
    assert (current/"models"/"local.bin").read_text() == "user data"
    assert (current/"profiles"/"local").read_text() == "custom data"
    print("PASS packaged ZIP, retained data, cleared pending release, no script execution and rollback")

    if len(sys.argv) == 2:
        plugin = run("install", Path(sys.argv[1]).resolve(strict=True))
        print("PASS supplied example", plugin.decode())
