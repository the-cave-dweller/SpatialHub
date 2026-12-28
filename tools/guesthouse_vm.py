"""Plan and provision a Windows 11 Pro machine through Guesthouse's own CLI."""
from dataclasses import dataclass
from pathlib import Path
from collections import Counter
import fcntl
import json
import os
import re
import subprocess
import tempfile


def xdg(key, fallback):
    value = os.environ.get(key, "")
    return (Path(value) if value.startswith("/") else Path.home() / fallback).resolve()


def root():
    return xdg("XDG_DATA_HOME", ".local/share") / "guesthouse"


def machines():
    return root() / "machines"


def images():
    return xdg("XDG_DATA_HOME", ".local/share") / "spatialhub" / "iso"


def registry():
    return xdg("XDG_STATE_HOME", ".local/state") / "spatialhub" / "windows"


def host():
    cpus = set(os.sched_getaffinity(0))
    # Compare last-level cache size per logical CPU, as in Guesthouse.
    sizes = {}
    for cpu in cpus:
        try:
            l3 = Path(f"/sys/devices/system/cpu/cpu{cpu}/cache/index3")
            if (l3 / "level").read_text().strip() == "3":
                sizes[cpu] = int((l3 / "size").read_text().strip().removesuffix("K"))
        except (OSError, ValueError):
            pass
    count = Counter(sizes.values())
    larger = count[max(count)] if len(count) > 1 and len(sizes) == len(cpus) else 0
    kib = int(Path("/proc/meminfo").read_text().split("MemTotal:")[1].split()[0])
    # Linux excludes firmware reservations. A 16 GiB PC often reports 15.x GiB.
    return len(cpus), round(kib / 1048576, 1), larger


def cpu_limit():
    """Guesthouse's start check caps vCPUs at the number of physical cores."""
    cpus = os.sched_getaffinity(0)
    try:
        cores = set()
        for cpu in cpus:
            topology = Path(f"/sys/devices/system/cpu/cpu{cpu}/topology")
            cores.add(tuple(int((topology / key).read_text()) for key in ("physical_package_id", "core_id")))
        return len(cores)
    except (OSError, ValueError):
        return len(cpus)


def suggest(threads, ram):
    return max(2, threads // 2), max(4, min(16, int(ram + .99) // 2))


def cli():
    for folder in [Path.home() / ".local/bin", Path.home() / ".local/lib/guesthouse/current",
                   Path("/usr/local/bin"), Path("/usr/bin")]:
        file = folder / "guesthouse-vm"
        if file.is_file() and os.access(file, os.X_OK):
            st = file.stat()
            if st.st_uid in (0, os.getuid()) and not st.st_mode & 0o022:
                return file
    raise RuntimeError("Install Guesthouse with its guesthouse-vm command first.")


def run(args, progress):
    progress("Guesthouse · " + args[0])
    # CLI logs may contain machine and account details. Show only the last
    # error, never persist raw output or put secrets into the command line.
    result = subprocess.run([str(cli()), *map(str, args)], stdin=subprocess.DEVNULL,
                            capture_output=True, text=True, errors="replace")
    if result.returncode:
        details = (result.stderr or result.stdout).strip().splitlines()
        reason = details[-1][:500] if details else f"Exit status {result.returncode}"
        if re.search(r"password|passphrase|token|https?://|credential", reason, re.I):
            reason = "Review the machine status in Guesthouse."
        raise RuntimeError(f"Guesthouse {args[0]} failed. {reason}")
    return result.stdout


def checked_name(value):
    if len(value) > 48 or not re.fullmatch(r"[a-z0-9]+(?:-[a-z0-9]+)*", value):
        raise ValueError("Use lowercase letters, numbers and single dashes for the machine name.")
    return value


@dataclass(frozen=True)
class Plan:
    name: str
    threads: int
    ram: int
    size: int
    folder: Path
    app_windows: bool = True

    @property
    def disk(self):
        return self.folder / self.name / "disk.qcow2"

    @property
    def metadata(self):
        return machines() / self.name

    def validate(self):
        checked_name(self.name)
        count, memory, _ = host()
        if not 2 <= self.threads <= min(count, cpu_limit()):
            raise ValueError("Choose at least two vCPUs within Guesthouse's physical core limit.")
        if not 4 <= self.ram <= int(memory) - 2:
            raise ValueError("Choose at least 2 threads and 4 GiB of RAM. Keep 2 GiB free for Linux.")
        if not 64 <= self.size <= 16384:
            raise ValueError("Windows 11 needs a disk of at least 64 GiB.")
        if not self.folder.is_absolute() or self.folder.resolve() != self.folder:
            raise ValueError("Choose an absolute disk folder without symbolic links.")
        if self.folder != machines() and (not self.folder.is_dir() or not os.access(self.folder, os.W_OK)):
            raise ValueError("Select an existing writable disk folder.")
        if self.folder.is_relative_to(machines()) and self.folder != machines():
            raise ValueError("Do not put a disk inside another machine.")
        if any(os.path.lexists(p) for p in (self.metadata, self.disk.parent, record(self.name))):
            raise ValueError("That machine or disk folder exists. Choose a different name.")
        if machines().is_dir():
            for item in machines().iterdir():
                if item.name.lower() == self.name or str(read(item / "machine.json").get("name", "")).lower() == self.name:
                    raise ValueError("That name is already in use in Guesthouse.")

    def command(self, iso):
        args = ["new", self.name, "--kind", "windows", "--iso", str(iso),
                "--cores", str(self.threads), "--ram", str(self.ram), "--disk", str(self.size),
                "--remote-desktop", "off", "--ssh", "off", "--lean", "off"]
        if self.folder != machines():
            args.extend(["--disk-folder", str(self.folder)])
        return args


def read(file):
    try:
        if file.is_symlink() or not file.is_file() or file.stat().st_size > 1024 * 1024:
            return {}
        info = json.loads(file.read_text())
        return info if isinstance(info, dict) else {}
    except (OSError, ValueError):
        return {}


def record(name):
    return registry() / (checked_name(name) + ".json")


def identity(name):
    folder = machines() / checked_name(name)
    if folder.is_symlink() or folder.resolve() != folder:
        raise RuntimeError("Machine folder changed. Use Guesthouse to inspect it.")
    cfg = read(folder / "machine.json")
    if cfg.get("kind") != "windows" or cfg.get("name") != name or not isinstance(cfg.get("disk"), str) or not cfg["disk"]:
        raise RuntimeError("Guesthouse did not return the expected Windows machine.")
    disk = Path(cfg["disk"])
    if disk.resolve() != disk or disk.parent.name != name or disk.name != "disk.qcow2":
        raise RuntimeError("Unexpected disk location. Use Guesthouse to inspect it.")
    if not disk.is_file():
        raise RuntimeError("The virtual disk is unavailable.")
    st = folder.stat()
    drive = disk.stat()
    if drive.st_nlink != 1 or drive.st_uid != os.getuid():
        raise RuntimeError("Unexpected disk owner or hard link. Inspect this machine in Guesthouse.")
    return {"folder": str(folder), "disk_parent": disk.parent.stat().st_ino, "disk": str(disk), "device": st.st_dev, "inode": st.st_ino,
            "drive_device": drive.st_dev, "drive_inode": drive.st_ino}


def owned(name):
    saved = read(record(name))
    if not saved or saved.get("identity") != identity(name):
        raise RuntimeError("This machine is not managed by SpatialHub. Use Guesthouse instead.")
    return saved


def managed():
    for entry in sorted(registry().glob("*.json")):
        try:
            yield entry.stem, owned(entry.stem)
        except (RuntimeError, ValueError, OSError):
            continue


def exclusive():
    registry().mkdir(parents=True, exist_ok=True, mode=0o700)
    lock = (registry() / ".lock").open("a")
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        lock.close()
        raise RuntimeError("Another Windows setup task is running.") from None
    return lock


def create(plan, iso, progress, driver=None, locale=None):
    with exclusive():
        plan.validate()
        cli()
        iso = Path(iso).resolve(strict=True)
        if not iso.is_file() or iso.suffix.lower() != ".iso":
            raise ValueError("Select a verified Windows ISO.")
        if driver or not (root() / "setup/setup.json").is_file():
            if driver and (not Path(driver).is_file() or Path(driver).suffix.lower() != ".exe"):
                raise ValueError("Choose the Windows GPU driver installer from the GPU vendor.")
            progress("Checking Guesthouse GPU setup…")
            run(["setup"] + (["--driver", driver] if driver else []), progress)
        plan.validate()
        progress("Creating the virtual disk and machine…")
        result = run(plan.command(iso), progress)
        if not re.search(r"guesthouse-vm install " + re.escape(plan.name) + r"(?:\s|$)", result):
            raise RuntimeError("Guesthouse returned a different machine ID. Inspect it in Guesthouse before continuing.")
        info = identity(plan.name)
        cfg = read(plan.metadata / "machine.json")
        if (info["disk"] != str(plan.disk) or cfg.get("installing") is not True
                or cfg.get("cores") != plan.threads or cfg.get("ram_gib") != plan.ram
                or cfg.get("iso") != str(iso)):
            raise RuntimeError("Guesthouse settings differ from the plan. The VM was left untouched for review.")
        with record(plan.name).open("x") as stream:
            json.dump({"identity": info, "apps": plan.app_windows, "iso": str(iso), "locale": locale}, stream)
        finish(plan.name, progress)


def _after_install(name, before, settings):
    # Guesthouse removes and recreates the disk during install. Only this
    # specific command may change its inode, including on a failed attempt.
    current = identity(name)
    original = before["identity"]
    cfg = read(machines() / name / "machine.json")
    if (dict(current, drive_inode=original["drive_inode"]) != original
            or read(record(name)) != before
            or any(cfg.get(field) != settings.get(field) for field in ("cores", "ram_gib"))
            or (cfg.get("installing") is not False and cfg.get("iso") != before["iso"])
            or cfg.get("iso") not in ("", before["iso"])):
        raise RuntimeError("The Windows machine changed during setup. Inspect it in Guesthouse.")
    if current == original:
        return
    with tempfile.NamedTemporaryFile(dir=registry(), mode="w", delete=False) as temp:
        path = Path(temp.name)
        try:
            json.dump(dict(before, identity=current), temp)
            temp.flush()
            os.fsync(temp.fileno())
            os.replace(path, record(name))
        finally:
            path.unlink(missing_ok=True)


def finish(name, progress):
    saved = owned(name)
    folder = machines() / name
    cfg = read(folder / "machine.json")
    if cfg.get("installing") is not True or cfg.get("iso") != saved.get("iso"):
        raise RuntimeError("Installation state changed. Inspect this machine in Guesthouse.")
    if saved["apps"]:
        progress("Enabling App Windows for this machine…")
        run(["set", name, "app-windows", "on"], progress)
    progress("Installing Windows 11 Pro. This can take a while…")
    if owned(name) != saved or read(folder / "machine.json").get("installing") is not True:
        raise RuntimeError("The Windows machine changed before installation.")
    try:
        run(["install", name], progress)
    finally:
        _after_install(name, saved, cfg)
    if read(folder / "machine.json").get("installing") is not False:
        raise RuntimeError("Windows installation is incomplete. Inspect the VM in Guesthouse.")
    progress("Windows installation finished. Publish game shortcuts from Guesthouse.")


def remove(name, confirmation, progress):
    with exclusive():
        if not name or confirmation != name:
            raise ValueError("The machine name does not match.")
        saved = owned(name)
        path = Path(saved["identity"]["disk"])
        if path.parent.is_symlink() or path.is_symlink():
            raise RuntimeError("The disk changed. Inspect this machine in Guesthouse.")
        # Guesthouse checks running state, snapshots and disk ownership.
        run(["remove", name, "--yes"], progress)
        if (machines() / name).exists() or path.exists():
            raise RuntimeError("Guesthouse kept machine data. Review it before continuing.")
        record(name).unlink()
        progress("Machine removed. The Windows ISO was kept.")
