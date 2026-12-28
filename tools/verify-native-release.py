#!/usr/bin/env python3
"""Prepare a native release manifest from one SpatialHub distribution workflow run."""

import argparse
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path


REPO = "the-cave-dweller/SpatialHub"
# Artifact indices follow strategy.job-index in distros.yml, including older runs.
TARGETS = (
    ("arch", "pkg.tar.zst"),
    (r"fedora-[1-9][0-9]*", "rpm"),
    ("fedora-44", "rpm"),
    ("debian-13", "deb"),
    (r"ubuntu-26\.04", "deb"),
    (r"ubuntu-24\.04", "deb"),
    ("opensuse-tumbleweed", "rpm"),
)


def read_object(path):
    data = json.loads(path.read_text(encoding="utf-8"))
    if not isinstance(data, dict):
        raise ValueError(f"expected a JSON object in {path}")
    return data


def check_run(run, run_id, sha):
    fields = {
        "id": run_id, "head_sha": sha, "head_branch": "main",
        "path": ".github/workflows/distros.yml", "status": "completed",
        "conclusion": "success",
    }
    for field, expected in fields.items():
        if run.get(field) != expected:
            raise ValueError(f"run {field}: expected {expected!r}, found {run.get(field)!r}")
    for field in ("repository", "head_repository"):
        repository = run.get(field)
        if not isinstance(repository, dict) or repository.get("full_name") != REPO:
            raise ValueError(f"unexpected run {field}")
    if run.get("event") not in ("push", "workflow_dispatch"):
        raise ValueError("expected a push or a manually dispatched distribution build")


def package_digest(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def make_manifest(directory, run_id, sha, version):
    check_run(read_object(directory / "run.json"), run_id, sha)
    return validate_packages(directory, run_id, sha, version)


def validate_packages(directory, run_id, sha, version):
    expected = {f"native-{i}" for i in range(len(TARGETS))}
    found = {item.name for item in directory.glob("native-*")}
    if found != expected:
        raise ValueError(f"artifact directories: missing {sorted(expected - found)}, extra {sorted(found - expected)}")

    packages = []
    seen = set()
    for index, (distro_pattern, extension) in enumerate(TARGETS):
        artifact = directory / f"native-{index}"
        if artifact.is_symlink() or not artifact.is_dir():
            raise ValueError(f"expected a directory for {artifact.name}")
        files = list(artifact.iterdir())
        packages_only = sorted(p for p in files if not p.name.endswith(".sha256"))
        # Since 3.0 each artifact also holds the Qt workshop package, built from the same payload.
        if len(packages_only) not in (1, 2) or len(files) != 2 * len(packages_only):
            raise ValueError(f"{artifact.name}: expected the package, optionally the workshop package, and their checksums")
        distro = None
        kinds = set()
        for package in packages_only:
            checksum = artifact / (package.name + ".sha256")
            if any(p.is_symlink() or not p.is_file() for p in (package, checksum)):
                raise ValueError(f"{artifact.name}: missing or invalid package/checksum")
            pattern = (r"(spatialhub|spatialhub-workshop)" + re.escape(f"-{version}-{sha[:12]}-")
                       + f"({distro_pattern})" + re.escape(f"-x86_64.{extension}"))
            match = re.fullmatch(pattern, package.name)
            if not match:
                raise ValueError(f"{artifact.name}: unexpected package name {package.name}")
            kind, package_distro = match.group(1), match.group(2)
            if kind in kinds or (distro is not None and package_distro != distro):
                raise ValueError(f"{artifact.name}: unexpected package name {package.name}")
            kinds.add(kind)
            distro = package_distro
            digest = package_digest(package)
            if checksum.read_bytes() != f"{digest}  {package.name}\n".encode("ascii"):
                raise ValueError(f"{artifact.name}: checksum mismatch for {package.name}")
            packages.append({"artifact": artifact.name, "distribution": package_distro, "package": kind,
                             "name": package.name, "digest": f"sha256:{digest}"})
        if "spatialhub" not in kinds:
            raise ValueError(f"{artifact.name}: the spatialhub package is missing")
        if distro in seen:
            raise ValueError(f"duplicate distribution {distro}")
        seen.add(distro)
    tag = f"v{version}"
    return {"tag": tag, "release_url": f"https://github.com/{REPO}/releases/tag/{tag}",
            "run_id": run_id, "commit": sha, "packages": packages}


def check_draft(draft, manifest):
    tag = manifest["tag"]
    commit = subprocess.check_output(
        ["git", "rev-parse", "--verify", f"refs/tags/{tag}^{{commit}}"], text=True).strip()
    if commit != manifest["commit"]:
        raise ValueError(f"local tag {tag} points to a different commit")
    if draft.get("tag_name") != tag or draft.get("draft") is not True:
        raise ValueError(f"expected a draft release for {tag}")
    release_api = f"https://api.github.com/repos/{REPO}/releases/"
    url = draft.get("url")
    if not isinstance(url, str) or not re.fullmatch(re.escape(release_api) + r"[1-9][0-9]*", url):
        raise ValueError("unexpected draft repository or release URL")
    expected = {p["name"]: p["digest"] for p in manifest["packages"]}
    assets = draft.get("assets")
    if not isinstance(assets, list):
        raise ValueError("expected a draft asset list")
    for asset in assets:
        if not isinstance(asset, dict) or not isinstance(asset.get("name"), str):
            raise ValueError("invalid draft asset")
        name = asset["name"]
        if not name.endswith((".deb", ".rpm", ".pkg.tar.zst")):
            continue
        if name not in expected:
            raise ValueError(f"unexpected or duplicate native asset {name}")
        if asset.get("state") != "uploaded" or asset.get("digest") != expected[name]:
            raise ValueError(f"incomplete upload or digest mismatch for {name}")
        del expected[name]
    if expected:
        raise ValueError(f"missing draft packages: {', '.join(sorted(expected))}")


def download(directory, run_id, sha, version):
    if directory.exists():
        raise ValueError(f"download needs a new directory: {directory}")
    # Keep partial downloads out of the offline cache.
    with tempfile.TemporaryDirectory(dir=directory.parent) as staging:
        bundle = Path(staging) / "bundle"
        bundle.mkdir()
        response = subprocess.check_output(
            ["gh", "api", "--hostname", "github.com", f"repos/{REPO}/actions/runs/{run_id}"])
        (bundle / "run.json").write_bytes(response)
        check_run(read_object(bundle / "run.json"), run_id, sha)
        subprocess.run(["gh", "run", "download", str(run_id), "--repo", f"github.com/{REPO}",
                        "--pattern", "native-*", "--dir", str(bundle)], check=True, stdout=sys.stderr)
        manifest = make_manifest(bundle, run_id, sha, version)
        bundle.rename(directory)
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="saved run.json and native-* directories")
    parser.add_argument("--run-id", required=True, type=int)
    parser.add_argument("--sha", required=True, help="full commit in the local checkout's history")
    parser.add_argument("--download", action="store_true", help="read one CI run into a new directory")
    parser.add_argument("--draft-json", type=Path, help="also check saved GitHub REST release metadata")
    args = parser.parse_args()
    if args.run_id < 1 or not re.fullmatch("[0-9a-f]{40}", args.sha):
        parser.error("provide a positive run ID and a full lowercase commit SHA")
    # A partial clone must already contain VERSION when replaying a saved run offline.
    os.environ["GIT_NO_LAZY_FETCH"] = "1"
    try:
        version = subprocess.check_output(["git", "show", f"{args.sha}:VERSION"], text=True).strip()
        if len(version) > 15 or not re.fullmatch(r"[0-9]+(?:\.[0-9]+)+", version):
            raise ValueError("invalid release version in the selected commit")
        operation = download if args.download else make_manifest
        manifest = operation(args.directory, args.run_id, args.sha, version)
        if args.draft_json:
            check_draft(read_object(args.draft_json), manifest)
        print(json.dumps(manifest, indent=2))
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"native release verification failed: {error}\n")


if __name__ == "__main__":
    main()
