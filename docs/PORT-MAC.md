# Porting to macOS: the map

Status: **prepared, nothing written** (v1.18). The program is still Linux only. This guide goes with
[PORT-WINDOWS.md](PORT-WINDOWS.md), which explains how the code is split, and with [PLATFORMS.md](PLATFORMS.md), how the variants
are kept together; here goes what is different on macOS.

## The difference with Windows: macOS is POSIX

Launching processes, files, the serial port and the user's paths work the same as on Linux. That is why there is a third folder:

| Where | What it is | Lines |
|---|---|---|
| `src/posix/` | What Linux and macOS share: the lens's protocol over its serial port (`lens.cpp`) and launching a loose program (`plataforma.cpp`) | 277 |
| `src/linux/` | What is Linux's only (12 files) | 5,033 |
| `src/mac/` | It does not exist yet: the same names as `src/linux` | — |

On macOS `CMakeLists.txt` stops saying what is missing. Windows does not use `src/posix`: there `lens` and `plataforma` go whole.

## What each piece would be on macOS

| Interface | On Linux | On macOS | Difficulty |
|---|---|---|---|
| `plataforma.h` | `/proc`, `xdg-open` | `_NSGetExecutablePath`, `open`, `libproc` (`proc_name`); `lanzarSuelto` already serves | low |
| `lens.h` (finding the port) | `/sys/class/tty` | walk IOKit by VID/PID up to `/dev/cu.usbmodem*`; the rest already serves | low |
| `notify.h`, `bandeja.h` | D-Bus | `UNUserNotificationCenter`, `NSStatusItem` | low |
| `atajos.h` | KGlobalAccel | `RegisterEventHotKey` (Carbon) | low |
| `overlay.h` | wlr-layer-shell | an `NSPanel` that does not activate, at a high window level | medium |
| `capture.h` | PipeWire | ScreenCaptureKit (macOS 12.3 or later); it delivers `IOSurface`, which goes into Vulkan through `VK_EXT_metal_objects` | medium |
| `wm.h` | KWin's protocol | the Accessibility API (`AXUIElement`) and `CGWindowList` | medium: not everything KWin does is possible |
| `mpris.h` | MPRIS | there is no public API to command another program's player; what is left is simulating the pause key | medium |
| `camera.h` | V4L2 | AVFoundation | medium |
| `ircam.h` | UVC extension controls | no public API: USB control requests through IOKit | high, not measured |
| `scaler.h` | SCSI command (`SG_IO`) | no direct equivalent: IOKit (`SCSITaskUserClient`) and, if the system already took the device as a disk, it may not allow it | high, not measured |

All of that is Objective-C++ (`.mm`) except `plataforma` and `lens_puerto`.

## What the common code takes for granted and does not exist on macOS

Counted on 28 Nov in `src/*.cpp` and `src/*.h` (outside the platform folders). It is what has to go through `plataforma.h` or
through an interface before it compiles on macOS; it is the same step 2 as in the Windows guide:

| What | Where it appears |
|---|---|
| `/proc` (processes, their variables, their memory) | 16 files: `main.cpp` 5, `vkview.cpp` 3, `util.cpp` 3, `capasajenas.cpp` 3 and others |
| `/sys` (cards, screens and their EDID, USB) | 9 files: `util.cpp` 5, `pantallas.h` 3, `puerto3d.h` 3 and others |
| D-Bus (`sd-bus`) | `preferencias.cpp` 13 (clipboard and portals), `bususuario.h` |
| Wayland directly | `vkview.cpp` 24, `main.cpp` 10 |
| `systemctl` and `pkexec` | `main.cpp` 17 (the service, installing, going back a version) |
| `fopen` with glibc's `e` | 42 times in 14 files: to be checked whether macOS's libc admits it |

What does serve as it is: `fork`/`exec`/`waitpid`, POSIX files and the paths under the user's folder.

## Vulkan on macOS

There is no native Vulkan: it goes on Metal with MoltenVK.

- The program asks for Vulkan 1.3. Recent versions of MoltenVK say they cover it. The equivalent of the Linux diagnostic `spatialhub ctl vkprobe` has yet to be measured here.
- Extensions it uses that do not exist on macOS: `VK_EXT_external_memory_dma_buf`, `VK_EXT_image_drm_format_modifier`,
  `VK_KHR_external_memory_fd`, `VK_KHR_external_semaphore_fd`, `VK_EXT_pci_bus_info`. They are the capture's and those for choosing
  a card: the capture comes in another way (above) and choosing a card is superfluous on a Mac.
- Its own shaders are fragment (4) and vertex (3) ones: there is no geometry shader, which is what MoltenVK does not have.

## What macOS asks for and Linux does not

- **Permissions**: recording the screen (capture), Accessibility (windows) and, depending on how they are made, the shortcuts. They
  are granted to a signed application: the program has to go as an `.app`.
- **The service**: a `launchd` agent instead of systemd.

## What makes no sense or is not known

- **The monitor's 3D**: Samsung only gives a program for Windows. The lens is a serial port and should answer; the scaler's 3D mode
  and the infrared camera are the two points of the table not measured. Nobody has checked that the monitor goes into 3D from a Mac.
- **Games**: on macOS there is no Proton, gamescope or MAKO, and the DLSS depth layer has nowhere to hook. What is left that makes
  sense is **ShaderHub** (shaders over a window) and the 3D of videos and of conversion.

## Where it can be tested

| Where | Good for | Not good for |
|---|---|---|
| A macOS virtual machine on a PC | compiling, the tests without a card, the panel painted on the CPU | the viewer: without acceleration there is no Metal and MoltenVK does not start; the monitor's devices |
| GitHub Actions' macOS machines (they are real Macs; free in a public repository) | compiling and the tests on every push | anything with a screen; whether they give Metal is **not measured** |
| A real Mac | all of ShaderHub | 3D, if the monitor is not connected to it |

Two notices about the virtual machine on a PC:

- macOS's licence only allows installing and virtualising it on Apple computers.
- There is a community project (`qemux/qemu-macos`, with “Reims”) that says it gives a guest macOS acceleration over the host's
  Vulkan. **Not tested**; if it worked, it would change the first row.

## Order proposed

1. (done) `src/posix` with what is shared, and CMake that tells macOS apart.
2. Windows' step 2: take through `plataforma.h` what is in the table above. It serves both ports.
3. `src/mac/plataforma.cpp` and `lens_puerto.cpp`, and the tests without a card compiling on a macOS machine.
4. `capture`, `overlay` and `wm` for ShaderHub: it needs a Mac with Metal.
5. 3D, only if someone with the monitor and a Mac measures `scaler` and `ircam`.
