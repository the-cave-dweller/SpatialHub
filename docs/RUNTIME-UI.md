# Runtime and UI guidelines

How SpatialHub's interface looks and behaves, what it may do on the user's machine, and how a
change gets shipped. Each rule has a one-line *why* and, where one exists, a link to the code
that implements it. Performance rules are in [Runtime performance](RUNTIME-PERFORMANCE.md#rules);
language and command rules are in [CONTRIBUTING](../CONTRIBUTING.md).

Trace the user's action through the current implementation before changing a rule. When an
interaction, compositor capability or measured workload calls for a different choice, explain
the trade-off and update this file in the same change.

- [Visual system](#visual-system)
- [Desktop and Console](#desktop-and-console) · [Store bar](#store-bar-and-accounts) · [QA](#desktop-and-console-checks)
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
- **Controller navigation.** Each action has a single category outside Home shortcuts.
  The dashboard owns navigation between categories. A child editor shows its own rows and local
  controls, with Back returning to its source tile. Hide shortcuts that point back to the active
  category and disable their input targets. Keep the regular desktop rail and combined list in
  the desktop panel.
- **VirtualHub** uses the provider's grey accent `#9AA7B4`, window `#101318` and raised surface
  `#1B2027` for a virtual window and explicit Guesthouse views. This presentation choice leaves
  output capabilities, game depth and device routing unchanged.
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
  Complementos first, then Pantalla y 3D, Fluidez (FG), Offload, Cámara y seguimiento, Smoke,
  Interfaz and Programa. Juegos e integraciones is one more tile on the desktop, and so is Mando,
  which opens the controller's page and shows whether controller mode is on. A tile has an icon,
  a short name, one line of live state («Weft x0 · Justo a tiempo») and a badge with a count, or
  «!» in red, when its section has a notice. Only the sections that apply on this machine appear.
  A category placed on the tab row leaves the tiles until it is taken off the row. Its tab is
  then the one place for it, and a notice or link that opens it lands on that tab.
- **Tile sizes** follow the available width and the monitor scale. Up to six columns fit at
  270 pt times the scale per column. A balanced last row can include the separately labelled
  page shortcuts. On a shorter panel the shortcuts can sit below the categories with the label
  alongside them. A side column requires multiple shortcuts and must leave the row count intact.
  Category tiles range from 72 to 192 pt high, with the icon beside the name and live state.
  The hint wraps to the panel width. Only the inner list needs the section index. Directional
  navigation skips the label between categories and shortcuts. [settingsgrid](../src/settings_sections.h)
- **One page per category on the desktop**: a tile opens that category alone, with all its rows
  in sight, in two columns when the width allows it. Its icon, name, state and notices are the
  page's title and appear once. The way out of a category is back to the tiles: the title carries
  no shortcuts to the other categories. A category that is also a tab has no way back either,
  because the tabs already do that. The bumpers walk the tabs from there, and the categories
  inside Ajustes. *Why:* the single list with an index that changed sides, the task cards that
  followed and the strip of icons in the title all let one category lead into another. Ajustes is
  the overview, and the tab row holds the shortcuts.
- **Mando** is a category like the others. Its tile opens the controller's page with
  «‹ Categorías» by the title and Ajustes lit on the tab row. Taken to the row it is a tab, and it
  leaves the tiles. It no longer comes onto the row by itself when a controller is used.
- **«‹ Categorías»** by the title (also Esc and the Ajustes tab) goes back to the tiles.
- **The controller keeps its list** (3.0.56): every section one after another, with LB and RB
  between them (labelled «LB · Fluidez (FG)»), the ring on each section's first control and B to go
  back. Efectos, Renderizado neuronal and Juegos e integraciones keep their own pages.
  [settingsindex](../src/settings_sections.h)
- **Pages that stay as they are**: 3D, FG, Integraciones and Mando fit one screen at 1366x768 or
  carry three groups or fewer, so an index there would be buttons that do nothing; Integraciones is
  also a catalogue, not settings. Efectos and Fondos are separate preview pages.
- **Each section ends with its «Avanzado» fold** for options most people never change
  (installed provider details and viewer priorities). A fold never hides the warning of a visible
  option.
- **GPU placement.** Show GPU names directly on the buttons. Keep Weft analysis, composition,
  the viewer and supported renderer controls visible when the per-effect list is collapsed.
  List the active shaders in processing order. Explain disabled routes next to the affected
  shader. Game profiles override defaults. Keep traffic estimates in diagnostics.
- **ShaderBeam starts off.** Separate the power switch, scan timing and GPU selection. First use
  selects automatic CRT scanning. Preserve explicit timing and power choices. Explain motion
  clarity, the brightness trade-off and potential flicker before the switch is turned on.
- **Every row is still made by the same code**, tagged with its section as it is made
  (`markSection`); only where it is shown changes. *Why:* clicks, ids, conflicts and scopes stay
  exactly as before.
- **Danger zone**: uninstalling lives last in Programa, folded, under «Zona de peligro». *Why:* a
  destructive button must not sit between everyday ones.
- **Renders**: `spatialhub ctl hud` with `SPATIALHUB_HUD_SETTINGS=KEY` opens a section and
  `SPATIALHUB_HUD_SCALE=1.5` sets the scale. Screenshots of 3.0.36 at the three sizes are in the
  release notes.

## Desktop and Console

Desktop is for direct manipulation and longer edits. Console is for choosing a game or an action from
across the room. Both open the same library, profiles and settings. Keep the selected display, game ID
and source of each setting across transitions. A switch of interface must leave the display layout,
GPU assignment and running applications alone.

### Desktop settings controls

Every button in the desktop settings is the same control: 32 pt high, a 10 pt corner, the same
type size and the same edge. Only its meaning changes how it is filled:

- **Primary**, in the accent: the row's own action, and what is on in a plugin card.
- **Plain**: opens or explains something («Página del autor», «Detalles»).
- **Danger**, a quiet red tint: removes or resets. Never solid red, which is the accent on a 2D
  monitor.
- **Off**: cannot be pressed now. It never lights up under the pointer.

Drop-downs, text fields, shortcut keys and segmented choices share that height, corner and edge.
A plugin card uses the common size when all its buttons fit and a compact one when they do not,
so no action disappears. The controller, Console and playback menus keep their own larger controls.

Check that each page has the same action IDs as the controller's rows and that its way back is
there at 800x600 and 1280x720, except on a category that is a tab. See the
[panel test](../tools/test_desktop_home_panel.cpp).

### Desktop library

Use Games as the default mouse destination. Treat the previous Home ID (63) as a compatibility
alias for Games (1). Keep saved tab order, explicit destinations and the existing ultrawide split.
When the library is empty, leave the store and account tools reachable.

Show the selected game with its full poster, landscape when available and stable controls.
Use a single scroll offset and one navigation strip. The feature occupies two or three cells in the first
row on wide panels. Each subsequent row starts at the left edge. Favourites and Recent are
filters. With Installed in sight and no search, the starred games also take the rest of the
first row as a carousel with Console's projection, in the order they were starred. The front
jacket is the featured game when it is starred. A click on a jacket selects that game, a second
one launches it, and the row waits for the second click before it turns. A right-click on a
jacket holds the carousel and opens a menu with the title and **Remove from favourites**.
Only choosing that action removes the star. Escape, the close button or an outside click
dismisses the menu without changing the selection. Track the game by its store-qualified ID
across catalogue refreshes. More favourites than
fit turn as a ring. The pointer turns the row: beside the front jacket it carries the row towards
the nearer end of the band, faster the closer it is to that end. Over the front jacket the row
stays still, and a click holds it until the pointer moves on. With animations disabled the
pointer does not turn it. Two arrows facing the heading turn the row a jacket at a time, and so
does the wheel while the pointer is over the row, in either axis. Turning does not change the
featured game. In a row with ends, the arrow that leads nowhere is left out and the wheel moves
the page again once the end is reached. A jacket under the pointer may rise over the toolbar's
strip while the row sits right under it. The covers begin on the next row. Without favourites, or on a panel too
narrow for the row, the covers start beside the feature. Place search below the feature when space allows. Dock it at the top as the feature scrolls out.
Keep store access and the list selector fixed. Search across the combined local catalogue by default.
Show store and install status in a bounded results drawer. Up and Down navigate the matches, Enter
on a highlighted match or a single click selects its feature without launching or installing.
Keep Hidden isolated, including during search. An explicit list selection refines a submitted query. Clip hits and art together.
Project the poster, its rim and the centres of the corner controls together.
Keep hit areas aligned to the projected controls and inside the original tile. Keep captions still.
Horizontal desktop tabs use the dashboard underline and preserve the full clickable area. Respect disabled animations. On narrow surfaces stack the
feature above the catalogue. The alphabet jumps to the first row with each initial and its star
returns to the favourites. The alphabet follows the pointer to either side. Omit the ordinary thumb and its drag target
while the index is visible. Keep the thumb for long lists without an index.
Keep search and list selection reachable for empty results. Recent uses play order.

Pin Games, 3D on compatible displays, Smoothness, Integrations and Settings along the top by
default. Honor saved pins and explicit edge choices. A controller connection, held axis or repeat
must leave the desktop layout alone. A fresh Confirm or Menu press enters the dashboard from
the regular desktop, and so does a direction while the desktop library is in sight. Once a controller has been used in that visit, moving the
mouse 48 points reopens the desktop library on the same display, with the same game selected. The
travel counts from where the pointer rests 0.3 s after the last controller input, so the pointer
that the controller itself drives on the desktop cannot trigger it. A dashboard opened with its
button keeps the pointer for its own targets. Keep controller tests, modals, editors and in-game input separate.
Exercise [the wheel transition](../tools/test_wheel_library.cpp) at multiple refresh rates. The
alphabet marker and the transition between the wheel and dashboard require independent clocks.

A single click selects. A second click on the same installed entry within 380 ms launches it.
Keep the star, gear, 3D switch and Play independent. The gear and the plug in the feature open
one overlay bound to a store-qualified game ID. Consume external clicks and Escape there.
The overlay exposes compatible controls, effects, advanced profile, Steam product link and hide.
Guesthouse entries lead to Windows Support. Keep the main Integrations tab global.

Hidden games can only be restored here. Not installed uses the existing account inventories
and explicit confirmation for Epic, GOG and Amazon. The Steam Library action delegates
installation to the client. Show previous Steam games only when the account history and the
local game catalogue agree. Keep those candidates outside game launch, integrations and
controller lists. Only the explicit Install in Steam action can request installation.
Never infer account ownership from artwork, history or incomplete downloads.
There is one library: the switch for the game's real depth in all games is in its footer, and
store tabs retain their sign-in controls.

Share a store-qualified game ID across the two surfaces. Ignore stale, hidden or uninstalled entries.
Use the last played game after a new session. Never treat the saved selection as a launch request.
Run [layout checks](../tools/test_desktop_home.cpp) and [panel checks](../tools/test_desktop_home_panel.cpp)
with an isolated profile. Exercise both tab numbers.

### Shared design tokens

Use the named values in [marca.h](../src/marca.h), [Hud::paleta](../src/vkui.cpp) and the
[dashboard renderer](../src/pad_dashboard_hud.inc). The reference sizes below are in layout units
before scaling. Change the shared value and check both views when revising the system.

| Element | Reference | How to apply it |
| --- | --- | --- |
| Surfaces | `ventana`, `elevado`, `filo`, `suave` | Window, raised tile, edge and tinted control background. The standard blue palette uses `#0C0F14`, `#18202B`, `#2E3A4A` and `#1C2A42` respectively. |
| Mode accent | `marca::accent` and the active palette | Regular displays use ShaderHub red. On a 3D display, resolve OEM purple, Performance amber, live DLSS green and SpatialHub blue in that priority order. Keep the accent local to the selected output. |
| Text and highlight | `ink`, `dim`, `panelLight` and the dashboard's `light` | Mix the current accent 84% toward near-white for primary text. Mix the elevated surface 75% toward that text for secondary labels. The focus highlight mixes the accent 26% toward near-white. |
| Typography | Barlow, measured at the rendered scale | Use the bold face for hierarchy. Console uses 40 for the brand, 30 for tabs, 22 for footer prompts and 21 for display details. Allow translated labels and fallback glyphs to fit. |
| Dashboard geometry | 1440 × 820 reference, centered and aspect-fitted | Multiply the smaller viewport ratio by 0.978 for Console, 0.925 for the desktop dashboard and 0.747 for compact playback. Keep ordinary editor controls on the responsive panel grid. |
| Content and focus | 12 columns × 6 rows, 1336 × 477 content area, 16 gap | Use the same tile rectangles for navigation and drawing. Keep a 22-unit outer radius. The focus edge grows from 1.25 to 3.85, with a short lift and a soft glow. |

A single stable header identifies the mode and output. Show Hz and FPS only from current readings.
Give Home one central action, the recent game when available or the library otherwise. Reserve the
footer for controls that work now. Keep the desktop Console button in the gap between displays and
quick actions. Show the controller icon alone when its label cannot fit. Below 42 scaled units,
omit the button and retain another way to open Console.

### Desktop controls

- Group adjacent settings on one surface within a column. Keep the section heading and its live state.
  A passive label that repeats the heading can have zero height. Keep its row ID for existing actions.
- Align standalone switches on the right when their label fits. Show a check in the active knob.
  Keep compact checkboxes where a switch would crowd a label, a drag handle or a removal action.
  The row and its switch trigger the same action unless the row has a separate expansion target.
- Draw field borders inside their hit areas. Show the selected dropdown option with a check
  and highlight. Keep disabled choices dim and distinguish an inactive power action from a selection.
- Reserve space for slider values and shrink the track before clipping a long label. Leave the
  controller, live preview and playback layouts independent. Respect the user's saved tab positions.

### Loading Integrations

Show the local defaults and allow scrolling and expanding sections while Steam folders are
being checked. Keep changes, per-game settings and write status unavailable until the checks
for the current catalogue finish. A library refresh supersedes checks for an earlier catalogue.
The panel uses up to three concurrent folder readers. Closing the panel stops new work.

### Store bar and accounts

Use **Games & stores** to reach the existing Games view from Console. Apply the same store order
to the regular and split layouts. Preserve entries with no games when they offer account access.
A title, an icon, a hover effect and a store filter must agree on the same entry.

- Measure the space after the visible title. Reserve 18 scaled units before the right edge or Back
  control. Use the available width of the Games half in split view. A repeated title hidden by a
  side tab consumes no extra width.
- Start with a 32-unit button and a gap up to 7 units at panel scale. Fit all stores in the span.
  Measure all localized names at 14 units before showing labels. When the row would overflow, use
  icons throughout, with the initial as a fallback for a missing icon. Shrink the buttons only as
  needed. Keep the icon inset at 16% of the button size.
- Retain the selected underline when hover moves. Display the hovered or selected name and game
  count in spare space. Fall back to hover help when it does not fit. Hover must never sign in,
  change the filter or launch a game.
- Keep one `panelStores_` rectangle per button. Route pointer and directional focus through
  `HitPanelStore` and `stores:view` with the original index. Preserve store-qualified game IDs,
  installed and hidden filters, and per-game launch options. Account actions belong to the
  selected store's existing view. Never collect store passwords or payment details in the overlay.

#### Steam store navigation

Build a [store request](../src/steam_store.h) from an explicit action. The existing Store buttons
use the catalogue. A future game detail view can request a product without changing the launcher.

```cpp
const auto surface = fromController ? steamstore::Surface::Controller : steamstore::Surface::Desktop;
auto catalogue = steamstore::Request::home(surface);
auto product = steamstore::Request::product(surface, game.id);
```

Offer the product action only for a Steam entry with a valid request. Keep the original store ID.
The parser accepts canonical nonzero decimal AppIDs that fit a 32-bit unsigned integer. It rejects
shortcuts outside that range and IDs with other store prefixes. A valid number proves neither
availability nor ownership. Use the request's optional webURL() only for an explicit public link.
Keep store navigation separate from game launch, installation, account, and profile actions.

Pass one request through DashboardVisit::steam and the [session handoff](../src/console_session.inc).
Release the panel's input and remove the layer before dispatch. Reject requests over a game or
managed video. Desktop opens the requested destination once. On controller, wait for a focused
fullscreen Steam client before sending the destination. If KWin observation is unavailable, send
the ordinary client link once. A timeout, cancellation or change of task must leave focus alone.
The [Linux adapter](../src/linux/steam_client.h) tries native Steam, a detected Flatpak installation
and the registered protocol handler in order. A successful launch only confirms that a handler
started. Steam owns account access, the cart and checkout. Never infer a purchase from window focus.

Run [route tests](../tools/test_steam_store.cpp), [isolated dispatch tests](../tools/test_steam_client.cpp)
and [return checks](../tools/test_console_route.cpp) before binding another store action.

Weft is included. Keep the optional neural rendering plugin distinct from the external Neural Forge
integration. Detect Neural Forge only when installed and gate actions on the capabilities reported by
that installation. The same discovery rule applies to MAKO and LSFG. Never offer downloads,
installer buttons or first-run recommendations for these external integrations. Keep existing
settings, removal controls and update checks for installed components.

Show the model selector only when the current use has a working alternative to Weft. A video
can use the MAKO FG host independently. A game needs the MAKO Vulkan layer and either that host
or Lossless.dll. The standalone lsfg-vk layer has its own catalogue entry. It cannot substitute
for the game DLL. Refresh the visible controls, pointer targets and controller focus together.
Opening a menu or losing a provider must leave the saved choice untouched.

### Windows Support

Keep [Windows Support](WINDOWS-SUPPORT.md) in Integrations. Show a single install action until Guesthouse is available, then expose its own tab. Release the overlay input grab during setup. Show the machine ID, ISO, disk path, resource values and per-machine permissions before confirmation. Keep application removal and permanent disk deletion separate.

### Navigation, accessibility and motion

- Home, Games, Picture, Tools and Settings keep their order. Skip Games during video playback. Show up to
  five covers in the carousel or six consecutive rows in list view. Keep neighbours visible at
  the end of the list. Move the initials towards the selection in a wave without a backing rail. Index installed games with the desktop sort keys.
  Keep the Home order intact. Offer Stores even for an empty library. Preserve previous shortcuts
  without exposing pin controls or drag hints in the controller interface.
- Open Games first when titles are available. While a game runs, reuse the launch mat with
  a localized Now Playing label. Keep up to four grey covers behind it, without actions or input
  regions. Back to game dismisses the Hub. Preserve the circular launcher. Check live activity
  again before handing off any new launch.
- Maintain a visible outline, active-tab underline, text and button hints. Color, movement and hover
  must never be the sole cues. Test long names, missing art, high scaling, a disconnected controller
  and swapped confirm buttons. Publish only valid hit targets. One click on a cover opens a prompt.
  A separate confirmation launches it. Back cancels the prompt before it can leave Console.
- On the Console dashboard, match the D-pad and left stick to arrow keys, LB/RB to Shift+Tab/Tab,
  LT/RT to Page Up/Page Down, and confirm/back to Enter or Space and Esc or Backspace. Use X for
  Steam Store and R3 or F7 for store filters. Y changes the library view or opens Settings elsewhere. Respect controller
  bindings and show the app ID on per-app 3D actions. View or F6 opens the screen selector outside
  playback. Recheck the selected Wayland connector before moving the Hub. Never change the game
  or desktop display configuration as a side effect.
- Drive every regular desktop menu with directional focus. Left stick and D-pad navigate, right stick
  scrolls and a left stick click explicitly enables precision pointing. Keep the game and video overlays
  independent. Avoid moving hit boxes under the pointer when input changes.
- Resolve button assignments before selecting labels from the active layout. Carry that layout into
  the editor, side guide and both keyboards. Test generic, DualShock, DualSense and Nintendo prompts.
  One Back action dismisses only the foremost layer. Preserve the launching tile and section when
  returning by controller, header click or Escape.
- Use the elapsed-time [motion model](../src/dashboard_motion.h). Focus uses 120 ms. The carousel and list travel for 185 ms. Cover reflections
  run for 720 ms with a 170 ms stagger, or 1050 ms with a 220 ms stagger for the subtle idle pass.
  Keep labels stationary and clip the reflection to the art. A quick reversal must preserve the
  current pose. With animation disabled, retain the static focus and skip the idle timer.
- Share frame and input scheduling with the existing surface. Decode only the featured cover and
  visible shelf away from the input loop. Avoid store scans, network calls and device waits in paint.
  Repaint while input, artwork, telemetry or motion changes. Rest between passes. Compare p95 frame
  and input times alongside medians, including uploads, synchronization and GPU transfers.
  Follow the [performance rules](RUNTIME-PERFORMANCE.md#rules).

### Plasma session behavior

Opening `spatialhub settings --console` or the Console action uses the current Plasma Wayland session.
Keep the compact launcher in control during a game or video. Console and the desktop dashboard share
desktop pins. Restore the section and title after returning from an editor. The Console surface may
take keyboard input while visible and must give it back on every exit path.

Guide alone opens the desktop wheel on a short release. The Hub tile opens the dashboard. Holding it for 1.5 seconds opens Console
once on a free Linux desktop. Require fresh input after a reconnect. Respect the Steam preference,
held-button combinations, media controls and VM ownership. Keep the controller hint in sync with ownership.

Keep **Startup** in **Settings → Interface**. Default to Desktop and require an explicit sign-in request
before opening Console automatically. Remember the chosen surface only after it opens or the user leaves
it. Keep the value through game handoffs, editor visits and session shutdown. Never use unlock, a service
restart or controller connection as a sign-in event. Exercise [gesture](../tools/test_console_gesture.cpp)
and [startup](../tools/test_console_startup.cpp) checks with an isolated profile.

Reuse the existing Heroic, Lutris and Faugus launcher routes. Epic Games, GOG and Amazon Games use
the existing browser sign-in and panel confirmation through Legendary, gogdl and Nile when supported.
Keep the account's library separate from the installed-game shelf.

Use the [KWin adapter](../src/console_windows.inc) and [return policy](../src/console_route.h).
Follow the active game by store ID and window UUID. Allow 45 seconds to identify Steam or 120 seconds
for a game, and one second for a replacement window on exit. A timeout, a different focused task,
a minimized game, a checkout dialog or a lost compositor connection must leave the current task
undisturbed. Release the old layer, input grab and panel PID before starting the next action.
[Session handoff](../src/console_session.inc) · [User guide](CONSOLE.md)

## Interaction

### Controller dashboard

The following launcher and radial-menu behavior describes the Linux overlay. The Console controls
and shared rendering rules above also apply to the Windows viewer.

- A short Guide tap on the desktop or in a game opens the radial launcher. Console and video
  open the dashboard directly. The radial Hub button opens the compact dashboard on the same layer. Back cancels a
  prompt, returns from a destination to its tile, then from the game dashboard to the circle.
  Guide dismisses the launcher. Re-arm the left stick at neutral between the two views.
  *Why* — the short route to game actions stays available without moving through a library.
- D-pad and left stick move focus. LB/RB switch sections. Move horizontally through games
  and vertically by letter in the carousel. Swap the axes in the list. A selects. Keep per-context bindings, confirm-side preferences,
  monitor accents and motion settings. The right stick moves a compact launcher.
  The dashboard is a controller entry surface. Explicit effects pages and mouse launches
  retain the existing editor.
- Select tools using the active viewer and output. Keep playback and games on the current
  title, with a way to resume. The desktop lists installed, visible games. Recheck the
  selection before launching through the existing library action. Retain only the first
  cover and the visible shelf. Load artwork locally off the input loop.
- When a game only has a small icon, compose a portrait with its title. Preserve
  complete square album art by extending the edges. For installed games with no
  image, show a stable landscape and title. Check for real art before consulting
  the generated poster cache so a new cover replaces it at the next scan.
- In Games, turn the visible covers in order on entry and on shelf changes. Move the
  diagonal reflection in artwork coordinates so that it follows the tilted surface.
  Keep the labels fixed while focus moves. Reuse the controller poll for a lighter pass
  after ten seconds. Let the renderer rest between passes and during confirmation.
  Skip both the movement and the timer when animations are off or artwork is absent.
- Check the graph with `tools/test_dashboard.cpp` and timed motion with
  `tools/test_dashboard_motion.cpp`. For offline testing, `ctl hud` accepts
  `SPATIALHUB_HUD_DASHBOARD=page,focus,confirm` alongside `ODYSSEYVK_HUD_PAD_LAUNCHER`.
  Page -1 in game mode selects the circle. The animation script takes the same arguments
  after `dashboard`.
  [Navigation](../src/pad_dashboard.h) · [Drawing](../src/pad_dashboard_hud.inc) ·
  [Motion](../src/dashboard_motion.h) · [Routing](../src/pad_dashboard_panel.inc)

- **A monitor chip's options open with a click, never by hovering.** A chip of a monitor with a lens
  ends in a small chevron; a click on the chip or the chevron drops its Full 3D and 2D-mode
  switches right under it (kept inside the window), and a click outside, Esc or B closes it. The
  controller opens it with A on the chip. Hovering only shows the monitor's full name after half a
  second, over the chip's own rectangle. *Why:* the old hover zone was the drop-down's invisible
  rectangle, which opened it over the tab row. [chip_menu.h](../src/chip_menu.h)
- **Controller navigation** uses the same visible controls as the pointer. The D-pad follows
  the grid across viewport boundaries, skipping disabled covers. The left stick moves the
  pointer for free positioning and dragging. A activates the focus. B closes the foremost
  dialog, menu or editor before returning to its parent.
  LB and RB switch sections or tabs. In Juegos, LT and RT switch tabs, Y changes views and
  X opens the selected game's integrations from the grid or carousel. On a foldable effect
  the label opens its options and the switch has separate focus.
  [pad_focus.h](../src/pad_focus.h) · [gamepad.h](../src/gamepad.h)
- **Round shortcuts** for Efectos, Fondos and Renderizado neuronal share one row above Ajustes
  on a vertical rail. Their availability follows the active context and installed plugins. Only
  the rail carrying them widens as needed to keep each target at least 28 points wide.
  The D-pad reaches enabled shortcuts. LB and RB skip them.
- **Controller hints** use a dedicated bottom strip on the full hub from 1120 × 600 virtual
  points. The View button can fold the guide. Narrow windows and floating previews keep the
  side guide. The layout uses the available height after accounting for the expanded strip.
- **Reorder with the D-pad** by holding A for 450 ms on a title-bar action or an effect. Move
  by one slot per step. A saves and B cancels. The preview keeps expanded effect children with
  their parent. Disconnecting cancels the preview.
- **Type with a controller** in the panel's own fields. A types, holding A on a supported letter
  chooses its accent, X adds a space and B deletes. Menu accepts and Y or View cancels.
- **Return to the selected game** by its identity, including the carousel and recent games.
  A reconnect waits for release. During play use Guide to give the panel control again.
- **Head parallax** in the Normal and Performance pill menus shares its settings with
  Efectos → Rendimiento. Games and videos are independent. Off keeps 3D relief and lens
  tracking. Horizontal is the native default. Both uses the current depth map and a filtered
  vertical offset capped at a quarter of a half-eye distance. Existing guest calibration remains
  in effect until explicitly configured. A zero base gain prevents motion. Steady filters
  small changes near rest. Direct SBS and desktop controls remain separate.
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
- **Write new code, identifiers, comments, log messages and commits in English.** Keep compatibility
  keys, command aliases and existing translations intact. Spanish remains the source language for
  user-facing strings in `idioma::tr` and `idioma::trf`. Append new entries to `tools/traducciones.py`
  and `tools/traducciones_ru.py`. Regenerate the language table, check placeholders and verify the
  translated controls at runtime. [Language and localization](../CONTRIBUTING.md#language)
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
- **Angles on request.** A viewer measures the head's direction while one of its own options needs
  it, and also while the panel calibrates or a recentre waits for its answer
  (`headcal::Tracker::wantsAngles`, at most 30 s for a recentre nobody can answer). *Why:* with Gaze
  and head tilt off the face model was idle, every recentre came back `noangles` and the calibration
  said it could not see the face. [head_calibration.h](../src/head_calibration.h)
- **A rest that follows the head.** The 3D desktop's tilt counts from the median of the last 16 s of
  poses near the current rest. A head held elsewhere for 12 s gets a rest of its own, up to three are
  kept, and returning to one takes it up at once. *Why:* a rest taken once stayed wrong after any
  change of posture until someone asked for a new one. [head_rest.h](../src/head_rest.h) ·
  [test](../tools/test_head_rest.cpp)
- **Nobody in sight.** The lattice keeps the last pose for 3 s, goes to the nominal pose over 2.5 s
  and returns to the measured one within 1 s of seeing a face. The parallax keeps its own rest.
  *Why:* the picture stayed aimed at an empty seat. [head_away.h](../src/head_away.h)
- **One face followed.** Among several faces the tracker keeps the one nearest to where the followed
  one was last measured (2.5 eye separations, 3 s). A new search takes the nearest, most centred face
  among those the detector is about as sure of as of its surest. A single face is taken as before,
  and the jump guard still judges the pose. [face_choice.h](../src/face_choice.h)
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
- **Limit keyboard ownership to active controls.** The desktop editor requests keys during text entry
  or shortcut recording. Console accepts navigation keys while visible. Let clicks pass through passive
  overlays and release keyboard and controller input on exit. *Why:* the game keeps its input otherwise.
  [panel_ajustes.cpp](../src/panel_ajustes.cpp)
- **Playback controls.** The controller and explicit shortcuts open the full 44-point row directly.
  At startup and on mouse entry, show a 40-point preview. Treat the entire preview as one target.
  Its first click expands the row without changing any setting. Keep the row open until the usual
  dismissal. Power controls 3D, the source selects rendering, and the preset opens the detailed menu.
  Keep Conversion and SBS next to each other. Reuse the HUD widget for the FPS preview.
- **Playback controls.** Match the rounded surfaces, selected controls and mode accent across the
  GPU drawer, frame generation and Manual. Leave room for the pill on short displays. Keep disabled
  options visibly distinct and preserve the same locks for mouse and controller. The pill hides after
  two seconds away from it. Pause dismissal during a drag, controller navigation or an open menu.
- **Overlay layout.** The shared editor under Interface uses a draft. Save persists the normalized
  travel and angle in `hud_layout` and sends the same value to the viewer. Untouched elements
  use the defaults below. A positioned FPS readout stays independent of the pill and drawers.
  Playback controls and drawers take their reveal strips to the nearest edge. Separate coincident
  strips so that each remains reachable. Use the same transform for drawing, pointer input, slider
  travel and controller targets. Leave calibration points and scene-aligned effects in scene space.
  [Layout](../src/hud_layout.h) · [Interaction tests](../tools/test_hud_layout.cpp)
- **FPS.** Preserve Full, Pill, Square, Compact and Basic. Default to Full in games and keep video
  opt-in. With the compact pill visible, show a passive total beside the row. With the pill hidden,
  use the frame generation header when that drawer is open. Otherwise restore the chosen style at
  the top right, including while the GPU drawer is open. Never substitute a frame generation target
  for the current reading. [Playback checks](../tools/test_playback_menus.cpp)
- **Opening lights.** Use the current mode accent and the same reveal strips for input, the editor
  preview and the opening animation. The default edges are top for the bar, right for frame
  generation and left for the GPU menu. At a corner use the orientation to break the tie.
  Only available menus share the edge at startup. Leave the center shortcut, controller and menu input
  unchanged. Pulse twice above a steady base, skip the pulses when animations are disabled, then fade
  out. Later videos use a shorter light-only hint.
  Use `SPATIALHUB_HUD_LAYOUT` with a saved `hud_layout` value to reproduce a layout in `ctl hud`.
  [vkui.cpp](../src/vkui.cpp) · [vkview.cpp](../src/vkview.cpp) · [HUD checks](../tools/test_compact_pill.cpp)

## Validation

### Desktop and Console checks

For every UI change, compare two configurations of the same build at the same size and language.
Keep paired previews when reviewing visual changes.

| Configuration | Expected behavior |
| --- | --- |
| Clean | Weft controls work directly. No empty picker, external download prompt or hidden focus target appears. |
| With integrations | Installed providers appear where supported. Existing profiles, controls and update paths remain reachable. |

Repeat after installing, removing and restoring an integration externally. Include a partial
installation and a saved profile referencing the missing engine. Check desktop, controller and
edge menus, first run and the plugin catalogue. Exercise the cases in
`test_playback_menus.cpp`, `test_option_conflicts_panel.cpp` and `test_plugin_catalog.cpp`.

1. Record the build, platform, output, scale, refresh rate, language and input device. Use an isolated
   profile and local fixtures. Compare the same views before and after the change. Keep account data
   and personal artwork out of screenshots.
2. Exercise a 640 × 460 desktop window, 1280 × 720, 1366 × 768, 1920 × 1080, 2560 × 1080 ultrawide,
   2560 × 1440 and 3840 × 2160 at 1.5 scale. Check both tab orientations, split and single layouts,
   all applicable mode accents, empty and populated libraries, several store counts and missing icons.
   Check button bounds, the Back target, the selected underline and name/count help at the width
   where labels disappear. Verify every displayed store routes to the same account view after resizing.
3. Traverse the five sections with controller, keyboard and mouse. Exercise 0, 1, 5 and 6 visible
   games, a hidden title, late artwork, a fourth pin, reversed confirmation, rapid input, cancellation
   and focus after returning. Use simulated launches for checkout, failed launch and loss of focus.
   Keep live credentials, purchases and real game launches out of layout tests.
4. Compare motion on and off, including a complete idle interval, then record frame pacing and
   input-to-repaint measurements on the actual target display. Separate automated coverage, visual
   review and live observations in the report. Identify any untested platform or route.

On Linux run [dashboard navigation](../tools/test_dashboard.cpp), [motion](../tools/test_dashboard_motion.cpp),
[Console input](../tools/test_console_input.cpp) and [window routing](../tools/test_console_route.cpp).
For the Console render set `ODYSSEYVK_HUD_PAD_LAUNCHER=desktop`, `SPATIALHUB_HUD_CONSOLE=1` and
`SPATIALHUB_HUD_DASHBOARD=1,0`. For the desktop store strip use `ODYSSEYVK_HUD_PANEL=1` instead.
Check game capture exclusion, ordinary desktop and Full 3D separately where supported.

### Linux panel and game validation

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
  3D session, restore whatever they change and stop their own processes by PID. *Why:* concurrent
  tests on a shared machine can disrupt each other and the active desktop session.
- **Before a release that touches the layer, the launcher or the game path**, run
  `tools/smoke_games.py`. *Why:* no unit test catches a game that slows down.
  [Local game smoke check](../CONTRIBUTING.md#local-game-smoke-check-before-a-release)
- **Licensing**. From 4.0, use the [SpatialHub Personal Use License 1.0](../LICENSE) for
  the author's own work. Retain the [prior licenses and notices](../LICENSES/README) in
  packages and keep separate contributions under their original terms.
