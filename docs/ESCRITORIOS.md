# Other Linux desktops

Status (v1.18): **done and tested only on KDE Plasma with Wayland.** On another desktop part of it works, and the program
says so itself:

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
| The card, the pill and the panel on top of the game | `zwlr_layer_shell_v1` | almost all of them except GNOME |
| The global shortcuts | KGlobalAccel, over the bus | KDE only |
| Putting the panel in its native mode on entering 3D | `kscreen-doctor` | KDE only |
| The system tray | StatusNotifierItem | KDE and others; on GNOME, with the AppIndicator extension |
| Copy and paste in the panel | Klipper or `wl-copy` | any with `wl-clipboard` |
| The 3D viewer launched by hand (`spatialhub play`, `spatialhub test`) | a Wayland compositor | all of them |
| The lens, the scaler and the camera | the Linux kernel | they do not depend on the desktop |

## What is left on each desktop

KDE's part is measured. The rest is not, on a real desktop: it comes from which protocols each compositor publishes
(wayland.app, looked up on 28 Nov) and from a test inside gamescope, which is not KWin.

| Desktop | Today | For the service it offers | For the capture it offers | For the panel's mode it offers |
|---|---|---|---|---|
| KDE Plasma | everything | — | — | — |
| GNOME (Mutter) | only the viewer by hand; neither card nor panel | nothing | the capture portal | nothing over Wayland |
| Sway, labwc | the viewer by hand and the layer on top | `zwlr_foreign_toplevel_manager_v1` | `ext_image_copy_capture` (to be confirmed) | `zwlr_output_manager_v1` |
| Hyprland | the same | `zwlr_foreign_toplevel_manager_v1` | `ext_image_copy_capture` (to be confirmed) | `zwlr_output_manager_v1` |
| niri, Wayfire | the same | `zwlr_foreign_toplevel_manager_v1` | the capture portal | `zwlr_output_manager_v1` |
| COSMIC | the same | only the list of windows (`ext_foreign_toplevel_list_v1`) | `ext_image_copy_capture` (to be confirmed) | `zwlr_output_manager_v1` |
| An X11 session | not measured | — | — | — |

“Offers” means that the compositor has the means; **it is not written**. On GNOME there is no protocol either for the windows or
for putting something on top: a GNOME Shell extension would be needed.

## What was measured

The commands in these test notes use the executable name from those releases.

Inside gamescope 3.17 without a screen (it announces `zwlr_layer_shell_v1` and nothing of KDE's), on 28 Nov:

- `odysseyvk serve` left with “the compositor does not offer org_kde_plasma_window_management”. With the systemd unit that was a
  restart every 4 seconds, without end and without telling anyone.
- The settings panel opens and paints: the layer on top does not depend on KDE.
- `odysseyvk environment` gives there: layer yes; service, capture and shortcuts no.

And what was changed because of it: where the service cannot work, it writes the table in its log, gives one notice per desktop
with a notification and leaves with 3, which the unit does not retry.

On GNOME Shell 51.1 (Mutter 51.1), headless and apart, with the AppIndicator extension, on 30 Nov (1.62):

- `odysseyvk environment` is right, and `odysseyvk serve` gives its notice once and leaves with 3.
- The settings panel does not open (no `zwlr_layer_shell_v1`): since 1.62 a notification says so. The workshop window
  (`odysseyvk-ajustes`) opens, and so does the viewer by hand (`odysseyvk play`), at 60 frames per second.
- The tray icon is put up by the service, so there is none. Put up alone, for the test, the extension takes it and its menu works.
- Up to 1.61 opening the panel on a Mutter without a keyboard brought the whole desktop down: the keyboard was asked for before the
  compositor announced one.
- Not seen: a GNOME with a screen, and the 3D on it.

## What would have to be written, by benefit

1. **The windows with `zwlr_foreign_toplevel_manager_v1`** (another implementation of `wm.h`): with that the service starts on
   Sway, Hyprland, niri, labwc and Wayfire.
2. **The capture**, through `ext_image_copy_capture` or through the portal (which asks the user each time).
3. **The panel's mode** with `zwlr_output_manager_v1`.
4. **The shortcuts** through the portal, where there is one.
5. **GNOME**: a Shell extension for the windows and the layer. It is the largest one.

None of that can be tested without that desktop in front. To test it without changing sessions, a nested compositor will do (a
window with another desktop inside): `labwc` or `sway` for wlroots' part, `gnome-shell` for GNOME.
