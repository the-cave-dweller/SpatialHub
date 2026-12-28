# Plasma, KWin and independent KDE tools

Choose requirements for the operations your Linux plugin actually performs. A SpatialHub panel page can draw a switch without talking to the compositor. Following a game across outputs, changing its stacking order or capturing its window requires a desktop integration capable of that operation.

[Plugin API](PLUGIN-API.md) · [Desktop adapters](PLUGIN-DESKTOP.md) · [Depth observers](PLUGIN-DEPTH.md) · [KDE tools example](../examples/kde-tools/)

## Choose the smallest dependency

| What the plugin needs | What to declare or check | If support is missing |
| --- | --- | --- |
| A panel page, settings or a command | Use `panel` or `cli`. See [Hello](../examples/hello/). | Keep desktop-specific actions out of the basic workflow. |
| A KDE dialog or a KConfig read | Require the exact tools, for example `tool:kdialog tool:kreadconfig6`. | Offer a panel control or a read-only default where possible. |
| Optional preferences export | Add `optional = tool:kwriteconfig6`. Check availability again before using it. | Keep the reader active and disable the export action. |
| Plasma wallpaper, lock-screen configuration, KWin rules or effects | Require the KDE session and probe the actual shell service or KWin interface needed. Add `session:wayland` for a Wayland-specific operation. | Leave the existing desktop configuration untouched. |
| Window tracking, placement or capture on another desktop | Implement an opt-in [desktop adapter](PLUGIN-DESKTOP.md) for the target. Check each capability independently. | Keep the launcher available. Offer a manual return when tracking is unavailable. |
| Processed depth from the viewer | Follow the [depth observer API](PLUGIN-DEPTH.md). | Handle unavailable depth without requesting extra capture permissions. |

## KDE utilities outside Plasma

KDialog provides dialogs. KConfig's `kreadconfig6` and `kwriteconfig6` read and write settings. A desktop can have those utilities without running Plasma. Install the needed components separately through the distribution's package manager. Search for packages that provide the executable names because package names vary. A plugin should explain the missing helper, leave installation to the user and avoid changing their desktop session.

For a plugin that needs dialogs and reading, but can function without writing, use the following lines in `plugin.conf`.

```ini
requires = tool:kdialog tool:kreadconfig6
optional = tool:kwriteconfig6
```

See the [KDE tools example](../examples/kde-tools/) and [SpatialHub's KConfig helper](../src/linux/kde_config.h). Pass file, group, key and value as separate arguments. Prefer a plugin-owned settings file. Check the result of the operation and preserve cancellation. Finding a binary on `PATH` says nothing about a running shell, D-Bus service or authorization to capture another program.

## What SpatialHub uses on Plasma Wayland

SpatialHub's [Console](CONSOLE.md) is an overlay within the current Plasma session. Opening it keeps KWin, applications and the current display configuration running. A plugin that uses the normal SpatialHub controls can leave focus and session management to the host.

| Native path | What it provides | Source |
| --- | --- | --- |
| Plasma window management | The `org_kde_plasma_window_management` Wayland interface exposes window identities, states and stacking information. Match a live window by its ID and observe state changes after a request. | [Window monitor](../src/linux/wm.cpp), [Console return logic](../src/console_route.h) |
| KWin screen casting | `zkde_screencast_unstable_v1` requests a window or output stream. PipeWire transports frames. A working window list alone cannot establish capture or GPU import support. | [Capture](../src/linux/capture.cpp) |
| KWin scripting and settings | Native observers use the session bus, verify the sender and unload temporary scripts. Full 3D has separate, KDE-specific effect settings. | [Observer](../src/linux/kwin_observer.h), [Full 3D](../src/linux/full3d_kde.cpp) |
| Plasma shell services | Wallpaper and lock-screen integrations use Plasma packages and KDE settings. A generic window adapter cannot supply those shell services. | [Wallpaper](../src/linux/wallpaper.cpp), [Lock screen](../src/linux/lockscreen.cpp) |

For a plugin whose entire function depends on the native Plasma Wayland path, declare `requires = desktop:kde session:wayland`. If only one optional action needs that path, probe it before enabling that action and keep the rest of the plugin usable. The [catalogue](../src/plugin_catalog.h) checks declared requirements. A matching environment still needs a working connection to the compositor.

## Bringing another desktop to SpatialHub

On a different desktop, translate SpatialHub requests using the compositor's supported APIs. The following is a manifest fragment for a GNOME-targeted implementation. It does not install a GNOME bridge by itself.

```ini
desktop_target = gnome
desktop_adapter = desktop.so
requires = desktop:gnome session:wayland
enabled = 0
```

Use the normalized target reported by `spatialhub plugin desktop`. Export `shd_desktop_entry` from the shared object and implement the [desktop ABI](../include/spatialhub/desktop.h). Window tracking is mandatory. Advertise output discovery, stacking, window actions and authorized capture only when the adapter implements them. A window-only bridge can still be useful. Return failure for a denied request and let the user choose what to do next.

The [adapter loader](../src/plugin_desktop.h) requires explicit activation and one eligible adapter for the selected non-KDE desktop. Use `spatialhub plugin enable ID` after reviewing the plugin. Use `spatialhub plugin disable ID` to turn it off. Reopen the process using the adapter when testing a change. Plasma retains its native KWin path. See [Desktop adapters](PLUGIN-DESKTOP.md) for lifecycle and operation details.

## Check the current session

Run these probes as the signed-in desktop user, in a terminal opened inside the session. Replace `hello` with the plugin you are testing. The optional `busctl` probe asks which service names are present without starting KWin.

```sh
printf 'Desktop %s, session %s, Wayland display %s\n' "$XDG_CURRENT_DESKTOP" "$XDG_SESSION_TYPE" "$WAYLAND_DISPLAY"
spatialhub plugin doctor hello
spatialhub environment
spatialhub plugin desktop
for tool in kdialog kreadconfig6 kwriteconfig6; do
    command -v "$tool" || printf 'Missing %s\n' "$tool"
done
if command -v busctl >/dev/null; then
    busctl --user --no-pager list --acquired | grep -E '^org\.kde\.(KWin|plasmashell)[[:space:]]'
fi
```

The [diagnostic commands](../src/plugin_diagnostics.h) serve different purposes. `plugin doctor` inspects the installed files, ABI, versions and prerequisites without loading plugin code. `plugin desktop` reports the native path on KDE. On another desktop it opens the enabled adapter and lists its declared capabilities without requesting capture. Those capabilities alone cannot enable Full 3D desktop capture.

Use `spatialhub ctl outputs`, `spatialhub ctl windows` and `spatialhub ctl stacking` to test each operation locally. Window lists may contain private titles. Keep raw output local. For capture, use a disposable test window, select it deliberately and test refusal as well as approval. A denied window request must never trigger a broader display capture.

## Test session safety

1. **Missing dependencies.** Test with a required tool missing, then with only an optional tool missing. Confirm the diagnosis identifies the right tool and unrelated features still work.
2. **Native Plasma.** Launch a game from Console, switch to another application, then close the game. Verify that an unrelated window or Steam checkout retains focus. If identification fails, leave a manual path back to Console.
3. **Alternative desktop.** Test without an adapter, then enable one matching adapter. Check window discovery separately from move, close and capture. Reject unsupported operations cleanly. Test a lost connection without replaying requests against stale IDs.
4. **Cleanup.** Disable the plugin and reopen its host. Release input, streams and temporary observers. Restore only changes the plugin owns. Preserve settings the user changed while it was active. Never replace the compositor, log out or restart Plasma to switch modes.
