<p align="center">
  <img src="docs/img/readme/v3/hero.jpg" width="960" alt="A painted desktop with windows at different depths: an editor, a terminal, a file manager and a game, with SpatialHub's Settings tiles floating in front, and the depth map the viewer builds of the same scene">
</p>

<p align="center"><b>English</b> · <a href="README.es.md">Español</a></p>

**SpatialHub is a 3D and depth runtime for Linux.** It takes the depth from the game itself (or from a neural network
when there is none), builds two views and weaves them for the lens of the **Samsung Odyssey 3D** (G90XF): your desktop,
videos and games in 3D, without glasses. On any other display the same runtime, as **ShaderHub**, gives your games
frame generation, effects and neural rendering. Written from scratch in C++ and Vulkan for KDE Plasma on Wayland.

<p align="center">
  <a href="#install"><b>Install</b></a> ·
  <a href="#what-you-get">What you get</a> ·
  <a href="#measured">Measured</a> ·
  <a href="#no-3d-monitor">No 3D monitor?</a> ·
  <a href="docs/FEATURES.md">Every feature</a> ·
  <a href="CAMBIOS.md">Changes</a>
</p>

<p align="center"><a href="https://paypal.me/thecavedweller"><img src="docs/img/readme/thanks.svg" height="34" alt="♥ Say thanks: paypal.me/thecavedweller (optional)"></a></p>

## New in 3.5

<img src="docs/img/readme/v3/bridge-3.5.png" alt="Diagram: before, the game on the RTX 4090 presents to its window and each frame crosses to the RTX 5080 pixel by pixel, 9 fps cut in stripes; in 3.5, SpatialHub's layer inside the game copies each finished frame and its depth to memory both cards read, and the viewer on the RTX 5080 shows whole frames, 60 fps">

- **SpatialHub's own GPU-to-GPU bridge.** With the game on one card and the monitor on another, the layer inside the game takes each finished frame and its depth straight to the viewer on the monitor's card, instead of the window path that crossed cards pixel by pixel. NINJA GAIDEN 2 on an RTX 4090 with the 3D monitor on an RTX 5080: 9 → 60 fps.
- **Two cards, end to end.** Games really go to the render card, Gamescope stays with the game, and neural rendering, Weft and ReShade effects can run on the monitor's card. Settings › Offload shows the route the next game takes.
- **Sharper depth and neural rendering.** Cyberpunk 2077's depth follows camera turns, *Detail where you look* starts on depth and faces, and with SpatialHub Neural 0.5.29 Ray Reconstruction's input no longer ghosts in motion.
- **A panel that sits on the right.** Bigger animated categories, tabs you can drag to any edge, and ShaderHub asks once per monitor without 3D.

## What you get

<table>
<tr>
<td width="50%" valign="top">
<img src="docs/img/readme/v3/card-full3d.jpg" alt="A game window in front of an editor and a video player, with the game's own depth map beside it">
<b>Full 3D desktop, videos and games.</b> Every window at its own depth, and games with the depth they draw themselves.
<a href="docs/FEATURES.md#full-3d-on-the-desktop">More</a>
</td>
<td width="50%" valign="top">
<img src="docs/img/readme/v3/chart-weft.svg" alt="Chart: at 60 real fps on 165 Hz, FIFO and Just in time stop at 165 pictures a second, Mailbox shows 120 to 360 from x2 to x6">
<b>Weft frame generation, x2 to x6.</b> Our own, on every game: FIFO, Just in time, or Mailbox for every generated frame.
<a href="docs/FEATURES.md#videos-and-frame-generation">More</a>
</td>
</tr>
<tr>
<td valign="top">
<img src="docs/img/readme/v3/card-neural.jpg" alt="A game window split down the middle: DLSS only on the left, DLSS plus SpatialHub Neural on the right">
<b>Neural rendering.</b> DLSS 5's network before DLSS inside the game, or on the finished frame in the viewer.
<a href="https://github.com/the-cave-dweller/spatialhub-neural">Plugin</a>
</td>
<td valign="top">
<img src="docs/img/readme/v3/card-zones.jpg" alt="A desktop tinted by the debug view: full detail where you look, a fall-off band and untouched edges">
<b>Detail where you look.</b> Full detail around your gaze, lighter at the sides: 30.6 → 15.5 ms of network time.
<a href="docs/FEATURES.md#neural-rendering">More</a>
</td>
</tr>
<tr>
<td valign="top">
<img src="docs/img/readme/v3/card-looks.jpg" alt="The same game crop with no model and with five looks">
<b>Compare two models, and looks.</b> Another model or one of your looks on the other side of the line.
<a href="https://github.com/the-cave-dweller/spatialhub-neural#models">Models</a>
</td>
<td valign="top">
<img src="docs/img/readme/v3/chart-offload.svg" alt="Diagram: the RTX 4090 draws the game and sends 12 bytes a pixel over PCIe 4.0 x4; the RTX 5080 runs the network and sends 4 bytes back; Raji goes from 47.8 to 67.6 fps">
<b>Offload to your second card.</b> The network, Weft or ShaderBeam on the card that is not drawing the game.
<a href="docs/FEATURES.md#two-graphics-cards">More</a>
</td>
</tr>
<tr>
<td valign="top">
<img src="docs/img/readme/v3/card-settings.jpg" alt="The Settings tiles and the Plugins page with its cards, over a desktop">
<b>Settings as tiles, Plugins as cards.</b> One tile per section; every plugin with its state, switch and update.
<a href="docs/FEATURES.md#plugins">More</a>
</td>
<td valign="top">
<img src="docs/img/readme/v3/card-smoke.jpg" alt="The Smoke page: watching, one game with something off, two actions, and where it acted">
<b>Smoke, the crash monitor.</b> If SpatialHub slows a game down, Smoke steps back for that game and tells you.
<a href="#what-works-where">More</a>
</td>
</tr>
<tr>
<td valign="top">
<img src="docs/img/readme/v3/card-calibration.jpg" alt="Head calibration: a face in the middle and nine dots, five of them green, «Look at each dot and hold still»">
<b>Head-tracking calibration</b>. Look at the centre, then at eight dots at the edges: the 3D follows your eyes.
<a href="docs/FEATURES.md#head-tracking-lighter">More</a>
</td>
<td valign="top">
<img src="docs/img/readme/v3/card-wheel.jpg" alt="The controller wheel over a desktop: hub, plugins, effects, FPS, capture and close">
<b>The controller wheel.</b> The hub, effects, the FPS monitor and KDE's own actions, from the gamepad.
<a href="docs/FEATURES.md#the-controller-on-the-whole-desktop">More</a>
</td>
</tr>
<tr>
<td valign="top">
<img src="docs/img/readme/v3/card-plugins.jpg" alt="3D screen saver skeletons and an owl dancing over a desktop with windows">
<b>Plugins.</b> A small core; neural rendering, the screen saver scenes and your own as plugins.
<a href="https://github.com/the-cave-dweller/spatialhub-plugins">Write one</a>
</td>
<td valign="top">
<img src="docs/img/readme/toasters-windows.png" alt="Flying toasters in 3D over a desktop with windows">
<b>3D screen savers and moving wallpapers.</b> Twenty scenes over your windows, flat on any other screen.
<a href="docs/FEATURES.md#screen-savers-in-3d-and-wallpapers-that-move">More</a>
</td>
</tr>
</table>

## Measured

<p align="center"><img src="docs/img/readme/v3/chart-measured.svg" width="880" alt="Before and after: Weft on striped fabric 19.6 → 46.5 dB; Mailbox step irregularity 0.58 → 0.36; 24/25 fps video jitter at x6 7.9 → 1.8 ms; Spyro in the 3D session 8 → 206 fps; neural on the second card 47.8 → 67.6 fps; Detail where you look 30.6 → 15.5 ms"></p>

Every figure was measured on an RTX 4090 and an RTX 5080; the hardware and conditions are under each bar, and the
method is in [CAMBIOS.md](CAMBIOS.md) (Spanish).

## No 3D monitor?

<img align="right" src="docs/img/readme/v3/card-2d.jpg" width="440" alt="ShaderHub's Settings on a normal monitor, with its first steps: Weft, effects, neural rendering and the second card">

**ShaderHub still gives you a lot.** On any monitor, the same runtime turns into ShaderHub:

- **Weft** frame generation, x2 to x6, on every game.
- **Effects**: ReShade shaders over any game, in the viewer or inside the game.
- **Neural rendering** with the [SpatialHub Neural](https://github.com/the-cave-dweller/spatialhub-neural) plugin (NVIDIA RTX 40 or newer).
- **A second card** that takes the network, Weft or ShaderBeam off the one drawing the game.
- **Smoke**, the controller wheel, the plugins, and per-game settings for all of it.

Settings opens with **First steps** that say what works on your monitor.

<br clear="right">

## Install

SpatialHub runs on **x86-64 Linux** with **KDE Plasma on Wayland** and a Vulkan 1.3 graphics card.

**One line, in a terminal:**

```bash
curl -fsSL https://raw.githubusercontent.com/the-cave-dweller/SpatialHub/main/get.sh | sh
```

[get.sh](get.sh) finds your distribution, downloads its package from the
[latest release](https://github.com/the-cave-dweller/SpatialHub/releases/latest), checks it against its `.sha256` and
installs it with your package manager, which asks for your password. `--dry` shows what it would run,
`--no-workshop` leaves out the optional Qt workshop, `--download-only DIR` only downloads and checks.

**Or pick your package** from the [latest release](https://github.com/the-cave-dweller/SpatialHub/releases/latest).
Each file carries the version and the commit, and has a `.sha256` next to it (`sha256sum -c FILE.sha256`):

| Distribution | Package | Install, in the download folder |
| --- | --- | --- |
| **Arch**, CachyOS, EndeavourOS, Manjaro | [`spatialhub-<version>-<commit>-arch-x86_64.pkg.tar.zst`](https://github.com/the-cave-dweller/SpatialHub/releases/latest) | `sudo pacman -U spatialhub*-arch-x86_64.pkg.tar.zst` |
| **Debian 13** | [`spatialhub-…-debian-13-x86_64.deb`](https://github.com/the-cave-dweller/SpatialHub/releases/latest) | `sudo apt install ./spatialhub*-debian-13-x86_64.deb` |
| **Ubuntu 26.04** | [`spatialhub-…-ubuntu-26.04-x86_64.deb`](https://github.com/the-cave-dweller/SpatialHub/releases/latest) | `sudo apt install ./spatialhub*-ubuntu-26.04-x86_64.deb` |
| **Ubuntu 24.04**, Mint 22, Pop!_OS 24.04 | [`spatialhub-…-ubuntu-24.04-x86_64.deb`](https://github.com/the-cave-dweller/SpatialHub/releases/latest) | `sudo apt install ./spatialhub*-ubuntu-24.04-x86_64.deb` |
| **Fedora 45** | [`spatialhub-…-fedora-45-x86_64.rpm`](https://github.com/the-cave-dweller/SpatialHub/releases/latest) | `sudo dnf install ./spatialhub*-fedora-45-x86_64.rpm` |
| **Fedora 44** | [`spatialhub-…-fedora-44-x86_64.rpm`](https://github.com/the-cave-dweller/SpatialHub/releases/latest) | `sudo dnf install ./spatialhub*-fedora-44-x86_64.rpm` |
| **openSUSE Tumbleweed** | [`spatialhub-…-opensuse-tumbleweed-x86_64.rpm`](https://github.com/the-cave-dweller/SpatialHub/releases/latest) | `sudo zypper install --allow-unsigned-rpm ./spatialhub*-opensuse-tumbleweed-x86_64.rpm` |

| Also | Where |
| --- | --- |
| **Qt workshop** (optional) | `spatialhub-workshop-…` next to each package; the patterns above install both |
| **Prebuilt archives** for source installs and the updater | the rolling [`paquetes`](https://github.com/the-cave-dweller/SpatialHub/releases/tag/paquetes) release (`spatialhub-<version>-<commit>-<distribution>-x86_64.tar.zst`) |
| **Neural rendering plugin** | [`spatialhub-neural-<version>-x86_64.tar.zst`](https://github.com/the-cave-dweller/spatialhub-neural/releases/latest) and its `.sha256`, or `curl -fsSL https://raw.githubusercontent.com/the-cave-dweller/spatialhub-neural/main/install.sh \| sh`, or tick it in the first-run picker |

**First start.** From your KDE Plasma Wayland session: `spatialhub service enable && spatialhub service start`, then
open **SpatialHub** from the application menu. A window offers the essentials and the plugins; **Not now** skips it.

**Updates.** Settings › Program, or `spatialhub update`: native installs get your distribution's package of the new
release (checksum verified, installed with pacman, apt, dnf or zypper); source installs use the `paquetes` archive and
build only when there is none. Plugins update themselves (Settings › Plugins › Updates). `spatialhub rollback` goes back
one version.

**Uninstall.** Close Steam first, then `spatialhub uninstall` (`spatialhub uninstall all` also removes MAKO and the
downloaded effects; `--dry` only says what it would do). Your package manager works too, for example
`sudo pacman -R spatialhub-workshop spatialhub`.

<details>
<summary><b>From source</b></summary>

```bash
git clone https://github.com/the-cave-dweller/SpatialHub.git
cd SpatialHub
./install.sh               # installs the build dependencies with your package manager, builds and installs
```

`./install.sh --deps-only` installs only the dependencies; `./install.sh --native PACKAGE` installs a downloaded package
with your distribution's tools. [Build requirements](docs/MANUAL.md#building-and-installing) ·
[Upgrading from 2.6.x](docs/FEATURES.md#upgrading-from-26x)

</details>

## What works where

| | |
|---|---|
| **Desktop** | KDE Plasma on Wayland: everything. On others, `spatialhub environment` tells you what works. [Details](docs/ESCRITORIOS.md) |
| **Graphics card** | Vulkan 1.3. Built and tested on NVIDIA; neural rendering needs an RTX 40 or newer. On AMD, the game's depth is tested on a test scene, not yet in real games |
| **3D monitor** | Samsung Odyssey 3D G90XF; connect its USB-B cable for the camera and the lens. `spatialhub doctor` says what it finds |
| **If a game slows down** | Smoke watches SpatialHub's work inside each game. If reading the depth slows it badly, it first copies the depth less often, then switches to the depth network, so the 3D stays. `spatialhub smoke list` shows what it did; `spatialhub smoke on APPID` hands it back |
| **Windows and macOS** | Not yet: [Windows](docs/PORT-WINDOWS.md), [macOS](docs/PORT-MAC.md) · [how the variants are managed](docs/PLATFORMS.md) |

## More

- [Every feature](docs/FEATURES.md) · [every setting and shortcut](docs/REFERENCE.md) · [short guide](docs/GUIDE.md) · [full manual](docs/MANUAL.md) · [changes](CAMBIOS.md) (Spanish)
- [Contributing](CONTRIBUTING.md) · [runtime and UI guidelines](docs/RUNTIME-UI.md) · [performance rules](docs/RUNTIME-PERFORMANCE.md#rules) · [the game's depth without DLSS](docs/PROFUNDIDAD-FSR.md)
- The pictures on this page are painted on the CPU with `python3 tools/readme_visuals.py` (no real desktop, no personal data); the figures in the charts are the measured ones in CAMBIOS.md.

## Credits

Built on the work of [macdissey-3d](https://github.com/Fulviuus/macdissey-3d) and
[Linux_3D_SBS_Player](https://github.com/m-j-tilley/Linux_3D_SBS_Player), with
[Depth Anything V2](https://github.com/DepthAnything/Depth-Anything-V2), [YuNet](https://github.com/opencv/opencv_zoo),
the [Blur Busters CRT Beam Simulator](https://github.com/blurbusters/crt-beam-simulator) as adapted in
[ShaderBeam](https://github.com/mausimus/ShaderBeam), and the look and typeface of
[vkDaedalus](https://github.com/Daaboulex/vkDaedalus) ([Barlow](https://github.com/jpt/barlow), SIL OFL 1.1).
The full list is in the [reference](docs/REFERENCE.md#credits). License: [PolyForm Noncommercial 1.0.0](LICENSE): free
for any noncommercial use; the author keeps commercial use, and for that you ask first. Earlier versions keep the
license they were published with ([LICENSES](LICENSES/README)).

If SpatialHub is useful to you and you feel like saying thanks, a coffee is welcome at
[paypal.me/thecavedweller](https://paypal.me/thecavedweller). It is entirely optional: the program is the same for everyone.
