# SpatialHub · ShaderHub — a 3D and depth runtime for Linux: glasses-free 3D on the Samsung Odyssey 3D (G90XF), and shaders, depth and frame generation on any display

> This is the **full reference** (it was the README until v1.18). The short, illustrated overview is the [README](../README.md).

> **A runtime, not one more app.** SpatialHub sits between games, videos and the desktop and the screen, and provides
> 3D and depth to them: the game's own depth (or a network's), the two views and the weave for the lens. It is built into
> the desktop, the game launchers (Steam, Heroic, Lutris, Faugus; Epic, GOG and Amazon with your account) and the tools
> around games (gamescope, MAKO, ReShade, Neural Forge), and turns itself on when something needs it.

> **Two faces, one runtime.** On the Odyssey 3D it is **SpatialHub**: everything below. On any other display it is
> **ShaderHub** (in red): the games list, ReShade effects, integrations and frame generation, with the 3D parts switched
> off. The display chips at the top of the panel select the display. The Linux commands are `spatialhub`, `spatialhub-panel`
> and `spatialhub-workshop`. The systemd unit and state and data paths keep their historical names. [Public commands and compatibility](../CONTRIBUTING.md#public-commands-and-compatibility)

**English** · [Español](REFERENCIA.md)

SpatialHub drives the Samsung Odyssey 3D G90XF (lenticular lens + eye tracking) on **Linux with
Wayland** (KDE Plasma). It turns the lens and the monitor's 3D mode on, weaves the two views for
your eyes, follows your head with the monitor's own IR camera, and turns everything off again when
you leave. Samsung only ships software for Windows; this is a from-scratch C++/Vulkan port.

What you get:

- **Side-by-side and top-bottom videos** in 3D, from any player or browser in fullscreen.
- **Normal 2D video → 3D** with a depth network that runs on your GPU (open model, downloaded once).
- **Games** from your Steam library, each with its own 2D/3D switch.
- A floating **settings panel** over the desktop or the video, in **7 languages** (English,
  Español, Français, Deutsch, 中文, 日本語, Русский), updates from this repository and a one-click
  uninstall.

![The pill and its relief menu](img/pill.png)

## New in 2.0

- **Full 3D mode** (KDE Plasma): the whole desktop in 3D on the Odyssey 3D, each window at its depth. The one with the focus sits on the
  screen's plane, where what you see is where you click; the others go behind in their stacking order, the wallpaper behind them all, and
  your head moves what is behind against the plane. A change of focus travels, it does not jump. Videos inside windows get their own
  depth; a game takes the depth chosen for it, and at full screen it is that game as always. Only on the 3D monitor (a second monitor
  stays as it is). Its switch is in the top bar, its settings in the 3D tab.
- **Every store in Games, one list**: Steam, Heroic, Lutris and Faugus as they are, and Epic, GOG and Amazon with your own account
  (legendary, gogdl and nile, which come with Heroic): sign in from the store's icon next to *Games*, see your whole library, install,
  stop and uninstall from the covers. What is not installed goes apart, with a search. Integrations go into each store's own fields,
  or into the launch itself for the ones SpatialHub starts. `spatialhub stores`.
- **Controller mode**: the central button opens the hub over a game or a video, and the panel without a session; D-pad and stick move a
  focus ring like on a console, A picks, B goes back, the bumpers change tabs, Games is a carousel (Y for the grid). The game does not
  get the controller while the hub has it. Settings → Interface: the central button can be given back to Steam.
- **Ultrawide**: Games always in sight in one half of the hub (since 1.89).
- **A 3D and depth runtime**: how SpatialHub is described now, built into the desktop, the launchers and the tools.
- Also: screen savers and the system's or a video as wallpaper, a cleaner ShaderHub pill, frame generation from the right edge.
  This release used PolyForm Noncommercial 1.0.0. See the [license history](../LICENSES/README).

## New in 1.89

- **Ultrawide** (from twice as wide as tall, on the desktop): Games stays in one half of the hub, with its letters in between, and the other tabs go in the other
  half; a cover's gear opens its settings beside it. Settings → Interface → *Games, on this wide screen*: left, right or as a tab, for each monitor
  (`~/.config/spatialhub/panel-juegos`). The covers at the front are smaller and more. The previews and the debug view stay full screen with their column.
- **Integrations**: parameters, commands, game options and gamescope's in lists with a checkbox and a cross; the resolution in one place; what depends on something else only
  comes out with it.
- **The tabs are dragged** to the order you like, and the Language option too. The keyboard shortcuts are in Settings.
- **The settings are in `~/.config/spatialhub`** (1.87); `~/.config/odysseyvk` stays as a link for earlier versions.
- **The covers at the front** after 8 s, never showing their back and tilting more as you look up and down.
- **Reporting a bug** takes the hub out of the browser's way.

## New in 1.82

- **The panel, rearranged**: the tabs in a low row at the top and the quick options in another at the bottom, dragged to the order you like. The short lines at
  the sides make it wider or narrower, on each monitor; what each tab and option has comes out with the mouse on it.
- **Games**: favourites and recent at the top, then by letter, and an eye that hides. No bars: the lists scroll with the mouse near their edges. Left alone, the
  covers come to the front; inside a game, *Now playing*.
- **Frame generation** comes out of the right edge of the screen, over videos and games.
- **ShaderBeam goes by itself**: the CRT beats with the frames that come out, the monitor's Hz go with the video, and films with frame generation no longer tremble.
- **Relief presets** (Gentle, Medium, Intense) and a viewer priority for videos and another for games.
- **Shortcuts** can be left without a key; Ctrl+Shift+Space shows and hides the hub on the desktop too.
- **HDR without mixing the eyes** only on the 3D monitors it is for, with a test that tells it on the others.
- **Everything you choose is in `~/.config/odysseyvk`** (since 1.87, `~/.config/spatialhub`): it moves there by itself. A `rollback` to an earlier version does not see what was moved.

### New in 1.67

- **A video obeys from the start**: while the pill shows itself, clicks go to the video and the keyboard is handed back to it, so a click or the space bar
  pauses it without touching the hub first. `foco_al_video = no` keeps the keyboard with the viewer, as before.

### New in 1.66

- **Red in the black, with the screen in HDR**: the desktop mixes the colours after the weave and one eye's light lights the other one's subpixels. Settings →
  *HDR without mixing the eyes* converts each eye's colours before the weave instead (off by default; only with the screen's HDR on).
- `spatialhub screentest black`: one eye black and the other one in colours, to see what leaks.

### New in 1.65

- **EdgeSync**: the lights under the screen follow the picture (Settings → *EdgeSync*; the monitor does it, SpatialHub turns it on and off over DDC/CI).
- **Other glasses-free monitors** can be prepared: the monitors are in one table, and the Acer SpatialLabs 27 is a candidate, off unless asked for.
- `spatialhub screentest colours`: whether each colour leaks at the same phase.

### New in 1.64

- **The viewer's priority on the card works again** for whoever chose it (Settings → *Viewer priority on the card*): each installation was taking
  its permission away without saying so. Install once more after choosing it (`spatialhub update`).
- **Each camera picture is dated by the camera**: one that takes longer to be worked out is no longer read as the head moving.
- The picture of the camera is only written while its preview is open.

### New in 1.63

- **The four corners of the lens**: the part of the weave that follows your eyes was right at the top of the screen and missing at the
  bottom, since the first Vulkan viewer. That is the double image. The ramps, the phase and the even crosstalk, which made up for it in one
  place, are taken out of `serve.conf` once (the earlier file stays in `serve.conf.antes-1.63`).
- **The eyes in their place and the lens's fine phase**, measured on the panel. `spatialhub screentest`: the tests it was measured with, for whoever
  sees a ghost ([how they are read](SCREEN-TEST.md)). They write no setting and nobody needs them.
- `lente = pitch slant d n`: the factory numbers of your unit's lens, if you know them.
- **Nothing to calibrate**: the camera's calibration now comes by default, so the eye tracking works on a new install. Your own monitor's, read with
  `spatialhub ctl calib`, rules over it. The lens's four numbers are, by default, those of the same unit.

### New in 1.62

- **Tried on GNOME Shell 51**: opening the settings no longer brings a desktop without a keyboard down, and says why they cannot open there;
  the tray menu's ticks are kept up to date.

### New in 1.61

- **A right click menu on the tray icon** (by Noa3): the current window's 3D, *Videos and YouTube in 3D* (`videos_auto`), the panel and quit.
- **The panel's scrollbar can be dragged with the mouse** (by Noa3).

### New in 1.60

- **The CRT's shape, faster and without closing the game if it can be**: a game that does not take it is first given Alt+Enter twice (out of
  full screen and back); only if that does not work is it closed and opened again.

### New in 1.59

- **Real 16:10 on the CRT**: many games do not change of shape while they are open (Raji kept 3840x2160). Moved from the settings, they
  are closed and opened again there, with a notice and 15 s to say no; it is learned per game.
- **The settings in the OEM mode's purple**, the cursor in the middle of the screen when the mouse is taken with its key, and *Cursor over
  the hub* in Settings: the desktop's or the hub's.

### New in 1.58

- **The hub's cursor: big, of the hub's colour and in 3D**, woven over the game with its tip on the screen and its body coming out; flat
  on the desktop and in ShaderHub. A ring opens from its tip when the mouse is taken. `cursor_3d = no` takes it away.
- **The OEM mode's parallax in Native, DLSS and Neural too**: its margin of reach and head parallax, with their own values for games.

### New in 1.57

- **On a 4:3 monitor, a game inside gamescope goes in 4:3 and, if it does not fill it, in 16:10**, also with the game open; back on a
  16:9 one, its own again. It is learned per game; *Aspect ratio on this monitor* (Auto, 4:3, 16:10, 16:9) in Integrations sets it by hand.
- **ShaderBeam and the effects work again in games inside gamescope**: the panel was writing the videos' ones.

### New in 1.56

- **Some parallax in the OEM mode**: its own margin of reach (15 %) and head parallax (150 % of the real geometry), two sliders under its
  two bars in the relief menu. At 0 % and 100 % it is as it was.

### New in 1.55

- **The game changes monitor from the settings**: with a game open, clicking another screen at the top moves the game there and opens
  the session that belongs there (3D or ShaderHub). If it will not stay, a card says so, closes it and opens it again on that screen
  (15 s to say no). From the terminal, `spatialhub ctl moveto DP-7`.

### New in 1.54

- **The image at 22 frames per second for a while, in games inside gamescope**: the viewer asks gamescope to compose every frame.

### New in 1.53

- **x0**: MAKO in the game, generating nothing, so that it can be turned on and off with the game open. Every game starts there.

### New in 1.52

- **FIFO or Mailbox in MAKO's frame generation**, in the FPS box's menu, the FG tab and each game's Integrations.

### New in 1.51

- **The OEM mode's warning comes up once**: accepted, it goes straight in from then on.

### New in 1.50

- **A reach margin in videos**: 15 % more relief and parallax over Samsung's limits, with its slider in the relief menu (0 to 50 %),
  and another one for the head's parallax in videos.

### New in 1.49

- **Frame generation is off in every game** until you turn it on there, and each game remembers it.
- **The 3D recovers by itself** when the desktop resizes its window for a moment (a screenshot, another monitor): it looked as if the
  eye tracking had stuck. And the tracking starts over by itself if it does get stuck.
- Closing a game no longer asks about the OEM mode again.

### New in 1.48

- **OEM mode**: over a game, the rules of Samsung's program. Its purple pill, to the right of Neural | Performance, first warns that
  it can trigger an anticheat. Settings → 3D takes it away.
- **Each game remembers its depth mode**, in the order Native, DLSS, Neural and Performance; native by default.
- **The image no longer stays frozen** for seconds with outlines moving over it.
- **Frame generation**: the flow and the performance mode are picked by hand again.

### New in 1.47

- **Game edges in motion**: the depth follows the game's pace, with the colours of the image of now, and softens when it runs.

### New in 1.46

- Dark slides are flat in the performance mode, and “FPS monitor” off also removes the videos' box.

### New in 1.45

- **Game edges in motion** are cleaner: each depth is paired with its frame.
- **DLSS's depth by default**, in green, and a click on the capsule goes to Neural, Native and Performance.
- The hub's shortcut is announced in the middle of the screen, and the FPS box's menu keeps the mouse.

### New in 1.44

- **Games that alternate two depth images** (Raji): one per frame, one frame fresher.

### New in 1.43

- **Game edges** are no longer scraped, and finer while the image is still.
- **A page's text** stays on a single plane, in the performance mode too. Menus with no scene behind are flat.

### New in 1.42

- **The head anticipation** no longer shakes the weave while you move.
- **In games with their own depth**, edges carry no invented depth, and the two planes leave it alone.

### New in 1.41

- **Raji** no longer freezes on starting with gamescope, MAKO and Neural Forge at once.

### New in 1.40

- **The FPS box's style** also applies over videos.
- **Its preview** is painted exactly like the box, with the real figures when a video or a game is underneath.

### New in 1.39

- **The FPS box** shows below it the keys that take the mouse to the pill.

### New in 1.38

- **Upscaling**, in Integrations, sits above Parameters as a drop-down; collapsed, it shows what is set.
- **The FPS monitor's menu** applies to the live box at once and shows a preview next to it.
- **Ctrl+Shift+Space** takes the mouse to the pill; the depth shortcuts are in a drop-down of their own.

### New in 1.37

- **Gamescope's 16:9 / 16:10 choice** is only shown while the hub is on a 4:3 monitor.

### New in 1.36

- **"Steam overlay" in Integrations → Gamescope**: it turns on together with gamescope (without it Steam does not activate
  the gamepad) and shows its state in Steam.

### New in 1.35

- **Adding gamescope to a game turns its Steam overlay on** (for the gamepad), also when Steam is already closed.

### New in 1.34

- **Gamepads in games that run in gamescope**: without the Steam overlay, Steam does not activate the gamepad for the
  game. When Steam closes, the service turns it on for those games (`superposicion_gamescope = no` disables this).

### New in 1.33

- **The text detector no longer runs with the game's own depth**: it took parts of the scene for text and flattened them
  to the screen plane. Text that is not in the HUD mask takes the depth of the scene behind it.

### New in 1.32

- **Stray blocks in games with native depth**: the depth carried isolated points much nearer than their surroundings;
  they are now removed before the relief is built. `ODYSSEYVK_MOTAS=0` turns it off.
- **Performance mode's depth is back to 1.28**: the 1.29 change took shape away from objects.

### New in 1.31

- **Ctrl+Shift+9** (the depth view) also saves the depth map of that moment to `~/.local/state/odysseyvk/foto-mapa/`,
  so the source of a depth artifact can be examined.

### New in 1.30

- **Fewer blocks and repeated outlines next to edges in games.** With the game's own depth the map is refreshed 24
  times per second instead of 6 and arrives sooner: it used to trail moving things by up to 200 ms.
- **Dark areas of a game are no longer taken for the black bars** of a film.

### New in 1.29

- **Performance mode no longer bends the image so much.** Text and menus no longer get a bump of depth on top of them
  (letters looked doubled and slanted), and in scenes the depth is smoother: the curvature of the map drops to less than
  half while the subject stays where it was.

### New in 1.28

- **Frame generation quality tunes itself in adaptive mode too**: the first time a game generates that way, the viewer
  tests the flow scale and the performance mode against the game's real frames and keeps the result.
- **The multiplier-up key no longer rewrites the profile** when it is already at its maximum.

### New in 1.27

- **Frame generation no longer holds the game back.** Inside gamescope, MAKO with a fixed multiplier kept the game at
  refresh ÷ multiplier (41 real frames with x4 at 165 Hz, 19 at 75 Hz), and the camera and the mouse moved at that rate.
  It is now adaptive: the game renders its own frames and MAKO generates the missing ones up to the refresh rate, at
  most the chosen multiplier. Nothing to configure.
- **Where to change it**: click the FPS box (Generation and Multiplier), the "FG" button on the ShaderHub pill, or the
  keys End (on/off), Page Up and Page Down (multiplier).
- **The FPS box shows real, generated and on-screen frames in every mode**, including ShaderHub and with Neural Forge;
  without generation, only the game's.
- **FPS limit** (Integrations, for every game or for one): Automatic, Display, 30, 45, 60, 90, 120 or No limit.
  *Automatic* (the default) checks which display the game opens on: on a CRT (4:3 or below 100 Hz) it makes the game
  present in sync with its refresh (FIFO), and on a modern monitor it leaves it alone. *Display* always syncs it. A
  number limits the real frames inside the game, without clashing with gamescope or MAKO. Gamescope's
  `--framerate-limit`, which did not limit the game, is no longer used.
- **Never below 45 real frames because of the multiplier**: a fixed profile that would hold the game below that
  switches to adaptive on its own.
- **Gamescope adaptive sync (VRR)**: a switch in its section, off by default.

### New in 1.26

- **Games inside gamescope no longer crash it**, however they are launched: our layer turns gamescope's WSI layer off
  inside the game itself (1.25 failed to do it, and Steam only gets the new launch lines when it is closed).
- **Less stutter**: the viewer no longer waits for the GPU to read the image for the depth network or to upload its
  map. It showed most with frame generation on videos.
- **The pill comes back when the mouse gets near** with the FPS counter on too.
- **The FPS box and its menu** recognise the game running inside gamescope: they show its generated frames and change
  its profile.
- **What you launch from the panel opens on the chosen display** (1.25 did not manage to move the window).

### New in 1.25

- **ShaderBeam goes up to the monitor's Hz**: the *CRT Hz* slider no longer stops at 120 (with a video at 96 fps from
  frame generation, or a game above 120, the CRT can run at the frames that arrive). *Simple BFI* always runs at a whole
  divisor of the monitor's Hz (at 165 Hz: 82.5, 55, 41…): no stray flashes.
- **ShaderBeam's debug view, redone**: turning it on from the panel leaves the panel as a column with ShaderBeam's
  settings and the rest is the real image; the divider can be dragged, and the box says in large type whether it works,
  how much blur remains, how many refreshes are lost per second (and whether the viewer or the compositor loses them)
  and what it costs the GPU.
- **Video upscaling no longer stutters while measuring**, and also takes a video that already arrives at the screen's
  resolution up to 6K or 8K.
- **Gamescope and MAKO no longer clash**: inside gamescope games run without its WSI layer and MAKO only loads in the
  game that has frame generation on (its upscaling never runs with gamescope). This is also applied when the game is
  launched, without waiting for Steam to be closed. `ENABLE_MAKO` is no longer a choice: it is set automatically.
- **Game covers**: 2D is shown in red (the frame and the pill), with more tilt and size on hover; in ShaderHub the
  2D/3D pill is gone.
- **The FPS box**: its arrow moves to the foot of the open submenu and points up; and with the counter on, the pill does
  not show at start: it appears when the mouse comes near.
- **On the desktop, clicking another display** in the panel's top bar moves the panel there at once, and what you launch
  from it opens on that display.

### New in 1.24

- **Upscaling follows resolution changes** of the video mid-playback (the player's automatic quality) within a few
  seconds, and starts sooner on soft videos.
- **The FPS box has an arrow**: click it to open its menu.

### New in 1.23

- **Terminal commands in English**: `spatialhub update`, `rollback`, `uninstall`, `settings`… The old ones
  (`actualizar`, `volver`, `desinstalar`) kept working until 2.6.29, when the Spanish names were removed.
- **Video upscaling goes further**: it recognises 144p, upscales everything that arrives below the screen's resolution
  (1440p on 4K too) and accepts 6K and 8K as the final resolution, which can also be picked in the FPS box menu.
- **The divider of the previews can be dragged**, in the effects, depth and upscaling previews.
- **A click on the video or the game hides the pill.**

### New in 1.22

- **The panel's update button updates again.** It had stopped working in 1.16. The current terminal command is
  `spatialhub update`.

### New in 1.21

- **Effects and FG are grayed out on the desktop**: they belong to what is on screen; they open with the panel over a
  game or a video.

### New in 1.20

- **Game covers**: the cover of a game set to 3D grows a bit more on hover; covers of games set to 2D stay still.

### New in 1.19

- **Videos are upscaled automatically.** The player stretches the video to the screen; the viewer measures from the
  picture what resolution it really is, recovers its pixels and upscales it again with FSR 1 (a shader, on the GPU).
  It is on by default and only acts on what was stretched to double or more (1080p or less on 4K): everything else is
  left untouched. With the panel over a video, the *Upscaling* tab (in place of Integrations) turns it off, picks the
  final resolution and the sharpness, and has its own preview, with the video split by a line.
- **ShaderBeam on videos too, with a debug view**: half the screen without it and half with it, moving bars and a box
  that says whether it is working with that monitor.
- **Simpler frame generation.** Over a video, the FPS box menu turns on the video one. In a game you only pick the
  multiplier: the viewer tests flow and performance mode by itself, keeping the highest quality that costs no frames.
  LSFG only shows up if Lossless Scaling is installed.
- **ShaderHub for videos** on any screen without 3D, with their own effects and profiles.
- **«Movie Mode»** paces a film's frames evenly and can switch the monitor to 119.88 Hz.

### New in 1.18

- **Monitor more than FPS.** The arrow on the *FPS box* tile opens a list, MangoHud-style: each GPU on its own row
  (usage, plus temperature, memory and power if ticked), CPU usage and temperature, system memory and the game's
  frame time. The box shows in the top-right corner once the pill hides, over games only. It says «DLSS» only while the depth really comes from DLSS.
- **The 3D no longer flickers when you open or close the panel**, and the browser no longer pauses the video: the
  viewer used to minimize itself whenever it lost focus.
- **The «game closed» card** only shows if the game closes within 20 seconds of entering 3D (a crash), not when you
  quit it.
- **A quiet install**: `install.sh` shows a few lines; the details go to `build/compilacion.log`.
- **The DLSS depth switch works straight away.** Turning off *Use DLSS depth* goes back to the depth network on the
  next map (it used to wait for the next video) and the game stops copying its depth; turning it on brings the game's
  depth back just as fast. *Performance* mode never uses it: no network and no DLSS.
- **The heavy part goes to the second card.** With two cards, the depth network now runs on the one that is not
  drawing the 3D and the game, on its own (`red = auto`, the default; a number still pins one). If it could go to
  more than one, the viewer times each with the network that is running and keeps the one that costs the game least,
  until you switch networks.
- **Frame generation from the FPS box.** A right-click on the FPS box opens MAKO's frame generation for the game
  underneath, like vkDaedalus's menu: on or off, the model (LSFG or MAKO FG), x2 to x4, flow and performance mode. It
  writes the game's profile in MAKO's `conf.toml` (backed up first, checked with `mako-cli validate`), which MAKO
  reads on the fly; with DLSS depth the box adds what reaches the screen. MAKO's layer goes in Integrations
  (`ENABLE_MAKO`).
- **An FG tab.** A new top tile, FG, shows the running game's MAKO multiplier (X2, X3, X4); inside are MAKO FG's
  install button and the game's MAKO settings.
- **Frame generation for videos.** In the FG tab, *Turn on for videos* with x2, x3 or x4: the 3D view itself asks MAKO FG for
  in-between frames of a video (not games), about 2 ms a frame on an RTX 4090; the video runs ~21 ms behind at x2.
- **MAKO FG with one button.** When MAKO's own frame generator (`mako-fg-host`) is missing, the menu and the FG tab
  offer *Install MAKO FG · 19 MB*: MAKO FG V1.24 from Hugging Face, pinned and SHA-256 checked, into
  `~/.local/share/odysseyvk/mako-fg` without root; games with MAKO get it through `MAKO_FG_HOST` in their Steam line.
  Also `spatialhub mako status|install|remove`. MAKO FG is non-commercial (CC BY-NC 4.0).
- **Real and generated frames in the FPS box.** Like vkDaedalus, a second tiny layer counts the frames below MAKO
  while the SpatialHub layer counts them above it, so the box shows *Real* and *Generated* fps
  (`ODYSSEYVK_CONTAR_MAKO=1`, added by Integrations next to `ODYSSEYVK=1` and `ENABLE_MAKO=1`).
- **Game keys.** Over a game only: `Insert` hides or shows the pill, `Delete` switches the depth between DLSS and the
  chosen model, `End` turns MAKO's frame generation on or off, `Page Up` / `Page Down` give x2 → x3 → x4 and back,
  `Home` turns the game's effects on or off (all changeable in Keyboard shortcuts). `End` is also vkDaedalus's menu key: KDE takes it while the viewer is over a game.
- **Each game's frame generation in its Integrations** (its MAKO profile, by its executable), and with the frame time
  ticked the FPS box shows *Real*, *Generated* and *On screen* without DLSS too. The box now shows only when the pill is
  hidden.
- **Neural Forge off after a crash.** With Neural Forge, Integrations runs the game through `spatialhub game`: if the GPU
  reports an Xid in the game's processes, Neural Forge is turned off for that game and the game reopens without it; it
  shows off in that game's Integrations until turned back on.
- **ReShade effects, in the 3D viewer.** An **Effects** tab next to Games and an effects icon on each game's cover:
  ReShade `.fx` effects from SpatialHub's own folder, `~/.config/spatialhub/reshade` (copied once from vkDaedalus's or vkBasalt's the first time), run on every game frame before the 3D, with the 3D's depth
  as ReShade's depth buffer (so depth effects work in any game). Each effect has its toggle pill and its sliders; all
  games share one set and any game can have its own (`~/.config/spatialhub/effects/`). The tab is split in two halves (your effects on the left; adding one and
  the public sources on the right) with a *Preview* checkbox on top: ticked over a game in 3D, the panel becomes a column
  on the left, like the debug view, and the viewer shows the game full screen with its effects (none if the main switch
  is off), drawn on the GPU every frame. Unticked, nothing extra runs. Drag an effect by its dotted handle to reorder
  the list; its small × removes it. *Add an
  effect* opens a full-width picker split into effects that use depth and those that don't, with hover-to-scroll
  buttons. *Public sources* (ReShade, SweetFX, qUINT, prod80, AstrayFX...) download only the files you don't have,
  compared by content against GitHub: files you already have by name are kept and never replaced, and downloaded files that
  end up duplicated are deleted; a source with nothing new is greyed out. *MAKO's effects* (the ones shipped with its vkBasalt: Bleach Bypass, Noir, Clarity, Levels Plus, Crop Stretch and its versions of fourteen SweetFX ones) sit apart, in a folded section at the end: they are optional and never downloaded on their own. Their button puts them in `Shaders/MAKO` with `MAKO_` in front of the name, leaving yours untouched; with MAKO installed they are copied from its package (checked against GitHub), and you don't need MAKO to use them. The compiler is ReShade FX
  (crosire, BSD-3) as patched by vkDaedalus.
- **A test on every layer change**: another network, DLSS depth coming or going, or another DLSS preset in the game
  gets a 3-second measurement of what runs (game FPS, maps per second, lost refreshes, how busy each card is) in the
  log.
- **ShaderBeam: motion clarity in the 3D viewer.** What [ShaderBeam](https://github.com/mausimus/ShaderBeam) does on
  Windows, inside SpatialHub: the Blur Busters CRT Beam Simulator runs at the end of the 3D weave on **every refresh of the
  panel**, lighting only the band a CRT's beam would be drawing and spreading bright pixels over the next refreshes like
  phosphor. A game locked at 60 fps on the 165 Hz G90XF (2.75 refreshes per frame) keeps a mid-grey point lit for about
  one refresh (6 ms) instead of 16.7 ms: much less blur when things move, at the cost of brightness, and without frame
  generation's latency. It is a switch in the **Effects** tab (all games or one game) with its mode (*CRT beam* or
  *Simple BFI*), the *CRT Hz* (the game's locked frame rate; 55 gives exactly 3 refreshes per frame), *Brightness vs
  blur*, the *Panel gamma* (move it if slow horizontal bands show) and the *Scan* direction. It is not a ReShade effect:
  those run once per game frame. The game frame changes only at the start of each simulated CRT refresh, as in
  ShaderBeam, and the pill and panel don't flicker. Not useful with MAKO frame generation or above ~100 fps. **It
  flickers at the CRT's rate: take care if you are photosensitive.**

| ShaderBeam, measured (4K, CRT at 60 Hz on 165 Hz, gain 0.5) | |
|---|---|
| Light of each of 8 screen bands, averaged over 4 CRT refreshes | 0.499 of normal in all of them (mid grey), 0.500 (white): no banding |
| GPU per refresh | 0.53 ms, 0.44 ms without (+0.09 ms) |

| | Before | 1.18 |
|---|---|---|
| Opening or closing the panel over a video | 3D view rebuilt, video paused | nothing happens to the video |
| Clicking the video | same | the 3D is back on top in ~20 ms |
| Reading 3 GPUs, CPU and RAM for the box | — | 0.9 ms, once a second |
| Compiler warnings while installing | 561 | 0 |

![The FPS box tile menu and the box with what it monitors](img/monitor.png)

### New in 1.17

- **Watch the depth while you choose the network.** The *Debug view* checkbox in the 3D tab shows the depth live and
  shrinks the panel to a column on the left. Switch networks and see the difference straight away; next to the
  checkbox, what the network costs, updated every second.
- **Use any depth network.** The 3D tab has two lists side by side: the usual networks, and networks for videos only.
  Drop any depth `.onnx` into `~/.local/share/odysseyvk/models` and it shows up; a list with more than two becomes a
  drop-down.
- **A network that looks at time (experimental, videos only):** Video Depth Anything Small looks at the last 32
  frames, so the depth jumps less from one frame to the next. It spots scene cuts in the picture, so a new shot
  starts clean.
- **AMD cards** can run the 2D→3D network through ROCm (not tested on AMD hardware yet).
- **The first time an app goes fullscreen,** a small popup asks 3D or 2D and remembers it.
- **Lighter on NVIDIA:** 30 MB less GPU memory per network, and with two GPUs the other card no longer loses 386 MB.

Measured on an RTX 5080:

| | Download | Time per depth map | GPU memory | For |
|---|---|---|---|---|
| Depth Anything V2 Small FP32 (recommended) | 99 MB | 7.3 ms | 1 GB | videos and games, on any GPU; and the CPU, where it's 5× faster than FP16 |
| Depth Anything V2 Small FP16 | 50 MB | 4.3 ms | 640 MB | faster when its GPU is already busy; much slower on a separate, idle GPU (see below) |
| Video Depth Anything Small | 117 MB | 122 ms | 2.8 GB | videos only |

| Video network at a scene cut | Before | Now |
|---|---|---|
| Depth of the new shot | up to 20 % off, for 2 to 7+ seconds | right from the first map |
| False cuts in a 7-second talking-head clip | 1 or 2 | none |

![The two network lists in the 3D tab](img/networks.png)

![Debug view: the depth live, with the lists on the left](img/debug-view.png)

## Install

Arch / CachyOS, everything in one go (an NVIDIA GPU with CUDA, or an AMD one with ROCm, for the 2D→3D converter;
the rest works on any Vulkan 1.3 GPU):

```bash
sudo pacman -S --needed cmake gcc pkgconf git glfw openssl libpng freetype2 vulkan-icd-loader vulkan-headers spirv-headers glslang wayland plasma-wayland-protocols libpipewire systemd-libs mpv onnxruntime-cuda cuda cudnn
```

With an **AMD** card, swap `onnxruntime-cuda cuda cudnn` for `onnxruntime-rocm` (not yet tested on AMD hardware): the converter then runs on the GPU through ROCm, with ONNX Runtime's MIGraphX engine. The first time in
each session the network is prepared for the card, which can take a while. If the processor has integrated Radeon
graphics, the network goes to the card with more memory (`HIP_VISIBLE_DEVICES` pins one). Without a GPU engine the
network runs on the CPU. The DLSS depth of games is NVIDIA-only.

```bash
git clone https://github.com/the-cave-dweller/SpatialHub.git && cd SpatialHub && ./install.sh
```

`install.sh` compiles (quietly: the details go to `build/compilacion.log`, shown if something fails), asks for your
password once (binary, udev rule and calibration data), installs the menu entry and starts the user service. Then check that the monitor is seen:

```bash
spatialhub doctor
```

There is nothing to calibrate: it comes with a default calibration. If the 3D does not follow your head well, `spatialhub ctl calib` reads the
factory one of your own monitor's camera, once, and that one is used from then on.

`doctor` must list the lens (`/dev/ttyACM0`), the scaler (`/dev/sgN`, vendor `GCREADER`), the
camera (`04e8:20d7`) and the panel in 4K. If it doesn't see them, **unplug and plug the monitor's
USB-B cable** once (the udev rule applies on reconnect). Never run `udevadm trigger` on the
monitor: it resets its internal hub and the lens, scaler and camera disappear until you replug.

The first time the service starts without a depth network, the settings panel opens by itself on its 3D tab, which
lists the networks with a checkbox each: Depth Anything V2 Small from
[huggingface.co/onnx-community/depth-anything-v2-small](https://huggingface.co/onnx-community/depth-anything-v2-small)
in **FP32** (recommended since 1.18) or **FP16** (the same map, half the size). Measured inside the viewer with a
video (one map every three frames): with the network on the GPU that is already working, FP16 takes 5.5 ms and FP32
10; with the network on a separate GPU that does nothing else and stays idle (an RTX 5080 in P5), FP16 takes 35 to
65 ms per map and FP32 8.7. One that isn't downloaded yet is
grey: clicking it downloads it and sets it; downloaded ones carry a blue tag, and the ticked one is the one in use.
Any other `.onnx` depth network you put in `~/.local/share/odysseyvk/models` shows up in the same list. When the
first download finishes the panel closes and the network loads. From a terminal it is:

```bash
spatialhub ctl net download        # FP32
spatialhub ctl net download fp16   # FP16
```

When the network has to run on the processor (no GPU engine, or no room on any GPU), SpatialHub uses the FP32 instead
of the FP16 if it is downloaded: on a CPU it is about 5 times faster (298 vs 1,447 ms per map, measured by
[Noa3](https://github.com/Noa3) on a Ryzen 9 7950X3D). With two GPUs, `red = N` in `serve.conf` picks CUDA device N.

**Videos only (experimental):** to the right of the list, *Videos only* offers
[Video Depth Anything](https://github.com/DepthAnything/Video-Depth-Anything) Small (a community ONNX export of the
Apache-2.0 model: there is no official one). It looks at the last 32 frames instead of one, so the depth jumps less
from frame to frame (about half the near/far reordering on a landscape, somewhat less on a talking head). It costs
far more GPU work (see the table above), still within the viewer's 6 maps per second, and doesn't run on the CPU.
Ticked, it's used for videos only; games keep the regular network. Scene cuts are found in the picture before the
network runs, so a new shot starts clean. Any `.onnx` with «video» in its name goes to this list. From a terminal:
`spatialhub ctl net download video`. With more than two networks on either side, that side turns into a drop-down.

**Try networks live.** *Debug view*, the checkbox above the two lists, turns on the viewer's depth debug view (the
same as `Ctrl+Shift+9`, below) and clears the panel down to a column on the left: the usual networks in the top half,
the video ones in the bottom half, and the video visible beside it. Next to the checkbox the panel shows what the
running network costs, refreshed every second: milliseconds per map (the network alone and in total), maps and frames
per second. Pick another network and watch the depth change; untick the box to get the whole panel back. It needs a
video or game open in 3D.

![First run: the panel asks for the depth network](img/first-run.png)

## Use

Put a video in fullscreen. The first time with each app (a browser, a player), a popup in the top-right
corner, in the pill's style and its mode colour, asks **3D** or **2D**, with **Remember for this app** ticked;
nothing changes on the monitor until you choose. 3D starts the viewer; 2D leaves the video as it is, and remembered,
the app is left alone from then on (both can be undone in 3D → *Apps that don't ask*). With 3D, the viewer tells a
**normal video** (one image, converted to 3D) from a **split** one (side by side or top and bottom)
and switches by itself. It decides on the first 3 s and, if that says normal, keeps looking (since 1.18):
a split video that starts with an ad or a 2D intro is switched as soon as the split picture arrives (one
clear window, or two in a row); once the mode is changed by hand it stops looking. It compares the two
halves of the frame — the picture and its fine detail, without the black bars — and was measured on
side-by-side 3D and normal YouTube videos (figures in `src/tipovideo.h` and CAMBIOS.md). A "full" split video
(each picture at its own size: a 32:9 video, which goes fullscreen between black bars) is recognised by those
bars after 3 s and each view is enlarged to fill the screen at its true proportion; before, it came out twice
as wide (a circle looked oval). `ODYSSEYVK_PROPORCION=0` leaves it as before and a number from 1 to 2 sets it
by hand. When the video runs at a film's pace (23 to 25.4 frames per second) a **Movie Mode** button shows
on the pill: with it on, the viewer draws at the film's pace instead of on every monitor refresh (and when you
move your head, so the weave keeps following the eyes). Apps marked as 2D and games keep their own way.

The pill in the top-right corner, as tall as the panel's title bar, stays while the 3D is on: a round power button
(3D on/off), the **Neural | Performance** switch (depth with the network or from the image on the CPU, switched on
the spot), the relief button (**Auto** or **Manual**, see below; in Manual its menu also has Depth and Pop-out), the
two video-type buttons (normal and split, to switch by hand) and the gear that opens the settings panel. Resting the
mouse on it shows the shortcuts. It hides by itself after 5 seconds without the mouse near it; moving the mouse to
the top edge of the screen, where it was, brings it back. Without the converter (a split video shown as it is, or no
depth network) the relief button is Manual only.

Keys (they also work while the video or game has the keyboard):

| Keys | What |
|---|---|
| `Ctrl+Shift+1` | 3D on / off |
| Configurable in Settings | 3D depth down / up |
| Configurable in Settings | 3D pop-out down / up |
| `Ctrl+Shift+F1` | hide / show the pill |
| `Insert` (over a game) | hide / show the pill |
| `Delete` (over a game) | depth: DLSS or the chosen model |
| `End` (over a game) | MAKO frame generation on / off |
| `Page Up` / `Page Down` (over a game) | more / fewer generated frames (x2 to x4) |
| `Home` (over a game) | ReShade effects on / off |
| `Ctrl+Shift+9` | depth debug view (flat, no 3D): the depth in gray (white = near), where saliency weighs in orange (it picks the screen plane in Auto) and what sits on the screen plane in cyan; again to go back |
| `Esc` (in the viewer) | leave 3D |

Every shortcut can be changed in the panel's Settings tab → **Keyboard shortcuts** (since 1.86; before, in the 3D tab. The section folds with the arrow
on its header, like *Apps that don't ask* in the 3D tab; both start folded): click it and press the new
combination or a single key (Esc cancels, the circular arrow puts the factory one back). A single
key, or one with only Shift, works too: while the 3D is on, that key no longer reaches the video or the game, and the
panel says so when you set it. Any letter, digit or sign, F1–F24, the arrows and navigation keys, Space, Pause/Break,
Print Screen, Scroll Lock and Menu. While the settings panel is open it keeps the whole keyboard, so the game underneath gets
no keys; Esc closes it.

![Keyboard shortcuts in the settings panel](img/shortcuts.png)

The settings panel opens from the gear on the pill, the SpatialHub entry in the app menu, its
taskbar icon or the system-tray icon (click: settings, middle click: games). It fills the screen in the
style of vkDaedalus's menu, at the same size on the desktop and over a game: a title bar with the close cross; in the middle a large tile per tab — **3D** (video,
screen, the depth network, keyboard shortcuts, apps that don't ask), **Games**, **Integrations** (each game's Steam
launch options; see below) and **Settings** (the performance figures — 3D viewer, GPUs — and the rest:
smoothness, head-tracking anticipation, updates, taskbar and tray, and **Uninstall** folded under its arrow) —; and
on each side three small tiles that work at a click: DLSS depth, the game's HUD, head tracking, the FPS box, the
version (check for an update or install it) and the language. Each option takes one row: its explanation shows when
the mouse rests on it. Inside a game Integrations is grey and in Games only that game is in colour; over a video
Games is grey too. The colours follow the mode: blue with the network, amber in Performance. Everything is also in
`~/.config/spatialhub/serve.conf`; the service picks up changes without restarting.

### Language

The **Language** tile switches the language at once: the panel, the pill, the cards and
the tray tooltip. English is the default. Chinese and Japanese use the Noto Sans CJK font
(`noto-fonts-cjk` on Arch).

## What makes the 3D good

**Depth from a single image.** For normal videos a depth network looks at each frame and tells
how far every pixel is; the viewer then shifts the image for each eye accordingly. The near and
far limits are the ones Samsung's own software uses, so nothing goes beyond what the lens can
show cleanly.

![A frame and its depth map](img/depth-map.png)

**Edges in the right place.** The network's map is coarse (518 points across a 4K frame) and its
edges land a few millimetres away from the real outline. SpatialHub refines every edge against the
colour of the image, per pixel, so each object's border is where you see it in both eyes. Measured
on real frames: the edge is within 2 pixels of the picture for 96 % of edges (it was 26 pixels
off before), with no ghost of the background beside it.

![Edges before and after the refinement](img/depth-edges.png)

**Depth and pop-out are remembered.** Normal video and smoothed split video start at Depth 75
(the screen plane fixed at 0.75) and Pop-out 50; plain split video starts neutral (50 and 0). Move
either slider and that value is remembered for that kind of video, each one on its own.

**The subject can stay on the screen.** With `profundidad_conv = auto` the plane of the screen is
placed on what you are looking at, as Samsung's Hub does, so faces and subjects stay sharp and the
background opens behind. In
green, what sits on the screen plane (measured with 1.07 on real frames): without saliency the
plane fell on the space behind the ship (0.36); now it is the ship (0.95). On the globe it moves
from the back of the frame to the globe's rim (0.27 → 0.39).

![Subject plane before and after](img/subject-plane.png)

**See what the 3D is built from.** `Ctrl+Shift+9` swaps the 3D for a flat view of the depth the
viewer is using, refined edges and anchored subtitles included: gray is the depth (white = near),
orange is where saliency weighs (in Auto it picks the screen plane; the brightest orange is what
weighed most in that frame) and cyan is what sits on the screen plane, the part that stays still and
sharp. A line under the pill explains the colours; press it again to go back to 3D. It needs the
converter (a normal video or a smoothed split one) and works in Neural and Performance alike. Below,
the same ship frame: saliency covers the ship and the screen plane runs along its hull.

![The depth debug view of a frame](img/depth-debug.png)

On the KDE desktop, press `Ctrl+Shift+9` on the active output. A regular 2D display shows its
window and background depth even while Full 3D runs on another monitor. The tracking face
appears only in a 3D monitor's desktop preview. Press again to close the map.

A line splits the picture (left) from the map (right); drag it with the mouse, or with the left
stick and A, or move it with LT and RT. The map side lets the picture show through, half by
default, so the windows stay readable and the map's edges can be checked against the picture's.
On the desktop there is no saliency: orange is what stands ahead of the screen plane (a window
brought forward, or what comes out of a video) and cyan is what rests on it.

From the hub, *Debug view* in the 3D tab turns the same view on and keeps the panel in a column on
the left, with *Divider* and *Show image* (0 % leaves the map alone). Untick it to get the whole
menu back. Opening the hub while the view is on opens that column, and closing the view elsewhere
(B on the controller, the shortcut) brings the menu back by itself.

During ShaderHub game or video capture the shortcut shows the viewer's depth on the capture
display. Performance mode estimates it from height, sharpness, color and position using the
3D image estimator. A depth effect or either depth preview starts the estimator on demand.
It needs a build with the converter enabled and works without a downloaded model.

**Split videos that are too deep get tamed.** Some side-by-side videos separate near objects by
several centimetres, more than the lens can show. "Smoothed split video" uses the left image and
the converter's relief instead, automatically when needed.

**The player's controls stay whole.** In a split video the player paints its bar across both
halves. SpatialHub finds those rows and shows the controls once, over the video, which goes on
soft and dimmed behind them; when the bar hides, the cut goes away with it.

![The player bar over a split video](img/player-bar.png)

**Games.** The Games tab lists your Steam library with covers; each game has a 2D | 3D switch.
Launch from the tab and the game enters 3D on its own when it goes fullscreen. With `modo = flat` in
`~/.config/spatialhub/serve.conf`, fullscreen windows and games that aren't switched on stay in 2D (the
switches show it). Games must run in
**borderless window** mode (also under gamescope): in exclusive fullscreen the desktop puts the
game above the 3D. If a game in 3D covers the viewer or closes within 20 seconds of entering 3D,
SpatialHub says so with a card (the one about a game covering the 3D closes itself after a
4-second countdown on its button). A game in exclusive fullscreen can also drop out of fullscreen
when the 3D comes in: SpatialHub gives it 3 seconds to come back, and after two failed entries in a
row it stops retrying on that window for a minute (then five) and says why with a card. Hovering a
cover shows a gear in its top-right corner: it opens that game's
[integrations](#integrations-steam-launch-options).

![Games tab](img/games.png)

![The card a game gets when it closes in 3D](img/card.png)

## Keeping it up to date

The service checks this repository every six hours. With a new version, a card appears in the
corner with **Update**, **Later** and a small "Don't notify about updates"; in the panel, the **Version** tile
turns its arrow amber and says which version is out.
Clicking the tile installs it, or checks again when there is nothing new. Update downloads, builds, installs
(a window asks for your password), restarts the service and reopens the video or game that was
in 3D. The **Settings** tab also has "Update automatically" (off by default) and **Uninstall**.

![Settings tab and the update card](img/settings-program.png)

## Configuration

`~/.config/spatialhub/serve.conf` (since 1.87; before, `~/.config/odysseyvk`, which stays as a link to the new one for earlier versions), one `key = value` per line. The ones you may want:

| Key | Meaning |
|---|---|
| `idioma = en \| es \| fr \| de \| zh \| ja \| ru` | interface language (English by default) |
| `modo = ask \| conv \| sbs` | ask with the card / always normal video / always split video |
| `auto = app:conv` | an app that goes straight to 3D (the card's "Don't ask again" writes these) |
| `pantalla = DP-4` | which output is the Odyssey |
| `rastreo = si` | follow your eyes with the monitor's IR camera (Settings → Head tracking) |
| `relieve = 1,00` | strength of the converter's relief (0,5 … 2) |
| `dividido_suavizado = si \| auto \| no` | smooth split videos: always / when needed / never |
| `edgesync = si \| no` | EdgeSync: the lights under the screen follow the picture / back to how they were (Settings → Monitor); without the line, they are left alone |
| `hdr_sin_mezcla = si` | with the screen in HDR, convert each eye's colours before the weave, so that nothing mixes them after (Settings → Monitor); off by default. Only on the 3D monitors it happens to: the G90XF, and those whose test says so (`hdr-ojos`) |
| `foco_al_video = no` | at the start of a video the keyboard stays with the viewer instead of going to the video; by default the video gets it |
| `crosstalk_base = 0,013` | how much of the other eye's image to subtract (ghosting) |
| `lente = 5,42 0,289 0,226 1,52` | the factory numbers of your unit's lens (pitch in subpixels, slant, height of the stack in cm, refractive index); without the line, the ones of the unit the program is made with |
| `probar_3d = si` | try the 3D of a monitor of the table that nobody has confirmed (see [Other glasses-free monitors](#other-glasses-free-monitors)); without it, it is a normal screen |
| `filtro = 10` | slope of the weave filter between the two views: the change from one view to the other takes 1/slope of the cycle (Samsung's 10 is almost a step; the panel's "Smooth between the views" writes it) |
| `profundidad_conv = 75` / `salida_conv = 50` | starting Depth and Pop-out for normal video (`_suave` smoothed split, `_sbs` split); written when you move the sliders; `profundidad_conv = auto` = automatic screen plane |
| `hz = 165` | panel refresh rate in 3D (default 120; the G90XF also runs at 165) |
| `vrr_en_3d = si` | keep variable refresh (VRR) during 3D; by default it is switched off while the 3D runs (with it on, games below the refresh rate stuttered) |
| `atajo_3d = Ctrl+Shift+1` | a shortcut (the panel writes these): `atajo_profundidad_menos`, `atajo_profundidad_mas`, `atajo_salida_menos`, `atajo_salida_mas`, `atajo_pastilla_menos`, `atajo_pastilla_mas`, `atajo_pastilla` |
| `barra_tareas = no` / `bandeja = no` | hide SpatialHub from the taskbar / the system tray |
| `desenfoque = no` \| `siempre` | `no`: do not blur what is behind the settings panel; `siempre`: blur over a game or over the 3D too (by default only on the desktop, because over a game it costs frames). Done by the compositor when it has `ext-background-effect-v1` (KWin in Plasma 6.8 does) |
| `animaciones = no` | interface without animations: no transitions and no game covers tilting toward the mouse (Settings → Program → "Interface animations") |
| `actualizaciones = no` / `actualizar_auto = si` | no update card / install updates automatically |
| `actualizaciones_cada = 6` | hours between checks of this repository |

Numbers use a decimal comma in this file. Everything else (lens pitch calibration, head tracking,
workshop variables) is in the guides.

## Relief: Auto and Manual

In normal video with the network the pill turns light blue: next to the switch, a button with a chip
says **Auto** or **Manual** and opens its menu.

- **Auto**: in each scene a saliency map finds what draws the eye (a face, an object) and puts it on
  the screen plane. The depth reach follows the distance of your eyes (0.3° of parallax
  between the eyes, never below the factory limits: those up to 75 cm, 1.33 times them at 1 m), and the pop-out is worked out for the most
  relief that fits without flattening the image against those limits (measured: 0.9 % of the frame on
  the limits instead of 61 % with a fixed pop-out).
- **Manual**: Depth and Pop-out by hand, with the same automatic reach.

Subtitles and captions stay on the screen plane, each line in one piece. Only text lines count:
the top and bottom bands where subtitles and tickers live, and in the middle of the frame only a
real line of text, so a face, a T-shirt print or a city full of signs keeps its depth. In games
(Steam or gamescope windows) the bands only take long subtitle lines, so a third-person character
at the bottom of the screen isn't flattened. On thin edges the depth
step follows the colour of the picture, and what an object uncovers when it shifts is filled with the
background next to it.

## Performance mode

Depth without the network (`exp_sin_red = si`, the **Neural | Performance** switch on the pill,
switched on the spot), worked out from the image itself on the CPU (~9 ms per map, no CUDA, and without the network's
~1.1 GB on the GPU). It is rougher than the network but steadier. The pill turns amber and carries a
lightning-bolt button: its drop-down menu has three measured presets (**Gentle · Medium · Intense**)
and four fine sliders (mix, strength, reach, head parallax), all applied at once; hover over each to
see what it changes. In this mode variable refresh is left as the desktop has it.

## Exact depth in DLSS games

> **Native depth (since 1.18).** The default is now native depth: the layer copies the game's own depth buffer (the
> one drawn to most each frame), without going through DLSS. It works with any upscaler and any card, also with
> Neural Forge, and copying it costs the game no measurable frames. The depth the game hands to DLSS (described below)
> stays as a fallback for when native depth cannot find its buffer. `ODYSSEYVK_PROF_USO=1` on the game restores the
> old order (DLSS first), `2` leaves native depth only and `0` DLSS only. The panel calls it "Native depth".

In games that use DLSS, SpatialHub can use the game's own depth instead of guessing it with the
depth network: the depth buffer the game hands to DLSS every frame, exact and steady, at the game's
render resolution (in Cyberpunk 2077, 1920×1080). It needs an NVIDIA card, DLSS on in the game (any
mode) and `ODYSSEYVK=1` in the game's Steam launch options. Switch it on for every game with the box at the bottom of the
panel's Games tab (hover it for a reminder), or for one game with the gear on its cover (Integrations); games
where you removed it one by one stay that way and SpatialHub writes it into Steam (with Steam closed; with it open, as
soon as it closes); or add it by hand:

```
ODYSSEYVK=1 %command%
```

That loads SpatialHub's small Vulkan layer into that game only (`install.sh` puts it in place). The
layer finds the depth DLSS receives and, while the 3D is on, the game's GPU writes it straight into
shared memory for the viewer; with the 3D off it copies nothing. When the viewer is over that game
it uses it instead of the network (the viewer's log says `[red] la profundidad del juego`); if the
layer isn't there or the depth stops arriving, it goes back to the network by itself. Measured in
Cyberpunk: the layer's depth is bit-for-bit the one DLSS gets (checked against Neural Forge's dump of
the same frame). Ctrl+Shift+9 shows it.

![The depth the network guesses and the game's own](img/depth-dlss.png)

The layer also finds the image the game draws its HUD into (in Cyberpunk, a 4K layer cleared to
transparent every frame) and hands its alpha to the viewer: the minimap, ammo, mission text and menus
stay flat on the screen instead of taking the depth of whatever is behind them. If a game draws its HUD
some other way nothing changes. When the pill hides, a small box in the top-right corner shows the game's FPS
(frames it presents) and the layer's (depths it sends; with DLSS frame generation the game's are double). The arrow on the *FPS box* tile picks more to show in it, MangoHud-style: each
GPU on its own row (usage, plus its temperature, memory and power if ticked), CPU usage and temperature, system
memory and the game's frame time (with it ticked and no DLSS, *Real*, *Generated* and *On screen*). Settings → Games
with DLSS turns each of the three things off: the DLSS depth, the flat HUD and the FPS box.
Settings → Smoothness → *Layer FPS cap* limits how many depths and HUD masks per second the layer copies
inside the game (the viewer makes 6 depth maps a second by default), so the game spends less on copies
nobody uses; it applies at once, as an exact average.

### Games with anti-cheat

In a game with anti-cheat the layer **stays out**. It reads the depth buffer inside the game's process, which is
exactly what a wallhack does, and an anti-cheat does not care what it is used for. So:

- Integrations removes `ODYSSEYVK=1` from that game's Steam line (and `ODYSSEYVK_CONTAR_MAKO=1`, which follows it),
  whatever the all-games box or the game's own box says. Its page shows a notice naming the anti-cheat that was
  found and the box is greyed out. Your setting is kept, in case the game drops its anti-cheat.
- If it gets loaded anyway (a hand-written line, the variable set for the whole desktop, a launcher that is not
  Steam), the layer goes **inert**: it hooks none of the game's calls, asks the device for no extensions and opens no
  shared memory. Its log says so (`[anticheat]`).
- Depth for 3D and for the effects then comes from the network, on the image the viewer captures from the screen:
  all of it outside the game. SpatialHub hides nothing from any anti-cheat; it leaves nothing of its own inside.

How it knows, offline: EasyAntiCheat, BattlEye, EA AntiCheat, GameGuard, XIGNCODE3, PunkBuster and others leave
their folder or launcher in the game's folder; VAC leaves no files and is read from Steam's cache
(`appcache/appinfo.vdf`, the store's "Valve Anti-Cheat" category). `spatialhub integrations list` says it game by game.

The other layers in Integrations (MangoHud, MAKO, vkBasalt…) belong to other programs and do go into the game if you
turn them on: that is your call. A game that only uses anti-cheat in its online mode counts the same: there is no
telling from outside which mode it was started in.

## Integrations: Steam launch options

The panel's **Integrations** tab puts together each game's Steam launch options from pieces
instead of typing them: the layers (`ODYSSEYVK`, `MANGOHUD`, `ENABLE_VKDAEDALUS`, `NEURAL_FORGE_ENABLE`,
`ENABLE_VKBASALT`), `vkdaedalus-run` and four lists of your own (since 1.86): parameters, commands in front of the game, options after it
and gamescope's options, each with its checkbox, its cross and a field to add one (several can be typed at once); *Detect* offers other programs' ones and those in your lines. If you change a line from Steam, what you added comes out at the top of the tab (since 1.90), to put it in your list or stop offering it. The lists are in
`~/.config/spatialhub/integraciones-propias`, `-comandos`, `-opciones` and `-gamescope`. Everything about the size is in *Resolution*, folded: the game's and the final one by abbreviation (the final one only with more than one screen to choose from), stretch or bars when they do not match,
and upscaling (you choose what does it ("Upscale with": nothing; *Native gamescope*, which opens the game in gamescope at the resolution of the monitor it goes to, without upscaling and with no `-w -h -W -H` in the line —`spatialhub game` gives it that at launch—; gamescope with FSR or NIS, which turns gamescope on, or MAKO, which does it inside the game without gamescope and lives in that game's MAKO profile: MAKO or LS1 method —greyed out without Lossless Scaling— and sharpness; the factor comes from the resolutions), and only the chosen one's settings show; the gamescope section stays folded while unused). Inside gamescope games run with `DISABLE_GAMESCOPE_WSI=1` (without it gamescope crashes with MAKO and with some programs; `ENABLE_GAMESCOPE_WSI=1` in your parameters removes it). And HDR: one button turns on whichever applies — gamescope's (`--hdr-enabled`, with its WSI layer and `__NV_DISABLE_EXPLICIT_SYNC=1` on the game instead of `DISABLE_GAMESCOPE_WSI=1`; works with any filter and with MAKO) when the game runs inside gamescope, and the game's (`PROTON_ENABLE_HDR=1 DXVK_HDR=1`, plus `PROTON_ENABLE_WAYLAND=1` outside gamescope: there is no HDR through X11) — with both as separate switches below it. The screen the game opens on must have HDR enabled in the system; and through Wayland the game's window is not called `steam_app_N`, so the 3D does not recognise it as a Steam game. What you set on the tab applies to every installed
game; the gear on a cover (Games tab) opens that game's own settings, marked with a dot. With Neural Forge
on, the game's `NEURAL_FORGE_TARGET_EXE` is taken from Neural Forge itself (a game missing from Neural Forge's list
says so: add it in its Setup tab). With a second NVIDIA card, *Neural Forge runs on* (under *Graphics card*)
chooses where its model goes, per game or for all: **Automatic**, what a game gets when nothing was chosen
(`NEURAL_FORGE_OFFLOAD_GPU` with that card's PCI IDs and address, and Neural Forge's own trial left on: it tries
the model on both cards and the faster one keeps it until the game closes); the **game's card** (nothing is
sent); the second card with a **round trip** (the same variable and `NEURAL_FORGE_OFFLOAD_TRIAL=off`, so the model
stays there: before or after DLSS only its edit comes back and is applied one frame late, and on the finished
frame the whole frame goes and comes back and is shown one frame later); or the second card **shows the frame
itself** (Neural Forge's `second_gpu_present` setting, sent through its command line: one crossing and nothing
back, with *Where it acts* on *Finished frame* and only on the card the desktop draws the game's window on;
anywhere else Neural Forge keeps the round trip). The row under it says what will happen with the placement
chosen in Effects › Neural rendering. What the installed Neural Forge cannot do is shown in grey: the trial and
the second card's own present come with its 4.7.0, and without the trial Automatic keeps the model on the game's
card. A saved `nf_offload = 0` or `1` means what it always did. With
two dedicated cards, *Game's card* sends the game to one of them (`DXVK_FILTER_DEVICE_NAME`,
`VKD3D_FILTER_DEVICE_NAME`, `MESA_VK_DEVICE_SELECT`); when that is not the card the 3D monitor is plugged into, it
says which link every frame crosses. The 3D view always runs on the 3D monitor's card.

![A game's integrations](img/integrations.png)

SpatialHub writes the whole line into Steam's configuration. Steam only reads it at startup and rewrites it
when it quits, so with Steam open the change waits and the service writes it as soon as Steam closes, after
saving a copy of Steam's file in `~/.local/state/odysseyvk/steam/`. The lines your games already have are
read first, and so are later changes made in Steam or by Neural Forge: they become that game's own
settings, so nothing is lost. A line that can't be split into pieces (with `;`, pipes or redirections) is
left alone. Details in the [guide](GUIDE.md#integrations-steam-launch-options-since-115).

## Games and the cursor

When a game enters 3D the pill shows for a few seconds, so the shortcuts
can be read, and then hides by itself. While you bring it back with `Ctrl+Shift+F1` it takes the
cursor from the game (the game stops being the active window, so it lets go of a locked cursor);
hiding it again, or clicking anywhere on the game, gives the cursor back. The settings panel does
the same while it is open over a game: a click outside it closes it and returns control, unless you
pin it with the pin left of its name: pinned, it stays on top and a click on the game just gives the
game the mouse and keyboard back.

## Side-by-side displays and support requests

For a TV, projector, headset or monitor with an SBS mode, start with the
[receiver patterns and Depth3D study](research/sbs/README.md). These are offline tests.
A screen may accept SBS through its own menu even when SpatialHub lists it as a normal display.
Use the [manual monitor request](research/sbs/MONITOR-REQUEST.md) if the button is missing,
the wrong display appears or you prefer to share only the results you enter yourself.
The lens and camera steps below are specific to the SpatialLabs trial.

## Other glasses-free monitors

The Odyssey 3D is the one this was made and tested with. The Acer SpatialLabs 27 carries the same platform (Simulated Reality) and the program
recognises it, but **nobody has tried it yet**: it is a candidate, treated as a normal screen until you ask to try its 3D. If you have one:

1. `spatialhub displays`. Under your monitor it has to say *Acer SpatialLabs 27 (ACR000n), its 3D can be tried*. If it does not, or it says that
   the pixel size does not match, send only the report of step 2.
2. In `spatialhub settings`, select the monitor and press **Port this monitor's 3D** next to the bug report button.
   Check the name and connector. **Opening the draft shares data with GitHub**, potentially including a display
   serial number and unrelated USB devices. Use the [manual form](research/sbs/MONITOR-REQUEST.md) to choose
   what to share. If you prefer the automatic report, confirm within 12 seconds and review it before posting.
3. `spatialhub ctl lens info` asks the lens board who it is. It changes nothing in the monitor. Add its output to the report, without the
   `ChipID` and `SEChipID` lines, which are your unit's.
4. From here on it is a trial, at your own risk. Settings → Program → **Try this monitor's 3D (unconfirmed)**, or `probar_3d = si` in
   `serve.conf`. Then `spatialhub ctl lens auth`, `spatialhub ctl lens on` (text should look doubled or with vertical stripes) and
   `spatialhub ctl lens off`. Say what each one answered.
5. `spatialhub ctl camera` lists the camera's modes: what matters is whether there is one twice as wide as tall (1280x480).
6. `spatialhub ctl calib --out ~/.config/spatialhub/calib` reads the calibration of your unit's camera. Do not publish those files; say only
   whether it understood them.
7. `spatialhub test`, and with one eye closed press `b`: the pattern of a single eye. The lens's numbers are another monitor's, so bands are to be
   expected; how many and which way they lean is what is needed to work yours out.

If anything looks wrong, turn the switch off or `spatialhub ctl lens off`; turning the monitor off and on leaves the lens as it was. A lens board with
the USB id `04d8:eb50` is not used: it is a generic id and no command is sent to it.

## Documentation

- [docs/GUIDE.md](GUIDE.md) — the short guide in English: every command, every key, troubleshooting.
- [docs/MANUAL.md](MANUAL.md) — the full manual, with the measurements behind each decision ([in Spanish](GUIA.md)).
- [CAMBIOS.md](../CAMBIOS.md) — what changed in each version (Spanish).

## Hardware this was built on

Samsung Odyssey 3D G90XF, KDE Plasma 6 on Wayland, NVIDIA RTX 4090 and RTX 5080 (CachyOS). The lens model
constants come from a G90XF; the fine pitch of your unit is tuned with `rampa_x` / `rampa_y`
(see the guide). The monitor's USB-B cable must be connected: lens, scaler and camera go through it.

## Credits

Built on the work of [macdissey-3d](https://github.com/Fulviuus/macdissey-3d) (macOS) and
[Linux_3D_SBS_Player](https://github.com/m-j-tilley/Linux_3D_SBS_Player) (lens model), with
[Depth Anything V2](https://github.com/DepthAnything/Depth-Anything-V2) for depth and
[YuNet](https://github.com/opencv/opencv_zoo) for face detection, and
[MediaPipe's face landmarker](https://ai.google.dev/edge/mediapipe/solutions/vision/face_landmarker) (Apache-2.0) for the
head's angles. See the [licenses and notices](../LICENSES/README).

The motion clarity mode is the [Blur Busters CRT Beam Simulator](https://github.com/blurbusters/crt-beam-simulator) by
Mark Rejhon (@BlurBusters) and Timothy Lottes (MIT), as adapted in [ShaderBeam](https://github.com/mausimus/ShaderBeam)
by mausimus (MIT).

The panel is styled after [vkDaedalus](https://github.com/Daaboulex/vkDaedalus), so both feel the same in a game,
and uses its typeface, [Barlow](https://github.com/jpt/barlow) (SIL Open Font License 1.1, see
`assets/fuentes/OFL-Barlow.txt`), built into the program.

The screenshots are made with `python3 tools/capturas-readme.py`.

## ShaderBeam on the Linux desktop

On KDE Wayland, the service can dim each fixed-refresh SDR output showing the 2D desktop. KWin composites one translucent black pixel over each screen. This approximates automatic beam gain and keeps desktop color management in the compositor. The service never reads or resubmits desktop pixels. The layer has an empty input region.

ShaderBeam starts off on every display. After the user enables it, automatic timing is the default. The desktop layer is available on fixed-refresh SDR displays, including CRTs. The service skips the layer when HDR is on or unknown, or when refresh policy is variable or unknown. It also removes the layer over fullscreen applications and before starting the viewer on that output. In Full 3D the viewer applies ShaderBeam at its own output rate. Manual scanning, BFI and debug visualization require the viewer. The 2D path requires KWin with layer-shell and viewporter.
