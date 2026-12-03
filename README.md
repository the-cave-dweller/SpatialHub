# SpatialHub · ShaderHub

[Español](README.es.md)

SpatialHub is a Linux runtime for games, video and the desktop. It drives glasses-free 3D on the **Samsung Odyssey 3D G90XF** and runs as **ShaderHub** on regular displays.

## Install

**[Download the latest release](https://github.com/the-cave-dweller/SpatialHub/releases/latest)** for **x86-64 Linux**. Pick the file named for your distribution and open it with your package installer.

| Distribution | Package |
| --- | --- |
| Arch Linux and CachyOS | `.pkg.tar.zst` |
| Debian 13, Ubuntu 24.04 and 26.04 | `.deb` |
| Fedora (match your release) and openSUSE Tumbleweed | `.rpm` |

After your first native install, start the service from your **KDE Plasma Wayland** session.

```bash
spatialhub service enable && spatialhub service start
```

Open **SpatialHub** from your application menu or run `spatialhub-panel`.

**Already installed?** Open **Version** in the hub to check and install the update. The current command-line equivalent is `spatialhub update`. Native installs use the package for your distribution and its package manager. Source installs use a matching prebuilt archive when available.

<details>
<summary>Install from a source checkout</summary>

Run `./install.sh` to build and install, or `./install.sh --native PATH_TO_PACKAGE` to install a package you already downloaded. See the [build requirements](docs/MANUAL.md#requirements).

</details>

## What you can do

<p align="center"><img src="docs/img/readme/banner.svg" width="960" alt="SpatialHub in blue and ShaderHub in red, two modes of the same Vulkan runtime"></p>

- **Play with the game's own depth.** SpatialHub can read depth from supported Vulkan titles or build it from the image. Save effects per game. Games launched from the hub open on the selected monitor.
- **Give YouTube its own settings.** Other videos use the general profile. Switch between depth conversion and side-by-side 3D, adjust effects during playback and return to Full 3D when you leave a video on the Odyssey.
- **Use the whole desktop in 3D.** Full 3D separates windows into layers that follow your head movement. Plasma keeps its panels, and the desktop supports video wallpapers and 3D screen savers.
- **Use shaders on a regular display.** ShaderHub brings effects, upscaling and frame generation to games and video.
- **Control it from the couch.** The Guide button opens a wheel for the desktop, video or game. The Gamepad tab tests buttons and rumble and lets you remap SpatialHub controls by mode.

<p align="center"><img src="docs/img/readme/game-and-depth.png" width="900" alt="Cyberpunk 2077 next to its depth map, with the nearby car interior brighter than the street"></p>

Run `spatialhub environment` to see which features are available on your setup. [Desktop compatibility](docs/ESCRITORIOS.md)

## Guides and credits

- [Quick guide](docs/GUIDE.md) · [Full reference](docs/REFERENCE.md) · [Release notes in Spanish](CAMBIOS.md)
- [Contributing and compatibility](CONTRIBUTING.md) · [Licenses](LICENSES/README) · [Credits](docs/REFERENCE.md#credits)

SpatialHub uses **CC BY-NC-SA 4.0**. If you'd like to support the project, you can [buy the developer a coffee](https://paypal.me/thecavedweller).
