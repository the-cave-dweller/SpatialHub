<p align="center">
  <img src="docs/img/readme/banner.svg" width="960" alt="SpatialHub, a 3D and depth runtime for Linux: glasses-free 3D on the Samsung Odyssey 3D. ShaderHub: shaders, depth and frame generation on any display.">
</p>

**English** · [Español](README.es.md)

**SpatialHub is a 3D and depth runtime for Linux.** It sits between your games, videos, desktop and the screen: it
takes the depth from the game itself (or from a neural network when there is none), builds the two views and weaves them
for the lens of the Samsung Odyssey 3D (G90XF), without glasses. On any other display the same runtime, as **ShaderHub**,
gives your games and videos shaders, depth for effects and frame generation.

It is not one more app to open: it lives in the desktop (KDE Plasma, its shortcuts, wallpapers and screen savers), in the
launchers you already use (Steam, Heroic, Lutris, Faugus, and Epic, GOG and Amazon with your own account) and in the
tools around your games (gamescope, MAKO, vkDaedalus, ReShade effects, Neural Forge, MangoHud), and it turns itself on
when a game or a video needs it. Samsung only ships software for Windows; this is written from scratch in C++ and Vulkan.

<p align="center"><a href="https://paypal.me/thecavedweller"><img src="docs/img/readme/thanks.svg" height="34" alt="♥ Say thanks: paypal.me/thecavedweller (optional)"></a></p>

## What's new

- **Weft: frame generation of our own.** The viewer makes the in-between frames from what it captures: no MAKO and
  nothing inside the game. x2 to x4, FIFO, Mailbox or **Just in time** for less latency. On a CRT it fills every
  refresh, whether the game runs at 30, 45 or 60. It works with the network, with the game's depth and in Performance
  mode. *(Trial.)*
- **Offload: two graphics cards, each with its own job.** A new section in Settings, only with two dedicated cards: draw
  your games on one card while the viewer works on the other, send Weft's motion analysis to the other card, or move the
  whole viewer there for ShaderBeam. Each row shows the PCIe link and what the crossing costs.
- **Effects where you want them.** *Where they run*: in the viewer, with depth, or **injected into the game** through
  vkDaedalus or vkBasalt, so they show up when you share the game window on Discord.
- **Neural rendering, from Effects.** Drive Neural Forge live without opening its window: the model, where it acts
  (before or after DLSS, or on the finished frame), strength, style, masks and more, with a **side-by-side or curtain
  comparison** you can drag.
- **Neural Forge on a second GPU, Automatic by default.** It tries the model on both cards and keeps the faster one. Or
  pick the game's card, a round trip through the second card, or let the second card show the frame itself.
- **A warning when KWin composes on the other card.** Captures would fall back to memory (measured: about 37 frames per
  second instead of 164). Settings tells you, with the exact line to fix it and a button to copy it.
- **Wallpapers, redesigned.** Three tabs (Wallpaper, Screen saver, Lock), switched with LB and RB; your videos with
  thumbnails and a big muted preview. A video wallpaper keeps its **relief in Full 3D, even behind the screen saver's
  figures**.
- **Games enter 3D in a second or two** instead of about 26 s: head tracking joins as soon as the camera answers.
- **The controller moves with style.** The radial launcher glows as you aim with the left stick and moves with the
  right one; the guide, the on-screen keyboard and the help cards slide and fade in.
- **The depth debug view is back**, with its panel in a column on the left, the picture showing through the map and its
  colours: grey for depth, **orange** in front of the screen, **cyan** on the screen plane.
- **The dancing skeletons peek in only from the edges** or from behind a real window, sized to it.

<p align="center"><img src="docs/img/readme/neural-rendering.png" width="960" alt="Effects in the hub: where effects run, in the viewer or injected into the game, and the Neural rendering section driving Neural Forge: where it runs, model on, where it acts, network, strength and sliders"></p>
<p align="center"><sub>Effects: where they run, and Neural Forge driven from the hub.</sub></p>

[Every change, in CAMBIOS.md](CAMBIOS.md) (Spanish) · [Everything since 2.0](docs/REFERENCE.md#new-in-20)

## Install

**[Download the latest release](https://github.com/the-cave-dweller/SpatialHub/releases/latest)** for **x86-64 Linux**. Pick the package named for your distribution and open it with your package installer.

| Distribution | Package |
| --- | --- |
| Arch Linux and CachyOS | `.pkg.tar.zst` |
| Debian 13, Ubuntu 24.04 and 26.04 | `.deb` |
| Fedora (match your release) and openSUSE Tumbleweed | `.rpm` |

After your first native install, start the service from your **KDE Plasma Wayland** session. Then open **SpatialHub** from your application menu.

```bash
spatialhub service enable && spatialhub service start
```

**Already installed?** Open **Version** in the hub. The updater verifies your distribution's package and installs it with your package manager. If you installed from source, it looks for a compatible prebuilt archive. The current terminal command is `spatialhub update`.

<details>
<summary>Install from source or from a downloaded package</summary>

From a source checkout, run `./install.sh` to build and install. If you already downloaded a package, run `./install.sh --native PATH_TO_PACKAGE` to open it with your distribution's package manager. [Build requirements and instructions](docs/MANUAL.md#building-and-installing)

</details>

## How it works

<p align="center"><img src="docs/img/readme/how.svg" width="960" alt="Game or video, depth, two views, woven for the lens, your eyes"></p>

Put a game or a video in fullscreen and the rest happens by itself. When you leave, everything turns off again.

## The depth comes from the game itself

<p align="center"><img src="docs/img/readme/depth.svg" width="960" alt="Time per depth map: the game's own depth 6 to 8 ms, a neural network 11 to 13 ms, the picture alone 8.5 to 14 ms"></p>

Most 2D-to-3D converters guess the depth from the picture. This one reads the depth the game already draws: the real
geometry, steady, with no AI model to load. Nothing in it is tied to DLSS or to one GPU brand. When a game doesn't
give it, and for videos, the network takes over by itself.

<p align="center"><img src="docs/img/readme/game-and-depth.png" width="960" alt="A game frame and the depth read from it"></p>
<p align="center"><sub>Cyberpunk 2077 and the depth read from it. Bright is near: the car's cabin; the street is far.</sub></p>

<p align="center"><img src="docs/img/readme/dlss-and-use.png" width="960" alt="The depth DLSS receives and the one read without DLSS, side by side"></p>
<p align="center"><sub>Raji: the depth the game hands to DLSS (left) and the one read without DLSS (right). They differ by 0.02 %.</sub></p>

The game's depth leaves the game before its picture does, so the viewer pairs each picture with its own map, up to two
frames back. [How it is read and what was measured](docs/PROFUNDIDAD-FSR.md)

## OEM mode: like Samsung's, in games

<p align="center"><img src="docs/img/readme/oem.svg" width="960" alt="OEM mode: Samsung's rule over the game's own depth, almost all of it behind the screen; it follows what is on screen; it works in a similar way to Samsung's, in games only"></p>

It works in a similar way to Samsung's own 3D, but only in games: it needs the depth a game draws. Videos go on with the
network.

## Smooth edges in motion

<p align="center"><img src="docs/img/readme/edges-motion.png" width="960" alt="A moving post as one eye sees it: before, its edges in teeth; now, smooth"></p>
<p align="center"><sub>A moving post as one eye sees it (a test scene, enlarged twice). The depth now follows the game's pace and takes the colours of the
image on screen: next to the edge, 3 % of the points are wrong instead of 27 %.</sub></p>

At a sharp silhouette, the gap that opens beside it is filled with the background next to it, not with the object's own
colour stretched across.

## Both eyes clean

<p align="center"><img src="docs/img/readme/hdr.svg" width="960" alt="With the monitor in HDR the desktop mixes the colours after the weave and one eye's light lights the other's subpixels: the eye in black sees dark red. Now each eye's colours are converted before the weave and it sees black"></p>

With the monitor in HDR, the desktop mixes the colours after the two eyes share each point. A switch (Settings → *HDR without mixing
the eyes*) converts each eye's colours beforehand, so the black of one eye stays black. It only comes out on the monitors it is for; on another
glasses-free one, a quick test by eye tells.

<p align="center"><img src="docs/img/readme/corners.svg" width="960" alt="The weave follows your eyes from the four corners of the screen: before, two of them were wrong and the lower part looked double; now the four are right. By the lens's model the light that reaches the wrong eye goes from 85 % to 0.7 %"></p>

The double image at the bottom of the screen had a cause too: two of the four corners the weave follows your eyes from.

## Videos and frame generation

<p align="center"><img src="docs/img/readme/videos.svg" width="960" alt="Videos get FSR 1 upscaling, frame generation up to x4, ShaderBeam and ReShade effects"></p>

Any fullscreen video, in the browser or a player: nothing to set up, and each piece has its own switch. YouTube has its
own profile for depth, upscaling and frame generation. From the pill you switch between conversion and side-by-side 3D,
open Effects with a live preview or change the frame generation while it plays.

The frame generation menu asks first **where the frames are made**:

- **In the viewer · Weft.** It turns on and off live, however the game was opened, and also works on videos without
  MAKO installed. Pick the multiplier, the output pace and the presentation: FIFO, Mailbox or *Just in time*, which
  waits for the last safe moment before each refresh to take the newest frame and head position. ShaderBeam still puts
  each frame on its refresh.
- **In the game · MAKO FG or LSFG.** SpatialHub writes the game's launch line so the right pieces go in, and tells you
  when a choice only applies the next time you open the game.

Hover over any option and a card explains what it does and when it helps. The FPS counter shows real, generated and
on-screen frames, for Weft as for MAKO.

### Effects, in the viewer or in the game

On a standard display, **ShaderHub** hands depth maps to the shaders that need them, and **CRT Beam** follows the
refresh rate of fixed-refresh displays. *Where they run* is remembered per game:

- **In the viewer (recommended):** on every captured frame, with depth from the network or DLSS, after frame generation.
- **Injected into the game:** vkDaedalus (or vkBasalt) applies the same list with the same values inside the game, so
  they are seen when you share only the game window. They go without depth, and ShaderBeam stays in the viewer.

Effects that read depth (MXAO, depth of field) now get the refined depth of the frame they draw, not the one before.

### Neural rendering

The **Neural rendering** section in Effects drives Neural Forge from the hub, for all games or for one: the model, where
it acts (Auto, before DLSS, after DLSS or the finished frame), the full or small network, strength, style, resolution,
masks, sharpness and clarity. **Compare** shows the difference side by side or as a curtain, and in 3D both eyes see
the same halves. *Now* says what the running game is really doing. The model is the one you extracted from your own
`nvngx_dlssnr.dll`; SpatialHub neither ships nor downloads it.

Optional: SpatialHub's own in-game renderer, **In the game · SpatialHub** under *Where it runs*, is a separate plugin,
[SpatialHub Neural](https://github.com/the-cave-dweller/spatialhub-neural), installed per user without root (it can
switch with Neural Forge while the game runs):

```sh
curl -fsSL https://raw.githubusercontent.com/the-cave-dweller/spatialhub-neural/main/install.sh | sh
```

## Two graphics cards

With two dedicated cards, **Settings → Offload** gives each one its job (everything starts off):

- **Rendering card:** your games draw on the other card and the whole viewer (weave, ShaderBeam, Weft) stays on the
  monitor's card. Each game frame crosses once and nothing comes back. It goes in each game's launch line, and a game
  that fails on the other card can stay on the monitor's from its own settings.
- **Weft's analysis on the other card:** the motion analysis, three quarters of Weft's cost, runs there; no frame
  crosses, only the brightness goes and the motion comes back. Measured without a window on an RTX 4090 and an RTX
  5080: the generated frames are identical to those made on one card.
- **ShaderBeam: the viewer on the other card:** each finished image crosses once to the monitor's card. That adds the
  crossing time to every image, so for ShaderBeam the rendering card is usually the better choice.

Each row shows the card, its PCIe link and what the crossing costs, and warns when the link is x4 or narrower.

In **Integrations → Graphics card**, *Neural Forge runs on* offers **Automatic** (the default: it tries both cards and
keeps the faster), the game's card, the second card with a round trip, or the second card showing the frame itself.
What your Neural Forge can't do comes out greyed, with the reason.

If KWin composes on one card and the 3D monitor hangs from the other, the viewer can't import the desktop's frames and
the capture falls back to memory. Settings warns you and, on KDE, gives the exact `KWIN_DRM_DEVICES` line for your
computer with a button to copy it; or turn on the 3D monitor before logging in.

## Full 3D on the desktop

<p align="center"><img src="docs/img/readme/new.svg" width="960" alt="Since 2.0: Full 3D mode, every store in one list, controller mode, and ultrawide"></p>

Windows can sit in front of the glass, on it or behind it, and as you move your head the layers travel at different
speeds. With **Gaze and head tilt**, the active window tilts with your posture. **Recenter head position** takes a new
reading from the hub. The Plasma panel keeps its plane.

### The depth debug view

<p align="center"><img src="docs/img/readme/depth-debug.png" width="960" alt="The depth debug view over a desktop with three windows: the picture on the left, the depth map on the right with the picture showing through, a window in front of the screen in orange and one on the screen plane in cyan; the panel in a column on the left with the Divider and Show image sliders"></p>
<p align="center"><sub>The debug view on a desktop: orange is in front of the screen, cyan on its plane, white is near. (Interface in Spanish.)</sub></p>

Turn it on from the hub, from the controller's wheel or with Ctrl+Shift+9, on the desktop, in Full 3D, in videos and
in games. The hub stays open in a column on the left: *Divider* moves the line and *Show image* sets how much of the
picture shows through the map. Drag the line with the mouse, with the left stick and A, or with LT and RT; B closes it.

## The hub, to your measure

<p align="center"><img src="docs/img/readme/panel.svg" width="960" alt="The panel at three widths: narrow, with icons that open; normal, each tab with its name; wide, with its settings in two columns. The options at the bottom are dragged"></p>

It starts as wide as your monitor asks for. Drag its edges and that monitor remembers it. The tray icon and
Ctrl+Shift+Space open it on the display you are using.

<p align="center"><img src="docs/img/readme/rest.svg" width="960" alt="Left alone, the panel gives way to your games' covers; inside a game, to the one you are playing"></p>

Leave it alone and your games take over; inside one, the one you are playing. Games open on the display you picked for
play.

<p align="center"><img src="docs/img/readme/wide.svg" width="960" alt="On an ultrawide monitor, 21:9 or 32:9, your games are always in sight in one half of the hub and the other tabs go in the other half; left alone, 9 covers at 16:9, 11 at 21:9 and 15 at 32:9; resolutions in your screen's shape, and the preview stays whole"></p>

An ultrawide monitor? Your games stay in sight in one half and everything else goes in the other, without changing tabs.

<p align="center"><img src="docs/img/readme/ultrawide-2.6.webp" width="960" alt="A 21:9 SpatialHub preview with game covers on the left and the selected display settings on the right"></p>

## Screen savers in 3D, and wallpapers that move

<p align="center"><img src="docs/img/readme/screensavers-windows.png" width="960" alt="The dancing skeletons over a desktop with two windows: one dances on top of a window, the rows dance below at different depths, a big one peeks in from the edge, notes float along the top and an owl blinks on its tree against the moon"></p>

Each monitor has its own screen saver, picked in *Wallpapers*. On the Odyssey 3D every plane sits at its own depth.

- **Solids that fly at you:** flying toasters, and gears, superquadrics, polyhedra, spiky balls and knots. They are
  our own shapes, made by maths, after the best 3D ones of XScreenSaver.

  <p align="center"><img src="docs/img/readme/toasters-windows.png" width="900" alt="Chrome toasters with wings and slices of toast fly at you over a desktop, and a window has stepped aside to let them pass"></p>

- **Your desktop stays behind:** what flies comes at you and your windows step out of its way. With *Who dodges* you can
  have them stay put instead, and the solids go around them.
- **Pipes** grow in five planes and go around your windows.
- **The dancing skeletons, redone after the 1929 film:**
  - two play a xylophone on a friend's backbone;
  - the rows dance nine different steps;
  - big ones peek in only from the screen's edges or from behind a real window, never bigger than it, and one climbs
    onto a window to dance;
  - notes float through every plane, and an owl blinks on its tree against the moon.

  <p align="center"><img src="docs/img/readme/screensavers.png" width="900" alt="Over a desktop: two play the xylophone on a friend's backbone, the others dance in rows, a big one peeks in from below and the owl sits on its tree"></p>

- **Kittens and penguins walk on your windows**, and some peek over their edges:

  <p align="center"><img src="docs/img/readme/kittens-windows.png" width="900" alt="Kittens walking along the tops of two windows, and a grey one peeking over an edge"></p>

- Also: bubbles, snow, stars, lights, and more. [Scenes and credits](docs/SCREENSAVERS-3D.md)

Or a video, any video you have:
- **As your wallpaper**, looped or not, on any monitor. It is a Plasma wallpaper, so your icons, widgets and panels stay on
  top. In Full 3D it gets relief that follows the video and moves with your head.
- **As your screen saver**, alone or **behind a scene**: with a video wallpaper, *Your wallpaper (the video)* plays that
  same video behind the figures, keeping its relief in Full 3D without ever reaching them.
- **On the lock screen**: one choice for every monitor, a video or one of the built-in scenes. Plasma draws it, so there
  it stays flat.

*Wallpapers* has three tabs, Wallpaper, Screen saver and Lock, switched with LB and RB on the controller, with the
monitors as buttons below. Each tab has one list of your videos with thumbnails; choosing one applies it, and the one
under the pointer plays muted in a big preview beside the panel. *What is shown* always offers *The screen's*, *In
relief* and *A video* in the same places; where relief can't be, it stays greyed and says why. Lock and screen-off times
are the same values as KDE's.

A side-by-side 3D video becomes a 3D wallpaper in Full 3D mode, and the system's wallpaper can get depth too. A
fullscreen video pauses the wallpaper on its display; a visible game pauses them all.

## The controller, on the whole desktop

<p align="center"><img src="docs/img/readme/gamepad-2.6.png" width="960" alt="The game wheel highlighting the Steam overlay beside the Gamepad tab with live inputs, rumble and remapping for desktop, video and games"></p>

When no game holds it, your controller is the desktop's mouse: the left stick moves the pointer, A clicks (hold it to
drag), the D-pad selects and the right stick scrolls; LB and RB set the volume. Pick a text box and a keyboard like a
phone's slides in.

The central button opens the **wheel** on the desktop, in videos and in games: aim with the left stick and each button
glows as you get near it; the right stick moves the wheel around, and each monitor remembers where. From it you reach the
hub, Effects, the debug view, the desktop and, in a Steam game, the Steam overlay.

- **Desktop:** the wheel moves and resizes windows; Start toggles a window between maximized and its size.
- **Video:** in YouTube the triggers skip back and forward.
- **Game:** one View press stays in the game; two open the side guide and hand the controller to the hub.

The **Gamepad** tab tests buttons, axes and rumble and saves your controls per mode. With *Interface animations* off in
Settings, everything changes at once.

## Head tracking, lighter

Following your head used to keep ten CPU cores busy; now it takes about half of one. The face finder runs in two threads
instead of one per core, each camera view is shrunk while it is still grey, and the finder only looks where its answer
is used. It follows you just as closely, and with Full 3D mode on the whole runtime goes from about ten cores to about two.

Games no longer wait for the camera either: they enter 3D in one or two seconds with the default position, and head
tracking joins as soon as the camera answers.

## Two faces, one program

<p align="center"><img src="docs/img/readme/faces.svg" width="960" alt="SpatialHub on the Odyssey 3D, ShaderHub on any other display"></p>

The panel knows which display it is on: blue with the 3D controls on the Odyssey, red without them anywhere else.

<p align="center"><img src="docs/img/readme/panel-spatialhub.png" width="960" alt="The panel on the 3D monitor"></p>
<p align="center"><img src="docs/img/readme/panel-shaderhub.png" width="960" alt="The panel on a normal display"></p>

Over a game, a small pill gives you the switches without taking the game's focus:

<p align="center">
  <img src="docs/img/readme/pill-spatialhub.png" width="470" alt="The pill on the 3D monitor, over a game, with the OEM mode's purple pill off">
  <img src="docs/img/readme/pill-oem.png" width="470" alt="The same pill with the OEM mode on, in purple">
  <img src="docs/img/readme/pill-shaderhub.png" width="470" alt="The pill on a normal display, with performance mode on">
</p>

Also: a panel in 7 languages, settings per game, Steam launch options written for you, and updates from this repository.

## What works where

| | |
|---|---|
| **Desktop** | KDE Plasma on Wayland: everything. On others, `spatialhub environment` tells you what works. [Details](docs/ESCRITORIOS.md) |
| **Graphics card** | Vulkan 1.3. Built and tested on NVIDIA. On AMD, reading the game's depth is tested with AMD's driver on a test scene, not yet with real games |
| **3D monitor** | Samsung Odyssey 3D G90XF; connect its USB-B cable for the camera and the lens, and `spatialhub doctor` says what it finds. For another glasses-free 3D monitor, the panel has a button to request it |
| **Windows and macOS** | Not yet. The code is being prepared: [Windows](docs/PORT-WINDOWS.md), [macOS](docs/PORT-MAC.md) · [how the variants are managed](docs/PLATFORMS.md) |

The figures above were measured on an RTX 4090 and an RTX 5080. How they were measured is in [CAMBIOS.md](CAMBIOS.md).

## More

- [Full reference](docs/REFERENCE.md): every feature, setting and shortcut.
- [Short guide](docs/GUIDE.md) · [Full manual](docs/MANUAL.md) ([Español](docs/GUIA.md)) · [Changes](CAMBIOS.md) (Spanish)
- [Contributing](CONTRIBUTING.md): code, comments, log messages and commits in English; interface strings in Spanish.
- [The game's depth without DLSS](docs/PROFUNDIDAD-FSR.md): how it is read and what was measured.

## Credits

Built on the work of [macdissey-3d](https://github.com/Fulviuus/macdissey-3d) and
[Linux_3D_SBS_Player](https://github.com/m-j-tilley/Linux_3D_SBS_Player), with
[Depth Anything V2](https://github.com/DepthAnything/Depth-Anything-V2), [YuNet](https://github.com/opencv/opencv_zoo),
the [Blur Busters CRT Beam Simulator](https://github.com/blurbusters/crt-beam-simulator) as adapted in
[ShaderBeam](https://github.com/mausimus/ShaderBeam), and the look and typeface of
[vkDaedalus](https://github.com/Daaboulex/vkDaedalus) ([Barlow](https://github.com/jpt/barlow), SIL OFL 1.1).
The full list is in the [reference](docs/REFERENCE.md#credits). License CC BY-NC-SA 4.0: free to use, share and change, giving credit, not for commercial purposes, and what comes from it, under the same license ([LICENSES](LICENSES/README)).

If SpatialHub is useful to you and you feel like saying thanks, a coffee is welcome at
[paypal.me/thecavedweller](https://paypal.me/thecavedweller). It is entirely optional: the program is the same for everyone.

The drawings and screenshots on this page are made with `python3 tools/graficos-readme.py`.
