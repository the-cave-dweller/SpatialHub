# SpatialHub · ShaderHub

[Español](README.es.md)

## Install

**[Download SpatialHub](https://github.com/the-cave-dweller/SpatialHub/releases/latest)** for x86-64 Linux. Choose the package named for your distribution and open it with your package installer.

| Distribution | Package |
| --- | --- |
| Debian 13, Ubuntu 24.04 and 26.04 | `.deb` |
| Fedora (match your release), openSUSE Tumbleweed | `.rpm` |
| Arch Linux and CachyOS | `.pkg.tar.zst` |

On your first native installation, run this to start the service in your KDE Plasma Wayland session.

```bash
spatialhub service enable && spatialhub service start
```

Open **SpatialHub · ShaderHub** from the application menu or run `spatialhub-panel`. Run `spatialhub-workshop` to open the optional Qt 6 workshop. To update, use **Version** in the hub or run `spatialhub update`. Native installs use the matching package and your system package manager. Source installs use the distribution’s prebuilt archive when available. [Build from source and check requirements](docs/MANUAL.md)

On Linux, `spatialhub` is the executable and the name to use in scripts. Existing launchers and profiles can keep their compatibility names. [Public commands and compatibility](CONTRIBUTING.md#public-commands-and-compatibility)

From a source checkout, `./install.sh --native PATH_TO_PACKAGE` also opens a downloaded package with your distribution’s package manager.

## Games, video and the desktop in one runtime

SpatialHub turns games, videos and the Plasma desktop into glasses-free 3D on the **Samsung Odyssey 3D G90XF**. On a regular display, **ShaderHub** gives games and video shaders, upscaling and frame generation.

<p align="center"><img src="docs/img/readme/panel-spatialhub.png" width="900" alt="SpatialHub settings and monitor tabs in KDE Plasma"></p>

- **Games.** Use depth from supported Vulkan games or convert from the image. Save an Effects profile for one game or reuse a general preset. Games launched from the hub use the selected monitor.
- **Video.** YouTube has its own settings. Other players use the general video profile. Switch between depth conversion and side-by-side 3D, or open Effects while the video plays.
- **Full 3D desktop.** Windows sit in front of, on and behind the screen plane. Head tracking makes those layers move separately. KDE panels stay in place, and 3D wallpapers and screen savers share the desktop.
- **Controller.** Press Guide for a radial launcher with actions for the desktop, video or the current game. View opens the side guide. The Gamepad tab tests inputs and rumble, and stores remaps by mode for SpatialHub controls.

<p align="center"><img src="docs/img/readme/game-and-depth.png" width="900" alt="Cyberpunk 2077 next to the game’s own depth map, with the nearby cabin brighter than the street"></p>

Full integration targets KDE Plasma on Wayland. Game-depth extraction has been tested on NVIDIA and with an AMD test scene. Run `spatialhub environment` to check what is available on your setup. [Desktop compatibility](docs/ESCRITORIOS.md)

## Guides and credits

- [Quick guide](docs/GUIDE.md) · [Full reference](docs/REFERENCE.md) · [Release notes in Spanish](CAMBIOS.md)
- [Contributing](CONTRIBUTING.md) · [License information](LICENSES/README) · [Project credits](docs/REFERENCE.md#credits)

SpatialHub is licensed under **CC BY-NC-SA 4.0**. If you’d like to support the work, you can [buy the developer a coffee](https://paypal.me/thecavedweller).
