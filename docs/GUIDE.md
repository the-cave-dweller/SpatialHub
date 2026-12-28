# SpatialHub quick guide

SpatialHub is a 3D and depth runtime for Linux, built into the desktop, the game launchers
and the tools around games; ShaderHub is the same runtime on a display without 3D.

The full manual, with the measurements behind every decision, is [MANUAL.md](MANUAL.md) ([GUIA.md](GUIA.md) in Spanish).
Install and overview: [README](../README.md); every feature in detail: [REFERENCE](REFERENCE.md).

## Commands

```sh
spatialhub doctor                        # Check hardware, permissions and output
spatialhub service status                # Check the desktop watcher
spatialhub-panel                         # Open the settings hub
spatialhub-panel --games                 # Open the hub on the Games tab
spatialhub-workshop                      # Open the optional Qt 6 workshop
spatialhub integrations list             # Inspect Steam launch options
spatialhub integrations write            # Apply pending launch options with Steam closed
spatialhub play video_sbs.mkv            # Play a stereo video
spatialhub test                          # Show the calibration pattern
spatialhub capture3d --uuid ID           # Weave a window captured by KWin
spatialhub ctl net download              # Download the default depth network
spatialhub ctl models                    # List installed and configured ONNX models
spatialhub ctl windows                   # List windows and the fullscreen candidate
spatialhub ctl tuning fase=0.004        # Send a live setting to the viewer
spatialhub depthmap frame.png --separate  # Generate a depth map from a still image
spatialhub update                        # Install the latest version for this distribution
spatialhub uninstall                     # Remove the program and keep user settings
spatialhub uninstall all                 # Also remove MAKO, MAKO FG and downloaded effects
```

The workshop and `spatialhub ctl models` look in `~/.local/share/odysseyvk/models`.
To include other folders, set `ODYSSEYVK_MODELOS` to a colon-separated list of their paths.
The workshop also lists models in the active model's folder.

The systemd unit is `odysseyvk-serve.service`. Follow its log with `journalctl --user -u odysseyvk-serve -f`. [Public commands and compatibility](../CONTRIBUTING.md#public-commands-and-compatibility)

## The card and the pill

A fullscreen window triggers the card (bottom right): *Normal video* converts a single image to 3D
with the depth network; *Split video* is side-by-side. The checkbox remembers the choice for that
app (`auto = app:conv|sbs` in `serve.conf`). Closing the card leaves the video in 2D.

The pill (top right) has the 3D switch, two sliders (3D depth / 3D pop-out), the two video-type
buttons and the gear. The mouse passes through the viewer outside the pill, so you can control the
player. `Tab` hands the screen back to the browser; clicking the taskbar returns it.

## Keys

| Keys | What |
|---|---|
| `Ctrl+Shift+1` | 3D on / off (global, like the Odyssey 3D Hub) |
| Configurable in Settings | 3D depth − / + |
| Configurable in Settings | 3D pop-out − / + |
| `Ctrl+Shift+7` / `8` | pill smaller / bigger |
| `Ctrl+Shift+F1` | hide / show the pill |
| `Ctrl+Shift+9` | depth debug view: depth in gray (white = near), saliency in orange, the screen plane in cyan (`ODYSSEYVK_VER_PROFUNDIDAD=1` starts with it, for `--dump`) |
| In the viewer: `Esc` leave · `3` 2D/3D · `F` swap eyes · `M` cycle format · `C` converter on/off · `P`/space pause · `1` `2` switch depth network · `[` `]` `;` `'` lens pitch fine-tune · `8` reset |

## Controller (since 1.98)

Over a game or a video, the controller's **central button** (Xbox, PS, Home) opens the hub and closes it, like a console's
overlay: the pill (the 3D one on the Odyssey, ShaderHub's on a monitor without 3D) and, when it has something to offer, the
frame generation menu at the right edge. A focus ring goes to the nearest control in the direction pressed.

| Button | What |
|---|---|
| Central button | open / close the hub (on releasing it) |
| D-pad / left stick | move the focus; on a slider, left / right move it |
| `A` | choose (what a click there does); on a cover, play |
| `B` | back: the open menu or list closes, then the hub (the settings panel goes back to the pill) |
| `LB` / `RB` | the other part (pill, its menu, frame generation); in the settings panel, the other tab |
| `LT` / `RT` | scroll the settings panel's lists, faster the harder they are pulled (the ring stays put, the focus goes to what passes under it) |
| `≡` (Menu) | the settings panel |
| Right stick | in the settings panel, a pointer of its own (the ring steps aside; `A` clicks under it) |
| `Y` | in Juegos, the carousel ↔ the grid |

In Juegos the controller shows a carousel (the covers at rest, inside the list's box): left/right one by one, the triggers and the
right stick spin it, up/down jump to the next letter (the strip at the side marks it), `A` plays the one in front, `Y` goes to the
grid on that game and back. Not while a game is running: then Juegos shows only that one.

The central button with another one at the same time (Steam's chords, such as Guide+RB) opens and closes nothing. While the hub
has the controller the game does not get it (EVIOCGRAB on its evdev device; the sticks and what was held are
centred and let go for the game first); it gets it back when the hub closes and nothing is held, and when a game is launched
from the panel. What reads the raw HID device (hidraw) is not cut off this way. The press that opens the hub reaches the game
and Steam: if Steam's overlay opens too, untick *Guide Button Focuses Steam* in Steam's controller settings. In Juegos on the
3D monitor, without a session and with head tracking on, the cover with the focus turns towards the face. `mando = no` turns
it all off; `mando_confirmar = derecha` swaps A and B (the Nintendo way).

### On the desktop: the mouse and the keyboard (since 2.0)

With no game and no Big Picture in front, the controller is also the **desktop's mouse** (a mouse and a keyboard of its own, through
uinput, which KWin takes as one more): the right stick moves the pointer (slow near the middle, quick at the edge), `A` and `B` are
its buttons (`A` held drags), the triggers scroll, the D-pad is the arrow keys, `≡` is Enter and View is Escape. With a Steam game,
gamescope or Big Picture the controller is theirs only. When it starts being used, its buttons show in a column at the right edge,
above the panels, and go after 8 s; `X` brings them back at any time. They also go when the mouse or the keyboard is touched.
`mando_raton = no` turns the mouse off and `mando_columna = no` the column.

The **on-screen keyboard** is KDE's virtual keyboard (KWin's input method): it comes out when a text field is chosen with `A`, or
with `Y` anywhere, only when the controller was the last thing used (with a real mouse or keyboard it stays away). It goes at the
foot and KWin moves the window up or shortens it so that the field stays in sight; a window at full screen it does not touch, and
the keyboard goes over it. With `teclado_lugar = campo` it goes next to the field, under the line being written (above it when it
does not fit below): that depends on what each program says of its cursor, and some browsers say it wrong. In a program without
text fields of its own (a game, an XWayland one) it always goes at the foot. Like a
phone's: `ñ`, the accented vowel by holding its key (the small letter in its corner), a capital at the start of a sentence, `?123`
and `=\<` for numbers and signs, arrows to move the cursor, and in Russian the Russian alphabet with the globe for the latin one.

| Button | On the keyboard |
|---|---|
| D-pad / left stick | the ring, key to key |
| `A` | types the key (held, its other letter) |
| `B` | deletes (held, keeps deleting) |
| `X` | space |
| `LB` | shift (twice in a row, locked) |
| `RB` | letters ↔ numbers and signs |
| `≡` | Enter |
| `Y` / View | hides it |

The mouse and a finger use it too. **Over a game**, `⊙ + Y` brings it out and the game does not get the controller while it is up
(the same grab as the hub's); hidden, it goes back to the game as soon as nothing is held. What is typed reaches the game as keys:
a letter the keyboard layout does not have does not get through that way.

**The controller's menu**: the **Mando** tile in the hub's bottom bar opens upwards everything about the controller: the central
button opens the hub, choose with A or with B, give the central button back to Steam, the controller as the mouse, its buttons at
the edge, the on-screen keyboard, and the keyboard at the foot or next to the field. The ones of a pair carry a round mark; the ones
that do nothing because another one is off are grey. «Teclado en pantalla» (`teclado_mando`): from the factory it is set up only if KDE has no other virtual keyboard; turned on there it replaces the
one there is, and turned off that one comes back (`~/.local/state/odysseyvk/teclado-anterior`). Its launcher is
`~/.local/share/applications/odysseyvk-teclado.desktop` (`spatialhub keyboard`), and KWin starts it by itself.

## 2D → 3D conversion

- Network: Depth Anything V2 Small (open, from Hugging Face `onnx-community/depth-anything-v2-small`) in
  `~/.local/share/odysseyvk/models/` (until 1.15 `modelos/`; 1.16 renames it on first start and updates the paths
  in `serve.conf`). The panel's 3D tab lists the networks with a checkbox each: the FP32 (`model.onnx`,
  99 MB, recommended since 1.18), the FP16 (`model_fp16.onnx`, 50 MB) and any other `.onnx` placed in that folder. One
  not downloaded yet is grey with its size and clicking it downloads it and sets it; downloaded ones show a
  blue tag. The ticked one goes to `modelo =` in `serve.conf` and a running viewer switches to it at once. From the
  terminal: `spatialhub ctl net download` (FP32) or `spatialhub ctl net download fp16`. If the Odyssey 3D Hub's own
  `mde_large.onnx` is in that folder it is used when nothing is ticked (key `1`/`2` switches).
- Videos only (since 1.17, experimental): Video Depth Anything Small (`video_depth_anything_small_fp32.onnx`, a
  community ONNX export of the Apache-2.0 model; any `.onnx` with «video» in its name counts too) looks at a window of
  the last 32 frames at 504×280 and keeps the newest map; the window restarts at scene cuts, which for this network
  are found on the image before it runs (a 32×32 luminance thumbnail against the previous one; cut above 0.14). It goes to
  `modelo_video =` in `serve.conf`; the service passes it to the viewer only for non-game windows, and a running video
  session switches when it's ticked or unticked (a game ignores it). Needs ~2.3 GB on the GPU (the CUDA cap rises to
  3.5 GB for it) and refuses the CPU, falling back to the usual network. In the panel the two lists sit side by side
  (the usual on the left, videos only on the right), and a side with more than two networks becomes a drop-down.
- Debug view (since 1.17): the panel's *Debug view* checkbox sends `ver_profundidad = 1|0` to the viewer (the
  `Ctrl+Shift+9` view) and keeps only the two network lists, in a column on the left, without the veil and with the
  keyboard on demand, so networks can be switched while watching the depth. Beside the checkbox: `red_ms` (the
  network alone), `mapa_ms` (with preparing and cleaning the map), `mapas_s` and `fps` from the viewer's `estado`,
  refreshed every second. It mirrors the viewer: opening the panel while the depth view is on opens this layout.
- GPU engine (since 1.17): whatever the installed ONNX Runtime offers, in this order: CUDA (`onnxruntime-cuda`,
  NVIDIA), MIGraphX (`onnxruntime-rocm`, AMD), the older ROCm engine, else the CPU (where the FP32 is used if
  present). `ODYSSEYVK_PROVEEDOR=cuda|migraphx|rocm|cpu` forces one. With AMD, ONNX Runtime's HIP device numbers are
  matched to the amdgpu cards by PCI address; if the requested card has under a quarter of the memory of the
  biggest one (an integrated Radeon, typically), the biggest is used, and `HIP_VISIBLE_DEVICES` pins one. MIGraphX
  prepares the network for the card at the start of each session, which can take a while. The AMD path is not yet
  tested on AMD hardware.
- Which card runs the network (since 1.18, `red = auto` in `serve.conf`, the default): the heavy part, the network,
  goes to a secondary card, never the one that draws the 3D and the game unless there is no other. In order: a
  dedicated card other than the viewer's (with one, straight there, nothing measured); else the viewer's card and the
  integrated ones, timed against each other; else the CPU. When the network could go to more than one card, the viewer
  times each with the network that is running (A B A: the current one, the others, the current one again; 8 maps to
  warm up and 3 s each), keeps the one that costs the game least (new frames per second, then lost refreshes, then how
  busy the viewer's card stays, then the network's time) and saves it in `~/.local/state/odysseyvk/tarjeta_red`
  (delete a line to time it again). `red = 0` or `red = 1` pins a card by hand, as before.
  `ODYSSEYVK_TARJETA_MEDIR=todas` times every card with room, the viewer's included (for testing on a machine with a
  single secondary card).
- A test on every layer change (since 1.18): when what gives the depth changes (another network, the video network,
  DLSS depth coming or going, or another DLSS preset in the game) and holds for 1.5 s, the viewer measures what runs
  for 3 s and writes a `[prueba]` line to the log (and `prueba =` to its `estado`): the game's FPS, the layer's copies,
  maps per second and their time, lost refreshes and how busy each card is.
- A map is computed 6 times per second on the GPU (`mapas_por_segundo`); the panel's Performance
  tab shows the time per map and the frame rate (120 or 165 fps).
- Edges are refined per pixel against the image colour (v0.89), the subject is placed on the
  screen plane (`saliencia = si`, `pivote = 0,3`), near/far limits are Samsung's. Relief strength:
  `relieve` (0,5–2) or the panel slider.
- Split videos too deep for the lens: `dividido_suavizado = si | auto | no`.
- Subtitles and overlays are pinned to the screen plane so they don't float.

## Head tracking

The monitor's IR stereo camera (`04e8:20d7`) is used when `rastreo = si`; the viewer prints
`[rastreo]` lines with the eye position. Without it, the nominal factory eye position is used.
Any webcam can stand in (`camara = /dev/videoN`), measuring face size for distance.

## Integrations (Steam launch options, since 1.15)

The panel's **Integrations** tab builds each game's Steam launch options from pieces instead of typing them:
the layer variables (`ODYSSEYVK=1`, `MANGOHUD=1`, `ENABLE_VKDAEDALUS=1`, `NEURAL_FORGE_ENABLE=1`, `ENABLE_VKBASALT=1`,
shown without `=1` while off), other variables, `vkdaedalus-run` and a custom command before `%command%`, game options
after it, and gamescope (render and output resolution by abbreviation, `-S stretch|fit`, `-f`,
`--force-grab-cursor`), and upscaling: "Upscale with" chooses nothing, gamescope (FSR or NIS, which turns gamescope on) or, since 1.18 and per game, MAKO (`scaling_*` in the game's `[[profile]]` of MAKO's `conf.toml`, with `ENABLE_MAKO=1`). Since 1.18 games inside gamescope get `DISABLE_GAMESCOPE_WSI=1`, and an HDR button adds what applies: `--hdr-enabled` to gamescope (then with `__NV_DISABLE_EXPLICIT_SYNC=1` instead of that variable) and `PROTON_ENABLE_HDR=1 DXVK_HDR=1` to the game, plus `PROTON_ENABLE_WAYLAND=1` when there is no gamescope. Since 1.16 the Games tab's footer
has a box for `ODYSSEYVK=1` in all games (DLSS depth; its reminder shows on hover, next to how many games have it
their own way): it changes only the all-games value. A game with `ODYSSEYVK=1` of its own follows it; a game where it
was removed (`odysseyvk = 0` in its section) keeps it removed either way. The result follows this format:

```
gamescope -w 2048 -h 1536 -W 3840 -H 2160 -S stretch -f --force-grab-cursor -- env MANGOHUD=1 ... vkdaedalus-run %command% --launcher-skip
```

- The tab's settings apply to **every installed game**; the gear on a cover (Games tab, on hover) opens that game's
  own settings, marked with a dot, and "Reset" returns it to the all-games ones.
- With Neural Forge on, `NEURAL_FORGE_TARGET_EXE` is taken from `neural-forge-cli games` (or kept from the game's line);
  a game missing from that list says "Not in Neural Forge's list: add it in its Setup tab".
- Since 1.18, Neural Forge's offloading (`nf_offload` in `integraciones.conf`): with Neural Forge on, a switch writes
  `NEURAL_FORGE_OFFLOAD_GPU=vendor:device@address` of the second card (an NVIDIA that is not the 3D monitor's: the
  `pantalla` output in `serve.conf`, else the one whose EDID says G90XF, else the boot GPU), and shows its name and
  real PCIe link (the lower of the card and its slot: an RTX 5080 that can do 5.0 x16 in a 4.0 x4 slot shows
  `PCIe 4.0 x4`), warning at x4 or x8. Turning it on turns Neural Forge on; turning Neural Forge off turns it off. A
  value already in the game's line (`=1`, `same`) is kept. `spatialhub integrations line TEXT` shows the card found.
- Since 2.6.25, `nf_offload` also takes `auto`, which is what it comes as: the second card is named only where the
  installed Neural Forge compares the two cards by itself (its trial, in the layer of its 4.7.0), and otherwise the
  model stays on the game's card. `0` and `1` in a saved file mean what they did (`1` names the card whatever the
  layer). `nf_trial = off` adds `NEURAL_FORGE_OFFLOAD_TRIAL=off` next to the card, so the model stays on it. That the
  second card shows the frame itself is Neural Forge's own `second_gpu_present`, set through `neural-forge-cli`
  (`shmctl set` for all games, `game-settings set APPID` for one): the line is the same. What the layer can do is read
  from its file (the `library_path` of the manifest that `NEURAL_FORGE_ENABLE` turns on; `ODYSSEYVK_NEURAL_FORGE_LAYER`
  names another, `-` none), not from a version number. The rule is `launchdecision::nfSecondCard`
  (`src/launch_decision.h`), tested by `tools/test_nf_offload.cpp` and `tools/prueba_native.cpp`.
- Since 2.6.25, Effects › Neural rendering shows what the game that runs is really doing: «Now» and the note under
  «Where it acts» come from `neural-forge-cli shmctl status` (`preupscale_state` and the channel's own Placement), and a
  game counts as running only while its `layer_frames` moves between two looks, as a closed game leaves its values in
  the channel. `tools/test_neural_forge_real.sh` checks it against the installed command line in a temporary home.
- Since 1.18, `ENABLE_MAKO` (MAKO's frame generation layer) is one of the layer switches; since 1.69, touching
  the right edge of the screen in the 3D brings out its menu for the game underneath (see below).
- Since 1.18, *Game's card* (`juego_tarjeta`, with two or more dedicated cards): sends the game to one card with
  `DXVK_FILTER_DEVICE_NAME` and `VKD3D_FILTER_DEVICE_NAME` (DX9 to DX12, by the name the game sees) and
  `MESA_VK_DEVICE_SELECT` (native Vulkan, the card order; not `_FORCE_DEFAULT_DEVICE`, which would also hide the other
  card from Neural Forge, whose layer sits above Mesa's). Empty means where Proton puts it: the first dedicated card by
  PCI address, which is not always the 3D monitor's card. When the game's card is not the monitor's, a note says which
  link every frame crosses (the slower of the two), and Neural Forge's second card is worked out against the game's.
- Since 3.2.34, a game drawn on another card than the one the desktop is composited on hands its frames straight to
  the viewer while the viewer shows it, instead of through its window: between cards the window is copied pixel by pixel
  (measured: 9 frames a second at 3840x2160, the picture cut in bands). `spatialhub game` arms it
  (`SPATIALHUB_DIRECT_FRAMES=1`) and the layer inside the game then gives the game images of its own and has the game's
  card copy each presented frame into shared memory; the window keeps its first frame. X11 (Xwayland) and Wayland windows
  alike. Not inside gamescope, not with a frame generator inside the game, not with an HDR swapchain: those go through the
  window as before. `SPATIALHUB_DIRECT_FRAMES=0` in the game's line keeps it off. The viewer's log says `[direct]` when it
  is on, and its state file has `direct_frames`. `tools/test_direct_frames.sh` checks the protocol and
  `tools/test_direct_present.sh BUILD` the whole path with vkcube in a compositor of its own.
- Since 4.0 the launcher asks whether the layer will be in the game before it arms that path (`src/direct_arm.h`). In a
  game whose own switch has the layer off (`odysseyvk = 0`), `spatialhub game` loads it for the frames alone:
  `ODYSSEYVK=1` with `SPATIALHUB_LAYER_BRIDGE=1`, and the layer then hooks the swapchain and the present and nothing else
  (no depth, HUD mask, neural plugin, frame limit, frame count, present map or Smoke). It first checks that the
  installed layer the game would load knows that mode (`src/layer_bridge.h`); an older one would load whole. Of two
  manifests with the same layer name, the Vulkan loader takes the one in the earlier folder, the user's before the
  system's, and so does the check. Where the layer cannot go in (the viewer shield of a game with an anticheat,
  `ODYSSEYVK_DISABLE=1`, none installed, or one older than the launcher), nothing is armed and the `[launch]` line
  says the game's window crosses cards on the CPU, and why. For an armed game with no region, the viewer's
  `direct_frames` says `window: armed, but SpatialHub's layer is not in the game` instead of `-`.
  `SPATIALHUB_LAYER_BRIDGE=1 tools/test_direct_present.sh BUILD` runs the whole path in that mode.
- The 3D view runs on the card that drives the 3D monitor (the `pantalla` output, by its PCI address); with the
  monitor on another card than the first, it used to draw on the first and every 3D frame crossed PCIe to the screen.
  And the depth network avoids the game's card too, read from the game's environment (or the default card).
  On the viewer's own card the network runs in a process of its own (`spatialhub net-worker`, started and ended by the
  viewer) while the viewer's device carries the neural plugin's CUDA kernels: in one process a network with kernels
  compiled at run time fails beside them (measured on an RTX 5080 with `mde_large.onnx`). The viewer's log says so, its
  state file has `net_process`, and `SPATIALHUB_NET_PROCESS=1` or `0` forces it either way. After a network fails inside
  the viewer, the next one opens in such a process too; and when no network opens, a normal video is shown in flat 2D, not
  woven as side by side.
  `tools/test_net_process.sh` checks the rule and `tools/test_net_worker.sh BUILD [CARD]` the two processes.
- What isn't installed shows greyed out with a "Not installed" pill and can't be turned on: a layer counts as
  installed when some Vulkan implicit-layer manifest is enabled by its variable (`enable_environment`), and
  `vkdaedalus-run` and gamescope when their command is in the `PATH`. `ENABLE_VKDAEDALUS` and `vkdaedalus-run` are
  one or the other: while one is on, the other is greyed out.
- SpatialHub writes the **whole line** into Steam's `userdata/<account>/config/localconfig.vdf`. Steam only reads
  it at startup and rewrites it on exit, so with Steam open the change is kept pending and the service writes it as
  soon as Steam closes. Every write first saves a copy in `~/.local/state/odysseyvk/steam/` (the very first one,
  `localconfig-antes-de-odysseyvk.vdf`, is never deleted).
- Existing lines are read first, and so are later changes made outside (by hand in Steam, or by Neural Forge):
  they become that game's own settings, so nothing is lost. A line that can't be split into pieces (`;`, pipes,
  redirections, `$(...)`) is left alone until you choose the launch options generated by SpatialHub.
- Stored in `~/.config/spatialhub/integraciones.conf`: `[todos]` for every game, `[appid]` for each game's own.

## Depth modes over a game (since 1.48)

- Over a game with `ODYSSEYVK=1`, the pill's capsule picks where the depth comes from: **Native** (the game's most used depth
  buffer, the default), **DLSS** (the one the game gives DLSS), **Neural** (the network) and **Performance** (no network). A left
  click goes to the next one; a right click, among the first three. Without the chosen one, the network.
- Each game keeps the mode it was left in (`~/.config/spatialhub/profundidad-juegos`, by its Steam appid or its executable; a
  line for `*` is the one for new games). The *Depth mode* tile changes that of the game that is open.
- **OEM**, the purple pill to its right, does what Samsung's program does with games on Windows: the engine's own geometry, almost
  everything behind the screen, the separation at a fifth with the game's interface open and at zero in its menus, the weave's
  sharpest filter and the head's real parallax. It is still one image and its depth: the two real views of Samsung's are not there.
  The first time it warns that it can trigger an anticheat (until 1.50, each time). Its two bars are in the pill's *Relief* menu. The *OEM pill*
  switch (Settings → 3D) takes it away.
- **A game with an anticheat**: the layer inside the game is the same one for Native, DLSS and OEM. SpatialHub does not put it in
  the games where it recognises an anticheat.

## With MAKO, vkDaedalus and MangoHud (since 1.15)

- MAKO's frame generation works alongside the SpatialHub layer when it is enabled with `ENABLE_MAKO=1` or through
  `vkdaedalus-run`. The SpatialHub layer sits above MAKO, so it sees the game's real frames. **Don't use
  `mako-launch`**: it sets `VK_IMPLICIT_LAYER_PATH` to MAKO's own folder, which leaves out the SpatialHub layer (and
  Neural Forge).
- Since 1.69, touching the right edge of the screen with the mouse (0.1 s on it; 0.35 s with a monitor on that side, so
  that crossing to it does not count) brings out the frame generation menu as a vertical panel there, and it hides when
  the mouse leaves it (or is left still on it for 8 s). Over a video it is the videos' (generation, multiplier,
  upscaling). Over a game it shows that game's controls. With the menu hidden the viewer only has a strip 4 points wide on that edge, free at
  the top and at the bottom; the FPS box lets the clicks through and shows, below it, only the word *DLSS* while that
  depth is in use. Over a game it only comes out with the veil (the game goes on being the active window). A game that
  locks the mouse lends it with the key that takes it to the pill; one that only confines it (strategy games, which
  scroll at the edge) loses it to the menu at the edge: `borde_fg_juegos = no` in `serve.conf` leaves the edge, over
  games, for when the mouse has been taken with the key. Before (since 1.18) the menu opened from the FPS box.
- **Weft** is included. With no compatible external generator, the menu opens directly on power,
  multiplier, presentation and output pace. It shows no model selector. The same rule applies in
  Settings, on game pages and with a controller.
- **Games** can also use MAKO FG or LSFG with the MAKO Vulkan layer. MAKO FG needs the host
  executable. LSFG needs Lossless.dll. The separate lsfg-vk layer appears under Plugins when
  detected. A running game may need to be reopened to load a newly installed layer. The game
  keeps its own model, multiplier, flow and performance settings in its MAKO profile.
- **Videos** can use a detected MAKO FG host without the game layer. Weft supports up to x6 and
  MAKO FG up to x4. Selecting an available provider is optional. Opening the menu preserves the
  saved choice even after an external provider is removed. Turning on Weft or choosing a new
  multiplier in the clean view saves Weft if the previous provider is missing.
- Use `spatialhub mako status` to inspect an existing installation. MAKO FG is licensed
  CC BY-NC 4.0 for noncommercial use.
- Real vs generated frames: `ODYSSEYVK_CONTAR_MAKO=1` (Integrations adds it with `ODYSSEYVK=1` and `ENABLE_MAKO=1`)
  enables the meta-layer `VK_LAYER_odysseyvk_mako_contado` = [SpatialHub layer, MAKO, `VK_LAYER_odysseyvk_contador`].
  The SpatialHub layer counts the game's presents above MAKO and the counter counts what MAKO presents below it, in
  `/dev/shm/odysseyvk-fg-<pid>`; the FPS box shows *Real* and *Generated*. Same idea as vkDaedalus's present counter.
  Integrations doesn't add it to games with Neural Forge: the meta-layer would pull MAKO above Neural Forge (implicit
  layers load in discovery order, closest to the game first), and Neural Forge would then run its model on generated frames too.
  `install.sh` puts the counter in `~/.local/share/vulkan/explicit_layer.d` and the meta-layer next to the SpatialHub
  layer's manifest. `ODYSSEYVK_NO_CONTAR=1` turns it off.
- Integrations puts `spatialhub game` before `%command%` in games with Neural Forge. The wrapper introduced in 1.18 used `spatialhub game`, which remains supported. It runs the game and
  waits; if the kernel log (`journalctl -k`) shows an `NVRM: Xid` for one of the game's processes (those with its
  `SteamAppId`) while it ran, it writes `~/.local/state/odysseyvk/nf-apagado-<appid>`, shows a notice and starts the
  game once more with `NEURAL_FORGE_DISABLE=1`. While that file exists the game starts without Neural Forge; turning
  Neural Forge back on in that game's Integrations deletes it. The game's exit code is passed through.
- Game keys (registered with KDE only while the viewer is over a game): `Insert` pill, `Delete` DLSS depth or the
  chosen model, `End` MAKO frame generation, `Page Up` / `Page Down` multiplier. `End` collides with vkDaedalus's menu
  key; rebind one of them if you use both.
- ShaderBeam starts off. Enabling it for the first time selects automatic CRT timing.
  A saved `shaderbeam.timing` value selects automatic output timing (`output`), manual CRT
  controls (`manual`) or black frame insertion (`bfi`). The power switch is stored separately.
  Automatic CRT uses whole refreshes when the output has headroom and returns to a full image
  under load. It leaves the display mode unchanged. See `src/beam_scan.h`.
- By default, ReShade effects run in the viewer. A compatible game layer can apply the first
  passes on the render GPU. The viewer takes over at the first effect that needs it.
  For viewer passes, `CadenaEfectos` (src/efectos_vk.cpp) blits the
  captured frame to its own RGBA8 image, runs each enabled `.fx` (compiled by `third_party/reshadefx`, the ReShade FX
  compiler with vkDaedalus's patches, on a worker thread) and the weave samples the result. ReShade's depth texture is
  the 3D depth map (R8G8, 255 = near) stretched into a 16-bit image, with `RESHADE_DEPTH_INPUT_IS_REVERSED=1` and
  `RESHADE_DEPTH_LINEARIZATION_FAR_PLANE=1.0`. Settings: `~/.config/spatialhub/effects/all.conf` and `<appid>.conf`
  (vkBasalt syntax plus `puestos = si|no`); folder: `efectos_carpeta` in serve.conf or `~/.config/vkdaedalus/reshade`.
  Not supported: compute passes, 3D textures, stencil. Tests: `spatialhub effects compile NAME`, `spatialhub ctl
  efectos IN.png OUT.png [--depth DEPTH.png] [NAME...]`, and `ODYSSEYVK_EFECTOS_JUEGO=APPID|todos` to force a game's
  effects in a test viewer. If vkDaedalus also runs effects in the game, they apply twice.
- Public shader sources: `spatialhub effects sources [ID...]` asks GitHub for each repository's tree
  (`api.github.com/repos/OWNER/REPO/git/trees/HEAD?recursive=1`, one request each) and compares every file's git blob SHA-1
  with the files under the ReShade folder's `Shaders/` and `Textures/`; the result goes to `~/.local/state/odysseyvk/efectos-fuentes`.
  `spatialhub effects download ID` downloads only new files from `raw.githubusercontent.com`, checks each SHA-1 and never
  replaces an existing file: anything named like a file you already have (same path or elsewhere) is skipped. Downloaded
  files are listed in `~/.local/state/odysseyvk/efectos-bajados`; `spatialhub effects clean` (also run after every
  download and check) deletes the ones that later duplicate another file by content or name, newest first, never your own.
  `ODYSSEYVK_EFECTOS_API` / `ODYSSEYVK_EFECTOS_RAW` point both at fixtures for testing.
- Only one overlay in front at a time:
  - while the vkDaedalus menu is open (End), the SpatialHub pill steps aside and the 3D goes flat, so the menu
    reads right. Its state is read from the file vkDaedalus's input hook keeps in `$XDG_RUNTIME_DIR`, so it needs
    a Wine game started with `vkdaedalus-run`;
  - if MangoHud or the vkDaedalus HUD shows FPS, SpatialHub's FPS box doesn't;
  - the corner where MangoHud (its `position`) or the vkDaedalus HUD (top left) draws goes to the screen plane, like
    the game's own HUD.

## Configuration keys (serve.conf)

| Key | Default | Meaning |
|---|---|---|
| `idioma` | `en` | interface language: `en` / `es` / `fr` / `de` / `zh` / `ja` / `ru` (Settings → App → Language; Other in 1.12, the Program tab up to 1.11) |
| `modo` | `ask` | `ask` / `conv` / `sbs` / `tb` / `flat` |
| `auto` | — | `app:modo`, one per line; the card's "remember" writes them |
| `ignore` | system apps | app ids never offered 3D (screen capture and recording apps, such as Spectacle, Flameshot or OBS, are always left out too, since 1.16) |
| `pantalla` | auto | output name of the Odyssey (`DP-4`) |
| `espera` | 40 | seconds the card stays |
| `rastreo` | `no` | eye tracking with the IR camera (Settings → Head tracking) |
| `suavizado` | 0,35 | tracker filter |
| `relieve` | 1,00 | converter relief strength |
| `dividido_suavizado` | `si` | smooth split videos: `si` / `auto` / `no` |
| `crosstalk_base` | 0,0129 | ghosting compensation (0–0,25) |
| `filtro` | 10 | weave filter slope between the views (Samsung's); the panel's "Smooth between the views" shows it as 1/slope (10–100 %) |
| `hz` | the monitor's own | panel refresh in 3D; without the line the monitor keeps the mode its desktop is at (120 before 3.2.20) |
| `prioridad_video` / `prioridad_juego` | `tiempo_real` / `alta` | since 1.68, the viewer's priority on the card over a video and over a game (`normal`, `alta` or `tiempo_real`; Settings → Smoothness). `install.sh` gives `odysseyvk-priority` the permission unless both are `normal`. `exp_prioridad`, the single key of before, still counts for whoever wrote it: `normal` and `alta` for both, `tiempo_real` for the videos |
| `vrr_en_3d` | `no` | `si` keeps variable refresh (VRR) during 3D; off by default since 1.11 |
| `pildora_oem` | `si` | the OEM mode's purple pill over a game with `ODYSSEYVK=1` (since 1.48, Settings → 3D); `no` takes it away. `profundidad_oem` (0–20, 10) and `salida_oem` (−50–50, −45) keep its two bars; since 1.56 `alcance_margen_oem` (0–50 %, 15) and `paralaje_oem` (0–200 %, 150), its margin of reach and head parallax |
| `alcance_margen` / `paralaje_video` | `15` / (none) | over a video, since 1.50: how much more reach it has (percent, 0–50) and the head's parallax (percent of the real geometry; without a line, `paralaje`): the two sliders at the foot of the relief menu |
| `alcance_margen_juego` / `paralaje_juego` | `15` / `150` | the same two over a game in Native, DLSS and Neural, since 1.58 |
| `relieve_fuerza` / `relieve_fuerza_juego` | `100` / `100` | since 1.68, the strength of the relief in Auto (60–150 %), over a video and over a game: below 100 everything gets flatter, above 100 the screen plane moves to use both per-eye limits. The relief menu's Gentle / Medium / Intense set it with the margin and the parallax. Over a game, what you choose is remembered for that game (`~/.config/spatialhub/relieve-juegos`) instead of in `serve.conf` |
| `borde_fg_juegos` | `si` | since 1.69, over a game too the right edge of the screen brings out the frame generation menu; `no` = only with the mouse taken from the game (its key, or the pill in sight) |
| `videos_auto` | `no` | full screen videos, YouTube included, go to 3D by themselves even with `modo = flat`; what an application has in `auto` rules (since 1.61, the tray icon's right click menu) |
| `cursor_3d` | `si` | the hub's own cursor, big and woven in 3D (since 1.58); `no` = the theme's; `mando` = the controller's round one (since 2.0; not woven) |
| `mando` | `si` | since 1.98, the controller's central button opens the hub over a game or a video (see *Controller*); `no` = not |
| `mando_confirmar` | `abajo` | since 1.98, which button chooses: `abajo` = A, `derecha` = B (the Nintendo way), and the other one goes back |
| `guia_a_steam` | `no` | since 1.98, the controller's central button is the hub's: whenever Steam is closed the service keeps Steam's *Guide Button Focuses Steam* off (`Controller_CheckGuideButton` in `localconfig.vdf`, with a copy in `~/.local/state/odysseyvk/steam/`); `si` (or `mando = no`) gives it back to Steam. With no session the service opens the hub (the panel with the controller) on that button. `spatialhub integrations guide [hub\|steam]` does it now |
| `mando_raton` | `si` | since 2.0, with no game in front the controller is the desktop's mouse (see *On the desktop*); `no` = not |
| `mando_columna` | `si` | since 2.0, the column of the controller's buttons at the right edge (8 s, and `X` again); `no` = not |
| `teclado_lugar` | `abajo` | since 2.0, where the on-screen keyboard goes: `abajo` = at the foot, the window moves up; `campo` = next to the text field (it depends on the cursor's rectangle each program gives) |
| `teclado_mando` | (none) | since 2.0, the on-screen keyboard is KDE's virtual keyboard: missing = only if KDE has no other; `si` = replacing it (it comes back with `no`); `no` = not |
| `hud_plano` / `fps_juego` | `si` / `si` | games with `ODYSSEYVK=1` in their launch options (since 1.14, Settings → Games with DLSS): keep the game's HUD flat on the screen (`no` also stops the layer from touching the HUD in the game); the small FPS box next to the pill |
| `capa_fps_tope` | 0 | the DLSS layer's FPS cap (Settings → Smoothness): at most this many depth and HUD copies per second inside the game; 0 = no cap. The viewer makes 6 maps per second by default |
| `profundidad_conv` / `salida_conv` | 75 / 50 | starting Depth (fixed screen plane; `auto` = saliency) and Pop-out for normal video; `_suave` 75/50, `_sbs` 50/0; written when the sliders move |
| `exp_red` / `exp_mapa` / `exp_tope_arrastre` / `exp_anticipacion` | — | network input proportion (`cuadrado`/`518`/`770`) and depth map size (`518`/`770`/`1022`), keys only since 1.12; lag cap (`si`, Settings → Smoothness); head anticipation in ms (Settings → Head tracking) |
| `exp_sin_red` / `exp_sin_red_mezcla` / `exp_sin_red_relieve` / `exp_sin_red_topes` / `exp_sin_red_paralaje` | `no` / `0,35` / `1,00` / `2,75` / `2,00` | performance mode (the Neural | Performance switch on the pill): depth from the image on the CPU instead of the network (`si`), its floor ↔ image mix, relief strength, relief reach (the per-eye caps multiplied) and head-parallax exaggeration; the lightning-bolt menu on the pill writes all four (a preset or the sliders); in this mode Depth, Pop-out and `relieve` don't apply. With it on, VRR stays as the desktop has it |
| `atajo_<action>` | factory | a shortcut, e.g. `atajo_3d = Ctrl+Alt+3`, or `no` to leave it without a key; set in the panel's Settings tab → Keyboard shortcuts |
| `cantos` | finos | `viejo` = pre-0.89 edges, to compare |
| `barra_2d` | `si` | player bar rows: `si` / `entera` (raw) / `no` |
| `actualizaciones` | `si` | update card |
| `actualizar_auto` | `no` | install updates automatically |
| `actualizaciones_cada` | 6 | hours between update checks |
| `lente` | — | the factory numbers of your unit's lens: pitch, slant, d, n |
| `probar_3d` | `no` | try the 3D of an unconfirmed monitor of the table (REFERENCE.md, Other glasses-free monitors) |
| `rampa_x`, `rampa_y`, `fase` | — | fine touch of the pitch by eye; not needed since 1.63 in the unit this was made with (see MANUAL.md) |

## Troubleshooting

- **`doctor` doesn't see lens / scaler / camera** → replug the monitor's USB-B cable. Never
  `udevadm trigger` on it.
- **A ghost or a double image** → update to 1.63 first. If it is still there, `spatialhub screentest bars` and [SCREEN-TEST.md](SCREEN-TEST.md).
- **Vertical fine stripes all over** → the lens pitch of your unit: tune `rampa_x` / `rampa_y`
  with the one-eye pattern (`b` key in the viewer); the procedure is in MANUAL.md ("Calibrating the pitch against the lens").
- **Ghosting** → lower `crosstalk_base` and `relieve` in the panel; check the IR camera is tracking.
- **Browser video freezes under the viewer** → Firefox/Zen: `about:config` →
  `gfx.vsync.compositor.unobserve-count = 0`; Chrome: `--disable-gpu-vsync`.
- **Monitor stays rotated / scaled after a crash** → `spatialhub ctl panel restore`.
- **A new version works worse than the one before** → `spatialhub rollback` lists the last two installed versions
  (kept automatically on each install) and `spatialhub rollback 1` brings one back (`volver` up to 1.22); the panel's "Report a problem" page
  has the same buttons.
- **No depth, video stays flat** → the network is missing: `spatialhub ctl net download`.
- Logs: `journalctl --user -u odysseyvk-serve -f`; the update log is
  `~/.local/state/odysseyvk/actualizar.log`.
