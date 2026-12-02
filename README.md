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
tools around your games (gamescope, MAKO, ReShade, Neural Forge, MangoHud), and it turns itself on when a game or a
video needs it. Samsung only ships software for Windows; this is written from scratch in C++ and Vulkan.

<p align="center"><a href="https://paypal.me/thecavedweller"><img src="docs/img/readme/thanks.svg" height="34" alt="♥ Say thanks: paypal.me/thecavedweller (optional)"></a></p>

<p align="center"><img src="docs/img/readme/new.svg" width="960" alt="New in 2.0: Full 3D mode, every store in one list, controller mode, and ultrawide"></p>

Already have it? `odysseyvk update`, or the panel's *Version* option. [Everything in 2.0](docs/REFERENCE.md#new-in-20).

**New in 2.2:** screen savers in 3D that fly at you while your windows step aside, the dancing skeletons redone after the
1929 film, and wallpapers and screen savers on from the start. [Below](#screen-savers-in-3d-and-wallpapers-that-move).

<p align="center"><img src="docs/img/readme/videos.svg" width="960" alt="New: videos get FSR 1 upscaling, frame generation up to x4, ShaderBeam and ReShade effects"></p>

Any fullscreen video, in the browser or a player: nothing to set up, and each piece has its own switch.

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

## OEM mode: like Samsung's, in games

<p align="center"><img src="docs/img/readme/oem.svg" width="960" alt="OEM mode: Samsung's rule over the game's own depth, almost all of it behind the screen; it follows what is on screen; it works in a similar way to Samsung's, in games only"></p>

It works in a similar way to Samsung's own 3D, but only in games: it needs the depth a game draws. Videos go on with the
network.

## Smooth edges in motion

<p align="center"><img src="docs/img/readme/edges-motion.png" width="960" alt="A moving post as one eye sees it: before, its edges in teeth; now, smooth"></p>
<p align="center"><sub>A moving post as one eye sees it (a test scene, enlarged twice). The depth now follows the game's pace and takes the colours of the
image on screen: next to the edge, 3 % of the points are wrong instead of 27 %.</sub></p>

## Both eyes clean

<p align="center"><img src="docs/img/readme/hdr.svg" width="960" alt="With the monitor in HDR the desktop mixes the colours after the weave and one eye's light lights the other's subpixels: the eye in black sees dark red. Now each eye's colours are converted before the weave and it sees black"></p>

With the monitor in HDR, the desktop mixes the colours after the two eyes share each point. A switch (Settings → *HDR without mixing
the eyes*) converts each eye's colours beforehand, so the black of one eye stays black. It only comes out on the monitors it is for; on another
glasses-free one, a quick test by eye tells.

<p align="center"><img src="docs/img/readme/corners.svg" width="960" alt="The weave follows your eyes from the four corners of the screen: before, two of them were wrong and the lower part looked double; now the four are right. By the lens's model the light that reaches the wrong eye goes from 85 % to 0.7 %"></p>

The double image at the bottom of the screen had a cause too: two of the four corners the weave follows your eyes from.

## The hub, to your measure

<p align="center"><img src="docs/img/readme/panel.svg" width="960" alt="The panel at three widths: narrow, with icons that open; normal, each tab with its name; wide, with its settings in two columns. The options at the bottom are dragged"></p>

It starts as wide as your monitor asks for. Drag its edges and that monitor remembers it.

<p align="center"><img src="docs/img/readme/rest.svg" width="960" alt="Left alone, the panel gives way to your games' covers; inside a game, to the one you are playing"></p>

Leave it alone and your games take over; inside one, the one you are playing.

<p align="center"><img src="docs/img/readme/wide.svg" width="960" alt="On an ultrawide monitor, 21:9 or 32:9, your games are always in sight in one half of the hub and the other tabs go in the other half; left alone, 9 covers at 16:9, 11 at 21:9 and 15 at 32:9; resolutions in your screen's shape, and the preview stays whole"></p>

An ultrawide monitor? Your games stay in sight in one half and everything else goes in the other, without changing tabs.

## Screen savers in 3D, and wallpapers that move

<p align="center"><img src="docs/img/readme/screensavers-windows.png" width="960" alt="The dancing skeletons over a desktop with two windows: one dances on top of a window, the rows dance below at different depths, a big one peeks in from the edge, notes float along the top and an owl blinks on its tree against the moon"></p>

Each monitor has its own screen saver, picked in *Wallpapers*. On the Odyssey 3D every plane sits at its own depth.

- **Solids that fly at you:** flying toasters, and now gears, superquadrics, polyhedra, spiky balls and knots. They are
  our own shapes, made by maths, after the best 3D ones of XScreenSaver.

  <p align="center"><img src="docs/img/readme/toasters-windows.png" width="900" alt="Chrome toasters with wings and slices of toast fly at you over a desktop, and a window has stepped aside to let them pass"></p>

- **Your desktop stays behind:** what flies comes at you and your windows step out of its way. With *Who dodges* you can
  have them stay put instead, and the solids go around them.
- **Pipes** grow in five planes and go around your windows.
- **The dancing skeletons, redone after the 1929 film:**
  - two play a xylophone on a friend's backbone;
  - the rows dance nine different steps;
  - big ones peek in from the screen's edges, and one climbs onto a window to dance;
  - notes float through every plane, and an owl blinks on its tree against the moon.

  <p align="center"><img src="docs/img/readme/screensavers.png" width="900" alt="Over a desktop: two play the xylophone on a friend's backbone, the others dance in rows, a big one peeks in from below and the owl sits on its tree"></p>

- **Kittens and penguins walk on your windows**, and some peek over their edges:

  <p align="center"><img src="docs/img/readme/kittens-windows.png" width="900" alt="Kittens walking along the tops of two windows, and a grey one peeking over an edge"></p>

- Also: bubbles, snow, stars, lights, and more.

Or a video, any video you have:
- **As your wallpaper**, looped or not, on any monitor. It is a Plasma wallpaper, so your icons, widgets and panels stay on
  top.
- **As your screen saver**: the wallpaper's video, or another one.

A side-by-side 3D video becomes a 3D wallpaper in Full 3D mode, and the system's wallpaper can get depth too. Both are on
from the start: until you pick something, you keep the system's wallpaper and no screen saver.

## The controller, on the whole desktop

When no game holds it, your controller is the desktop's mouse: the right stick moves the pointer, A and B are its buttons
(hold A to drag), the triggers scroll and the d-pad gives the arrows. Its buttons wait at the right edge and step aside
after a few seconds; X brings them back. Pick a text box with A, or press Y anywhere, and a keyboard like a phone's comes
out, at the bottom (the window moves up) or next to the box. The central button opens the hub, and you choose with A, or
with B as on Nintendo.

## Head tracking, lighter

Following your head used to keep ten CPU cores busy; now it takes about half of one. The face finder runs in two threads
instead of one per core, each camera view is shrunk while it is still grey, and the finder only looks where its answer
is used. It follows you just as closely, and with Full 3D mode on the whole runtime goes from about ten cores to about two.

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

## Install

Download the package for your distribution from the [latest release](https://github.com/the-cave-dweller/SpatialHub/releases/latest) and open it with your package installer. The release provides `.deb` for Debian 13 and Ubuntu 24.04/26.04, `.rpm` for Fedora and openSUSE Tumbleweed, and `.pkg.tar.zst` for Arch and CachyOS. Choose the file that names your distribution and version.

For a new native installation, enable and start the service once from your desktop session:

```bash
odysseyvk service enable && odysseyvk service start
```

Use *Version* in the hub or run `odysseyvk update`. A native installation downloads the matching package from the latest release, checks its SHA-256 digest, and asks the system package manager to install it. A source installation updates with the prebuilt archive for your distribution when available.

If you cloned this repository, `./install.sh --native PATH_TO_PACKAGE` opens a downloaded package with your distribution's package manager. Run `./install.sh` on its own to build from source. On Bazzite or SteamOS, whose system is read-only, build inside a distrobox.

## What works where

| | |
|---|---|
| **Desktop** | KDE Plasma on Wayland: everything. On others, `odysseyvk environment` tells you what works. [Details](docs/ESCRITORIOS.md) |
| **Graphics card** | Built and tested on NVIDIA. On AMD, reading the game's depth is tested with AMD's driver on a test scene, not yet with real games |
| **3D monitor** | Samsung Odyssey 3D G90XF. For another glasses-free 3D monitor, the panel has a button to request it |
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
