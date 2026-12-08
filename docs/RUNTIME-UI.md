# Runtime and UI guidelines

How SpatialHub's interface looks and behaves, what it may do on the user's machine, and how a
change gets shipped. Each rule has a one-line *why* and, where one exists, a link to the code
that implements it. Performance rules are in [Runtime performance](RUNTIME-PERFORMANCE.md#rules);
language and command rules are in [CONTRIBUTING](../CONTRIBUTING.md).

Trace the user's action through the current implementation before changing a rule. When an
interaction, compositor capability or measured workload calls for a different choice, explain
the trade-off and update this file in the same change.

- [Visual system](#visual-system)
- [Interaction](#interaction)
- [Content rules](#content-rules)
- [Settings and data](#settings-and-data)
- [Runtime safety](#runtime-safety)
- [Sessions, targeting and input](#sessions-targeting-and-input)
- [Validation](#validation)
- [Process](#process)

## Visual system

### The hub look

- **Barlow for all hub text**, embedded in the program (Regular, SemiBold for titles and names).
  *Why:* the same lettering on every distribution, with no system font to depend on.
  [vkui.cpp](../src/vkui.cpp) · [licence](../assets/fuentes/OFL-Barlow.txt)
- **Colours come from the palette and the mode accent**, never hard-coded per widget. A card's
  frame glows in the accent unless it carries its own colour. Amber marks something to look at,
  red something broken or destructive. *Why:* one place decides the colours for each mode and output.
  [Hud::paleta](../src/vkui.cpp) · [mode palettes](../src/marca.h)
- **Mode accents follow the output showing the UI.** ShaderHub stays red on a regular display,
  including in Performance mode. On a 3D output the palette prefers OEM purple, then Performance
  amber, live DLSS green and finally SpatialHub blue. Detached guides can use the active viewer's
  accent for that output. *Why:* the accent tells the user which mode owns that screen. [marca.h](../src/marca.h)
- **Icons are thin round strokes drawn as signed-distance shapes** in the HUD's atlas (distance to
  segments on a 64-unit box), never an icon font. *Why:* they stay sharp at any scale and need no
  extra assets. [Hud::buildAtlas](../src/vkui.cpp)

### Cards and the responsive grid

- **Lay out cards with the shared grid helpers**, not per-tab arithmetic:
  `cardColumns(width, scale)`, `cardGrid(x, y, width, cols, heights)` and
  `gridMove(count, cols, from, dx, dy)`. *Why:* every grid then resizes and navigates the same way.
  [panel_layout.h](../src/panel_layout.h)
- **A card is at least 420 pt wide times the monitor scale** (scale clamped to 1–2), with 1 to 4
  columns. A row is as tall as its tallest card. *Why:* a magnified 4K screen shows fewer, larger
  cards, like a smaller screen does (2 per row at 1366 px, 3 at 1440p, 2 at 4K with scale 1.5).
- **The monitor scale is KDE's**, read from `kwinoutputconfig.json` for the output's connector;
  `ODYSSEYVK_MONITOR_SCALE` overrides it for renders and tests. *Why:* the panel matches the size
  KDE gives everything else. [kwinOutputScale](../src/panel_ajustes.cpp)
- **Complementos is a grid of cards**: full name, state, one line of description and small buttons
  (switch, Actualizar, Quitar, developer link, «Más»). «Más» opens the card to full width.
  *Why:* one row per plugin took too much room. [Tarjeta](../src/vkui.h)

### Density

- **Dense sections stay compact**: one line of help with the rest on hover, folds for groups, and
  rarely used options at the end. *Why:* a long page of rows is hard to scan with a controller.
- **Sparse sections are made visual**: a status card with a large icon and the state in big
  letters, figure tiles, and a timeline of what happened. *Why:* Rodolfo asked for short, dull menus
  such as Smoke to be «más gráficos y grandes».
- **Two columns from 1400 pt** of panel width, one below it. *Why:* wide screens otherwise leave
  half the panel empty. [kTwoColumns](../src/panel_layout.h)

### Ajustes as tiles

Ajustes is a home of section tiles (3.0.36) and the pattern for pages with many groups.
[settings_sections.h](../src/settings_sections.h)

- **Home**: «Primeros pasos» (until hidden), the notice strip, then one tile per section:
  Complementos first, then Pantalla y 3D, Fluidez (FG), Efectos, Renderizado neuronal, Offload,
  Cámara y seguimiento, Juegos e integraciones, Smoke, Interfaz and Programa. A tile has an icon,
  a short name, one line of live state («Weft x0 · Justo a tiempo») and a badge with a count, or
  «!» in red, when its section has a notice. Only the sections that apply on this machine appear.
- **Tile sizes**: the card rule with its own bounds, `cardColumns(width, scale, 250, 6)`, so at least
  250 pt times the scale and up to 6 a row; height 112–210 pt from the free room, picking the column
  count nearest 1.9:1. From 140 pt the icon sits above the name, below that beside it. In practice
  4 a row at 1366x768, 2560x1440 and 3840x2160 at scale 1.5. [settingsgrid](../src/settings_sections.h)
- **One list behind the tiles** (3.0.56): a tile opens a single list with every section one after
  another, scrolled to that section; each section starts with a heading (icon, name, live state,
  notice badge). Efectos, Renderizado neuronal and Juegos e integraciones keep their own pages: their
  heading carries an «Abrir» button. *Why:* a page per section looked almost empty, and the tiles are
  only shortcuts into the list.
- **The section index** is Juegos' letter strip with icons, outside the list's edge (on the side the
  pointer is nearer to): click jumps to a section, press and drag scrubs through them continuously,
  hover names the section, the light slides with the scroll and the title follows the section in
  sight. A section's notice stays as a dot on its icon. With a controller, LB and RB jump to the
  previous or next section (labelled «LB · Fluidez (FG)») and the ring lands on its first control.
  Each section has an anchor scroll; those that never reach the top share the last stretch, so
  every icon still has its own place. [settingsindex](../src/settings_sections.h)
- **«‹ Categorías»** by the title, fixed while the list scrolls (also B, Esc and the Ajustes tab),
  goes back to the tiles.
- **Pages that stay as they are**: 3D, FG, Integraciones and Mando fit one screen at 1366x768 or
  carry three groups or fewer, so an index there would be buttons that do nothing; Integraciones is
  also a catalogue, not settings. Efectos and Fondos have their own tabs and a reorderable list.
- **Each section ends with its «Avanzado» fold** for options most people never change (per-stage
  Offload rows, MAKO's installers, viewer priorities). A fold never hides the warning of a visible
  option.
- **Every row is still made by the same code**, tagged with its section as it is made
  (`markSection`); only where it is shown changes. *Why:* clicks, ids, conflicts and scopes stay
  exactly as before.
- **Danger zone**: uninstalling lives last in Programa, folded, under «Zona de peligro». *Why:* a
  destructive button must not sit between everyday ones.
- **Renders**: `spatialhub ctl hud` with `SPATIALHUB_HUD_SETTINGS=KEY` opens a section and
  `SPATIALHUB_HUD_SCALE=1.5` sets the scale. Screenshots of 3.0.36 at the three sizes are in the
  release notes.

## Interaction

- **A monitor chip's options open with a click, never by hovering.** A chip of a monitor with a lens
  ends in a small chevron; a click on the chip or the chevron drops its Full 3D and 2D-mode
  switches right under it (kept inside the window), and a click outside, Esc or B closes it. The
  controller opens it with A on the chip. Hovering only shows the monitor's full name after half a
  second, over the chip's own rectangle. *Why:* the old hover zone was the drop-down's invisible
  rectangle, which opened it over the tab row. [chip_menu.h](../src/chip_menu.h)
- **Gamepad parity.** Everything the mouse can do, the controller can do from the same hit box:
  the D-pad and left stick move the focus to the nearest box in that direction (over a grid,
  `gridMove`), A opens or confirms, B goes back, LB and RB switch sections or tabs. *Why:* the hub is
  used from the couch, mid-game. [pad_focus.h](../src/pad_focus.h) · [gamepad.h](../src/gamepad.h)
- **The focus ring is always visible** while the controller drives the panel. *Why:* without it the
  user cannot tell what A will press. [vkui.cpp](../src/vkui.cpp)
- **A page opens at the edge of the control that opened it** (3.1.2). Fondos and Efectos opened from their chips at the end of the
  tab row dock to the row's edge and put their way back on that edge, at the chips' end: a sheet sliding up from the bottom with
  its head along the bottom edge (or down from the top, under the pill), or a column sliding in from that side, standing on the
  bottom edge with its head there (the chips sit at the tab column's foot); in the window, the card's head moves to the bottom (a
  row at the bottom or a column) or stays on top (a row on top). Opened any other way they keep the left column. A hint that points
  at something (the Full 3D one) never shows over a page that hides its target. *Why:* the way back stays where the user just
  clicked (Rodolfo: «con el botón de retorno abajo si los abro desde ahí»). [chip_page.h](../src/chip_page.h)
- **Back unwinds one level**: the open menu, then the page, then the tab or pill that opened it,
  restoring focus and scroll where possible. *Why:* B must never throw the user out of a deep page.
- **One-time hints stop by themselves.** The controller wheel's pulse shows on the first 3 game
  starts, and Ajustes › Interfaz turns it back on. Any controller input dismisses the pulse.
  *Why:* a reminder, not a habit. [wheel_pulse.h](../src/wheel_pulse.h)
- **Notices and badges** say what needs attention where the user will look: a line at the top of
  Ajustes, a badge on the section or card, and the action button beside it. *Why:* updates and
  pending work should be found without hunting.
- **A button that starts work says so on itself** («Actualizando…», then the result or
  «Reintentar»). *Why:* a click with no visible effect gets clicked again. [preferencias.cpp](../src/preferencias.cpp)
- **«Cerrar y aplicar» for pending launch parameters.** Steam rewrites launch options when it exits,
  so pending lines are written only with Steam closed. The button closes Steam, writes them and
  reopens it; a running game is closed only after asking, and nothing is ever killed by force.
  *Why:* the user should not have to know about Steam's file handling.
  [close_and_apply.h](../src/close_and_apply.h)

## Content rules

- **Abbreviations get their full name in parentheses**: «Weft (generación de cuadros de
  SpatialHub)», «MAKO FG (generación de cuadros de MAKO Renderer)», «LSFG (Lossless Scaling Frame
  Generation)», and likewise DLSS and VRR. *Why:* not every user knows the acronyms.
- **Plain names over environment variables**: a launch parameter is shown by what it does
  («Profundidad real del juego (capa de SpatialHub)», «Contador de MangoHud») with the variable in
  small grey letters under it. *Why:* `NEURAL_FORGE_ENABLE` means nothing to a newcomer.
- **One line under a choice says what the chosen option does**, as «Adaptativo» in the FG menu
  already does; the technical term goes in parentheses. *Why:* Weft, FIFO, Mailbox and «Ritmo de
  salida» are jargon.
- **«Primeros pasos» says where to start**, adapted to the screen: on a 3D monitor the depth network,
  the games and «open a video full screen»; on a 2D one what ShaderHub does there (Weft, effects,
  neural rendering, a second card). Each step only while it applies, with one button; hidden for good
  with «Ocultar primeros pasos». *Why:* a new user did not know where to begin.
- **On a 2D screen, say ShaderHub, not «visor» or «trama»**, keep the FG tab open on the desktop
  (it edits «Juegos (por defecto)»), offer the depth network as optional in the first-run picker,
  and show the 3D monitor switch only where there is a 3D monitor («Usar este monitor 3D como
  pantalla normal (2D)»); while it is on, a notice says so and leads back to it.
- **Interface strings are Spanish** through `idioma::tr` / `idioma::trf`; new ones go at the end of
  `tools/traducciones.py` and `tools/traducciones_ru.py`. Code, logs and commits are English.
  *Why:* one source language for the UI, one for the code. [CONTRIBUTING](../CONTRIBUTING.md#language)
- **Show an option only where it applies**: per monitor, per GPU vendor, neural rendering only on
  an NVIDIA RTX 40 or newer, no 3D-camera options without the camera. When it cannot be known,
  offer a visual yes/no test right there. *Why:* an option that does nothing erodes trust in the
  rest. [neural_stage.h](../src/neural_stage.h)
- **Hide 3D-only items without 3D**: on a plain 2D monitor, or with the 3D monitor in 2D mode,
  hide weave, lens, calibration, Full 3D, depth and relief, parallax, 3D camera items and the
  «¿Ver en 3D?» prompts. What works in 2D stays: Weft, effects, neural, offload, plugins, Smoke and
  games. *Why:* part of «solo donde aplica»; a 2D user should only see what can act on their screen.
  [preferencias.cpp](../src/preferencias.cpp) (`sin3D`)
- **An option that breaks another is greyed with the reason**, and the CLI and `ctl` refuse it with
  the same line. The other option is never changed silently. *Why:* the user decides what to turn
  off. [option_conflicts.h](../src/option_conflicts.h)
- **No dead buttons.** «Quitar» or «Actualizar» appear only when SpatialHub has a way to do it
  (distribution package via pkexec, Flatpak, the tool's own uninstaller, its user folder); otherwise
  only the developer's link, or nothing. *Why:* «si les vas a decir que no puedes, no lo ofrezcas».
  [plugin_updates.h](../src/plugin_updates.h)
- **Keep warnings for disabled or unavailable options visible** on their row: VRR during 3D, the
  KWin compositor on the other card, a PCIe x4 link («enlace x4: no recomendado»), HDR, a camera
  that does not respond. Never hide them in a fold while the option is visible. *Why:* the user
  needs to know why something is off. [compositor_card.h](../src/compositor_card.h) · [offload.h](../src/offload.h)
- **Third-party tools only notify; only SpatialHub's own plugins auto-apply updates.** MAKO,
  gamescope, lsfg-vk, vkBasalt, Neural Forge and other authors' plugins offer «Avisar» or «No
  buscar». *Why:* we do not install other people's software behind the user's back.
  [plugin_updates.h](../src/plugin_updates.h)

## Settings and data

- **Calibration defaults may come from the author's measured unit; the user's own calibration always
  overrides them.** The head calibration looks up the user's line in `~/.config/spatialhub/head-calibration`
  (per monitor EDID and camera), then the packaged default by monitor model and camera, then none.
  «Volver a la calibración de fábrica» only deletes the user's line. Only the mapping is packaged,
  never anything that identifies who measured it. *Why:* a good start for everyone, and nobody's
  own setup is ever overwritten. [head_calibration.h](../src/head_calibration.h)
- **One calibration that centres first** (Cámara y seguimiento, «Calibrar la cabeza»): the centre dot
  is up alone while the tracker takes its straight-ahead reference again, and where the head points is
  not drawn until the tracker answers that it has it (`head-recentered`); once the head holds still the
  centre turns green and the rest counts from it. Then one edge or corner dot at a time, in a fixed
  order, each counted only after the cross stays on it and still for 1.5 s (`headcal::Hold`, the
  median of that window is kept; passing over never counts); it ends with each target's error and a
  grade. It reads the pose the tracker
  shares and never opens a camera. *Why:* one step for the user, and no cross drawn from a stale
  reference.
- **User choices live in `~/.config/spatialhub`**, never in the state folder. *Why:* they must
  survive state cleanups, and the user can back them up. [config_dir.h](../src/config_dir.h)
- **Per monitor by EDID** (`pantallas::keyOf`) for anything that depends on the screen, and **per
  game** where a game can override the defaults. *Why:* a 4:3 CRT at 75 Hz and the Odyssey at 165 Hz
  need different values. [pantallas.h](../src/pantallas.h) · [fg_defaults.h](../src/fg_defaults.h)
- **Runtime state lives in `~/.local/state`** (`odysseyvk`, and `spatialhub/plugins/<id>` for
  plugins): live commands, snapshots, logs and one-time marks. Cross-process UI state goes in the
  runtime directory. *Why:* it can be deleted without losing a choice.
  [Settings ownership](../CONTRIBUTING.md#settings-ownership)
- **Plugin settings live in `~/.config/spatialhub/plugins/<id>.conf`**; which plugins are on, in
  `plugins.conf`. *Why:* each plugin owns its file and updates never touch it.
  [plugin_catalog.h](../src/plugin_catalog.h)
- **Defaults**: Weft on at x0 in every game (no generated frames until raised), presentation
  «Justo a tiempo» the first time, neural rendering off but armed so it can be turned on live.
  *Why:* raising frame generation or enabling neural rendering never needs a game restart, and costs
  nothing until used. [weft_profile.h](../src/weft_profile.h) · [fg_defaults.h](../src/fg_defaults.h) · [neural_hook.h](../capa/neural_hook.h)

## Runtime safety

- **Moving UI above the viewer is never shown twice.** The wheel, the panel, notices and drag frames that sit over the Full 3D
  viewer are excluded from the desktop capture (KWin's `excludeFromCapture`), asked again once their window exists, so the viewer
  never shows a late, depth-displaced copy under the live one. Check it with a KWin script while the surface is up. The same over a
  game or a video in 3D, whose viewer falls back to the monitor stream when the window's stalls. Nothing of a surface above the
  viewer is written into the viewer's depth map: a map arrives every few frames, so anything placed in it trails what moves.
  *Why:* Rodolfo's 3.0.42 video: a trailing rim behind the wheel; the first ask came before KWin had made its window. Over games
  (3.1.2) the trail was the depth flattened under the wheel, 50 to 130 ms late.
  [wm.h](../src/wm.h) · [panel_ajustes.cpp](../src/panel_ajustes.cpp) · [wheel_capture.h](../src/wheel_capture.h)
- **Its motion does not wait on the compositor.** A held-back frame callback costs one refresh at most, and easing stays short
  while the user drags. *Why:* a surface covered by a fullscreen window may get its callbacks late. [overlay.cpp](../src/linux/overlay.cpp)
- **Every new overlay is measured for input-to-screen pace in Full 3D** against the plain desktop with `SPATIALHUB_PAINT_TRACE`,
  the virtual pad `tools/wheel_lag_pad.cpp` and `tools/wheel_lag_check.py`: repaint interval (p95), frame callback (median) and
  input-to-repaint (p95) within one refresh plus 4 ms, plus, in a Full 3D, game or video session, the capture exclusion asked once the
  window exists (`tools/test_wheel_capture.cpp` holds the depth-map half). *Why:* «integra una regla que prevenga eso en el futuro».
- **Every in-game feature of the layer registers with Smoke** (the crash monitor), which probes a
  feature when the game turns slow or stalls. The keep-3D ladder: full, then reduced (fewer times
  per second), then off; with the depth copy off, the viewer's depth network keeps the 3D. Decisions
  persist per game. *Why:* in 3.0.24 the depth copy took Spyro from 246 to 8 FPS and nothing said so.
  [feature_guard.h](../capa/feature_guard.h)
- **Smoke leaves the neural plugin's hook alone** (3.0.54): it never watches, holds, measures or
  switches it off, and an old `neural-hook` line in `~/.config/spatialhub/smoke` is dropped. The
  plugin guards itself: since spatialhub-neural 0.5.4 a watchdog steps aside when the card has run
  none of the plugin's holds for 1.5 s (frames pass untouched, it retries after 2 s and doubles the
  wait up to 60 s, logs it and reports it in its status file: `watchdog`, `watchdog_times`…).
  *Why:* the network's cost is the user's choice; in Raji Smoke switched it off for its own price
  (18.1 ms with it, 3.9 without) and the effect was gone. Rodolfo: «debe excluirlo». A model must
  still never freeze the game, which is the watchdog's job.
- **A chosen effect is never judged by how much slower it makes the game**, only by sinking it
  (under 30 FPS from over 45). The «times slower» rule is for plumbing such as the copies.
  [feature_guard.h](../capa/feature_guard.h) · [spatialhub-neural](https://github.com/the-cave-dweller/spatialhub-neural)
- **One game copy per launch.** `spatialhub game` marks the launch and stops a later copy of the same
  executable and command line while the first one runs. *Why:* Cyberpunk's launcher started four
  copies from one Steam launch. [game_copies.h](../src/game_copies.h)
- **Never overwrite a loaded `.so` in place.** Build the new folder next to the old one and swap
  them with one rename, only when no process maps them; otherwise defer. *Why:* a `cp` over
  `viewer.so` closed the Full 3D viewer. [plugin_updates.h](../src/plugin_updates.h)
- **Nothing opens the Odyssey camera (USB `04e8:20d7`) except the tracker.** Other code reads the
  shared head pose; listing cameras reads names from sysfs and never opens the node. *Why:* the camera
  admits one process, and a second one leaves it silent until the monitor is turned off.
  [camera.h](../src/camera.h) · [headshare.h](../src/headshare.h) · [ajuste.h](../src/ajuste.h)
- **No sudo from the app.** System changes go through pkexec, or the panel shows the command for
  the user to run. *Why:* the user decides when to grant root. [plugin_updates.h](../src/plugin_updates.h)
- **Stand-ins only in tests.** With `SPATIALHUB_TEST_STANDINS=DIR`, update and window commands run
  only programs in that folder and never reach the user's windows. *Why:* a test must not run a real
  `yay`, terminal or pkexec. [plugin_updates.h](../src/plugin_updates.h)

## Sessions, targeting and input

- **Let the service coordinate** which viewer owns capture, presentation and optics on each output.
  When YouTube leaves fullscreen, a compatible viewer presents the first Full 3D desktop frame on the
  same surface with the optics active; if another viewer takes over, use the handoff and restore the
  prior display state if it fails. *Why:* one owner per output avoids flashes and double presenters.
  [session.h](../src/session.h) · [panel_handoff.h](../src/panel_handoff.h)
- **Share the editor across modes; scope effects, presets and controller mappings** to desktop,
  video or game. Preserve profiles and launch arguments on upgrade, and prefer per-unit calibration.
  *Why:* a game's look must not leak into the desktop. [Calibration](PLATFORMS.md#the-calibration)
- **Target the game by store ID**, then its compositor window (a UUID on KWin), and resolve the
  saved display to its current connector. Wait for the game window while a launcher has focus.
  *Why:* launchers and connector renames otherwise move the wrong window.
  [stores.h](../src/stores.h) · [pantallas.h](../src/pantallas.h)
- **Request keyboard input only while editing text or recording a shortcut**; let clicks pass through
  passive overlays, and release the controller on exit. *Why:* the game keeps its input otherwise.
  [panel_ajustes.cpp](../src/panel_ajustes.cpp)
- **Frequent actions on the pill, detailed ones in the editor**; the FPS preview reuses the HUD
  widget with live or sample values. *Why:* one widget, one look. [vkui.cpp](../src/vkui.cpp)

## Validation

- **Render UI changes off-screen before merging**: `spatialhub ctl hud --w W --h H` with
  `ODYSSEYVK_HUD_PNG`, at 1366x768, 2560x1440 and 3840x2160, the last at scale 1.5
  (`SPATIALHUB_HUD_SCALE=1.5`, and `ODYSSEYVK_MONITOR_SCALE=1.5` for the card columns), in Spanish
  and English, in a throwaway HOME. Other knobs: `SPATIALHUB_HUD_SETTINGS=KEY` (one Ajustes
  section), `ODYSSEYVK_HUD_PANEL`, `ODYSSEYVK_HUD_ANIMA`,
  `ODYSSEYVK_HUD_CARDS_OPEN`, `ODYSSEYVK_HUD_ERROR_HINT`. *Why:* layout bugs show up at the extremes,
  and `ctl hud` renders are allowed during an active 3D session.
  [render_plugin_updates.sh](../tools/render_plugin_updates.sh)
- **Exercise the affected route end to end** (launch from Juegos, open Efectos with the controller,
  return to play) and report the environment and what you saw. For optical flicker or frame pacing,
  report what the physical panel or the game showed, or name the check that is still open. *Why:* an
  off-screen render confirms layout, not timing.
- **Never click game covers in panel tests**; use `golpe juego:ID 1`. *Why:* a click launches Steam
  and downloads its client.

## Process

- **Each release with visible changes carries its images.** The GitHub release notes show before/after renders of the
  changed interface (off-screen `ctl hud`, cropped, with nothing personal in them) and measured charts where they help,
  attached as release assets or committed under `docs/img` and linked; the README's pictures are updated when a feature's
  look changes. *Why:* Rodolfo: «each release with its visual improvements if needed».
- **VERSION is main + 0.0.2 per change**, checked again against main right before tagging, with a
  Spanish entry in `CAMBIOS.md`. *Why:* parallel branches otherwise ship the same number.
- **Releases go out as drafts**: merge with `--no-ff`, push, tag, wait for CI, run
  `tools/verify-native-release.py`, attach the native packages and checksums, and leave the draft for
  the coordinator to verify and publish. *Why:* a second check before users get it.
  [Release assets](../CONTRIBUTING.md#prepare-native-release-assets)
- **GitHub texts are English**: release titles, notes and announcements. READMEs stay concise, with
  install steps per distribution, links to the packages, and images of a scene over a desktop with
  windows, painted on the CPU (`ctl hud`), never a bare panel. *Why:* the release page is the
  project's front door.
- **Visuals in releases**: every release with visible changes carries before/after images or
  measured charts in its notes (the README's pictures come from `tools/readme_visuals.py`; charts
  only from measured figures, with the hardware and conditions on them). *Why:* users see what
  changed before they install.
- **Live tests take the bench lock** (`flock /var/tmp/spatialhub-bench.lock`), stay out of an active
  3D session, restore whatever they change and stop their own processes by PID. *Why:* several agents
  share one machine and Rodolfo's session must stay usable.
- **Before a release that touches the layer, the launcher or the game path**, run
  `tools/smoke_games.py`. *Why:* no unit test catches a game that slows down.
  [Local game smoke check](../CONTRIBUTING.md#local-game-smoke-check-before-a-release)
- **Licence**: SpatialHub is under the [PolyForm Noncommercial License 1.0.0](../LICENSE) since
  3.0.30; the author keeps all rights, including commercial use. Third-party code keeps its own
  licence. *Why:* anyone may use and change it for non-commercial purposes; commercial use needs the
  author's permission.
