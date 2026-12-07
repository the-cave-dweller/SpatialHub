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

## Visual system

- **Type and colour.** Barlow (SemiBold for titles and names, Regular for the rest), white text
  for what you act on and the dim grey for its state. Colours come from the palette (`Hud::paleta`)
  and the mode accent; amber marks something to look at, red something broken or destructive.
- **Icons.** Thin round strokes drawn as signed-distance shapes in `Hud::buildAtlas`, on a 64-unit
  box with a 2.4-unit half stroke. No icon fonts. A section or a card's main icon sits in a soft
  halo of the accent; that halo is the hub's glow.
- **Tiles and section pages.** A page with many groups starts as a grid of tiles: icon, short name,
  one line of live state, and a badge when something needs action. A tile opens its section with
  the usual entrance (the contents rise ten points and fade in), a back button («‹ Ajustes»), the
  section's icon and name as the title, and on the right the strip of sibling sections.
  [Sections](../src/settings_sections.h)
- **Grid rule.** Columns come from the width in design points and the monitor's scale
  (`panellayout::cardColumns`): plugin cards are at least 420 pt wide (up to 4 a row), section tiles
  at least 250 pt (up to 6), both times the scale clamped to 1–2. The tiles take the free height,
  112–210 pt, keeping about 1.9:1; under 140 pt the icon moves beside the name.
  [Card grid](../src/panel_layout.h)
- **Rows.** From 1400 pt the sections of a page share two columns; below it, one. Plugins are
  cards in the grid; «Más» opens one to the full width.
- **Density.** Dense pages stay compact: help in one line with the rest on hover or in a fold, and
  the less used options in an «Avanzado» fold at the end of their section. Sparse pages are made
  visual: a status card with a large icon, the state in big letters and figure tiles (Smoke,
  Programa, Cámara y seguimiento), followed by the list of what happened.
- **Images for the README and releases** show a scene over a desktop with windows, painted on the
  CPU (`ctl hud`), never a bare panel.

## Interaction

- **Controller.** The D-pad walks rows, and over a grid of tiles or cards it walks its rows and
  columns (`panellayout::gridMove`). A confirms, B goes back (a section to its tiles, a page to the
  tab that opened it, the panel to the game). LB and RB change the hub's tab, or inside a section
  the section, or inside Efectos and Fondos their own tabs. The focus ring is always visible.
- **Notices.** Ajustes keeps one compact strip of notices above its tiles: a chip per notice that
  opens its section, and one button for the main action. The section's tile carries a badge and
  says the notice in its state line. Warnings tied to an option stay on that option's row and are
  never hidden in a fold while the option is visible.
- **One-time hints** (the bug report tab, the controller wheel's pulse) show a few times and stop;
  a switch in Interfaz brings them back.
- **Feedback.** A button that starts work says so on itself («Actualizando…»). Launch parameters
  waiting for Steam to close offer «Cerrar y aplicar».

## Content rules

- An abbreviation gets its full name in parentheses the first time it appears (FG, VRR, LSFG).
- Show an option only where it applies: on the monitor it is for, on the GPU vendor that has it,
  neural rendering only with an NVIDIA RTX 40 or newer. When it cannot be known, test it visually.
- An option that breaks another is greyed with the reason under it and refused with the same reason;
  never change the other one silently. [Option conflicts](../src/option_conflicts.h)
- No dead buttons: never offer what SpatialHub cannot do (an update or an uninstall with no way to
  perform it). Third-party tools only notify; only SpatialHub's own plugins apply updates by themselves.
- Interface strings are Spanish through `idioma::tr`, translated in `tools/traducciones.py`.
- What the user chooses lives in `~/.config/spatialhub`, per monitor (by EDID) and per game where
  it depends on them; state that is only observed lives in `~/.local/state`.
- Nothing opens the Odyssey's camera except the tracker; everything else reads its shared pose
  (`headshare.h`).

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

Before merging an interface change, render it off-screen (`spatialhub ctl hud` with `ODYSSEYVK_HUD_PNG`)
at 1366x768, 2560x1440 and 3840x2160 at scale 1.5 (`SPATIALHUB_HUD_SCALE=1.5`), in Spanish and English;
`SPATIALHUB_HUD_SETTINGS=KEY` opens a section of Ajustes. Before a release, run `tools/smoke_games.py`;
features the layer can break in a game go behind Smoke's per-game guard (`capa/feature_guard.h`).
Live tests on Rodolfo's machine take `flock /var/tmp/spatialhub-bench.lock`, stay out of an active 3D
session, restore what they change and stop their own processes by PID.
