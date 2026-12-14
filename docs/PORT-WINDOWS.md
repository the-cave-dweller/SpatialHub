# Windows port: master plan

Status (2026-12-14): **M0 in progress**; **M5, our own DirectX hook, written** on `claude/windows-dx-hook` (with
`claude/windows-plan`'s commits in it), run in a D3D11 game (Raji) and in a 32-bit D3D9 game (Alice: Madness Returns). Linux is the published platform. This file is the plan for Windows: where the code
goes, how it builds and ships, which existing Windows work is folded in, and the milestones with what Rodolfo checks on
Windows at each one. Deeper documents are linked from each section.

**What is only written, not compiled yet.** There is no Windows toolchain on the Linux machine. Everything under
`src/windows/dx/` and `tools/windows/dx_launch.cpp`, and the `_WIN32` branches added to common files, pass
`tools/windows/syntax_check.sh` (clang's front end against Wine's Windows and C/C++ headers) but have never been compiled
by MSVC or linked, let alone run. The Windows CI job is their first build; the checklists below are their first run. The
platform-neutral parts are compiled and tested on Linux (the tests are listed under each section).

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
src/windows/dx/      our own DirectX hook (M5): DXGI/D3D11/D3D12 hooks, injector, proxy dxgi.dll, in-game FX runtime, viewer import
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
| depth sources (`depth.h`) | estimated (ONNX Runtime), Vulkan layer under Proton | estimated (ONNX Runtime with DirectML); native DX through our own DirectX hook (`src/windows/dx`, same `capa/protocolo.h` region); the Vulkan layer for Vulkan and DXVK games | M1, M5, M6 |
| frames of a game (`frame_source.h`) | KWin screencast, or the layer's direct frames | the hook's frames with their present times (shared textures, or host slots across cards); Windows Graphics Capture without injection | M1, M5 |
| game launch and integrations (`stores`, `integraciones`, `anticheat`) | Steam line with variables, gamescope, MAKO | Steam launch options `spatialhub game %command%` (today `spatialhub-dx-launch.exe %command%`): the game starts suspended and the hook is loaded into it; proxy `dxgi.dll` as the fallback; the same anticheat list (no injection there); Steam's path from the registry; per-game DXVK copy | M5, M6 |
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
- **Toolchain**: MSVC (Visual Studio 2022 or newer; x64, and x86 for the DirectX hook alone) is the reference compiler: Codex's and `windows-port`'s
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
`-DSPATIALHUB_PLATFORM=windows`, builds and runs CTest. It publishes nothing until M7; since M5 it keeps `spatialhub-dx.dll`,
the proxies `dxgi.dll` and `d3d9.dll`, `spatialhub-dx-launch.exe` and `spatialhub-dx-readcheck.exe` as a run artifact
(`spatialhub-dx-msvc`, `spatialhub-dx-clang-cl`) for testing. A third job, `windows x86 (DirectX hook)`, configures with
`-A Win32` (no vcpkg: a 32-bit configure builds only the hook, with reshadefx's HLSL generator alone) and runs the hook's own
tests (`depth_pick`, and `dx_share`, which races the protocol in two threads with the 32-bit atomics); `bundle` lays both
architectures out as they are used, artifact `spatialhub-dx-windows`:

```
spatialhub-dx-launch.exe  spatialhub-dx.dll  spatialhub-dx-readcheck.exe     x64
spatialhub-dx32.dll  spatialhub-dx-inject32.exe                             x86, for 32-bit games
proxy/x64/{dxgi,d3d9}.dll  proxy/x86/{dxgi,d3d9}.dll                        next to a game's executable, by hand
SHA256SUMS
```

The hook's files are on the static C runtime (a 32-bit game's machine may not have the Visual C++ runtime installed).

Without Windows at hand, `tools/windows/syntax_check.sh [FILES]` parses Windows-only files on Linux with clang against
Wine's headers (`SHADERSP=BUILD/shadersp` for files that include generated shader headers). It catches syntax, type and
declaration errors, not link or MSVC-only ones.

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

## The viewer on Windows stays Vulkan

Decided 2026-12-13 (Rodolfo: «¿hay alguna especie de cosa que pueda suplir a Vulkan en el visor? Para no inyectarle Vulkan
a todo»): the viewer is our own process, so nothing is injected into games for it, and Vulkan ships with every Windows GPU
driver. Weft, the viewer's ReShade FX chain and the neural viewer module are the same code as on Linux; what reaches the
game is only the DirectX hook below (and, for Vulkan games, the layer at M6). Nothing is lost for frame generation:
Weft works on the frames the viewer gets, and the hook gives it every frame the game presents with its present time.

What was checked for Linux-only dependencies, and what was done (all with Linux unchanged: `build.ninja` is the same
apart from `cmake/shaders.cmake` as a configure dependency, and the full build has no warnings):

| Piece | State on Windows |
|---|---|
| Weft (`weft.cpp`, `weft_compose.cpp`, `weft_remote.cpp`) | portable (M0 core) |
| Weft's driver `fgvideo.cpp` | MAKO FG's Linux host (posix_spawn, socket, fd passing) under `#ifdef`: MAKO answers «not here», Weft is the engine. Compiles; links once `mako.cpp` and `util.cpp` join the core |
| Weft's depth and motion readers (`game_depth_reader.h`, `game_motion.h`) | `_WIN32` branches: shared clock, the session's numbered sections. `weft_test depthreader` passes on Linux |
| Effects chain on the card (`efectos_vk.cpp`) | portable (M0 core); its uniform values now in `effects_uniforms.h`, shared with the hook |
| Effects settings and compiling (`efectos.cpp`) | neutral part moved to `effects_core.h` (settings parser and writer, route plan, folders, macros); the rest of its system calls under `_WIN32`. Compiles; links once `util.cpp` and `ajuste.cpp` join |
| reshadefx | portable; its HLSL generator vendored for the hook (Windows build only) |
| Neural viewer module's ABI (`neural_viewer.h`) | plain C and Vulkan: portable |
| Neural host (`neural_stage.cpp`, `neural_switch.h`, `neural_plugin_ctl.h`, `neural_forge_ctl.h`, `neural_in_game.h`, `neural_viewer_host.h`) | **not yet**: `dlopen` (M4's `plat::loadModule`), `dirent`, `stat` nanoseconds, `getuid`, `access` |
| Main depth reader (`profjuego.cpp`, `depth_memory.h`) | **not yet**: five `shm_open` sites; same change as `game_depth_reader.h` (numbered sections) |
| `pngLoadRGBA` (in `glutil.cpp`, an OpenGL file) used by `efectos_vk.cpp` | **not yet**: on Windows a WIC loader like the hook's (`fx_runtime_d3d11.cpp`, `loadImage`) |
| `vkdev.cpp` | **not yet**: on Windows it must enable `VK_KHR_external_memory_win32`, `VK_KHR_external_semaphore_win32` and timeline semaphores for the hook's shared textures |

## M5 — our own DirectX hook

Decided 2026-12-13 (Rodolfo: «procura que la parte de los efectos de reshade y todo la reescribas, igual que como la
escribiste desde cero aquí»): no ReShade add-on and no code from ReShade, GITC-Uplift or others; written from scratch in
`src/windows/dx/` (ideas taken where useful, as ReShade's «copy before clear»). It replaces the old plan's «ReShade add-on
or NGX hooks».

### How it is put together

| File | What it does |
|---|---|
| `dxgi_hook.cpp` | `install()`: swaps DXGI's factory methods (`CreateSwapChain`, `...ForHwnd`, `...ForCoreWindow`, `...ForComposition`); every new swapchain gets `Present`, `Present1`, `ResizeBuffers`, `ResizeBuffers1` and `Release` swapped and its device goes to its backend. One hook per process (named mutex) |
| `d3d11_hook.cpp` | the immediate context's `OMSetRenderTargets`(`AndUnorderedAccessViews`), `Draw*` (all seven), `ClearDepthStencilView` and `OMSetDepthStencilState` feed the depth tracker; the chosen depth is copied before the clear that ends the frame's heaviest segment, or at the present; at each present the effects run, then the frame and the depth are copied for the viewer. d3d11.dll writes its own `Draw*` and `ClearDepthStencilView` back into the vtable (seen in Raji): then each depth binding counts as a draw and the depth tests vote reversed Z, and the copy is taken at the present |
| `d3d12_hook.cpp` | D3D12 through command lists: depth views known from `CreateDepthStencilView`; each list logs `OMSetRenderTargets`, draws, `ClearDepthStencilView` and the depth's `ResourceBarrier` states; the log is replayed into the tracker when the game's queue executes the list; the depth copy is recorded into the game's own list at a clear or at `Close`; the frame copy goes in a list of ours on the game's queue before `Present` |
| `publisher.cpp` | the channels to the viewer and a worker thread for the big copies |
| `fx_runtime_d3d11.cpp`, `fx_runtime_d3d12.cpp` | the in-game ReShade FX runtime (below) |
| `d3d9_hook.cpp`, `d3d9_kit.h` | D3D9 and D3D9Ex, 32-bit and 64-bit (below) |
| `inject.cpp`, `tools/windows/dx_launch.cpp` | the launcher: game started suspended, hook loaded by a remote `LoadLibraryW`, `SpatialHubDxInstall` run in a remote thread, game resumed; waits for the game and returns its exit code. A 32-bit game (its executable says so before it starts) gets `spatialhub-dx32.dll` through `tools/windows/dx_inject32.cpp` (below) |
| `proxy_dxgi.cpp`, `dxgi_proxy.def` | the fallback `dxgi.dll` next to the game's executable: carries the whole hook; the factory functions are ours, every other export is a jump thunk to the system's `dxgi.dll` filled at load (`proxy_thunk.h`: `jmp [rip+0]` on x64, `jmp [abs32]` on x86) |
| `proxy_d3d9.cpp`, `d3d9_proxy.def` | the same as `d3d9.dll`: `Direct3DCreate9` and `Direct3DCreate9Ex` are ours (the hook goes onto the object the game gets), the other 15 named exports jump through |
| `tools/windows/dx_readcheck.cpp` | `spatialhub-dx-readcheck.exe PID [SECONDS] [OUTDIR] [--no-read] [--no-depth] [--fps N]`: a stand-in for the viewer on the HOST path; it must run in the game's Windows session (`Local\` names are per session) |
| `hook_source.cpp` | the viewer's side (Frame sources, below) |
| `common.cpp`, `formats.h`, `hooks.h` | log (`%LOCALAPPDATA%\spatialhub\logs\dx-hook-<pid>.log`), vtable swap, settings from the launcher's environment, DXGI↔Vulkan formats, vtable indices |

Neutral and tested on Linux:
- `capa/depth_pick.h` — which depth surface is the scene: work drawn into it (vertices, plus 64 per draw call), size against
  the back buffer (render scales count: DLSS, FSR, dynamic resolution), multisampled ones out, D16 a little less; copy at the
  end of the heaviest segment between clears; reversed Z voted from the clear value; switches only after a 1.5× lead for 4
  frames; `ListRule` for D3D12. `tools/test_depth_pick.sh`: 89 checks.
- `capa/dx_share.h` — the hook's region and protocol; `capa/host_slots.h` — `direct_share.h`'s frame slots and
  `protocolo.h`'s depth slots written from the processor with the Linux layer's order. `tools/test_dx_share.sh`: 82 checks,
  a writer and a reader racing in two threads (no torn frame in 200 000), the depth read back by `game_depth_reader.h`.
- `capa/shared_region.h` — named shared memory and the shared clock on POSIX and Windows. `tools/test_shared_region.sh`.

### D3D9 and 32-bit games

- **Getting in.** The launcher reads the game's architecture from its executable (`GetBinaryTypeW`). A suspended 32-bit game
  has no 32-bit `kernel32.dll` mapped yet, and the address a remote thread must start at is the 32-bit `LoadLibraryW`, which
  only a 32-bit process knows (32-bit system DLLs sit at the same address in every 32-bit process of a boot). So the x64
  launcher runs `spatialhub-dx-inject32.exe <pid> <spatialhub-dx32.dll>`, which does the same two remote threads as a 32-bit
  process and exits 0, or 1 with the reason on its standard error. The install function's RVA is read from the DLL's export
  table on disk, so neither side loads a DLL of the other architecture. `hook.def` exports `SpatialHubDxInstall` by its plain
  name (on x86 a `__stdcall` export would be `_SpatialHubDxInstall@4`).
- **Which games.** `install()` hooks D3D9 when `d3d9.dll` is loaded or the game's executable imports it (in a 32-bit game,
  always). It swaps `CreateDevice` (and `CreateDeviceEx`) in the vtables of `Direct3DCreate9`'s and `Direct3DCreate9Ex`'s
  objects, and also points the game's own imports of those two functions at ours, so the object the game gets is hooked
  whatever its class: in Alice the swapped vtables alone did not catch the game's device on the first run, the import did.
  The originals are kept per vtable (an Ex device may not share a plain one's). `D3DCREATE_PUREDEVICE` is dropped (the hook
  saves and restores the device's state).
- **Depth.** D3D9 cannot copy or read a depth-stencil surface, but an INTZ texture is both a depth buffer and a shader input.
  As ReShade does, `CreateDepthStencilSurface(Ex)` hands out an INTZ texture's top level where the card takes INTZ and the
  surface is not multisampled, and the automatic depth-stencil of the presentation parameters is left out of the device and
  replaced by an INTZ texture of ours, bound with `D3DRS_ZENABLE` on as the game expects of an automatic one (again after each
  `Reset`). A multisampled depth stays as it is, with a log line. `SetDepthStencilSurface`, the four draws (while depth tests
  are on), `Clear` and `D3DRS_ZFUNC` feed `capa/depth_pick.h`'s tracker; the chosen INTZ is drawn into an R32F target of ours
  before the clear that ends the frame's heaviest segment, or at the present. Depth textures the game makes itself in D24
  formats (hardware shadow maps, whose sampling is a comparison) are left alone.
- **The present** (`Present`, `PresentEx`, the implicit swapchain's `Present`): the game's state is saved (a `D3DSBT_ALL`
  state block, the render targets and the depth-stencil surface), the effects run inside a scene of ours, the state goes back.
- **Frames to the viewer.** Plain D3D9 has no shared resources: the path is HOST, and nothing waits for the card. The back
  buffer (and the R32F depth) is copied by the card into a render target of a ring of four (`StretchRect`, which also resolves
  a multisampled back buffer); when a `D3DQUERYTYPE_EVENT` says that copy is done, `GetRenderTargetData` moves it into a
  `D3DPOOL_SYSTEMMEM` surface; when a second event says that is done, the surface is locked with `D3DLOCK_DONOTWAIT` and
  handed to the publisher's worker, and unlocked once the worker has copied it. 8-bit back buffers (`X8R8G8B8`,
  `A8R8G8B8`) only. The region says `SH_DX_API_D3D9`; `dxgiFormat` carries the DXGI format with the same bytes.
- **The device's references.** Our objects hold references on the game's device, so the game's last `Release` would never
  reach zero: each of our entries counts what it adds and drops, and a `Release` that leaves only ours means the game let go;
  then ours go and so does the device. Ours in `D3DPOOL_DEFAULT` (and the queries and the state block) go before a `Reset`.

### What reaches the viewer

- **Same card** (the viewer's Vulkan device has the game's adapter LUID): three textures created shareable
  (`D3D11_RESOURCE_MISC_SHARED_NTHANDLE`, or `D3D12_HEAP_FLAG_SHARED`) and a shared fence, named
  `Local\spatialhub-dx-<pid>-<generation>-c<slot>` and `...-fence`. The viewer imports them once per generation with
  `VK_KHR_external_memory_win32` (D3D11_TEXTURE or D3D12_RESOURCE handles, dedicated allocations) and the fence as a
  timeline semaphore with `VK_KHR_external_semaphore_win32`. A three-slot hold protocol (Dekker's handshake on the slot and
  the viewer's hold) keeps the hook from overwriting the frame the viewer is copying. Nothing crosses the bus.
- **Another card** (game on the 4090, monitor on the 5080): the frame is read back to the processor (a ring of three
  readback textures, mapped two presents later, copied by the worker) into `capa/direct_share.h`'s slots with its seqlock.
  On Windows the slots live in their own section per generation, `Local\spatialhub-direct-<pid>.g<generation>`, because a
  section cannot grow. 8-bit back buffers only; 10-bit and HDR go SHARED or not at all for now.
- **D3D12 cross-adapter heap**: reserved in the protocol (`SH_DX_PATH_CROSS`), not written. Vulkan cannot import a heap of
  another adapter, so the viewer would open it with a small D3D12 device of its own on its card and copy it into a texture
  it shares with Vulkan. Worth it only if the host path is too slow at 4K.
- **The depth** keeps `capa/protocolo.h`'s layout (VkFormat codes, three slots, seqAntes/seqDespues, reader heartbeat and FPS
  cap; `origen` 1, no HUD mask), so the viewer's depth readers are the Linux ones. On Windows the region is a numbered
  section of the session, `Local\odysseyvk-profundidad-<session>.<n>`: a section cannot be made again under its name while
  the viewer holds it, so a game that needs a bigger one leaves the old one with its magic at 0 and takes the next number;
  readers look through them for their game's pid.
- The viewer asks through the hook's region `Local\spatialhub-dx-<pid>`: its LUID, the paths it takes, a heartbeat and a
  cap. The hook copies only while the viewer asks and was heard from in the last two seconds.

### When nothing is injected

- The game's folder carries an anticheat (`capa/anticheat.h`, the Linux list): the launcher starts the game without the hook,
  and a hook that got in anyway (a proxy `dxgi.dll` copied by hand) stays inert. The viewer then takes the game through
  Windows Graphics Capture.
- `SPATIALHUB_DX=0`, a missing DLL (or, for a 32-bit game, a missing `spatialhub-dx-inject32.exe`).
- Not handled yet: games that run elevated (a non-elevated launcher cannot start them; their sections would not be
  writable by the viewer), Store/UWP games (AppContainer), D3D12 games that draw with render passes
  (`BeginRenderPass`, which bypasses `OMSetRenderTargets` and `ClearDepthStencilView`), multisampled depth (in D3D9 too: an
  INTZ texture cannot be multisampled, so the game's anti-aliasing has to be off for its depth, as with ReShade), D3D10, and
  D3D9 games that load `d3d9.dll` themselves later and are not started by the launcher (the proxy `d3d9.dll` covers them).
- DLSS-exact depth (what the game hands DLSS, as `origen` 0 on Linux) needs NGX hooks: a later step, written from scratch too.

### M6 — what the Vulkan layer needs on Windows (notes only)

`capa/` registered as an implicit layer (`HKCU\Software\Khronos\Vulkan\ImplicitLayers`, a JSON manifest beside the DLL);
its `shm_open`/`mmap` (depth, direct frames, motion, the FG counter) on `capa/shared_region.h` with numbered sections; its
`dlopen` of the neural plugin on `LoadLibraryExW`; `VK_EXT_external_memory_host` exists on Windows (NVIDIA and AMD), so the
card can still write the regions directly; `getpid`/`getuid`/`/proc` in `process_role.h` and `crash_timeline.h` behind
`_WIN32`; the anticheat check unchanged. DXVK games get it through DXVK's own Vulkan device.

### First run (2026-12-14, Guesthouse W11 VM, RTX 4090 by GPU-PV)

Raji: An Ancient Epic demo (UE4, D3D11, 1600x900 windowed, r10g10b10a2 back buffer, render scale 2/3) started with
`spatialhub-dx-launch.exe --effects` on the game's own executable. The hook installs, follows the swapchain and runs
the in-game effects; it found no depth until the fallback above (`8a23145`, `381562b`). Against ReShade 6.9.0 with
the same MXAO, Vibrance and LumaSharpen, the picture matches within the run-to-run noise and DisplayDepth is the same;
the frame rate stays at the game's own (CPU-bound in the VM: 167.5 fps against 168.6 without effects, three runs
each), where ReShade gets 147.2; on the card the chain takes 0.19 ms against ReShade's 0.25 ms. Not covered yet:
Steam's `%command%` for UE4 games is the bootstrap `Raji.exe`, which starts the real game as a child the launcher does
not follow (the proxy `dxgi.dll` does not have this problem).

### First run in a D3D9 game (2026-12-14, the same VM)

Alice: Madness Returns (UE3, D3D9, 32-bit, `Binaries\Win32\AliceMadnessReturns.exe`), started with
`spatialhub-dx-launch.exe --effects` from a local build in the VM (VS 2022 Build Tools, x86 and x64). The game's settings for
the test: windowed 1600x900, no anti-aliasing, no vsync, no frame-rate smoothing (`AliceEngine.ini`); always the same
checkpoint (a saved profile put back before each run), checked against a reference screenshot before measuring.

- **Injection**: `game N (32-bit) started with the hook`; `installed (32-bit, D3D9: yes, ...)`. The game's device came through
  its import of `Direct3DCreate9` (see «D3D9 and 32-bit games»): `D3D9 device followed (1600x900, windowed, back buffer
  format 21, INTZ yes, R32F target yes)`.
- **Depth**: UE3 makes its depth-stencil surfaces itself (no automatic one): five became INTZ (1600x900 and 800x450 D24S8, and
  the D24X8 shadow maps); the tracker picks the 1600x900 one (`format 2 score 83562`) and votes normal Z, which the depth read
  back agrees with (0.91 to 0.99 over the scene). With the game's anti-aliasing on, the scene's depth is a 4x multisampled
  surface and is left alone (logged), as with ReShade. The depth is copied once a frame, at the clear that ends the scene
  (`1.00 depth copies at clears a frame`).
- **Effects** (MXAO, Vibrance, LumaSharpen; `MXAO_SSAO_AMOUNT = 2.0`, `Vibrance = 0.5`, ReShade's far plane, depth not reversed
  in both): `effects running in the game: MXAO (6 passes) -> Vibrance (1 passes) -> LumaSharpen (1 passes) over 1600x900
  (shader model 3, depth normal)`; on the card 0.45 to 0.50 ms a frame, on the processor 0.03 ms. The hook's own work on the
  game's thread: 0.05 ms a present (0.014 ms of it saving and restoring the device's state) and 0.03 ms for the depth copy.
- **Against ReShade 6.9.0** (32-bit, `ReShade32.dll` as `d3d9.dll`, the Raji comparison's `ReShade.ini` with
  `RESHADE_DEPTH_INPUT_IS_REVERSED=0`, the same effects and values), PresentMon 2.6.1 (`--no_track_display --no_track_gpu`),
  10 s at a time, three in a row per launch, launches alternated (ours, ReShade, none) in two or three rounds:
  ours 159.3 to 170.2 fps, median 166.1 (9 runs); ReShade 144.1 to 167.0, median 162.9 (9 runs), and 111.0 to 158.1 with its
  «copy depth buffer before clear operations» on (3 runs); without either 173.7 to 180.3 in the undisturbed runs (Windows
  Defender and Steam's download of another game loaded the VM during some runs and took single runs of every mode down). The
  99th percentile frame time: 10.2 ms ours, 10.3 ms ReShade. So the same speed as ReShade or better, about a third of a
  millisecond a frame above no effects. On the card, ReShade's statistics page at the same checkpoint: 0.399 ms for the chain
  (0.376 ms with its copy before clear), 0.034 ms on the processor; ours 0.45 to 0.50 ms on the card (with the back buffer's
  copy) and 0.03 ms on the processor. A little more card time than ReShade's, which the frame rate does not show here; where
  it goes is still to be looked at.
- **The same depth and picture as ReShade**: ReShade's depth add-on picks the same surface (the 1600x900 INTZ, 315 draw
  calls), but with its default settings it reads it at the present, after UE3 has cleared it: its DisplayDepth and MXAO's AO
  view are empty and MXAO does nothing. The hook copies the scene's depth before that clear by itself (the tracker's heaviest
  segment). With ReShade's copy before clear turned on, the two DisplayDepth pictures differ by 0.43/255 on average (0.57 % of
  the pixels by more than 16, at the edges of Alice, who moves while idle). The effects' pictures, ours against ReShade's with
  its copy on: 1.16/255 on average, 34.7 dB (the scene is dark; the differences are Alice's idle movement). Screenshots,
  PresentMon files and logs: `~/Documentos/SpatialHub-VM/Results/dx-hook-d3d9-alice-2026-12-14`.
- **Frames to the viewer** (`spatialhub-dx-readcheck.exe`, x64, against the 32-bit game, so the two architectures' layouts
  are checked too): every frame and depth arrives whole (892 frames and 892 depths, none torn), 25 to 27 ms after its present.
  The game's thread pays 0.03 ms a present for it (`GetRenderTargetData` 0.002 ms, `LockRect` 0.001 ms, never «still
  drawing»), but in this VM each 1600x900 read back to host memory costs the game about 4 ms of frame time elsewhere (GPU-PV's
  transfers): with color and depth on every frame the game fell from ~150 to ~92 fps, with the viewer's cap at 30 copies a
  second to ~120, color alone at 30 to ~137. The cost grows with the bytes and the copies, not on the game's thread; on a
  card of its own (not paravirtualized) it should be far smaller, which is still to be measured on Rodolfo's PC.

### Checklist on Windows (Rodolfo)

From the CI run's artifact (or a local build), with the 4090 driving the Odyssey:
- [ ] The "Build on Windows" run is green for MSVC and clang-cl, CTest included (`core-check`, `depth_pick`, `frame_source`,
      `shared_region`, `dx_share`, `effects_core`).
- [ ] A D3D11 game without anticheat, from Steam with `"<path>\spatialhub-dx-launch.exe" %command%` in its launch options:
      it starts normally, and `%LOCALAPPDATA%\spatialhub\logs\dx-hook-<pid>.log` says `installed`, `D3D11 swapchain followed`
      and, after a few seconds of play, `depth: WxH, format N` with the game's render size.
- [ ] The same with a D3D12 game: `D3D12 methods swapped`, `D3D12 swapchain followed`, `depth: ...`.
- [ ] Resizing the game's window and alt-tabbing out of fullscreen do not crash it; quitting the game leaves no
      `spatialhub-dx-launch.exe` behind, and Steam shows the game as stopped.
- [ ] A game on the anticheat list started the same way: `spatialhub-dx-launch` prints `without the hook: the game's
      folder carries ...` and the game runs untouched (no dx-hook log for its pid).
- [ ] The proxy: `dxgi.dll` copied next to a D3D11 game's `.exe`, launched from Steam without launch options: the log says
      `installed`; removing the file brings the game back to normal.
- [ ] Once the viewer builds (M1): the game woven on the Odyssey from the hook's frames (log: `frames path: shared
      textures`), and with the game on the 5080 (log: `host memory`, reason `the viewer is on another card`); the depth
      drives the 3D.

## Effects in the game (our runtime)

On Linux `effectRoute[A] = game` hands effect A to a third-party Vulkan layer (vkDaedalus or vkBasalt, `efectos.cpp`'s
`textoCapa`). On Windows the route goes to our own runtime inside the hook, `src/windows/dx/fx_runtime_d3d11.cpp`, started
with `spatialhub-dx-launch.exe --effects` (SPATIALHUB_DX_EFFECTS=game; `spatialhub game` will pass it from the game's
route setting).

- **Shared with the viewer**: the settings files and their parser, the route plan and the folder lookup
  (`src/effects_core.h`), the compile steps (`src/effects_compile.h`) and the uniform values, special uniforms included
  (`src/effects_uniforms.h`). The viewer's `efectos.cpp` and `efectos_vk.cpp` call the same code, so a setting means the
  same in both. `tools/test_effects_core.sh`: 63 checks, including the viewer's macro list as it was before the move and a
  test effect compiled to HLSL and to SPIR-V with its uniform buffer filled.
- **Its own**: reshadefx's HLSL generator (shader model 5.0), `d3dcompiler_47.dll` loaded at run time, one constant buffer per
  effect at b0, textures at their t-registers and sampler states at their s-registers as the generator bound them, render
  targets and mips, `source` textures through WIC, the back buffer copied to A/B textures of its typeless family (UNORM and
  sRGB views) and back, the game's context state saved and restored around the passes.
- **The depth is the game's own**: the hook's depth copy as the DEPTH texture, `RESHADE_DEPTH_INPUT_IS_REVERSED` from the
  tracker's vote, ReShade's far plane (1000). So depth effects can run in the game here, where the Linux layer has
  `depthCapture = off`; the route plan holds nothing back for depth.
- Its cost: every 600 frames the log gets the chain's average time on the card (timestamp queries) and on the processor,
  the numbers ReShade's statistics page shows.
- **D3D9** (`fx_runtime_d3d9.cpp`): the same settings, folders, route plan, compile thread and cost log (`fx_common.h`), with
  reshadefx's HLSL at shader model 3.0 (`__RENDERER__` 0x9000), as ReShade's D3D9 runtime: every uniform in float registers
  from c0 for both shaders (ints and bools written as floats), the COLOR and DEPTH pixel sizes in the registers the generator
  gave them, `__TEXEL_SIZE__` (c255) for D3D9's half-pixel offset, one sampler register per texture with sRGB reads through
  `D3DSAMP_SRGBTEXTURE` and writes through `D3DRS_SRGBWRITEENABLE`, vertex IDs from a buffer, `D3DUSAGE_AUTOGENMIPMAP` render
  targets, formats D3D9 lacks falling back to a wider one (rg8 to rgba8, rg11b10f to rgba16f...), the back buffer copied with
  `StretchRect` and the last pass drawn straight into it when it covers it whole without blending. A shader that does not fit
  shader model 3 at optimization level 3 is compiled again at level 1. The DEPTH texture is the R32F copy of the game's INTZ
  depth. The hook logs its own cost too: its work at each present and each depth copy at a clear, and, while a viewer reads,
  what the copies cost the game's thread.
- **D3D12** (`fx_runtime_d3d12.cpp`): the same settings, route plan, compile thread and cost log, reshadefx's HLSL at shader
  model 5.0 (`__RENDERER__` 0xc000). The compile thread also makes the card's objects after the compile (D3D12's device is
  free-threaded): one root signature (a root CBV at b0, a table of SRVs and one of samplers as wide as the chain's widest
  pass), a pipeline state per pass, the textures and their descriptors, so the game's thread never waits for a driver
  compile. The chain is recorded into the hook's own list for the frame, on the game's queue before `Present` and before the
  frame copy for the viewer, behind the same fence. Each of the hook's frame slots has its own part of the uniforms' upload
  buffer and of the shader-visible heap (the SRV tables of the passes that read the depth, with this frame's depth; the
  others are fixed). States: the back buffer from PRESENT to COPY_SOURCE and to PRESENT or COPY_SOURCE for the viewer's
  copy; A, B and the effects' textures tracked across frames and batched; the depth copy read as a shader resource and back
  to COPY_DEST. The last pass draws straight into the back buffer when it covers it whole without blending; mipmaps by a
  pixel-shader downsample per level. A chain for another size stays until the new one is ready, and old objects go when
  the fence passes their last frame; ResizeBuffers needs nothing. The effects run in every frame, so when the frame slot's
  last list has not run yet (the game three frames ahead), the hook waits for it before `Present`, counted in the log.
- Not yet: compute passes, 3D textures and the stencil (skipped and logged, as in the viewer); 16-bit HDR back buffers; a
  cache of chains by size, so going back to a size does not compile again (G19).

Checklist on Windows:
- [ ] A 32-bit D3D9 game (Alice: Madness Returns; its anti-aliasing off) launched with `spatialhub-dx-launch.exe --effects`:
      the launcher's log says `(32-bit) started with the hook`, the game's says `installed (32-bit, D3D9: yes...)`,
      `D3D9 device followed`, `the game's depth surface WxH ... is an INTZ texture` and `effects running in the game: ...
      (shader model 3, depth normal)`; DisplayDepth shows the game's depth.
- [ ] A D3D11 game with one effect set to «game» in its effects settings (`%APPDATA%\spatialhub\effects\<appid>.conf`) and
      the folder `%APPDATA%\spatialhub\reshade\Shaders`: launched with `--effects`, the log says `effects in the game: 1` and
      `effects running in the game: <name> (N passes)`, and the effect shows in the game's own window.
- [ ] Changing a slider value in the settings file changes the picture within a second, without a recompile in the log.
- [ ] A depth effect (MXAO, or DisplayDepth) shows the game's real depth, the right way round.
- [ ] A D3D12 game (Cyberpunk 2077) with one effect at «game», launched with `--effects`: `effects running in the game: ...
      (D3D12)`, the effect in the game's window, every 600 frames `effects: X ms a frame on the card`; a depth effect shows
      the depth the tracker picked; a resolution change in the game's menu rebuilds the chain at the new size with no crash;
      `effects: waited for the card` rare or absent; the D3D12 debug layer (if turned on) reports no state errors.

## Frame sources

`src/frame_source.h` is the seam between where a game's frames come from and Weft (`FgVideo::nuevoReal(src, ahora)`):
- **Hook** (`src/windows/dx/hook_source.cpp`): every presented frame exactly once with its present time on the machine's
  shared clock (QueryPerformanceCounter, which `steady_clock` also reads with MSVC); the image imported from the shared
  texture with the semaphore value to wait for (`Frame::acquireFromExternal`: the viewer acquires it from
  `VK_QUEUE_FAMILY_EXTERNAL`), or the host slots' pixels for the viewer's upload path.
- **Wgc**: Windows Graphics Capture when nothing is injected; Codex's `src/windows/capture.cpp` implements it as a
  `FrameSource` (stamped with WGC's `SystemRelativeTime` through `framesrc::wgcTimeNs`). Not written here.
- `framesrc::choose`: the hook when it is alive and the game is not on the anticheat list, WGC otherwise.
- `framesrc::PresentClock`: the game's interval as the median of present times, and each frame put on that grid (arrival
  jitter out, real hitches kept), for Weft's moments. `tools/test_frame_source.sh`: 22 checks.

## What is left, in order

1. The Windows CI run: fix what MSVC and clang-cl find in `src/windows/dx`, `efectos.cpp`, `fgvideo.cpp` and the tests.
2. Rodolfo's first run of the hook (checklist above): the logs say what each step found.
3. The viewer on Windows (M1, with Codex): `vkdev.cpp`'s Windows extensions, `profjuego.cpp`'s depth region on numbered
   sections, the hook source wired into the viewer's loop next to Codex's WGC source, `util.cpp` and `ajuste.cpp` into the
   core, `pngLoadRGBA` on WIC.
4. The neural host on Windows (M4): `plat::loadModule` and the five neural headers' system calls.
5. D3D12 in-game effects: written (`fx_runtime_d3d12.cpp`); its first run in a game is in the checklist above.
6. NGX hooks for DLSS-exact depth; D3D12 render passes; the cross-adapter heap if the host path is too slow.
7. D3D9: a SHARED path for D3D9Ex games (their shared handles, opened by the viewer as D3D11 KMT handles); plain D3D9 has
   no shared resources, so it stays on HOST.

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

### M5 — game depth and frames through our own DirectX hook

Written (see «M5 — our own DirectX hook» above for the design and the step-by-step checklist).

- [ ] A DX11 game and a DX12 game without anticheat: frames and depth reach the viewer and the game shows in 3D.
- [ ] The game on the 5080 and the monitor on the 4090 (or the reverse): the frames come through host memory.
- [ ] Effects routed to the game run in it (D3D11).
- [ ] A game on the anticheat list is left alone, and the hub says why.
- [ ] Later: a DLSS game with NGX hooks, its depth matching the DLSS output.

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
- **Claude** also wrote M5's DirectX hook (`src/windows/dx/`, 2026-12-13) and the frame-source seam
  (`src/frame_source.h`). **Codex**: the WGC source behind that seam, in `src/windows/capture.cpp`, is yours; the hook's
  files do not touch `src/windows/*` outside `dx/`.
- **Together**: the viewer's wiring of both sources (M1) and the Windows sessions with Rodolfo.
- This file is shared: each one updates the sections of its own milestones.
