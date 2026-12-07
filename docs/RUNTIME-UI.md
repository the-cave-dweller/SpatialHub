# Runtime and UI guidelines

Trace the user's action through the current implementation. When an interaction, compositor
capability or measured workload calls for a different choice, explain the trade-off and
update any guidance that depended on the old behavior.

## Session handoffs and profiles

For managed desktop, video and game sessions, let the service coordinate which viewer owns
capture, presentation and optics on each output. When YouTube leaves fullscreen, a compatible
viewer can present the first Full 3D desktop frame on the same surface with the optics active.
Retire the video controls and restore desktop effects and overlays. If another viewer takes over,
use the existing handoff and restore the prior display state if it fails.
[Session state](../src/session.h) · [Viewer handoff](../src/panel_handoff.h)

Share the editor across modes. Keep effects, named presets and controller mappings scoped to
desktop, video or game. A title can inherit the game defaults or save its own overrides. Preserve
existing profiles and launch arguments on upgrade. Use the user's per-unit calibration ahead of
compatible packaged defaults. Honor the tracking preference and the desktop's capture consent
flow, including cancellation. [Settings ownership](../CONTRIBUTING.md#settings-ownership) · [Calibration](PLATFORMS.md#the-calibration)

## Targeting and input

Match the Steam app ID or other store's qualified ID to the running game, then target its
compositor window (a UUID on KWin). Resolve the selected display to its current connector. If a
launcher still has focus, wait for the matching game window before moving it. When focus moves
to another monitor during video playback, check whether the original window still shows the video.
[Store identities](../src/stores.h) · [Display selection](../src/pantallas.h)

Opening Effects with a controller can leave keyboard focus with the game. Request keyboard input
while editing text or recording a shortcut. Let clicks and scrolling pass through passive overlays.
Use the active mode's bindings for actions and hints, and release the controller on exit.
[Panel input handling](../src/panel_ajustes.cpp)

## Navigation and appearance

Reuse the panel rows and HUD controls. Click and controller confirm should invoke the same action
from the same hit area. Back should unwind the open menu or return to the originating page or pill,
with focus and scroll position restored where possible. Keep frequent actions on the pill and
detailed adjustments in the editor. The FPS preview reuses the HUD widget with live readings or
sample values when idle. [HUD controls and previews](../src/vkui.cpp)

Resolve mode accents for the output showing the UI. ShaderHub stays red on a regular display,
including in Performance mode. On a 3D output the palette gives priority to OEM purple, then
Performance amber, live DLSS green and finally SpatialHub blue. Detached guides can use the
active viewer's accent for that output. [Mode palettes](../src/marca.h)

## Frame cost and validation

A small desktop guide can repaint changed regions on the CPU. Composite the viewer's HUD on
its existing Vulkan output. For a large animated panel, compare both paths at the same resolution
and refresh. Include upload and synchronization costs, gaps between fresh frames and the game's
slow frames. Preserve direct capture paths, keep blocking I/O and library scans outside the frame
loop, and reuse buffers once their consumers release them.
[Runtime measurements](RUNTIME-PERFORMANCE.md)

Exercise the affected route end to end, such as launching from Games, opening Effects with the
controller and returning to play. Report the environment and what you observed. An offscreen
render can confirm layout and a virtual compositor can confirm window placement. For optical
flicker or game frame pacing, report what you observed on the physical panel or in the game,
or identify the check that remains open.
