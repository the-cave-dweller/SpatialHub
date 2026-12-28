# Desktop adapters for SpatialHub on Linux

Use an adapter to connect an existing desktop to the same window monitor and capture pipeline used by the launcher, panel and viewer. Start with the [public C interface](../include/spatialhub/desktop.h) and the [offline adapter](../examples/desktop-adapter/desktop.c). The example has one simulated window and two simulated outputs. It cannot control your desktop or grant a stream.

## Choose the smallest integration

| Goal | Interface | What must actually work |
| --- | --- | --- |
| Settings, game profiles or a launcher command | [Panel or CLI module](PLUGIN-API.md) | The SpatialHub host and any declared utilities |
| Reuse individual KDE components | [KDE tools example](../examples/kde-tools/) | Each binary or library, plus any service the operation needs |
| Observe the processed depth map | [Depth observer](PLUGIN-DEPTH.md) | An active viewer producing a supported map |
| Follow focus and fullscreen changes | Desktop adapter with `SHD_WINDOWS` | Compositor events, a complete initial snapshot and stable window identity |
| Move or resize windows | State, placement and output capabilities | An authorized mechanism to perform each requested action |
| Supply a captured image to the viewer | Window or output capture capability | A working Wayland session and an authorized PipeWire stream for the requested target |
| Weave the entire desktop in 3D | Native KWin path in 1.0 | Exclusion of the viewer from its own capture, layer shell, stacking and output coordination |

The host tries its native window management protocol first. When unavailable it can open one enabled adapter for the current desktop on the default display. Explicitly named nested displays stay independent. KDE keeps its native path. The monitor also supports adapters without a Wayland connection for window events. SpatialHub's alternate capture path still needs a Wayland connection. The native Full 3D checks stay in place. A plugin cannot enable that mode by reporting a desktop name.

## Reuse KDE components separately

The [KDE tools example](../examples/kde-tools/plugin.conf) declares two required KConfig programs and an optional KDialog program. Build and install it from the source or SDK directory.

```sh
python3 -m zipfile -c kde-tools.zip examples/kde-tools
spatialhub plugin install kde-tools.zip
spatialhub plugin doctor kde-tools
spatialhub plugin enable kde-tools
spatialhub plugin run kde-tools set "My desktop"
spatialhub plugin run kde-tools show
spatialhub plugin run kde-tools choose
```

The example writes only to its own per-user configuration. The last command prints a selected ZIP path and performs no installation. A missing KDialog leaves both KConfig commands available. The reverse works for plugins that only need KDialog. Declare only what you need.

For a Qt helper, link the specific KDE Frameworks targets needed by that helper, such as [KWindowSystem](https://api.kde.org/kwindowsystem-module.html). Load Qt in a separate process when it needs its own event loop. Distribute private dependencies with their licenses or document their distribution packages. Use distro packages for shared tools. Never download another shell or start a second compositor to satisfy a missing capability. An activation token for your own window and permission to control other applications are separate operations. See [KDE and Plasma integration](PLUGIN-PLASMA.md).

## Package an adapter

```ini
id = my-desktop
name = My desktop integration
abi = 1
version = 1.0.0
min_spatialhub = 4.0
category = tools
enabled = 0
desktop_target = example
desktop_adapter = desktop.so
requires = desktop:example session:wayland
optional = tool:kdialog
```

Replace `example` with the desktop ID shown by `spatialhub plugin desktop`. SpatialHub normalizes the session's colon-separated XDG desktop list to lowercase. KDE and Plasma map to `kde`, GNOME to `gnome`, and other names use the first token. Use a single target per package. Omit `session:wayland` for a tracker that also works without Wayland. Leave `display = any` for a session-wide adapter. Add your license and any required third-party notices. Use the [same ZIP and release flow](PLUGIN-API.md#release-updates) as all other SpatialHub plugins.

1. Export `shd_desktop_entry` with C linkage. Check the ABI, then return a static `ShdDesktop` table or null. Initialize `struct_size` in every structure. Keep C++ exceptions inside the module.
2. Open an independent session per `open` call. Copy argument strings if you need to keep them. Return null on failure. The service, panel and viewer can each open instances. Each must use the same stable IDs for the same live windows. Do not request a stream during discovery.
3. Report only supported flags. Return a pollable descriptor that remains valid until `close`. Drain pending work in `dispatch`. Return 1 to refresh the complete snapshot, 0 for no changes, or -1 to disconnect. Do not block the render loop. Use a private worker for asynchronous desktop events.
4. During `snapshot`, call the sink synchronously once for each mapped window and each available output. All strings are borrowed for those calls. Return 1 only on complete success. Report logical geometry in the global coordinate space, pixel sizes separately and refresh in millihertz. Use 0 for unknown pixel size or refresh. Window IDs and output names must be unique within their type. IDs must contain 1–255 bytes. At most 4,096 windows and 128 outputs are accepted. Report bottom to top order only with `SHD_STACK`. Closing a window removes it from the next snapshot.
5. Translate each `ShdRequest` into the compositor's native action. Return 1 for acceptance, then confirm actual state through events. Validate identity, current focus, geometry and permissions again at execution. Refuse unsupported operations. Do not interpret strings as commands or treat acceptance as proof of success.
6. Stop event delivery and free all per-instance resources in `close`. Close owned descriptors. The host can unload the library immediately after this call.

## Capture and depth

Choose the exact requested window or output. Obtain consent with the compositor's supported mechanism. A [ScreenCast portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html) session may provide a restricted PipeWire remote. When authorized, return 1 and fill in the selected node ID and the connected file descriptor. Transfer ownership of the descriptor to SpatialHub. Use -1 only for an authorized node on the normal session server. Keep the permission session alive through `close`. Denial, revocation, an unknown target or a mismatch must end the request. Never substitute another screen or a wider capture.

SpatialHub uses its existing PipeWire, DMA-BUF and memory-frame code. The adapter supplies a source. It does not provide game Z data, select a GPU or guarantee zero-copy transfer. The [depth observer](PLUGIN-DEPTH.md) can read processed maps only when the viewer produces them. A window tracker alone can still restore focus or follow a game without a capture capability.

## Verify a port

```sh
spatialhub plugin doctor my-desktop
spatialhub plugin enable my-desktop
spatialhub plugin desktop
spatialhub environment
spatialhub ctl windows
```

`doctor` checks metadata, required and optional tools, version gates and file presence without loading the module. `desktop` opens the selected adapter and reports its declared capabilities without requesting capture. `environment` reports native session support. Restart the relevant SpatialHub processes after enabling, replacing or disabling a loaded module. Keep the desktop session open. Only one adapter may be enabled for the same target. Set `SPATIALHUB_PLUGINS=0` for a diagnostic run without loading adapters.

Build the Linux host with Wayland support and run `bash tools/test_plugin_desktop.sh build` from the source tree. The test uses a temporary profile, builds the example, installs it by ZIP and exercises the production monitor. Check real hardware separately. Exercise two different output scales, hotplug, minimized and closed games, focus loss during placement, denied and revoked streams, session locking, adapter failure and restoration of native Plasma. Verify no capture feedback, no unintended changes to settings and no additional GPU transfer before advertising support for a particular desktop.
