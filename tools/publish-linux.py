#!/usr/bin/env python3
"""Validate a Linux build and promote only a complete, versioned GitHub release."""
import json
import os
from pathlib import Path
import re
import runpy
import subprocess
import sys
import tempfile

verification = runpy.run_path(str(Path(__file__).with_name("verify-native-release.py")))
repo = verification["REPO"]
digest = verification["package_digest"]


def require(condition, message):
    if not condition:
        raise ValueError(message)


def inputs(root, sha, version):
    """The needs: build gate provides all matrix slots from this workflow run."""
    manifest = verification["validate_packages"](root, int(os.environ["GITHUB_RUN_ID"]), sha, version)
    require(len(manifest["packages"]) == 2 * len(verification["TARGETS"]), "missing Workshop package")
    files, archives = {}, set()
    for item in manifest["packages"]:
        package = root / item["artifact"] / item["name"]
        files[package.name] = package
        checksum = package.with_name(package.name + ".sha256")
        files[checksum.name] = checksum
        if item["package"] != "spatialhub":
            continue
        archive = f"spatialhub-{version}-{sha[:12]}-{item['distribution']}-x86_64.tar.zst"
        archives.add(archive)
        archives.add(archive + ".sha256")
        with tempfile.TemporaryDirectory() as tmp:
            cmd = ["dpkg-deb", "-x", package, tmp] if package.suffix == ".deb" else [
                "bsdtar", "--no-same-owner", "-xf", package, "-C", tmp]
            subprocess.run(cmd, check=True)
            subprocess.run(["bash", Path(tmp) / "usr/lib/odysseyvk/desktop-migration.sh",
                            "--verify-package"], check=True)
        print("Verified", package.name, flush=True)
    folder = Path("paquetes")
    found = {p.name for p in folder.iterdir()}
    alias = f"spatialhub-{version}-{sha[:12]}-x86_64.tar.zst"
    if alias in found:
        archives.update({alias, alias + ".sha256"})
        require(digest(folder / alias) == digest(folder / alias.replace("-x86", "-arch-x86")), "bad Arch alias")
    require(found == archives, "unexpected archive set")
    for name in sorted(archives):
        if name.endswith(".sha256"):
            continue
        check = (folder / (name + ".sha256")).read_text()
        require(check == f"{digest(folder / name)}  {name}\n", f"bad checksum for {name}")
    return files


def api(path, *args):
    return json.loads(subprocess.check_output(["gh", "api", f"repos/{repo}/{path}", *args]))


def check_upload(release, files):
    assets = release["assets"]
    require(len(assets) == len(files) and {a["name"] for a in assets} == set(files), "wrong asset set")
    for asset in assets:
        path = files[asset["name"]]
        require(asset["state"] == "uploaded" and asset["digest"] == "sha256:" + digest(path),
                f"upload mismatch for {path.name}")


def promote(files, sha, version):
    tag = "v" + version
    notes = Path("docs/releases") / (tag + ".md")
    if not notes.is_file():
        print("No release notes for this version. Only rolling archives are enabled.")
        return
    require(notes.read_text().strip(), "empty release notes")
    latest = api("releases/latest")["tag_name"]
    require(re.fullmatch(r"v[0-9]+(?:\.[0-9]+)+", latest), "unexpected latest version")
    if tuple(map(int, version.split("."))) <= tuple(map(int, latest[1:].split("."))):
        print(f"Keeping existing release {latest}.")
        return
    require(api("commits/main")["sha"] == sha, "main has advanced")
    require(not any(i["ref"] == f"refs/tags/{tag}" for i in api(f"git/matching-refs/tags/{tag}")),
            "tag already exists, refusing to move it")
    drafts = [r for r in api("releases?per_page=100") if r["tag_name"] == tag]
    title = f"SpatialHub {version}"
    if drafts:
        draft, = drafts
        require(draft["draft"] and draft["target_commitish"] == sha and draft["name"] == title
                and draft["body"].strip() == notes.read_text().strip(), "conflicting draft")
    else:
        draft = api(
            "releases", "--method", "POST", "-f", f"tag_name={tag}", "-f", f"target_commitish={sha}",
            "-f", f"name={title}", "-f", "body=" + notes.read_text(), "-F", "draft=true")
    endpoint = f"releases/{draft['id']}"
    pending = files.copy()
    for asset in draft["assets"]:
        local = pending.pop(asset["name"])
        check_upload({"assets": [asset]}, {asset["name"]: local})
    if pending:
        subprocess.run(["gh", "release", "upload", tag, *pending.values(), "--repo", repo], check=True)
    current = api(endpoint)
    require(current["draft"] and current["target_commitish"] == sha and current["tag_name"] == tag,
            "draft changed while uploading")
    check_upload(current, files)
    require(api("commits/main")["sha"] == sha, "main has advanced during upload")
    published = api(endpoint, "--method", "PATCH", "-F", "draft=false", "-f", "make_latest=true")
    require(not published["draft"] and api(f"git/ref/tags/{tag}")["object"]["sha"] == sha, "wrong tag")
    check_upload(published, files)
    print(published["html_url"])


def main():
    sha = os.environ["GITHUB_SHA"]
    version = Path("VERSION").read_text().strip()
    require(os.environ["GITHUB_REPOSITORY"] == repo and os.environ["GITHUB_REF"] == "refs/heads/main",
            "wrong repository or branch")
    require(re.fullmatch("[a-f0-9]{40}", sha) and re.fullmatch(r"[0-9]+(?:\.[0-9]+)+", version),
            "invalid commit or version")
    require(subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip() == sha, "wrong checkout")
    files = inputs(Path("native"), sha, version)
    if sys.argv[1:] == ["--publish"]:
        promote(files, sha, version)
    else:
        require(sys.argv[1:] == ["--check"], "use --check or --publish")


if __name__ == "__main__":
    main()
