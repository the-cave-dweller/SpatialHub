<p align="center"><a href="https://paypal.me/thecavedweller"><img src="docs/img/readme/thanks.svg" height="34" alt="Support SpatialHub on PayPal"></a></p>

# SpatialHub 4.0.8

**[Install](#install) · [Update](#update) · [Controller guide](docs/CONSOLE.md) · [All features](docs/FEATURES.md) · [Español](README.es.md)**

Pick a game with the controller, adjust the picture while you play and return to your open windows.
**Desktop** and **Console** share the same KDE Plasma session on Wayland.

![SpatialHub Console showing the five-cover game shelf and controller shortcuts](docs/img/readme/v4/games-en.png)

On a regular display, **ShaderHub** gives you per-game profiles, ReShade effects and built-in **Weft** frame generation.
On a **Samsung Odyssey 3D G90XF**, SpatialHub also turns games, videos and the desktop into glasses-free 3D.
It uses the game's depth when available or estimates it with a compatible model.

## From the desktop to the couch

| [Desktop](docs/GUIDE.md) | [Console](docs/CONSOLE.md) |
| --- | --- |
| ![Desktop library with local title posters](docs/img/readme/v4/desktop-en.png) | ![Console home with the last game and Steam shortcuts](docs/img/readme/v4/console-en.png) |
| Search your library, filter by store and star a game. Right-click its cover in the moving row to open the menu, then choose **Remove from favourites**. | Choose **Console** in the top bar or run `spatialhub settings --console`. Open your last game, the library or Steam. Press **B** from Home to return to Plasma. |

### What's new

- **[Move the on-screen controls](docs/FEATURES.md#move-the-on-screen-controls).** In **Settings → Interface → On-screen elements**, drag and rotate the controls. The opening lights follow the edges you choose.
- **Faster access to updates.** Open **Settings → Program** without waiting for plugin version checks. A second click queued on the tile leaves the new page’s controls untouched.
- **Open the installed version.** Updates recognize standard preview shortcuts, including Neo, and back them up before switching the menu to the installed panel. Custom commands stay in place.
- **Faster Integrations.** Read your global settings and expand sections while the panel checks Steam game folders. Editing becomes available when the checks finish.
- **One scroll control.** In Games, choose a letter to jump to a group or use the wheel. The alphabet follows the pointer to either edge. Recent keeps its scrollbar.
- **One view across stores.** Browse Steam titles and games installed through Heroic, Lutris or Faugus. Select **Sync libraries** for all linked accounts or a single store. Eligible accounts refresh in the background every six hours. Steam handles sign-in and purchases.
- **A quicker second visit.** The panel loads the catalogue and artwork in the background, then reuses unchanged entries and thumbnails. A small icon or missing artwork gets a local title poster. A real cover takes priority when it becomes available.
- **Shortcuts that stay put.** Pin a settings category by dragging it to the tab bar. Use the corner pin to pick your startup page. Change input devices in Games and keep the selected title.

<details>
<summary><b>Picture, performance and integrations</b></summary>

![SpatialHub settings categories](docs/img/readme/v4/settings-en.png)

- Choose **Weft** from ×2 to ×6 for compatible games. Check the rendering and display cards in **Settings → Offload**. The direct bridge can transfer frames between GPUs even when depth and effects are off. Protected games keep their window capture path.
- Calibrate head tracking from the controller. The viewer adapts to your resting posture, recentres when you step away and releases capture resources when a session closes.
- Install trusted ZIPs in **Settings → Plugins**. Plugins can check GitHub for updates and roll back separately. See the [plugin API](docs/PLUGIN-API.md), [examples](examples/hello/) and [optional neural rendering](docs/FEATURES.md#neural-rendering).
- [Windows Support](docs/WINDOWS-SUPPORT.md) connects the Linux library to Guesthouse shortcuts. The native Windows viewer remains in testing.

</details>

[4.0.8 release notes](docs/releases/v4.0.8.md) · [Full change history](CAMBIOS.md) · [Display compatibility and SBS tests](docs/research/sbs/README.md)

## Update

Close the old panel, then run `spatialhub update` in a terminal. Use `odysseyvk actualizar` on 2.2 or 2.5.
Reopen the panel and run `spatialhub --version` to confirm the installed version. Your calibration, game profiles and shortcuts stay in place.

- **Native packages** use your distribution's package manager. Updaters through 2.6.29 may install only the core. Restore the optional Qt editor with `spatialhub plugin install-workshop`.
- **Source installations** use the matching prebuilt archive when available. Run `spatialhub rollback` to list saved builds.
- **Still seeing the old menu?** Close the previous panel. For a native installation, run `bash /usr/lib/odysseyvk/desktop-migration.sh --prepare` as your desktop user, then use `--verify`. The helper backs up stock launchers and flags custom commands for review. [Migration and recovery](docs/DESKTOP-MIGRATION.md)

<details>
<summary><b>More features and benchmarks from earlier releases</b></summary>

## Picture features

<table>
<tr>
<td width="50%" valign="top">
<img src="docs/img/readme/v3/card-full3d.jpg" alt="A game window in front of an editor and a video player, with the game's own depth map beside it">
<b>Full 3D desktop, videos and games.</b> Every window at its own depth, and games with the depth they draw themselves.
<a href="docs/FEATURES.md#full-3d-on-the-desktop">More</a>
</td>
<td width="50%" valign="top">
<img src="docs/img/readme/v3/chart-weft.svg" alt="Chart: at 60 real fps on 165 Hz, FIFO and Just in time stop at 165 pictures a second, Mailbox shows 120 to 360 from x2 to x6">
<b>Built-in Weft frame generation, ×2 to ×6.</b> Choose FIFO, Just in time or Mailbox to present generated frames in compatible games.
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
<a href="docs/PLUGIN-API.md">Write a plugin</a>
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

- **Weft** generates intermediate frames at multipliers from ×2 to ×6 for compatible games.
- **Effects**: ReShade shaders over any game, in the viewer or inside the game.
- **Neural rendering** with the [SpatialHub Neural](https://github.com/the-cave-dweller/spatialhub-neural) plugin (NVIDIA RTX 40 or newer).
- **A second card** that takes the network, Weft or ShaderBeam off the one drawing the game.
- **Smoke**, the controller wheel, the plugins, and per-game settings for all of it.

Settings opens with **First steps** that say what works on your monitor.

<br clear="right">

</details>

## Install

SpatialHub runs on **x86-64 Linux** with **KDE Plasma on Wayland** and a Vulkan 1.3 graphics card.

**Ubuntu 24.04 and derivatives.** The prebuilt runtime includes Desktop and Console, with Workshop available separately. It omits head tracking and the 2D-to-3D converter because this build lacks OpenCV 4.8 or later and ONNX Runtime.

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
| **Neural rendering plugin** | [`spatialhub-neural-<version>-x86_64.tar.zst`](https://github.com/the-cave-dweller/spatialhub-neural/releases/latest) and its `.sha256`, or `curl -fsSL https://raw.githubusercontent.com/the-cave-dweller/spatialhub-neural/main/install.sh \| SPATIALHUB_PLUGIN_HOST_QUERY=1 sh`, or tick it in the first-run picker |

**First start.** From your KDE Plasma Wayland session: `spatialhub service enable && spatialhub service start`, then
open **SpatialHub** from the application menu. A window offers the essentials and the plugins; **Not now** skips it.

**Updates.** Settings › Program, or `spatialhub update`: native installs get your distribution's package of the new
release (checksum verified, installed with pacman, apt, dnf or zypper); source installs use the `paquetes` archive and
build if no usable archive is available. Plugins have their own updates (Settings › Plugins › Updates). For source installs,
`spatialhub rollback` lists saved versions. For native packages, use your distribution’s package manager to roll back.

**Uninstall.** Close Steam first, then `spatialhub uninstall` (`spatialhub uninstall all` also removes MAKO and the
downloaded effects; `--dry` only says what it would do). Your package manager works too, for example
`sudo pacman -R spatialhub-workshop spatialhub`.

### From source

```bash
git clone https://github.com/the-cave-dweller/SpatialHub.git
cd SpatialHub
./install.sh               # installs the build dependencies with your package manager, builds and installs
```

`./install.sh --deps-only` installs only the dependencies; `./install.sh --native PACKAGE` installs a downloaded package
with your distribution's tools. [Build requirements](docs/MANUAL.md#building-and-installing) ·
[Upgrading from 2.6.x](docs/FEATURES.md#upgrading-from-26x)

## What works where

| | |
|---|---|
| **Desktop** | Console targets KDE Plasma on Wayland. Run `spatialhub environment` to check other desktops. [Details](docs/ESCRITORIOS.md) |
| **Graphics card** | Vulkan 1.3. Built and tested on NVIDIA; neural rendering needs an RTX 40 or newer. On AMD, the game's depth is tested on a test scene, not yet in real games |
| **3D monitor** | Samsung Odyssey 3D G90XF; connect its USB-B cable for the camera and the lens. `spatialhub doctor` says what it finds |
| **If a game slows down** | Smoke watches SpatialHub's work inside each game. If reading the depth slows it badly, it first copies the depth less often, then switches to the depth network, so the 3D stays. `spatialhub smoke list` shows what it did; `spatialhub smoke on APPID` hands it back |
| **macOS** | [Proposed port](docs/PORT-MAC.md) · [Platforms](docs/PLATFORMS.md) |

## More

- [Every feature](docs/FEATURES.md) · [every setting and shortcut](docs/REFERENCE.md) · [short guide](docs/GUIDE.md) · [full manual](docs/MANUAL.md) · [changes](CAMBIOS.md) (Spanish)
- [Contributing](CONTRIBUTING.md) · [runtime and UI guidelines](docs/RUNTIME-UI.md) · [performance rules](docs/RUNTIME-PERFORMANCE.md#rules) · [the game's depth without DLSS](docs/PROFUNDIDAD-FSR.md)
- The 4.0 screens come from the runtime with a fictional library. [Reproduce the gallery](tools/render-release-gallery.sh)

## Credits

Thanks to [Noa3](https://github.com/Noa3) for work on camera tracking, display selection, the tray menu
and panel controls. See [contributors and their work](CONTRIBUTORS.md).

Built on the work of [macdissey-3d](https://github.com/Fulviuus/macdissey-3d) and
[Linux_3D_SBS_Player](https://github.com/m-j-tilley/Linux_3D_SBS_Player), with
[Depth Anything V2](https://github.com/DepthAnything/Depth-Anything-V2), [YuNet](https://github.com/opencv/opencv_zoo),
the [Blur Busters CRT Beam Simulator](https://github.com/blurbusters/crt-beam-simulator) as adapted in
[ShaderBeam](https://github.com/mausimus/ShaderBeam), and the look and typeface of
[vkDaedalus](https://github.com/Daaboulex/vkDaedalus) ([Barlow](https://github.com/jpt/barlow), SIL OFL 1.1).
The [reference](docs/REFERENCE.md#credits) lists the component credits.

## License

From 4.0, the author's work in SpatialHub is covered by the
[SpatialHub Personal Use License 1.0](LICENSE). It is free of charge for private personal and
household use, and permits renamed, clearly marked source forks under the same terms. Third-party redistribution of
binaries and installers, commercial use, organizational use and hosted services require written
permission. Independent reviews, tutorials, benchmarks and livestreams may earn revenue under
section 4.6. Contributions are welcome: see section 3 and [CONTRIBUTING](CONTRIBUTING.md).

[Earlier releases and separately licensed work](LICENSES/README), including Noa3's contributions,
keep their original licenses.

## Develop an integration

- [Plugin structure, lifecycle and ZIP releases](docs/PLUGIN-API.md)
- [KDE components and Plasma-specific requirements](docs/PLUGIN-PLASMA.md)
- [Desktop events, window actions and authorized capture](docs/PLUGIN-DESKTOP.md)
- [Read-only depth maps](docs/PLUGIN-DEPTH.md)
