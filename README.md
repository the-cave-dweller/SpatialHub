# SpatialHub · ShaderHub

[Español](README.es.md)

<p align="center"><img src="docs/img/readme/banner.svg" width="960" alt="SpatialHub brings glasses-free 3D to the Odyssey. ShaderHub brings effects, upscaling and frame generation to standard displays."></p>

SpatialHub is a depth runtime built with C++ and Vulkan. It uses the depth games already render to create two views on the **Samsung Odyssey 3D G90XF**. It also converts video, adds depth to the desktop and uses depth maps to drive effects on standard displays.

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

## New in 2.6

- **3D follows what's on screen.** The viewer holds the image through mode changes. If a video stays fullscreen when you focus another display, it can switch to capturing the video's display and return to the video window when it regains focus.
- **More layers on the desktop.** Windows in the middle get their own depth. Full 3D can recover part of a covered window when the view exposes it to the side, above or below. Recenter head position takes a new reading from the hub.
- **The right display for each task.** The tray icon and Ctrl+Shift+Space open the hub on the active viewer's display. Games launch on the display you picked for play. Ctrl+Shift+9 opens the side-by-side depth comparison on the active display, including a secondary 2D display. Move the divider with LT and RT, or hold A and drag it with the left stick.
- **Navigate the whole hub with a controller.** The wheel opens controls for each mode. Test and remap your controller from its tab. In Steam games, you choose when to open the Steam overlay.

[Read all the 2.6 changes](CAMBIOS.md)

## Depth from the game itself

In supported Vulkan titles, SpatialHub reads the depth map the game produces as it draws the scene. The map already separates a character from the wall behind them. If a game doesn't expose its depth, you can convert it from the image.

<p align="center"><img src="docs/img/readme/game-and-depth.png" width="960" alt="Cyberpunk 2077 beside the depth map SpatialHub reads. The car interior is bright and the street farther away is dark."></p>
<p align="center"><sub>Cyberpunk 2077 and its depth map. Brighter pixels are closer to the player.</sub></p>

- **Native, DLSS and Neural.** Each option gets depth from a different source. Native and DLSS compare the edges in the depth map with the image before adjusting smoothing as the camera moves.
- **OEM mode.** It uses depth from supported games and puts most of the scene behind the display. Performance mode can also estimate a depth map from the image for effects.
- **HDR per eye.** The runtime converts color before weaving the two views to keep one eye's light from leaking into the other. The viewer continues to use the display's calibration.

<p align="center"><img src="docs/img/readme/hdr.svg" width="960" alt="How the runtime converts color for each eye before weaving both views for the lens."></p>

<p align="center"><img src="docs/img/readme/corners.svg" width="960" alt="The four corners of the display optical correction compared with the previous calculation."></p>

## Smooth edges in motion

<p align="center"><img src="docs/img/readme/edges-motion.png" width="960" alt="The jagged and smooth edges of a moving post, enlarged to compare what one eye sees."></p>
<p align="center"><sub>In this test scene, misplaced points next to the post's edge dropped from 27% to 3%. The image shows one eye's view at double scale.</sub></p>

In **2.6**, Native and DLSS compare edges in the image with recent depth maps from the game. At a sharp silhouette, the viewer fills the revealed area with color from the nearby background. This reduces the streak that can appear when an object's color stretches across the gap.

<p align="center"><img src="docs/img/readme/dlss-and-use.png" width="960" alt="The same frame from Raji using DLSS depth on the left and depth read from the game on the right."></p>
<p align="center"><sub>Raji. The median difference between the two maps was 0.02% of the depth range in this test.</sub></p>

[How the maps are aligned and measured](docs/PROFUNDIDAD-FSR.md)

## Full 3D on the desktop

Windows can sit in front of the glass, at the screen plane or behind it. As you move your head, the layers travel at different speeds. With **Gaze and head tilt**, the active window can tilt with your posture while the background follows parallax. **Recenter head position** takes a fresh reading from the hub.

If parallax reveals part of a window that was covered, the viewer can recover its real edge from an auxiliary KWin capture. The Plasma panel keeps its plane. When you leave 3D, SpatialHub keeps the previous display settings until KDE confirms that it restored your resolution and refresh rate.

<p align="center"><img src="docs/img/readme/screensavers-windows.png" width="960" alt="Skeletons dancing in front of and behind desktop windows. One dances along the top of a window."></p>

Each display has its own wallpaper and screen saver. A video can loop or hold its last frame. With a video as wallpaper, a screen saver scene can play over that same video, which keeps its relief behind the figures in Full 3D. In Full 3D, an SBS video supplies two views, and kittens and penguins can walk across your windows. A fullscreen video pauses the wallpaper on its display. A visible game pauses animated backgrounds on every display.

**Wallpapers** has three tabs: Wallpaper, Screen saver and Lock. Each one has a list of your local videos with thumbnails, and choosing a video applies it. The video under the pointer or the controller plays muted in a large preview beside the panel. The wallpaper and the screen saver apply to the selected monitor. The lock screen uses one choice across all monitors and can also show one of five built-in scenes. Each use starts muted and remembers its own volume.

<p align="center">
  <img src="docs/img/readme/toasters-windows.png" width="454" alt="Chrome flying toasters avoiding windows">
  <img src="docs/img/readme/kittens-windows.png" width="454" alt="Kittens walking on top of windows">
</p>

[Screen saver scenes and credits](docs/SCREENSAVERS-3D.md)

In a CPU test with moving windows and wallpaper, time to prepare the same desktop depth map went from **6.4 ms to 1.55 ms**. [2.6 changelog](CAMBIOS.md)

## Video and effects in 3D or 2D

YouTube has its own depth, upscaling and frame generation settings. Other videos use the general profile. From the pill, you can switch between conversion and side-by-side 3D (SBS), open Effects with a live preview or change frame generation during playback.

On a standard display, **ShaderHub** supplies depth maps to the shaders that need them. **CRT Beam** in Automatic follows the refresh rate of fixed-refresh digital displays and respects your saved setting. Game-specific effects stay with that game, alongside your library of general presets.

<p align="center">
  <img src="docs/img/readme/panel-spatialhub.png" width="454" alt="The blue SpatialHub panel on a 3D display">
  <img src="docs/img/readme/panel-shaderhub.png" width="454" alt="The red ShaderHub panel on a standard display">
</p>

## Ultrawide and multiple displays

<p align="center"><img src="docs/img/readme/wide.svg" width="960" alt="The hub on 21:9 and 32:9 ultrawide displays, with game covers on one side and settings on the other."></p>

On **21:9 and 32:9**, game covers and settings can stay visible at the same time. The hub adapts to the space available on each display. Choose the screen for your games from its tab. If the hub is open on a different screen, the destination display shows a notice.

<p align="center"><img src="docs/img/readme/ultrawide-2.6.webp" width="960" alt="A 21:9 SpatialHub preview with game covers on the left and the selected display settings on the right."></p>
<p align="center"><sub>The 2.6 hub on a 21:9 canvas with a sample library.</sub></p>

## Full controller navigation

The hub brings together covers from Steam, Heroic, Lutris and Faugus. Use the D-pad to move through the library and Settings, A to confirm and B to go back. The left stick moves the cursor and the right stick scrolls pages. In Effects, the triggers move the live comparison.

The Guide button opens a **wheel** on the desktop, in video and in games. Select with the left stick and confirm with A. From the wheel you can open Effects, Diagnostics or the Steam overlay in a Steam game. The **Gamepad** tab tests buttons, axes and rumble and saves controls per mode.

<p align="center"><img src="docs/img/readme/gamepad-2.6.png" width="960" alt="The game wheel highlighting the Steam overlay beside the Gamepad tab with live inputs, rumble and remapping for desktop, video and games."></p>
<p align="center"><sub>The game wheel and the Gamepad tab as rendered by the 2.6 hub.</sub></p>

- **Desktop.** The wheel lets you move and resize windows that support it. Start toggles between a maximized window and its previous size.
- **Video.** In YouTube, the triggers skip back and forward. LB and RB change the volume. B takes you back to video from Effects.
- **Game.** One View press goes to the game. Press twice to open the side guide and hand the controller to the hub. If Guide is assigned to SpatialHub, B or Guide can close the Steam overlay.

## Compatibility

| | |
| --- | --- |
| **Desktop** | Full integration targets **KDE Plasma on Wayland**. `spatialhub environment` lists features available in your session. [Desktop compatibility](docs/ESCRITORIOS.md) |
| **GPU** | Vulkan 1.3. Game depth has been tested on NVIDIA and in an AMD test scene. |
| **Glasses-free 3D** | Samsung Odyssey 3D G90XF. Connect its USB-B cable for the camera and lens. `spatialhub doctor` reports what the runtime detects. |
| **Other platforms** | This release ships Linux packages. [Windows and macOS status](docs/PLATFORMS.md) |

## Guides and credits

- [Quick guide](docs/GUIDE.md) · [Reference](docs/REFERENCE.md) · [2.6 changes in Spanish](CAMBIOS.md)
- [How game depth is read](docs/PROFUNDIDAD-FSR.md) · [Performance measurements](docs/RUNTIME-PERFORMANCE.md)
- [Contributing](CONTRIBUTING.md) · [Licenses](LICENSES/README) · [Credits](docs/REFERENCE.md#credits)

SpatialHub uses **CC BY-NC-SA 4.0**. The project draws on the work of macdissey-3d and Linux 3D SBS Player. If you'd like to support it, you can [buy the developer a coffee](https://paypal.me/thecavedweller).
