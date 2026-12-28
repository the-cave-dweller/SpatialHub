#!/usr/bin/env python3
"""Exercise the plugin CLI with temporary ZIPs and a local GitHub Releases fixture."""
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess
import sys
import tempfile
import zipfile

binary = Path(sys.argv[1]).resolve(strict=True)
with tempfile.TemporaryDirectory(prefix="spatialhub-plugin-") as scratch:
    root = Path(scratch)
    for part in ("home", "config", "data", "cache", "run", "state", "bin", "out", "system"):
        (root / part).mkdir(mode=0o700)
    env = dict(PATH=f"{root}/bin:/usr/bin:/bin", HOME=root/"home", LANG="C.UTF-8",
               XDG_CONFIG_HOME=root/"config", XDG_DATA_HOME=root/"data", XDG_CACHE_HOME=root/"cache",
               XDG_STATE_HOME=root/"state", XDG_RUNTIME_DIR=root/"run", XDG_DATA_DIRS=root/"system",
               XDG_CONFIG_DIRS=root/"system", SPATIALHUB_PLUGIN_RELEASES=(root/"api").as_uri())
    repo = root/"api"/"studio"/"plugins"
    repo.mkdir(parents=True)
    current = root/"data"/"spatialhub"/"plugins"/"sample"
    state = root/"state"/"spatialhub"/"plugins"/"sample"/"update.conf"

    def call(*args, ok=True):
        result = subprocess.run([binary, "plugin", *args], cwd=root, env=env, capture_output=True,
                                text=True, timeout=25)
        if ok and result.returncode:
            raise RuntimeError(f"{args}: {result.returncode} {result.stderr} {result.stdout}")
        return result

    def package(version, identifier="sample", prefix="sample-v", license="LicenseRef-Studio"):
        path = root/"out"/f"sample-{version}-{platform.machine()}.zip"
        with zipfile.ZipFile(path,"w",zipfile.ZIP_DEFLATED) as z:
            z.writestr("sample/plugin.conf", f"id = {identifier}\nabi = 1\nversion = {version}\n"
                       f"author = Studio\nlicense = {license}\nlicense_file = LICENSE\n"
                       f"min_neo = 1.0.0\nmin_spatialhub = 3.0\nupdate = studio/plugins\n"
                       f"tag_prefix = {prefix}\nenabled = 0\npanel = panel.so\n")
            z.writestr("sample/LICENSE", "Example fixture only.")
            z.writestr("sample/panel.so", "Inert test fixture " + version)
        return path

    def publish(version, wrong=False, identifier="sample", use_sidecar=False):
        artifact = package(version, identifier)
        digest = "0"*64 if wrong else hashlib.sha256(artifact.read_bytes()).hexdigest()
        item = {"name":artifact.name,"browser_download_url":artifact.as_uri()}
        assets = [{"name":"other.zip","browser_download_url":"file:///unused"},item]
        if use_sidecar:
            sidecar = artifact.with_suffix(".zip.sha256")
            sidecar.write_text(digest + "  " + artifact.name + "\n")
            assets.append({"name":sidecar.name,"browser_download_url":sidecar.as_uri()})
        else:
            item["digest"]="sha256:"+digest
        releases = [{"tag_name":"other-v8.0.0","assets":assets},
                    {"tag_name":"sample-v7.0.0","prerelease":True,"assets":assets},
                    {"tag_name":"sample-v6.0.0","draft":True,"assets":assets},
                    {"tag_name":"sample-v"+version,"assets":assets}]
        (repo/"releases").write_text(json.dumps(releases))
        call("updates","--force",ok=False)
        return state.read_text()

    selected = package("1.0.0").rename(root/"A plugin's archive.zip")
    picker = root/"bin"/"kdialog"
    picker.write_text('#!/bin/sh\nprintf "%s\\n" "$PICKED_ARCHIVE"\n')
    picker.chmod(0o700)
    env["PICKED_ARCHIVE"] = str(selected)
    call("install", "--choose")
    assert (current/"LICENSE").is_file() and "sample" in call("list").stdout
    assert "LicenseRef-Studio" in (current/"plugin.conf").read_text()
    print("PASS local selection and custom license")
    (current/"models").mkdir()
    (current/"models"/"local").write_text("keep")
    call("disable","sample")
    assert "bad-checksum" in publish("1.0.1",wrong=True)
    assert "failed" in publish("1.0.2",identifier="other")
    assert "1.0.0" in (current/"panel.so").read_text()
    print("PASS corrupt and mismatched releases leave the installation unchanged")
    assert "available" in publish("1.1.0",use_sidecar=True)
    call("update","sample")
    assert "1.1.0" in (current/"panel.so").read_text()
    assert (current/"models"/"local").read_text()=="keep"
    assert "enabled no" in next(line for line in call("list").stdout.splitlines() if line.startswith("id sample "))
    call("rollback","sample")
    assert "1.0.0" in (current/"panel.so").read_text()
    assert (current/"models"/"local").read_text()=="keep"
    print("PASS ZIP release, settings, retained data, rollback and prefixed tags")
    assert "available" in publish("1.2.0")
    call("update","sample")
    assert "1.2.0" in (current/"panel.so").read_text()
    print("PASS release digest")
    assert "available" in publish("1.3.0")
    staged = Path(next(line.split(" = ", 1)[1] for line in state.read_text().splitlines() if line.startswith("staged = ")))
    staged_conf = staged/"plugin"/"plugin.conf"
    staged_conf.write_text(staged_conf.read_text().replace("min_neo = 1.0.0", "min_neo = 9.0.0"))
    call("update", "sample", ok=False)
    assert "needs-host" in state.read_text() and "1.2.0" in (current/"panel.so").read_text()
    print("PASS cached package host minimum rechecked")
    (repo/"releases").unlink()
    (repo/"releases").mkdir()
    call("install", str(package("1.3.1",prefix="v")))
    artifact = package("1.4.0", prefix="v")
    item = {"name":"sample.zip", "browser_download_url":artifact.as_uri(),
            "digest":"sha256:" + hashlib.sha256(artifact.read_bytes()).hexdigest()}
    latest = repo/"releases"/"latest"
    def simple(assets):
        latest.write_text(json.dumps({"tag_name":"v1.4.0","assets":assets}))
        call("updates","--force",ok=False)
        return state.read_text()
    assert "status = available" not in simple([item, dict(item,name="sample-v1.4.0.zip")])
    assert "status = available" in simple([item])
    call("update","sample")
    assert "1.4.0" in (current/"panel.so").read_text()
    print("PASS default v tags and ambiguous ZIP rejection")
