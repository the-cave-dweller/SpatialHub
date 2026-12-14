# Windows port: master plan

Status (2026-12-14): **M0 in progress**; **M5, our own DirectX hook, written** on `claude/windows-dx-hook` (with
`claude/windows-plan`'s commits in it); the viewer's frame sources, the anticheat check and the depth network integrated on
`claude/windows-viewer` (see «The viewer branch» below). Linux is the published platform. This file is the plan for Windows: where the code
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
`-DSPATIALHUB_PLATFORM=windows`, builds and runs CTest. It publishes nothing until M7; since M5 it keeps `spatialhub-dx.dll`,
`dxgi.dll` and `spatialhub-dx-launch.exe` as a run artifact (`spatialhub-dx-msvc`, `spatialhub-dx-clang-cl`) for testing.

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
| `vkdev.cpp` | portable (M0 core): on Windows it enables `VK_KHR_external_memory_win32` and `VK_KHR_external_semaphore_win32` (and timeline semaphores, as on Linux) for the hook's and WGC's shared textures; the DMA-BUF import answers «not here» |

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
| `fx_runtime_d3d11.cpp` | the in-game ReShade FX runtime (below) |
| `inject.cpp`, `tools/windows/dx_launch.cpp` | the launcher: game started suspended, hook loaded by a remote `LoadLibraryW`, `SpatialHubDxInstall` run in a remote thread, game resumed; waits for the game and returns its exit code |
| `proxy_dxgi.cpp`, `dxgi_proxy.def` | the fallback `dxgi.dll` next to the game's executable: carries the whole hook; the factory functions are ours, every other export is a jump thunk to the system's `dxgi.dll` filled at load |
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

- The game carries an anticheat, by `anticheat::hookAllowed` (`capa/anticheat.h`, one pure C++ core shared with Linux; the
  launcher, the hook and the viewer all ask it): the launcher starts the game without the hook, and a hook that got in anyway
  (a proxy `dxgi.dll` copied by hand) stays inert. The viewer then takes the game through Windows Graphics Capture. What it
  looks at:
  - the game's files. Not only the executable's folder: under `steamapps\common\<installdir>` it is that whole folder, which
    covers Unreal's `<root>\<Project>\Binaries\Win64` with `EasyAntiCheat\` or `BattlEye\` at `<root>`. Outside Steam, the
    folder above the executable's `bin`/`x64`/`Win64`/`Binaries` folders, the executable's own, and (Unreal layout) the names
    directly inside the root, one level only, so a folder of games is not read as one game. Steam's install folder also comes
    from the appmanifest of the `SteamAppId` (Steam's path from the registry, `SPATIALHUB_STEAM` to name it by hand), through
    every library in `libraryfolders.vdf`;
  - VAC, from Steam's `appcache\appinfo.vdf` (category 8), by the `SteamAppId` or, for a game started by hand, by the appid of
    the install folder's appmanifest;
  - the Are We Anti-Cheat Yet catalog, the ids file `%LOCALAPPDATA%\spatialhub\anticheat-catalog.ids` that the viewer's
    `refreshCatalog` writes (`curl.exe` from System32): a listed game is refused too;
  - `SPATIALHUB_DX=0`, the force-capture lever: nothing is injected, whatever the game.
- 32-bit games (the hook is 64-bit; a 32-bit build is future work), `SPATIALHUB_DX=0`, a missing DLL.
- Not handled yet: games that run elevated (a non-elevated launcher cannot start them; their sections would not be
  writable by the viewer), Store/UWP games (AppContainer), D3D12 games that draw with render passes
  (`BeginRenderPass`, which bypasses `OMSetRenderTargets` and `ClearDepthStencilView`), multisampled depth, D3D10 and D3D9.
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

### Checklist on Windows (Rodolfo)

From the CI run's artifact (or a local build), with the 4090 driving the Odyssey:
- [ ] The "Build on Windows" run is green for MSVC and clang-cl, CTest included (`core-check`, `depth_pick`, `frame_source`,
      `shared_region`, `dx_share`, `effects_core`, and weft_test's no-card `weft_pacing`, `weft_route`, `weft_adaptive`,
      `weft_depthreader`).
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
- Not yet: compute passes, 3D textures and the stencil (skipped and logged, as in the viewer); 16-bit HDR back buffers;
  **D3D12**: `fx_runtime_d3d12.h` holds the interface and the plan (one root signature, a PSO per pass, ring-allocated
  descriptor heaps, the back buffer from PRESENT and back), not written.

Checklist on Windows:
- [ ] A D3D11 game with one effect set to «game» in its effects settings (`%APPDATA%\spatialhub\effects\<appid>.conf`) and
      the folder `%APPDATA%\spatialhub\reshade\Shaders`: launched with `--effects`, the log says `effects in the game: 1` and
      `effects running in the game: <name> (N passes)`, and the effect shows in the game's own window.
- [ ] Changing a slider value in the settings file changes the picture within a second, without a recompile in the log.
- [ ] A depth effect (MXAO, or DisplayDepth) shows the game's real depth, the right way round.

## Frame sources

`src/frame_source.h` is the seam between where a game's frames come from and Weft (`FgVideo::nuevoReal(src, ahora)`):
- **Hook** (`src/windows/dx/hook_source.cpp`): every presented frame exactly once with its present time on the machine's
  shared clock (QueryPerformanceCounter, which `steady_clock` also reads with MSVC); the image imported from the shared
  texture with the semaphore value to wait for (`Frame::acquireFromExternal`: the viewer acquires it from
  `VK_QUEUE_FAMILY_EXTERNAL`), or the host slots' pixels for the viewer's upload path.
- **Wgc** (`src/windows/capture.cpp`, `WgcFrameSource`): Windows Graphics Capture of a window or a monitor when nothing is
  injected, on a D3D11 device of its own on the viewer's card (LUID match). A capture thread copies the newest frame on the
  card into three `SHARED_NTHANDLE` textures and signals a shared D3D11 fence; the viewer imports them once per generation
  (D3D11_TEXTURE handles, dedicated allocations; the fence as a timeline semaphore) and gets the same `Frame` as from the
  hook (`acquireFromExternal`, the fence value to wait for, held until `release`). Stamped with WGC's `SystemRelativeTime`
  through `framesrc::wgcTimeNs` (in `Timing::presentNs`: when the desktop composed it). The session asks for no border, no
  cursor and a lowered `MinUpdateInterval` (Windows 11 24H2; before it WGC gives 60 frames a second at most); an HDR monitor
  is captured in FP16 scRGB (`hdr()`). With `Backend::Auto`, a window in exclusive fullscreen switches to DXGI Desktop
  Duplication of its monitor (only when that monitor is on the viewer's card) and back when it leaves.
  `wgc::excludeFromCapture()` keeps the viewer's window out (`WDA_EXCLUDEFROMCAPTURE`). The WGC loop is Codex's, from
  `codex/windows-native-candidate`'s `native_viewer.cpp`. `tools/test_capture_slots.sh`: the slot ring and stamp
  statistics, 39 checks. `spatialhub-wgc-probe` (`tools/windows/wgc_probe.cpp`) measures a capture: frames a second, the
  copy on the card, stamp jitter and the Vulkan import. Wired into the viewer's loop (below).
- `framesrc::choose`: the hook when it is alive and `anticheat::hookAllowed` lets it in, WGC otherwise.
- `framesrc::PresentClock`: the game's interval as the median of present times, and each frame put on that grid (arrival
  jitter out, real hitches kept), for Weft's moments.
- `framesrc::Intake` (branch `claude/windows-hook-frames`): what the viewer's loop holds. It keeps the hook asked, picks the
  hook or WGC with `choose` each turn, hands out each frame with a lease that gives it back to its source once the viewer's
  copy is done (no other frame of that source meanwhile), counts presents the source did not hand over and the
  present-to-pickup delay, and gives Weft each frame's moment: its present time on the game's grid, at the least recent
  distance from arrival, on the viewer's clock. `tools/test_frame_source.sh`: 260 checks.
- In the viewer (`vkview.cpp`, Windows only): the sources are opened for the game behind the viewer's window (its HWND's
  process: `dxhook::gamePidOfWindow`, `SPATIALHUB_DX_PID` for tests) and, while one gives frames, they replace the window's
  capture. `VkWeave::sourceFromFrame` copies a frame into the weaver's source on its queue: the submission waits for the
  frame's timeline value, the image is acquired from `VK_QUEUE_FAMILY_EXTERNAL` and given back around the copy, and the lease
  goes once the copy's fence passes. The hook hands out a frame only when its fence already reached the frame's value, so the
  viewer's queue never waits for the game's card. Host-memory frames (the game on the other card) go through the Linux
  direct frames' upload. `FgVideo` converts a source that is not 8-bit (A2B10G10R10, FP16) to RGBA8 with a blit on the way
  into Weft; 8-bit sources keep the copy. The game's depth is the hook's game's, paired with the frame by its number
  (`gamedepth::Reader::takeBySeq`: the frame's own slot, or the present before's, one frame late). A hook that cannot give
  frames (a format it does not copy, no path, shared textures not imported with no host path) is not alive, so WGC takes
  the game. Log tags: `[frames]`, `[hook]`. Whether the hook may be used is the same `anticheat::hookAllowed` the launcher and
  the hook ask (`src/windows/anticheat.cpp`: the game's executable from its process, its Steam appid once the viewer knows
  it, VAC, the catalog, and `SPATIALHUB_DX=0`), asked again only when the game or its appid changes; the log says
  `[frames] game process N: the hook is left out, <reason>`. The viewer's own window is kept out of captures
  (`wgc::excludeFromCapture`).
- Only testable in a game: the shared-texture import and its colours (Raji's r10g10b10a2 through the blit), the
  present-to-pickup delay and the pace in the `[frames]` line, depth paired by number (`[weft] ... the game's own depth`),
  and the host path with the game on the other card.

## Estimated depth: the network on Windows (M-C)

Branch `claude/windows-ort-depth`. The converter's network (`src/depth.cpp`, Depth Anything V2 Small) is the depth when the
hook has none (D3D9, MSAA or unknown depth formats, render passes, menus, the first presents) and the only depth under
anticheat, where only capture runs.

- **ONNX Runtime at run time**: `depth.cpp` loads `onnxruntime.dll` itself (`ORT_API_MANUAL_INIT`, `ortLoaded`), so nothing
  links against it and the program runs without it, as Linux without the library. Which one: `SPATIALHUB_ORT_DIR` (a
  folder); else, with NVIDIA's driver, a CUDA build the user puts in `onnxruntime-cuda\` beside the program (Microsoft ships
  CUDA and DirectML in separate builds); else the DirectML build beside the program. The log says which:
  `[conversor] ONNX Runtime 1.24.4 from ...`.
- **Providers**: CUDA when the loaded build brings it and nvcuda.dll sees a card; else DirectML (memory pattern off,
  sequential, as its provider asks); else the CPU (FP32 at 252, as on Linux). `ODYSSEYVK_PROVEEDOR=cuda|dml|cpu` forces one.
  MIGraphX and ROCm are Linux only. The card number is the engine's: DirectML's adapter in `IDXGIFactory::EnumAdapters`
  order, CUDA's ordinal.
- **What replaced Linux's pieces**: cards and free memory from DXGI (`QueryVideoMemoryInfo`: the budget left to this
  process) and CUDA's cards matched to DXGI by LUID through nvcuda.dll, where Linux reads libcuda and nvidia-smi; cuDNN's and
  CUDA's folders (`CUDNN_PATH`, `%ProgramFiles%\NVIDIA\CUDNN`, `CUDA_PATH\bin[\x64]`) first in the process `PATH`, where
  Linux preloads cuDNN with `RTLD_GLOBAL`; free RAM from `GlobalMemoryStatusEx`; UTF-8 model paths opened wide.
- **The network in its own process** (`net_process.h`): a `CreateProcessW` child of the same program with only its handles
  inherited (`PROC_THREAD_ATTRIBUTE_HANDLE_LIST`), a `SEC_RESERVE` section of 512 MiB committed as far as the worker needs
  (a section cannot grow as the memfd does), two events and a mailbox at the end of the header page for the socket's bytes.
  The worker ends when the viewer's process does. With DirectML there is no cuDNN in the process, so the reason for it on
  Linux (cuDNN beside `VK_NV_cuda_kernel_launch`) only applies with the CUDA build.
- **Build** (`cmake/platform-windows.cmake`): Microsoft's NuGet packages pinned by SHA-256 in `SPATIALHUB_DOWNLOAD_CACHE`:
  ONNX Runtime 1.24.4 with DirectML (the newest DirectML build; DirectML is in maintenance and the CUDA builds went on to
  1.32) and DirectML 1.15.4, with their licences. `onnxruntime.dll`, `onnxruntime_providers_shared.dll` and `DirectML.dll`
  go beside the program (so System32's older DirectML.dll is never the one loaded), the licences in `licences\`.
  `spatialhub_depth` = `depth.cpp` + `src/windows/util_depth.cpp` (util.cpp's functions it needs; models in
  `%LOCALAPPDATA%/spatialhub/models/`) + `src/windows/stubs/profjuego.cpp` (no game depth until profjuego.cpp reads the
  hook's region). Both go when util.cpp and profjuego.cpp join the core.
- **The model** is not shipped, as on Linux: Depth Anything V2 Small, Apache-2.0, from
  `huggingface.co/onnx-community/depth-anything-v2-small` (`onnx/model_fp16.onnx` as `depth_anything_v2_small_fp16.onnx`,
  or `onnx/model.onnx` as `depth_anything_v2_small.onnx`) into that folder.
- **Bench**: `spatialhub-depth-bench [--providers dml,cuda,cpu] [--runs N] [--gap MS] [--reopen] [--own-process]`, one
  `[bench] provider=... open_s=... net_ms_median=... map_ms_median=... maps_per_s=...` line per provider; `--list` prints the
  providers and each one's cards. CTest checks that ONNX Runtime loads and brings DirectML; the CI job runs the model on
  the runner's CPU and uploads the bench (`spatialhub-depth-bench-msvc`).

Checklist (the Guesthouse VM for the first three, Rodolfo's PC for the numbers that count):
- [ ] `spatialhub-depth-bench --list`: DirectML lists the 4090 with its free memory.
- [ ] `spatialhub-depth-bench --providers dml --reopen` with the FP16 and the FP32 model: `open_s` the first time ever (the
      old port saw up to 105 s) and `reopen_s`; ms per map against the old port's DirectML 1.17 (4090: 9.0 FP16, 12.3 FP32).
- [ ] The same with `--own-process`: `own_process=yes`, the same ms, and no `spatialhub-depth-bench` left after it ends.
- [ ] `--gap 160` (the viewer's 6 maps a second), idle and with Raji running: ms per map and maps per second.
- [ ] With a CUDA build (ONNX Runtime 1.32 GPU, cuDNN 9) in `onnxruntime-cuda\`: `--providers cuda,dml` side by side.

## The viewer branch (`claude/windows-viewer`, 2026-12-14)

`claude/windows-viewer` is `claude/windows-dx-hook` at `463e5f5` with four branches merged in order. What each added:

| Branch | What it added |
|---|---|
| `claude/windows-anticheat` (M-A) | One pure C++ check, `anticheat::hookAllowed` (`capa/anticheat.h`), asked by the launcher, the hook and the viewer: the game's files (whole Steam install folder, or the Unreal and `bin\x64` roots above the executable), VAC, the Are We Anti-Cheat Yet catalog, `SPATIALHUB_DX=0`. Steam's folder from the registry (`src/windows/anticheat_env.h`); `src/windows/anticheat.cpp` implements `src/anticheat.h`. CTest `anticheat` (54 checks) |
| `claude/windows-ort-depth` (M-C) | `depth.cpp` on Windows with ONNX Runtime 1.24.4 + DirectML 1.15.4 loaded at run time (CUDA build optional), the net-worker on a section and events, `spatialhub-depth-bench`; CTest `depth_ort`; the CI runs the FP16 model on the CPU |
| `claude/windows-wgc` (M-B) | `wgc::WgcFrameSource` (`src/windows/capture.cpp`): WGC, or Desktop Duplication for exclusive fullscreen, copied into shared textures and a fence, imported into Vulkan; `spatialhub-wgc-probe`; CTest `capture_slots` |
| `claude/windows-hook-frames` (W1, W3 step 1) | `vkdev.cpp`'s Win32 external memory and semaphores; `framesrc::Intake`; `VkWeave::sourceFromFrame` (timeline wait, external acquire and release); the blit for 10-bit and FP16 sources into Weft; `gamedepth::Reader::takeBySeq`; the viewer's wiring; `weft_test` without a card, CTests `weft_pacing`, `weft_route`, `weft_adaptive`, `weft_depthreader` |

**What is wired** (in `vkview.cpp`, which is not compiled on Windows yet): for the game behind the viewer's window, the hook's
region and a WGC capture of the window are opened; each turn `framesrc::choose` takes the hook when it is alive and
`anticheat::hookAllowed` allows it, WGC otherwise, and the window's capture when neither gives frames. The verdict is asked
when the game or its appid changes, with the executable from the game's process. Frames go into the weave and Weft with
their present times; the depth's owner is the hook's game, paired by frame number. The viewer's window is excluded from
captures. CTest on Windows: `core-check`, `depth_pick`, `frame_source`, `shared_region`, `dx_share`, `effects_core`,
`anticheat`, `depth_ort`, `weft_pacing`, `weft_route`, `weft_adaptive`, `weft_depthreader`, `capture_slots`.

**What is not wired, or not written:**
- ~~The viewer does not link on Windows (M1).~~ It does on `claude/windows-viewer-m1`: see «The viewer on Windows (M1)» below.
- **The depth network is not called by the viewer on Windows**, and the hook-to-model switch (M-E: the validator and the
  diagnostics) is not written. The model has no downloader on Windows (`preferencias.cpp` not ported).
- ~~**Presenter (W2)**~~: written on `claude/windows-presenter`, see «The DXGI presenter (W2)» below. Not yet run on a card.
- **W3 steps 2-3**: the hook's reduced depth in the shared slot and the fence-driven drain. HDR sources are clipped to 8 bits
  until Weft has an FP16 variant.
- ~~**UI and panel (M8)**~~: `spatialhub-panel` builds on `claude/windows-ui` (see «The hub and panel on Windows (M8)» below); still left: tray, toasts, shortcuts; Native depth greyed out
  with `Verdict.reason` under anticheat.
- **Service (M7)**: `spatialhub service` from the HKCU `Run` key, single instance.
- **Installer and update (M7)**: Inno Setup, the release assets, `spatialhub update`. The CI artifact does not carry
  `spatialhub-wgc-probe.exe` yet (`windows.yml` is being changed on `claude/windows-dx-hook`).
- **Game runs**: nothing of this branch has run in a game. The VM checks: the shared-texture import and colours (Raji's
  r10g10b10a2 through the blit), the GENERAL-layout assumption for the external acquire, the `[frames]` line's pace and
  delay, depth by number, WGC with `SPATIALHUB_DX=0` against the hook, `wgc_probe`, the anticheat verdict on a real Unreal EAC
  game and a VAC game, DirectML in `spatialhub-depth-bench`.
- **To merge later**: `claude/windows-dx-hook` went on with the D3D9 hook and the 32-bit helper (three commits after
  `463e5f5`, and uncommitted work); `inject.cpp`, `common.cpp`, `cmake/platform-windows.cmake` and `windows.yml` will need a
  small merge. `dxgi_hook.cpp` still logs «the game's folder carries X» for a VAC or catalog verdict.

## The viewer on Windows (M1, `claude/windows-viewer-m1`, 2026-12-14)

`spatialhub.exe` is the Linux viewer (`vkview.cpp` and what it links: `vkweave`, `vkui`, `session`, `panel`, `util`,
`ajuste`, `profjuego`, `neural_stage`, `integraciones`, `stores`, `accounts`, `mako`, `video_previews`, `calib`, `monitor`,
`capasajenas`, `weave`'s `lensCorner`, and the core) built by MSVC and clang-cl, with GLFW, FreeType and the Vulkan loader from
vcpkg. Its entry is `src/windows/viewer_main.cpp`: `--version`, `self-check`, `test [options]`, `capture3d --uuid HWND
[options]` and `net-worker`; the options are Linux's, from `src/viewer_flags.h` (moved unchanged out of `main.cpp`).

How the common files build there:
- `src/windows/posix_compat.h`, force-included in the core and the viewer: the POSIX names with a plain Windows equivalent
  (`getpid`, `unlink`, `access` modes, `setenv`, `usleep`, `localtime_r`, `mkstemp`, `stat` with `st_mtim`, `readdir`, `kill`
  for liveness and ending, `popen`, a monotonic `clock_gettime` on QPC, a named mutex for `flock` on a folder) and two fixes:
  glibc's `"e"` in `fopen` modes, which stops a process under the Microsoft C runtime, is dropped; `rename` replaces its target as
  POSIX's does. `src/windows/posix_include` has `unistd.h` and `dirent.h` stand-ins. It is the temporary shim of «Existing Windows
  work»: it shrinks as the files go behind interfaces. Fork and exec, signals, shared memory, sockets and `/proc` have `_WIN32`
  branches at their callers (MAKO, gamescope, the stores' tools, vkDaedalus, the FG counter and the Linux direct frames answer
  «not here»).
- Folders: settings in `%APPDATA%\spatialhub` (`config_dir.h`), state in `%LOCALAPPDATA%\spatialhub\odysseyvk`, models in
  `%LOCALAPPDATA%\spatialhub\models`; `plat::prepareEnvironment` sets `XDG_CONFIG_HOME`, `XDG_STATE_HOME`, `XDG_DATA_HOME` and
  `HOME` when they are not, so the headers that follow them land there. `spatialhub.manifest`: UTF-8 code page, per-monitor DPI.
- `headshare.h` on named sections: `Local\spatialhub-head` (and `-source`, `-angles`) from the camera's owner in the session,
  `Global\spatialhub-head` from a session-0 service (the VM bridge, readable by every user); readers take Global first, then
  Local. `profjuego.cpp` and `depth_memory.h` read the hook's numbered depth sections.
- `plat::loadModule`/`moduleSymbol`/`freeModule` (nvml.dll, the neural plugin's module); PNG through WIC (`src/windows/png_wic.cpp`);
  `VirtualInput` through `SendInput`; `src/linux/atajos.cpp` without D-Bus (the shortcut table and serve.conf's keys).
- CTest: `viewer_version`, `viewer_self_check` (folders written and replaced, the head's section round trip, depth sections,
  Vulkan and GLFW as the runner has them), `headshare` (a writer process and a reader on the named sections). Green with MSVC
  and clang-cl on the runner (run 49286145429), where there is no Vulkan driver: the self-check says so without failing.

Not working on Windows yet: the lens board (`src/windows/stubs/lens.cpp`; the COM-port I/O of the old `windows-port/src/lens.cpp`
waits for the SR+ protocol to leave `src/posix/lens.cpp`), the scaler, the monitor's modes (`Panel::available()` says no),
controllers, global shortcuts, MPRIS, the settings panel and hub (M8), video previews (ffmpeg through a pipe), Steam's running
games for «close and apply», head tracking (OpenCV, the cameras), the neural plugin's Windows module name (M4), and nothing of
it has run on a card: only CI builds it. (The DXGI presenter is W2, below.)

## The DXGI presenter (W2, `claude/windows-presenter`, 2026-12-14)

Design: «Weft on Windows», section 3 (side-session notes). The viewer still draws everything with Vulkan (weave, effects,
neural pass, interface, HUD and pill), but into textures it shares with a D3D11 device on the same card, and D3D11 presents
them through our own flip-model swapchain. Vulkan's swapchain stays behind `SPATIALHUB_PRESENTER=vulkan` for the A/B.

| Piece | Where | What it does |
|---|---|---|
| Arithmetic | `src/present_pacing.h` (portable) | `callFor` (FIFO and just in time = `Present(1)` behind the waitable object; Mailbox = `Present(0)` without tearing; tearing only flat, never while weaving), `Ring` (fence values), `Ledger` (our present ids against `GetLastPresentCount`, settled by `GetFrameStatistics`: done, and shown at which vblank's QPC time), `RefreshClock` (the panel's rate from the vblank count; variable refresh shows), `SleepPlan` (timer part and spun part), `exactHz`, `overlayStyle` |
| Presenter | `src/windows/present_dxgi.{h,cpp}` | D3D11 device on the Vulkan device's LUID; a ring of 3 `SHARED_NTHANDLE` B8G8R8A8 textures imported into Vulkan; one shared `ID3D11Fence` imported as a timeline semaphore (Vulkan signals frame N, D3D11 waits for N on the card, copies the texture into the back buffer, signals its own copy fence, presents); `FLIP_DISCARD`, 3 buffers (a real Mailbox), `FRAME_LATENCY_WAITABLE_OBJECT`, `SetMaximumFrameLatency(1)`, `MakeWindowAssociation(NO_ALT_ENTER)`; `SetGPUThreadPriority(7)`; GPU timestamps of the copy; a `[dxgi]` line every 10 s; resize by `ResizeBuffers` (a new swapchain if refused) and a lost device made again |
| Window | `present_dxgi.cpp`, `styleWindow` | when the viewer covers a monitor: borderless popup, topmost, out of the taskbar, **layered and opaque** (`SetLayeredWindowAttributes(255)`: the game or browser under it keeps painting), `WDA_EXCLUDEFROMCAPTURE`; click-through (`WS_EX_TRANSPARENT` + `NOACTIVATE`) only with `SPATIALHUB_DXGI_CLICK_THROUGH=1` or `setClickThrough`, since the viewer takes its input today; a swapchain refused on the layered window makes it opaque and tries again |
| Timer | `presentdxgi::preciseSleep` | `CREATE_WAITABLE_TIMER_HIGH_RESOLUTION` plus a spin learned from the timer's lateness (0.1 to 2 ms); `timeBeginPeriod(1)` for the process's other sleeps while the presenter is open |
| Refresh | `presentdxgi::exactRefreshHz` | `QueryDisplayConfig`'s rational `vSyncFreq` for GLFW's adapter name, when it is within a hertz of GLFW's whole number |
| GPU class | `presentdxgi::raiseGpuPriority` | the old port's `gpuprio.h`: `D3DKMTSetProcessSchedulingPriorityClass` real time (high if refused; `SPATIALHUB_GPU_PRIORITY` = `normal`, `high` or `realtime`), then `ODYSSEYVK_PRIORIDAD=realtime` so `vkdev.cpp` asks for the real-time queue |

Hook points (nothing else of the viewer changed): `VkWeave` takes the presenter's ring in place of the swapchain images
(`createSwapchain`, `destroySwapchain`, `frame`'s acquire, the two barriers as queue-family transfers with
`VK_QUEUE_FAMILY_EXTERNAL`, the submit's timeline signal, the present), and answers `waitPresented`/`presentDone` from the
statistics, so `JustInTime` and `LockWatch` (`fg_pacing.h`) are fed as on Linux; `presentedAgo()` gives JIT the vblank's exact
time. `vkview.cpp`: the presenter made after the window, the GPU class before the device, the JIT sleep and the idle nap on
the high-resolution timer, and the exact refresh in `g_hzPanel`. A presenter that cannot start falls back to Vulkan's
swapchain with a `[dxgi]` line; once it has presented, a failure remakes it (or ends, as Vulkan's swapchain would). HDR10
stays SDR on this path until Weft's FP16 variant (W7: an FP16 ring and `SetColorSpace1`).

Tests: `present_pacing` (`tools/test_present_pacing.cpp`; also `tools/test_present_pacing.sh` on Linux, 168 checks): the
arithmetic, and a made-up 165 Hz DXGI screen whose statistics feed `JustInTime` (it settles with lag 0, a late start of about
2 ms, a new picture at every refresh, no misses; a slow copy makes it miss and grow its margin; work over a refresh stands it
down) and `LockWatch` (two grid points a refresh in Mailbox: it learns the later class). `present_check`
(`spatialhub-present-check`, WARP on the runner): the presenter driven by D3D11 alone, FIFO then Mailbox, a resize, a lost
device; the fence handshake never stalls and only grows; the timer's lateness, each monitor's exact refresh, the statistics.
By hand in the VM: `spatialhub-present-check --frames 2000`.

The viewer and the check build into `build\viewer\<config>`, not `build\<config>`: there the hook's proxies (`dxgi.dll`,
`d3d9.dll`) sit, and Windows loads a `dxgi.dll` beside the program before the system's, so the viewer's own D3D11 devices
(presenter, WGC) went through our hook. The clang-cl proxy also crashed there in `D3D11CreateDevice` (an execute fault in its
`.shthk` thunk section; the MSVC proxy passed). `spatialhub-panel` joins them there (`claude/windows-viewer-2`): the viewer
starts it from its own folder, and the Vulkan loader opens `dxgi.dll` too. The hook's launcher and `spatialhub-dx.dll` build
there as well (`spatialhub-dx32.dll` and `spatialhub-dx-inject32.exe` into `build32\viewer\<config>`): Integraciones writes the
launcher's path from the running program's folder into Steam's line, and leaves the launcher out (with an `[integraciones]`
line) when it is not there. Only the proxies stay in `build\<config>`. `spatialhub-wgc-probe`, `spatialhub-dx-readcheck` and
`spatialhub-depth-bench` still sit beside the proxies.

Checklist (VM: functional only; the rest needs his real Windows):
- [ ] VM: `spatialhub capture3d` or `test` logs `[dxgi] the viewer draws into 3 shared textures` and presents; `[dxgi]` lines every
      10 s with no stalls, the copy's GPU time (about 0.1 ms at 4K expected), statistics answering or not, the timer's lateness.
- [ ] VM: resizing and minimising the viewer's window, and `SPATIALHUB_PRESENTER=vulkan` against the default.
- [ ] Real: PresentMon's PresentMode (Hardware Independent Flip or Composed) for {opaque (`SPATIALHUB_DXGI_LAYERED=0`), layered,
      layered + click-through} × {game covered on the same monitor, game on the other one}, on the 4090/Odyssey and 5080/CRT;
      whether the covered game keeps its frame rate.
- [ ] Real: Weft x2/x4 with just in time, FIFO and Mailbox on both monitors (`[weft] just in time` lines: lag, misses); the
      real-time class covering the D3D11 contexts (the `[gpu]` line).

## The hub and panel on Windows (M8, `claude/windows-ui`, 2026-12-14)

`spatialhub-panel.exe` is Linux's panel: `panel_main.cpp`, `panel_ajustes.cpp`, `preferencias.cpp` and the hub's drawing in `vkui.cpp`,
with the same pages, the Games library, the controller's wheel (`--pad-wheel`) and the same Spanish strings. The pill and the HUD were
already the viewer's (M1); the viewer now starts the panel beside itself (`abrirPanelDeAjustes`). What is Windows' own:

| Seam | Windows | Where |
|---|---|---|
| `overlay.h` (card, wheel, panel, veil) | layered, topmost, non-activating windows; the Hud paints on the processor into a premultiplied bitmap given to `UpdateLayeredWindowIndirect`, only the part that changed; transparent pixels let the mouse through; the veil is a whole-monitor window at an opacity of 1/255 (its clicks are `kClicFuera`). The panel's pointer (tabs, tiles and cards dragged, sliders, the list's bar, the letters, the window moved and resized) follows `linux/overlay.cpp` step for step; keys are named as xkb names them, with what they type | `src/windows/overlay.cpp` |
| `wm.h` (windows) | `EnumWindows`: process, title, place, states; the id is the handle as a number (`capture3d --uuid`); a Steam game is `steam_app_<appid>` (its executable under a library's `steamapps\common\<installdir>`), so per-game settings are found by the same id as under Proton; `excludeOwnFromCapture` is `WDA_EXCLUDEFROMCAPTURE` | `src/windows/wm.cpp` |
| monitors (`pantallas::lista`) | `QueryDisplayConfig`'s active paths: the GDI name as the connector (`DISPLAY1`), the friendly name, place, size, refresh, DPI, and the EDID from the monitor's device key, so per-monitor settings keep their EDID keys | `src/windows/displays.cpp` |
| `gamepad.h` | XInput's four slots, Guide through `XInputGetStateEx` (ordinal 100); the same `Edges`, stick directions, trigger hysteresis, bindings and A/B swap; no exclusive mode on Windows, so `grab` is only noted | `src/windows/gamepad.cpp`, `src/xinput_pad.h` |
| Steam's library | the registry's Steam folder, `libraryfolders.vdf`, the appmanifests, the covers in `appcache\librarycache` (folder per game, hash folders, the older flat `<appid>_library_600x900.jpg`), and the games added by hand (`userdata\<user>\config\shortcuts.vdf`, binary) with their grid covers, listed by the 64-bit id Steam starts them with. The parser is shared with Linux (`juegosSteam`); covers decode through WIC | `src/game_library.h`, `src/windows/game_library.cpp` |
| launching | `steam://rungameid/<id>` through the shell; a game whose settings want what the hook brings (its own depth, effects in the game, Weft) gets `"…\spatialhub-dx-launch.exe" [--effects] %command%` in its Steam launch options (Windows' Steam takes no `NAME=value` words), and the launcher asks `anticheat::hookAllowed` itself. Integraciones finds Steam's folder in the registry and Steam running as `steam.exe` | `src/integraciones.cpp`, `src/dx_launch_line.h` |
| panel requests (close, wake, toggle) | named events of the session instead of SIGTERM, SIGUSR1, SIGUSR2 | `src/panel_ajustes.cpp`, `plataforma.h` |
| helpers (curl, the extractor) | `posix_spawn`/`waitpid` in the POSIX shim (`CreateProcessW`) | `src/windows/posix_compat.*` |
| Plasma's features (video wallpapers, screen savers, lock screen, KWin's keyboard), the service manager, the webcam list | «not here»: the hub greys or leaves them out, as on a Linux desktop without KDE | `src/windows/stubs/` |

A GUI program (no console window): started from the desktop, its output goes to `%LOCALAPPDATA%\spatialhub\odysseyvk\panel.log`.

### Roles

`role = auto | viewer | provider | off` in `serve.conf`, `SPATIALHUB_ROLE` over it (`src/vm_role.h`, the coexistence design). `viewer` is
everything, as on Linux (bare-metal Windows runs camera tracking, depth, Weft, effects and the weave itself); `provider` is the game's side
for a Linux SpatialHub that shows the VM's screen: no interface, no presenter, no capture, lens/scaler/camera closed, the hook and its
anticheat check on; `off` is nothing. `auto` gives provider only for a detected virtual machine: another hypervisor's vendor (also KVM
behind Hyper-V's enlightenments, CPUID 0x40000100), a virtual machine's firmware strings, or Guesthouse's guest agent. Windows' own
hypervisor (memory integrity) and a machine with only remote displays stay viewer. `spatialhub-panel role` prints the decision and why;
the panel exits without an interface in provider and off. The viewer has the same gate since `claude/windows-viewer-2`
(`spatialhub role`; `test` and `capture3d` open no presenter, capture or window outside viewer). The VM-specific interface (the Linux hub talking to the guest) is not written: its design is separate.

### Tests

CTest on Windows (and the same `tools/test_*.sh` on Linux, without a display): `game_library` (fixtures in
`tools/fixtures/steam_library`, the binary `shortcuts.vdf` built by the test), `vm_role` (every case, plus what the runner is detected
as, printed), `xinput_pad`, `dx_launch_line`; and `panel_version`, `panel_role`, `panel_games` (the whole panel on the Games tab over the
fixtures' Steam, painted and dumped to a PNG by its script, then closed).

### Not working on Windows yet

The covers at rest and the controller's carousel in Juegos (their layer: the panel stays as it is), the desktop's depth beam, the pad
window frame, the compositor's blur and appearance (the panel animates by repainting); the tray icon, toasts, global shortcuts
(`RegisterHotKey`), media keys; non-XInput controllers (GameInput or SDL); webcams and head tracking; the other stores (Heroic, Lutris
and Faugus are Linux's; Epic, GOG and EA manifests on Windows are not read yet); `spatialhub report capture`, `headstream`, the HDR screen
test and plugin updates (Linux's CLI); and none of it has run on a display: only CI builds it.

## Viewer, presenter and panel together (`claude/windows-viewer-2`, 2026-12-14)

`claude/windows-viewer-2` is `claude/windows-viewer-m1` (27ac834) with `claude/windows-presenter` (W2, 1c0e596) and
`claude/windows-ui` (M8, 1aefa88) merged in that order. Git joined them on its own: both touched `cmake/platform-windows.cmake`,
`src/vkview.cpp` and this file in different places. On top of the merges:
- `spatialhub-panel.exe` builds into `build\viewer\<config>` beside `spatialhub.exe`. The viewer starts the panel from its own
  folder, and the panel stays away from the hook's proxies.
- The viewer has the panel's role gate: `spatialhub role` prints the decision, and `test`/`capture3d` exit without a window in
  provider or off. To run the viewer inside the Guesthouse VM, where `auto` gives provider, set `SPATIALHUB_ROLE=viewer`. CTest
  `viewer_role`.

**What works (CI only: MSVC and clang-cl build it, CTest passes on the runner; nothing has run on a card or a display):**
- `spatialhub.exe` (viewer) links with the DXGI flip-model presenter, its pacing (`JustInTime`, `LockWatch` from
  `GetFrameStatistics`), the high-resolution timer, the exact refresh and the real-time GPU class. The game's frames come from
  the hook or WGC, and the role gate decides whether the viewer runs.
- `spatialhub-panel.exe`: the Linux hub and settings panel on layered overlay windows, XInput controllers, Steam's library and
  launch lines, real monitors with EDIDs, and the role gate.
- The hook (x64 and x86 proxies, the launcher), the depth network's bench, the WGC probe.

**What is left:**
1. **Runs in the Guesthouse VM** (functional only: virtual GPU and display). The viewer with `SPATIALHUB_ROLE=viewer`:
   `test` and `capture3d` on a game through the presenter (the W2 checklist). The panel opened from the viewer, with its
   pages, the Games tab and a controller. A game through the hook with the viewer showing it, and the anticheat verdicts.
   `spatialhub-present-check --frames 2000`.
2. **Merge with `claude/windows-dx-hook`'s D3D9 and 32-bit work.** That work is still uncommitted in its own worktree. The
   merge touches `inject.cpp`, `common.cpp`, `cmake/platform-windows.cmake` and `windows.yml`. The clang-cl `dxgi.dll` proxy
   crash (its `.shthk` section is not executable) is that branch's to fix.
3. **Service and installer (M7).** `spatialhub service` from the HKCU `Run` key, single instance, starting the viewer and the
   panel. Inno Setup lays out `spatialhub.exe`, `spatialhub-panel.exe` and the hook's files (the proxies in their own folder,
   never beside the programs). `spatialhub update`. The CI artifact must carry the viewer, the panel and their DLLs from
   `build\viewer\Release`. `windows.yml` waits for the dx-hook merge.
4. **The VM-specific interface** (the Linux hub talking to the guest in provider). Its design is still being written. Until it
   is ready, the panel code stays shared and nothing VM-only is added.
5. **On Rodolfo's real Windows** (4090/Odyssey, 5080/CRT): the PresentMon matrix of W2, Weft with just in time, the lens board
   and scaler, head tracking (camera), HDR through Weft's FP16 variant (W7), and the M8 items still missing (tray, toasts,
   global shortcuts, media keys, other stores).
6. Later: the neural host (M4), D3D12 in-game effects, NGX hooks for DLSS-exact depth, the cross-adapter heap if the host path
   is too slow.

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
- [ ] A game on the anticheat list is left alone, and the hub says why. Core and Windows layouts: `prueba_anticheat` (CTest
      `anticheat`, and `g++ -std=c++17 -Icapa tools/prueba_anticheat.cpp` on Linux). In the VM (M-A): point the launcher at an Unreal
      layout with `EasyAntiCheat\` at the root and confirm "without the hook"; then `SPATIALHUB_DX=0` on any game.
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
- [ ] Juegos lists the Steam games of every library and the games added to Steam by hand, with their covers; a cover starts its game
      through Steam, and a game with its own depth on gets the hook's launcher in its Steam launch options.
- [ ] The Odyssey and the CRT show in the panel's monitor chips with their names; per-monitor settings keep their place.
- [ ] In the Guesthouse VM, `spatialhub-panel role` says `provider (auto)` and the panel does not open; on bare metal, `viewer`.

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
