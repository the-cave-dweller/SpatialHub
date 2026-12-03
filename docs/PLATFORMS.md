# Platforms: how the Linux, Windows and macOS variants are managed

It is **one program**, with one `VERSION` and one common code. A platform is a folder with its own implementations, not a fork and
not a branch. What each piece would be on each system is in [PORT-WINDOWS.md](PORT-WINDOWS.md) and [PORT-MAC.md](PORT-MAC.md);
this file says how the three are kept together.

| | Linux | Windows | macOS |
|---|---|---|---|
| State | the published one | runs on one PC; not published | prepared, nothing written |
| Its own code | `src/linux`, `src/posix` | `windows-port/`, beside the repository, not in it yet: `src` (the interfaces), `compat` (the POSIX the common code calls), `patches` | none. `src/posix` serves it; what is missing goes in `src/mac` |
| Built with | CMake (`install.sh`) | `windows-port/build.py`: MSVC, without CMake or git. It copies the common code, applies `patches` to the copy and adds `src` as `src/windows`; it writes nothing in the repository | CMake stops and lists what is missing |
| Installed in | `/usr/local` | `BASE\app` (`windows-port/tools/install.py`) | — |
| Public commands | `spatialhub`, `spatialhub-panel`, `spatialhub-workshop` | See the Windows port | — |
| Service | `systemd --user` | `windows-port/tools/start.ps1`, which lends it the lens | a `launchd` agent (proposed) |
| Updated with | `spatialhub update` | build it again and `install.py` | — |

`BASE`, on Windows, is `ODYSSEYVK_BASE`; without it, `OdysseyVK` in the user's profile if it is there; if not, the one in
`%LOCALAPPDATA%`.

Linux keeps the historical Vulkan identifiers, service unit and persistent data paths. [Public commands and compatibility](../CONTRIBUTING.md#public-commands-and-compatibility)

## Linux desktop integration

Run `spatialhub environment` in the session you want to check. Keep compositor
adapters in `src/linux` and share capture scheduling and effect profiles after
source selection. [Desktop compatibility and test scope](ESCRITORIOS.md)

## Where the user's things are

The common code asks for `HOME` and the XDG folders. On Windows `compat/posix_win.cpp` sets them inside `BASE` before anything
reads them, so the same paths serve.

| | Linux | Windows | macOS (as it would come out) |
|---|---|---|---|
| settings (`serve.conf`) and everything the user chooses, also per game | `~/.config/spatialhub` | `BASE\.config\spatialhub` | `~/.config/spatialhub` |
| **this unit's calibration** | `~/.config/spatialhub/calib` | `BASE\.config\spatialhub\calib` | `~/.config/spatialhub/calib` |
| state, logs (never a choice: uninstalling deletes it) | `~/.local/state/odysseyvk` | `BASE\.local\state\odysseyvk` | `~/.local/state/odysseyvk` |
| depth networks | `~/.local/share/odysseyvk/models` | `BASE\.local\share\odysseyvk\models` | `~/.local/share/odysseyvk/models` |
| what comes with the program (face model, default calibration) | `/usr/local/share/odysseyvk` | `BASE\app` | — |

## The calibration

The same on every platform (`src/calib.cpp`, `calibDirs`), in this order:

1. **The user's own**, in the folder of the table above. It is from the factory, per unit, and rules.
2. **The default one**, which comes with the program so that nobody has to calibrate: `calib/` of the repository, the unit the program is
   made with. It is looked for beside the program or installed with it, never in the current folder.
3. Without any: flat maps for the weave, and no tracking (the pill and the panel say so).

| What | What for | Default | One's own |
|---|---|---|---|
| `SR+CALCAM.bin`, `SR+CALET.bin` | tracking the eyes with the monitor's camera | yes | `spatialhub ctl calib`, once, from one's own monitor |
| `3DStackCorrection_A.png`, `_B.png` | the weave's fine correction | yes | Samsung's program for Windows leaves them in `C:\ProgramData\Simulated Reality\Devices\SERIAL`: they are copied |
| `chip.bin` | which board the calibration was read from (`doctor`) | **never**: it is a serial number | `ctl calib` leaves it |
| `SR+CAL3D.bin` | nobody reads it | **never** | `ctl calib` leaves it |
| `lente = pitch slant d n` in `serve.conf` | the lens's four factory numbers | the same unit's, in the code (`LensField`) | if they are known |

| | Default one | Reading one's own |
|---|---|---|
| **Linux** | `/usr/local/share/odysseyvk/calib` (CMake); from a clone, `calib/` | `ctl calib`, through `/dev/ttyACM*` |
| **Windows** | `BASE\app\calib` (`install.py` copies the repository's `calib/`) | `ctl calib`, with the board's COM port free: Samsung's services hold it while they run (`start.ps1` stops them and gives them back). **Not tried** there. The files of the same monitor's Linux installation are the same ones and can be copied |
| **macOS** | to be installed beside the program | the protocol is `src/posix/lens.cpp` as it is; finding the port is missing (`src/mac/lens_puerto.cpp`). Not measured |

What the default one costs somebody else: the correction maps of another unit leave 0.037 cycles of phase error on average (p95 0.087;
MEASURED with the two units that are known). The camera's is **not measured**: only one unit's is known. `spatialhub doctor` says which one
is used and, if it is the user's, whether it was read from the monitor that is connected.

## Changing the common code

1. **Common first.** Only what talks to the desktop or to a device goes in a platform's folder, behind an interface of `src/*.h`.
2. **A new function in an interface is written on every platform that exists in the same change**: `src/linux` (or `src/posix`) and
   `windows-port/src`. If it can be done with what there is, it is not added. Example: `doctor` had to know whose board was connected;
   it was going to be a function of `lens.h` that read sysfs, and Windows would not have linked. It asks the board instead
   (`Lens::readFixed`), which every platform has.
3. **The OpenGL half does not exist on Windows** (`Weave`, `viewer.cpp`, `weave.cpp`): `windows-port/src/stubs.cpp` answers for
   `Weave`. A method called from `main.cpp` needs its stub there.
4. **No data from the current folder.** What comes with the program, beside it or installed with it; the user's, through
   `rutaConfigOdyssey` and `rutaEstadoOdyssey`, and it rules.
5. **Nothing new to `/proc`, `/sys`, D-Bus, `fork` or `popen` in the common code**: PORT-WINDOWS.md counts what is left to take out.
6. What cannot be avoided in a common file goes under `#ifdef _WIN32` or `#ifdef __APPLE__` and changes nothing on Linux.

## The Windows patches

`windows-port/patches/*.patch` is what the common code still needs on Windows. They are against one version, they go one on top of
another and `build.py` asks for exact context: **if one does not apply, the build stops**.

- A patch that is good for Linux too is not a Windows patch: it is taken to the common code (that is how the lens field of 1.63 came)
  and, **with the version that brings it, it is deleted from `patches`**.
- The others are to disappear one by one, through `plataforma.h` or through an interface.
- `linux-improvements/` is the other direction: what was found on Windows and is for the common code. All five are in it: 01 to 03 since
  1.42 (02 off by default since 1.43), 04 and 05 since 1.63.

| Version | Which apply (checked with `build.py`'s own rule) |
|---|---|
| 1.62 | the twelve |
| 1.63 | ten. `08-lens-field-std140` and `09-lens-of-this-unit` are in it already: **they have to be deleted to build 1.63 on Windows** |

Before a version is closed, on Linux, from the repository (it writes nothing; `-F0` is exact context):

```bash
for p in windows-port/patches/*.patch; do patch -p1 -F0 --dry-run -s -f < "$p" > /dev/null && echo "ok $p" || echo "NO $p"; done
```

Each one is tried on its own there: one that builds on another can say NO and be right. `build.py` has the last word.

## A version, step by step

1. **Linux**: what is measured goes together in one version; `VERSION` and `CAMBIOS.md`.
2. **Windows**: delete the patches that version brings, `build.py`, try it, `install.py`. If it lags behind, it says the `VERSION` it was
   built from: there is no number of its own.
3. **macOS**: nothing to build. If an interface changed, PORT-MAC.md's table is kept true.

## What only one has

- **Linux**: the game's own depth (DLSS, a Vulkan layer under Proton), MAKO, gamescope, the Steam line, the systemd service, `update`,
  `rollback` and `uninstall`.
- **Windows**: the two real views of a game through OpenXR. Not done there: `notify`, the installer proper, frame generation and the
  effects' downloads.
- **macOS**: nothing. Whether the monitor goes into 3D from a Mac is not known.
