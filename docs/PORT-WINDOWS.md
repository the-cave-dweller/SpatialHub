# Porting to Windows: the map

Status: **first step done** (v1.18). What is published is Linux only; the part that talks to the desktop and to the devices is apart
and counted, so that a port knows what it has to write. There is a Windows variant that runs on one PC, not published: how it and
the others are kept together is in [PLATFORMS.md](PLATFORMS.md).

## How the code is split

| Where | What it is | For another platform |
|---|---|---|
| the platform's `src/*.h` | The interfaces: `wm.h`, `capture.h`, `overlay.h`, `atajos.h`, `notify.h`, `bandeja.h`, `mpris.h`, `camera.h`, `lens.h`, `scaler.h`, `ircam.h`, `plataforma.h` | They stay as they are: they are the contract |
| `src/linux/` | Their Linux implementations (12 files) | A sibling folder (`src/windows/`) with the same names |
| `src/posix/` | What Linux shares with macOS: almost all of the lens, and launching programs ([PORT-MAC.md](PORT-MAC.md)) | No use on Windows: there `lens` and `plataforma` go whole |
| The rest of `src/` | Common code | Part of it does not touch the system; part still calls it on its own (below) |

`CMakeLists.txt` chooses the folder with `PLAT` and, outside Linux, stops saying which implementations are missing.

## What each piece does and what it would be on Windows

| Interface | On Linux (`src/linux`) | On Windows |
|---|---|---|
| `wm.h` — the windows: which one is fullscreen, activating it, sending it below, to another output | KWin's window protocol (Wayland) | `EnumWindows`, `SetWindowPos`, `SetForegroundWindow`, focus hooks |
| `overlay.h` — the card, the panel and the veil on top of everything, without taking the focus | wlr-layer-shell | a `WS_EX_LAYERED \| WS_EX_TOPMOST \| WS_EX_NOACTIVATE` window |
| `capture.h` — a window's frames | PipeWire (DMA-BUF or memory) | Windows Graphics Capture; it delivers Direct3D 11 textures, which have to be shared with Vulkan (`VK_KHR_external_memory_win32`) |
| `atajos.h` — global shortcuts | KGlobalAccel over D-Bus | `RegisterHotKey` |
| `notify.h`, `bandeja.h` — notices and tray | D-Bus (notifications, StatusNotifierItem) | `Shell_NotifyIcon` |
| `mpris.h` — pausing and resuming the player | MPRIS over D-Bus | `GlobalSystemMediaTransportControls` |
| `camera.h`, `ircam.h` — the eye camera | V4L2 and its extension controls | Media Foundation; the IR's controls, through `IKsControl` |
| `lens.h` — the lens's board | serial port (`/dev/ttyACM0`) | COM port |
| `scaler.h` — the monitor's 3D mode | SCSI command (`SG_IO`) | `IOCTL_SCSI_PASS_THROUGH` |
| `plataforma.h` — processes, opening addresses, the executable itself | `fork`/`exec`, `xdg-open`, `/proc` | `CreateProcess`, `ShellExecute`, `GetModuleFileName` |

With the official SDK of the monitor's platform (LeiaSR; it is asked of Leia, not a public download) `lens`, `scaler`, `camera`,
`ircam` and the calibration could be replaced by its calls: it is the short way to 3D on Windows.

## What serves as it is

The drawing (Vulkan and GLFW), the weave and the effects (the shaders and ReShade's compiler), the depth network (ONNX Runtime),
the interface (it is painted with code of its own) and Steam's logic. Measured when doing the first step: 61 files of `src/`
(17,500 lines of 52,800) call nothing of the platform's.

## What still calls the system from the common code

Counted on 28 Nov (calls to processes, to `/proc` and `/sys`, to POSIX files and to D-Bus outside `src/linux`). It is the list of
what is left to go through `plataforma.h` or through an interface of its own:

| File | What it does on its own |
|---|---|
| `preferencias.cpp` | launching programs (installing, updating, Steam), POSIX files, the clipboard's D-Bus |
| `main.cpp` | the service: processes (launching and collecting the viewer), signals, `/proc` |
| `vkview.cpp` | its window's input region (Wayland), launching the panel, `/proc` |
| `efectos.cpp`, `efectos_fuentes.cpp`, `mako.cpp`, `mako_instalar.cpp`, `fgvideo.cpp` | downloading and unpacking (`curl`, `tar`), launching the frame generator |
| `integraciones.cpp`, `util.cpp`, `monitor.cpp`, `pantallas.h`, `informe.h`, `capasajenas.cpp` | reading `/sys` and `/proc` (cards, screens, USB, a process's variables) |

## What has no direct equivalent

- **DLSS's depth** (`capa/spatialhub_layer.cpp`): it is a Vulkan layer that works because Proton translates the game to Vulkan. On
  Windows games go through Direct3D: another hook would be needed.
- **MAKO, gamescope, Neural Forge and the Steam line with variables**: they are Linux's.
- **The systemd service, the installer and the update**: they have to be redone.

## Order proposed

1. (done) Take the implementations apart and open `plataforma.h`.
2. Take through `plataforma.h` what is left in the table above, file by file, without changing anything on Linux.
3. `src/windows/`: first `plataforma`, `wm`, `overlay` and `capture`, with the flat viewer (ShaderHub) as the first goal: it needs
   neither lens nor camera.
4. 3D on Windows, on LeiaSR's SDK if it is obtained.

`tools/prueba_plataforma.cpp` is `plataforma.h`'s contract: what each platform's implementation has to pass.
