# Other Linux desktops

The automatic workflow targets **KDE Plasma on Wayland**. The manual viewer and
Qt Workshop have also been exercised under a virtual X11 server. Check the
capabilities of the current session with:

```
spatialhub environment
```

It looks at what your desktop offers (the interfaces the compositor announces, the names on the user's bus and a few programs)
and answers, item by item, whether it works, works in part or does not, and what your compositor offers that could be used
instead. It only looks: it changes nothing. If you run it on a desktop other than KDE, its output is exactly what a report needs.

## What each thing depends on

| What | What it depends on today | Where it exists |
|---|---|---|
| 3D by itself when something goes fullscreen (the service) | `org_kde_plasma_window_management`: knowing which windows there are and commanding them | KWin only |
| Capturing a window (a game to 3D, ShaderHub) | `zkde_screencast_unstable_v1` | KWin only |
| The desktop card and Hub overlay | `zwlr_layer_shell_v1` | Wayland compositors that expose it to SpatialHub |
| The global shortcuts | KGlobalAccel, over the bus | KDE only |
| Putting the panel in its native mode on entering 3D | `kscreen-doctor` | KDE only |
| The system tray | StatusNotifierItem | KDE and others; on GNOME, with the AppIndicator extension |
| Copy and paste in the panel | Klipper or `wl-copy` | any with `wl-clipboard` |
| Playing a file (`spatialhub play`) | the mpv player, then the service's window capture | KWin for 3D; elsewhere mpv plays it in 2D |
| The manual 3D viewer (`spatialhub test`) | GLFW on Wayland or X11 and the graphics driver required by the command | A Vulkan test pattern exercised on Xvfb |
| The lens, the scaler and the camera | the Linux kernel | they do not depend on the desktop |

## Paths by desktop

| Session | Current evidence | Next integration point |
|---|---|---|
| KDE Plasma on Wayland | The compositor for the existing automatic service and Full 3D | Use its window state, capture and output protocols as the reference |
| GNOME on Wayland | Manual playback and Workshop opened in an earlier headless GNOME test | Consent-based capture through ScreenCast, then window state and geometry from a compositor adapter. [Mutter DisplayConfig](https://github.com/GNOME/mutter/blob/d444f1eb79a3cb434f76b61cf1789c1daed901b1/data/dbus-interfaces/org.gnome.Mutter.DisplayConfig.xml) |
| COSMIC on Wayland | Upstream interfaces inspected | `zcosmic_toplevel_info_v1` exposes focus and fullscreen state. Check layer-shell and capture availability in the running session. [COSMIC toplevel info](https://github.com/pop-os/cosmic-protocols/blob/7410f60f26c711ee4b69e42453cb913fbfeb1922/unstable/cosmic-toplevel-info-unstable-v1.xml) |
| Sway, labwc, Hyprland, niri and Wayfire | Protocol and portal support depends on the compositor and backend | Confirm window tracking, capture source types and output management separately before enabling automatic sessions. [wlroots portal backend](https://github.com/emersion/xdg-desktop-portal-wlr) |
| Cinnamon or Xfce on X11 | The manual rendering path was exercised on Xvfb | An X11 adapter would need EWMH window state, a source capture backend and XRandR output control |
| LXQt on X11 or Wayland | The manual X11 viewer uses the shared X11 path. Virtual KWin with the LXQt session label exposed window management, capture and layers, and KScreen enumerated its output | KWin on Wayland provides the existing path. Check the selected compositor for other LXQt Wayland sessions. [LXQt Wayland session](https://github.com/lxqt/lxqt-wayland-session) |

An advertised interface is a route for integration. The diagnostic reports
the existing behavior and the capability it found in that session.
KWin window management needs protocol version 13 for the service. Output moves
use version 15 and Full 3D needs version 20 for capture exclusion.

### GNOME extension integration

SpatialHub can offer a setup action that asks Shell to install a supported
extension from the official catalogue. Shell selects a compatible release
and prompts the user. If the extension is already installed, offer to enable
it. Check that it is active and that the required D-Bus interface responds
before showing a feature as available. Report incompatible releases and
administrator policies in the setup status.
[GNOME Shell installer](https://github.com/GNOME/gnome-shell/blob/51.2/js/ui/extensionDownloader.js#L34-L70) · [Extension commands](https://github.com/GNOME/gnome-shell/blob/51.2/subprojects/extensions-tool/man/gnome-extensions.rst#L52-L71)

AppIndicator provides a host for the tray icon. To use it on GNOME, publish
the tray independently of the service's KWin check. Window Calls Extended
provides window identities and focus metadata. A Full 3D adapter also needs
window geometry, fullscreen state, stacking order, and capture exclusion.
Use the ScreenCast portal for authorized frames and a Shell-specific surface
for overlays.
[AppIndicator](https://extensions.gnome.org/extension/615/appindicator-support/) · [Window Calls Extended](https://extensions.gnome.org/extension/4974/window-calls-extended/) · [ScreenCast portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html)

## What was measured

The commands in these test notes use the executable name from those releases. The libmpv clips below were
played by the in-process player that `play` used until 2.8.5; it now hands files to mpv and the service captures them.

With the packaged viewer on Xvfb, a local clip played through OpenGL and libmpv.
The Vulkan test pattern rendered through a software driver and the Qt Workshop
opened. This exercises an X11 server with virtual outputs. The Wayland Hub,
automatic service and Full 3D still require their compositor interfaces.

The `2d9cadcf` package ran 16 interleaved software trials with the same
320×180 RGB sequence, CPU affinity and driver per render route. A local
30 FPS libmpv clip sustained 30 presentations per second with OpenGL on
both servers, with about 1.09 ms of viewer CPU time per presentation.
The Vulkan pattern used SwiftShader. The trial ranges overlapped across
the two servers.

| Render route | Virtual display | First presentation, median | API returns/s, median | Time between returns, p95 |
|---|---|---:|---:|---:|
| libmpv and llvmpipe | KWin Wayland | 195 ms | 30.00 | 33.38 ms |
| libmpv and llvmpipe | Xvfb | 152 ms | 30.00 | 33.40 ms |
| SwiftShader | KWin Wayland | 1,144 ms | 12.76 | 82.90 ms |
| SwiftShader | Xvfb | 1,140 ms | 11.75 | 89.28 ms |

These are presentation timings from virtual display servers. Assess game
frame pacing, live capture, GPU performance and compositor behavior in
the target desktop session.

A private D-Bus fixture exercised ScreenCast source selection, descriptor
transfer, restoration and cancellation with simulated data. It included a
backend that offered monitor capture alone. Actual captured frames are part
of backend validation.

Virtual KWin recognized a synthetic layer-shell dock with the LXQt session label.
Its stacking API reported the dock and its exact output geometry. The Full 3D
panel lookup can use this information for a future LXQt adapter. Test the real
LXQt panel, including auto-hide behavior, before enabling the adapter.

Inside gamescope 3.17 without a screen (it announces `zwlr_layer_shell_v1` and nothing of KDE's), on 28 Nov:

- `spatialhub serve` left with “the compositor does not offer org_kde_plasma_window_management”. With the systemd unit that was a
  restart every 4 seconds, without end and without telling anyone.
- The settings panel opens and paints: the layer on top does not depend on KDE.
- `spatialhub environment` gives there: layer yes; service, capture and shortcuts no.

And what was changed because of it: where the service cannot work, it writes the table in its log, gives one notice per desktop
with a notification and leaves with 3, which the unit does not retry.

On GNOME Shell 51.1 (Mutter 51.1), headless and apart, with the AppIndicator extension, on 30 Nov (1.62):

- `spatialhub environment` is right, and `spatialhub serve` gives its notice once and leaves with 3.
- The settings panel does not open (no `zwlr_layer_shell_v1`): since 1.62 a notification says so. The workshop window
  (`spatialhub-workshop`) opens, and so does the viewer by hand (`spatialhub play`), at 60 frames per second.
- The tray icon is put up by the service, so there is none. Put up alone, for the test, the extension takes it and its menu works.
- Up to 1.61 opening the panel on a Mutter without a keyboard brought the whole desktop down: the keyboard was asked for before the
  compositor announced one.
- Not seen: a GNOME with a screen, and the 3D on it.

## Implementing additional capabilities

1. Add a manual ScreenCast source to the viewer. Read `AvailableSourceTypes`,
   ask the portal to select a source and pass its PipeWire descriptor to the
   existing reader. Restore a grant when the backend supports it and the user
   selected persistence. Keep the frame queue and effect profiles shared.
   [ScreenCast portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.ScreenCast.html)
2. Add and verify window and display adapters per compositor. Automatic Full 3D
   needs geometry, focus, stacking, output control, input pass-through and
   capture that excludes the visor. Test each capability in a private virtual
   session, then verify display-mode restoration and optics on a real panel.
3. Test keyboard, pointer and global shortcuts separately. Use the session's
   permission flow for input emulation or shortcut registration. [Remote Desktop portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.RemoteDesktop.html) · [Global Shortcuts portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.GlobalShortcuts.html)
