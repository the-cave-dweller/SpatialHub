# Windows port: master plan

Status (2026-12-06): **M0 in progress** on `claude/windows-plan`. Linux is the published platform. This file is the plan
for Windows: where the code goes, how it builds and ships, which existing Windows work is folded in, and the milestones
with what Rodolfo checks on Windows at each one. Deeper documents are linked from each section.

## Decision: one repository

Windows is developed **in this repository**, as a platform layer (`src/windows`) next to `src/linux`, built from the
same CMake tree. It is not split.

- **The value is in the common code.** Weft, the weave, the ReShade FX chain, effects, settings (`serve.conf`, per
  game, per monitor), translations, Steam logic and the hub UI are what Windows reuses as they are (the agreed plan:
  Weft, the viewer's ReShade chain and the neural `viewer` module unchanged). A second repository would need a fork or
  a submodule of all of it, and every change would be made twice.
- **The seams already exist.** `src/*.h` interfaces with `src/linux` and `src/posix` implementations since v1.18;
  [PLATFORMS.md](PLATFORMS.md) already says a platform is a folder, not a fork and not a branch.
- **One version, one changelog, one release.** `VERSION`, `CAMBIOS.md` and the versioned GitHub release cover both
  systems; Windows assets attach to the same release as the seven Linux packages.
- **All existing Windows work targets this tree.** Codex's three branches add only `src/windows/**` and
  `docs/WINDOWS-*.md`; the out-of-tree `windows-port/` implements the same `src/*.h` interfaces.
- **Linux is protected by construction.** The Windows build is a separate CMake file (`cmake/platform-windows.cmake`)
  that Linux never reads, and the generated Linux build is identical (`build.ninja` compared before and after M0).

**Plugins**: `spatialhub-neural` also stays one repository and builds its Windows DLLs there. Its network kernels
(SPIR-V and PTX) are platform neutral and already built in their own CI job; only the module build and packaging
differ. `VK_NV_cuda_kernel_launch` is in NVIDIA's Windows driver too.

## Structure

```
src/                 common code and the interfaces (*.h)
src/linux/           Linux implementations (unchanged)
src/posix/           what Linux shares with macOS (not used on Windows)
src/windows/         Windows implementations, same file names as src/linux for the same interface
src/windows/stubs/   seams not written yet: they link and answer "not available" (M0)
src/windows/tests/   Windows smoke tests and recorders (Codex's, kept at their path)
src/windows/depth/   native DirectX depth sources: ReShade add-on and NGX hooks (M5)
capa/                the Vulkan layer; on Windows a DLL for Vulkan and DXVK games (M6)
cmake/shaders.cmake  GLSL -> SPIR-V -> header, shared by both platforms
cmake/platform-windows.cmake   the Windows build
packaging/windows/   the Inno Setup script and layer manifests (M7)
tools/windows/       Windows checks (core_check.cpp) and scripts
vcpkg.json           Windows dependencies (manifest mode; Linux ignores it)
.github/workflows/windows.yml  the Windows CI job
```

### The seams

| Seam (interface) | Linux | Windows | Milestone |
|---|---|---|---|
| `plataforma.h`: processes, URLs, own path | `fork`/`exec`, `xdg-open`, `/proc` | `CreateProcessW`, `ShellExecuteW`, `QueryFullProcessImageNameW` (done) | M0 |
| `capture.h`: a window's or a monitor's frames | KWin screencast + PipeWire (DMA-BUF) | Windows Graphics Capture (D3D11 texture) shared into Vulkan with `VK_KHR_external_memory_win32` and a shared fence; DXGI Desktop Duplication as fallback | M1 |
| `wm.h`: windows, fullscreen, outputs | KWin window protocol | `EnumWindows`, `SetWindowPos`, WinEvent hooks; monitors and EDID through `QueryDisplayConfig` | M1 |
| `overlay.h`: card, panel, veil without focus | wlr-layer-shell | a `WS_EX_LAYERED \| WS_EX_TOPMOST \| WS_EX_NOACTIVATE` window | M1, M8 |
| compositor and 3D desktop (`desk_session`, `full3d_kde`) | KWin, Plasma plugin | no compositor hook: the viewer captures the 3D monitor (WGC on its `HMONITOR`) and presents fullscreen on it; per-window Full 3D later, from per-window WGC | M1, later |
| depth sources (`depth.h`) | estimated (ONNX Runtime), Vulkan layer under Proton | estimated (ONNX Runtime with DirectML); native DX through a ReShade add-on or NGX hooks (GITC-Uplift style, MIT); the Vulkan layer for Vulkan and DXVK games | M1, M5, M6 |
| game launch and integrations (`stores`, `integraciones`, `anticheat`) | Steam line with variables, gamescope, MAKO | Steam launch options `spatialhub game %command%` (Windows Steam supports them); Steam's path from the registry; per-game DXVK copy; the same anticheat list | M5, M6 |
| service and autostart (`service.h`) | `systemd --user`, or `spatialhub service` | `spatialhub service` as a per-user process started from the HKCU `Run` key; single instance by named mutex; AF_UNIX sockets exist on Windows 10 1803+ | M7 |
| `notify.h`, `bandeja.h` | portal, StatusNotifierItem | WinRT toasts (AUMID from the Start-menu shortcut), `Shell_NotifyIcon` | M8 |
| `atajos.h`, `mpris.h`, `gamepad.h`, `virtual_input.h` | KGlobalAccel, MPRIS, evdev/uinput | `RegisterHotKey`, GlobalSystemMediaTransportControls, XInput/GameInput or SDL3, `SendInput` | M8 |
| devices: `lens.h`, `scaler.h`, `camera.h`, `ircam.h` | serial, SCSI `SG_IO`, V4L2 | COM port, `IOCTL_SCSI_PASS_THROUGH`, Media Foundation, `IKsControl` (all in `windows-port/src`) | M1 |
| plugins (`dlopen`) | `.so` | `LoadLibraryExW` (see "Plugin ABI") | M4 |
| packaging and update | 7 native packages + archives | Inno Setup installer + portable zip | M7 |

The common files that still call POSIX on their own (counted 2026-12-06, outside `src/linux` and `src/posix`): 22
launch processes, 34 read `/proc` or `/sys`, 60 include POSIX headers, 17 use Wayland, 8 call `dlopen`. Only 17 of the
49 `src/*.cpp` files are free of all of them. Each one moves behind `plataforma.h` or an interface without changing
Linux, then joins `spatialhub_core` in `cmake/platform-windows.cmake`: that list is M0's work queue. The rules for
changing common code are in [PLATFORMS.md](PLATFORMS.md#changing-the-common-code).

### Build

- **CMake switch**: `SPATIALHUB_PLATFORM` = `auto` (default), `linux`, `windows` or `mac`. `auto` resolves from the
  host; `windows` includes `cmake/platform-windows.cmake` and stops reading the Linux part.
- **Targets on Windows today**: `reshadefx`, `spatialhub_core` (static, the portable common code),
  `spatialhub_platform` (static, `src/windows`) and `spatialhub-core-check` (CTest). The service, viewer and panel
  executables appear as their files join the core.
- **Toolchain**: MSVC (Visual Studio 2022 or newer, x64 only) is the reference compiler: Codex's and `windows-port`'s
  builds were MSVC, and NVIDIA's NGX and ReShade's add-on SDKs are MSVC first. clang-cl (`-T ClangCL`) runs in CI as
  the second compiler.
- **Dependencies**: vcpkg in manifest mode (`vcpkg.json`): `vulkan-headers`, `spirv-headers` and `glslang[tools]`
  now; `glfw3`, `libpng`, `freetype`, `libjpeg-turbo` and `opencv4` (optional) as the files that need them join.
  ONNX Runtime with DirectML comes from Microsoft's release package, pinned by SHA-256; libmpv is loaded at run time
  as on Linux. The LunarG Vulkan SDK (`VULKAN_SDK`) also serves for headers and `glslangValidator`. OpenSSL is not
  needed: `windows-port/compat/evp_bcrypt.cpp` covers its use with BCrypt.
- **Presets**: `CMakePresets.json` arrives at M1, when there is something to run (`windows-msvc`,
  `windows-msvc-debug`, `windows-clang-cl`).

From a Windows PowerShell prompt with vcpkg and Visual Studio:

```powershell
cmake -S . -B build -A x64 -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

### CI

`.github/workflows/windows.yml` ("Build on Windows") runs on `windows-latest` for pushes to `main` and
`claude/windows-**`, and by hand. Matrix: MSVC and clang-cl. It caches vcpkg's binary archives, configures with
`-DSPATIALHUB_PLATFORM=windows`, builds and runs CTest. It publishes nothing until M7.

### Installer, update and releases

- **Installer: Inno Setup**, per user (`PrivilegesRequired=lowest`, `%LOCALAPPDATA%\Programs\SpatialHub`), no admin.
  It registers the Vulkan implicit layer under `HKCU\Software\Khronos\Vulkan\ImplicitLayers`, the Start-menu shortcut
  with the toast AUMID, and the `Run` key for the service. Uninstalling keeps the user's settings, as on Linux.
  - Not MSIX: its virtualized registry and file system hide the implicit layer from games, block the per-game DXVK
    copy, and it requires signing.
  - Not WiX/MSI: heavier, and aimed at machine-wide admin installs.
  - Signing: unsigned at first (SmartScreen warns); SignPath's free OSS plan or Azure Trusted Signing later.
- **Update**: `spatialhub update` downloads the versioned release's installer, checks its `.sha256` and runs it with
  `/VERYSILENT`. A source install uses the portable zip.
- **Releases**: one Windows build per run, like one per distribution. The versioned release gets
  `SpatialHub-<version>-windows-x64-setup.exe` and its `.sha256`; the rolling `paquetes` release gets
  `spatialhub-<version>-windows-x64.zip` and its `.sha256` (the legacy updater archive).
  `tools/verify-native-release.py` learns an eighth artifact, `native-windows`. Both READMEs get one Windows line in
  the common install workflow.

### Plugin ABI on Windows

- The C ABI in `include/spatialhub/plugin.h`, `capa/neural_plugin.h` and `src/neural_viewer.h` is unchanged: plain C,
  `struct_size` first, one calling convention on x64.
- Exports: a `SHP_EXPORT` macro (`__declspec(dllexport)` on Windows, default visibility elsewhere) on the entry points.
- Manifest: module values keep their Linux names (`viewer = viewer.so`). On Windows the host loads the same stem with
  `.dll` from the plugin's folder; an explicit `viewer.windows = viewer.dll` key overrides it, and older hosts ignore
  keys they do not know. `service` and `cli` get `.exe` the same way.
- Loading goes through `plataforma.h` (`plat::loadModule`, `plat::moduleSymbol`): `LoadLibraryExW` with
  `LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS`, so a plugin's own DLLs next to it resolve.
- `SPATIALHUB_PLUGIN_PATH` is separated by `;` on Windows.
- Packages: `<name>-windows-x64.zip` with a SHA-256, beside `<name>-<arch>.tar.zst`; `min_spatialhub` gates it the same.
- `spatialhub-neural`: a `windows` job in its `release.yml` reuses the `kernels` artifact and builds `viewer.dll` and
  the extractor DLL with MSVC. `layer.dll` matters only for Vulkan and DXVK games (M6).

## Existing Windows work and where it goes

Two sources. Codex's branches (2026-12-03, based on `2d9cadc`, 297 commits behind `main`) add only `src/windows/**`
and `docs/WINDOWS-*.md`, plus small edits to `docs/PLATFORMS.md` and `CAMBIOS.md`; `codex/windows-native-candidate`
holds everything in `codex/windows-gpu-midpoint` and what was kept of `codex/windows-runtime`. The untracked
`windows-port/` folder in the old checkout (`Documentos/LU agent/odysseyvk-linux/windows-port`, v1.63) ran on Rodolfo's
PC on real Windows 11 with the Odyssey.

| Piece | Branches | Verdict | How it fits | Verify on Windows |
|---|---|---|---|---|
| `src/windows/CMakeLists.txt` (standalone C project) | all three | adapt | its targets move into `cmake/platform-windows.cmake`; the file goes | CI builds them |
| `main.c` launcher, `window_picker.c`, `picker_text.c` | all three | adapt | the picker becomes `wm.cpp` plus a hub page; the `capture3d --uuid <HWND>` child contract stays | pick a window; the viewer follows it |
| `displays.c`, `display_status.c` (CCD, GDI cross-check) | all three | keep | the monitor inventory behind `pantallas.h` (EDID keys per monitor) | Odyssey and CRT listed with EDID and refresh |
| `features.c` (gray out what is missing) | all three | adapt | a capability table the hub reads (options only where they apply) | missing features show gray |
| `capture_preflight*.c` (WGC support, Vulkan LUID, D3D11 import) | runtime, candidate | keep | `spatialhub doctor` on Windows; the gate of M1 | `doctor` reports import supported on the 4090 |
| `native_viewer.cpp` (WGC + D3D11 present) | gpu-midpoint, candidate | adapt | its WGC loop, resize and closure handling go into `capture.cpp`; presenting is the Vulkan viewer's, so Weft, ReShade and neural apply | resize and close a source while viewing |
| `native_viewer_beam.h` (CRT beam on D3D11) | gpu-midpoint, candidate | superseded | the common Vulkan beam | CRT at 75 Hz with the common beam |
| `native_effects.h` | gpu-midpoint, candidate | superseded | the ReShade chain (M3) | — |
| `native_viewer_sbs.h` (one eye of a packed SBS) | gpu-midpoint, candidate | superseded | the common SBS input | an SBS clip keeps the eye order |
| `native_frame_pacing.*` and its tests | gpu-midpoint, candidate | adapt | its measurements become the pacing check for Weft on Windows | 30 fps clip at 60 Hz: drops and repeats counted |
| `tests/gpu-midpoint/` | gpu-midpoint, candidate | superseded | Weft is the interpolator; kept only as a benchmark reference | — |
| `live_view.c` (GDI live view), `Start SpatialHub.cmd` | runtime only | superseded | the candidate replaced them with the native viewer | — |
| `tests/`: smoke, Wine check, recorder, pixel checker, optical inventory, stereo stimuli | all | keep | stay in `src/windows/tests`; CTest runs those that need no display | the recorder gate in WINDOWS-NATIVE-ROADMAP |
| `docs/WINDOWS-RUNTIME.md`, `WINDOWS-FLAT-SMOKE.md`, `WINDOWS-NATIVE-ROADMAP.md` | all | keep | deeper docs, linked from here once merged | — |
| `windows-port/src/*.cpp` (capture, wm, overlay, lens, scaler, camera, ircam, atajos, bandeja, notify, mpris, plataforma) | out of tree | keep | the real implementations of the same interfaces: they replace `src/windows/stubs` file by file, updated to today's headers; `plataforma.cpp` is in M0 | each seam's line in the milestones |
| `windows-port/compat/` (POSIX shim) | out of tree | adapt, temporarily | only where a common file cannot go behind an interface yet; it shrinks to zero | — |
| `windows-port/patches/` | out of tree | superseded | each one becomes a common-code change (PLATFORMS.md's rule) | — |
| `windows-port/build.py`, `tools/install.py`, `start.ps1` | out of tree | superseded | CMake + vcpkg and the installer (M7) | — |
| `windows-port/xr/` (two views of a game through OpenXR) | out of tree | keep | another game source next to the depth sources (after M5) | a D3D11 OpenXR app shows two real views |

## Milestones

Each one ends with a checklist Rodolfo runs on Windows: his PC, Windows 11, the RTX 4090 on the Odyssey and the RTX 5080
on the CRT. The Guesthouse W11 VM is for smoke tests only: its GPU and display are virtual.

### M0 — build skeleton, CI green

The switch, the shared shader file, `src/windows` with `plataforma.cpp` and stubs, the portable core and the Windows
CI. Then the POSIX callers of the common code move behind interfaces, one file per commit, each joining the core.

- [ ] The "Build on Windows" run is green for MSVC and clang-cl.
- [ ] On Windows, a local build runs `spatialhub-core-check.exe` and prints `all ok`.
- [ ] On Linux the branch builds as before (the generated `build.ninja` is the same).

### M1 — viewer: WGC capture, weave on the 3D monitor

`capture.cpp` (WGC into Vulkan), `wm.cpp`, the monitor inventory, and `lens`, `scaler`, `camera`, `ircam` from
`windows-port`; the Vulkan viewer linked on Windows.

- [ ] `spatialhub doctor` lists the Odyssey and the CRT with EDID, the lens board's COM port and the scaler.
- [ ] The viewer's window picker: the chosen window appears woven on the Odyssey and follows its changes.
- [ ] Resizing, covering and closing the source: the picture follows, and the viewer exits when the source closes.
- [ ] The monitor goes into 3D and back to 2D on exit; the lens board is handed back to Samsung's services.
- [ ] Head tracking moves the weave with the head; the one-eye test shows no reversal.

### M2 — Weft

- [ ] Weft x2 on a 30 fps clip on the Odyssey: smooth, no ghosting at the edges.
- [ ] The Weft modes (x0 to x6) switch live from the hub.
- [ ] The CRT at 75 Hz with FIFO keeps pace.

### M3 — ReShade chain

- [ ] A downloaded ReShade effect pack loads; an effect toggles live in the viewer.
- [ ] Game and desktop effect settings stay separate, as on Linux.

### M4 — neural `viewer.dll`

- [ ] `vulkaninfo` lists `VK_NV_cuda_kernel_launch` on the 4090.
- [ ] The neural plugin installs from its Windows zip; its page shows in the hub.
- [ ] The viewer runs the neural pass; the compare line shows it against the plain picture.

### M5 — game depth on native DirectX

A ReShade add-on (the depth buffer through ReShade's add-on API) and, for DLSS games, NGX hooks in the GITC-Uplift
style.

- [ ] A DX11 game and a DX12 game without anticheat: depth reaches the viewer and the game shows in 3D.
- [ ] A DLSS game: the depth matches the DLSS output, and DLSS keeps working.
- [ ] A game on the anticheat list is left alone, and the hub says why.

### M6 — DXVK option per game

- [ ] Turning DXVK on for a DX11 game copies DXVK's DLLs into its folder; turning it off removes them.
- [ ] Under DXVK the `capa` layer gives depth as on Linux.
- [ ] DX12 games do not offer the option.

### M7 — installer and updater

- [ ] The installer runs without admin; Start menu entry; the service starts at logon.
- [ ] `spatialhub update` installs the next version silently; uninstalling keeps the settings.
- [ ] The release has the installer and its checksum, `paquetes` has the zip and its checksum, and the tag's commit
      matches the package names.

### M8 — hub and panel UI

- [ ] `spatialhub-panel` opens on the 3D monitor without taking the focus; the card and veil show over a game.
- [ ] Tray icon, toasts, global shortcuts, controller navigation and media pause work.
- [ ] Features Windows does not have yet show gray, with the reason.

## Coordination with Codex

Following `COORDINACION-IA.md` (local, beside `CLAUDE.md`): each assistant keeps an entry with branch, worktree,
commits, what passed and what is pending, and announces before touching a shared file.

- **Claude**: the build (`CMakeLists.txt`, `cmake/`, `vcpkg.json`, `.github/workflows/windows.yml`), moving POSIX out
  of the common files (M0), the plugin ABI and `spatialhub-neural`'s Windows job (M4), Weft and ReShade on Windows
  (M2, M3), the installer and the release wiring (M7).
- **Codex**: the Windows implementations in `src/windows` (capture, wm, displays, overlay, devices, service, notify:
  M1 and M8), its test harness and the `docs/WINDOWS-*.md` notes. First step: rebase
  `codex/windows-native-candidate` onto `claude/windows-plan` (or onto `main` once merged) as `codex/windows-port`,
  moving its targets into `cmake/platform-windows.cmake`.
- **Together**: M5 (depth on native DirectX) and the Windows sessions with Rodolfo.
- This file is shared: each one updates the sections of its own milestones.
