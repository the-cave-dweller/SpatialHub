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

## What's new in 3.0

<table>
<tr>
<td width="50%" valign="top">

**🧩 Plugins, chosen on the first start.** A small core and the rest as plugins you install, switch off or remove
whenever you want: **Settings › Plugins**, a first-run picker with the essentials, and `spatialhub plugin` in the
terminal. The Qt workshop is its own package now, so Qt is no longer required.

**🧠 Our own neural rendering.** The [SpatialHub Neural](https://github.com/the-cave-dweller/spatialhub-neural) plugin
runs the network before DLSS inside the game and on the finished frame in the viewer: desktop, videos and any game.
**Detail where you look** keeps full detail around your gaze, **Faces with detail** follows up to three faces,
**Compare with** puts two models side by side on the line, and every **pass** says whether it covers the area or the
whole picture.

**🔀 Neural rendering on your second card.** With two graphics cards, Settings › Offload sends the network to the
other one. The round trip carries only what the network needs, and *Automatic* picks it when it pays: Raji went from
47.8 to 67.6 fps (80.3 without the model). The PCIe link matters, and Offload says what crosses at today's link and at
x8 and warns about x4.

**📥 The DLSS model from your Downloads.** Leave your own `nvngx_dlssnr.dll` in Downloads: on the next start the plugin
extracts the model by itself and tells you that you can delete the file. No Neural Forge needed.

</td>
<td width="50%" valign="top">

**🎞️ Weft up to x6, smooth on videos.** Our own frame generation now goes from x2 to x6 with no ghosting on striped
fabric, keeps 24 and 25 fps videos on their own beat (frame time jitter 7.9 → 1.8 ms at x6), and with **Mailbox** it
presents every generated frame: 60 fps at x6 is 360 pictures a second.

**▶️ `spatialhub play` through mpv.** Files open in mpv, full screen on the 3D monitor, with GPU decoding and HDR where
mpv supports it, and the service turns the window 3D at once. The core no longer links libmpv: commands start in about
14 ms instead of 52.

**⚡ Real-time priority from the packages.** Every native package now grants the viewer's queue priority on install
and update. Check it with `getcap /usr/lib/odysseyvk/odysseyvk-priority`.

**🖥️ And more:** ReShade effects on the Full 3D desktop, one shared head tracker for parallax and the detail area,
viewers that follow the screen's HDR, and windows that no longer cover the corner of a 3D video.

</td>
</tr>
</table>

<p align="center"><img src="docs/img/readme/detail-where-you-look.jpg" width="960" alt="A desktop with windows, tinted by the debug view: the full-detail area in green, its soft fall-off in yellow, and each face's own full-detail box in cyan"></p>
<p align="center"><sub>Detail where you look, with faces: the debug view tints the full-detail area (green), its fall-off (yellow) and each face (cyan).</sub></p>

[Every change, in CAMBIOS.md](CAMBIOS.md) (Spanish) · [Everything since 2.0](docs/REFERENCE.md#new-in-20)

## Highlights

<p align="center"><img src="docs/img/readme/screensavers-windows.png" width="960" alt="3D screen saver figures floating over a desktop with windows"></p>

| | |
| --- | --- |
| **The game's own depth** | Read from the game's depth buffer with `ODYSSEYVK=1`, or from DLSS; a neural network for everything else. [More](docs/FEATURES.md#the-depth-comes-from-the-game-itself) |
| **Glasses-free 3D** | Two views woven for the Odyssey 3D lens, with clean edges in motion and both eyes free of ghosting. [More](docs/FEATURES.md#both-eyes-clean) |
| **Videos and Weft** | Any video in 3D, and our own frame generation from x2 to x6. [More](docs/FEATURES.md#videos-and-frame-generation) |
| **Effects and neural rendering** | ReShade effects in the viewer or inside the game, and neural rendering with the SpatialHub Neural plugin. [More](docs/FEATURES.md#effects-in-the-viewer-or-in-the-game) |
| **Full 3D desktop** | The whole KDE Plasma desktop in 3D, window by window. [More](docs/FEATURES.md#full-3d-on-the-desktop) |
| **Screen savers and wallpapers** | 3D screen savers and video wallpapers with relief. [More](docs/FEATURES.md#screen-savers-in-3d-and-wallpapers-that-move) |
| **The controller everywhere** | A radial launcher, an on-screen keyboard and the hub, all with the gamepad. [More](docs/FEATURES.md#the-controller-on-the-whole-desktop) |
| **Two cards** | Draw on one graphics card while the viewer works on the other. [More](docs/FEATURES.md#two-graphics-cards) |
| **ShaderHub on any display** | The same runtime without a 3D monitor: shaders, depth for effects and frame generation. [More](docs/FEATURES.md#two-faces-one-program) |

Every feature in detail: **[docs/FEATURES.md](docs/FEATURES.md)** · every setting and shortcut: [docs/REFERENCE.md](docs/REFERENCE.md).

## Plugins

<img align="right" src="docs/img/readme/first-run-picker.png" width="400" alt="The first-run plugin picker: the essentials (depth network, Neural Re-Detailer, official DLSS model) and the plugins by group, each with its size and state">

The first time you open the hub on the desktop, a window asks what to install. **The essentials** come first, with
their size and state: the depth network for 3D (50 MB, ticked), the **Neural Re-Detailer** (from its author's page,
after you accept their notice) and the official DLSS model, which you provide yourself from your own
`nvngx_dlssnr.dll`. Below them, the plugins by group: neural rendering, shader effects, upscaling, frame generation,
and desktop and tools.

- **Ours** say *Built in* or have a **Download** box.
- **gamescope** (upscaling, HDR and the Steam overlay) is found with its version; if it is missing, **Install** runs
  your distribution's package manager, which asks for your password, and the exact command is there to copy.
- **Weft**, SpatialHub's own frame generation, is listed as *Built in*: you already have it.
- **Other authors'** tools that cannot be downloaded reliably (Neural Forge, lsfg-vk, vkBasalt) are only **detected**,
  with a link to their developer's page.
- It works with the controller, downloads everything at once with a progress bar, and **Not now** skips it.
  Everything stays in **Settings › Plugins**, where any plugin can be switched off or removed.
- **Updates** (3.0.2, 3.0.8): once a day and when the panel opens, SpatialHub looks for new plugin versions. **Apply
  automatically** (the default) installs one right away and keeps the previous one for **Go back**; **Ask** offers it with
  **Update**; **Don't check** never looks. If the Full 3D viewer is using the plugin, SpatialHub closes it, installs the
  update and opens it again at once, showing **Updating…**; if a game is using it, it is installed when the game closes.
  Tools from a distribution package (gamescope, MAKO's `mako-render`) get **Update** too: it runs the package manager
  through pkexec, which asks for your password. Packages from the AUR show the helper's command (`yay -S mako-render`)
  instead, and a version your distribution does not ship yet is only mentioned.

```bash
spatialhub plugin list                 # every plugin and its state
spatialhub plugin enable neural        # or disable, remove
spatialhub plugin essentials           # the depth network and the models
spatialhub plugin updates              # look for new versions and list them
spatialhub plugin update neural        # or --all; `plugin rollback neural` goes back
```

**Our plugins live in their own repositories:**

| | |
| --- | --- |
| [**spatialhub-neural**](https://github.com/the-cave-dweller/spatialhub-neural) | Neural rendering inside the game and in the viewer, with foveation, faces, model comparison and our own DLSS model extractor. |
| [**spatialhub-plugins**](https://github.com/the-cave-dweller/spatialhub-plugins) | The plugin interface (`include/spatialhub/plugin.h`), an example plugin, and the **Backgrounds** plugin with the screen saver scenes. |

<br clear="right">

## Install

SpatialHub runs on **x86-64 Linux** with **KDE Plasma on Wayland** and a Vulkan 1.3 graphics card.

### One line, in a terminal

```bash
curl -fsSL https://raw.githubusercontent.com/the-cave-dweller/SpatialHub/main/get.sh | sh
```

It finds your distribution, downloads the native package of the **[latest release](https://github.com/the-cave-dweller/SpatialHub/releases/latest)** and the optional
Qt workshop, checks both against their `.sha256` files and installs them with your package manager, which asks for
your password. `--dry` shows what it would run, `--no-workshop` leaves the workshop out.
[get.sh](get.sh) is short: read it first if you like.

### By distribution

Every release has one native package per distribution, the optional workshop package and a `.sha256` for each. The
names carry the version and the commit, so pick them from the **[latest release page](https://github.com/the-cave-dweller/SpatialHub/releases/latest)**:

| Distribution | Files on the release page | Install, in the download folder |
| --- | --- | --- |
| **Arch Linux**, CachyOS, EndeavourOS, Manjaro | `spatialhub-3.0.2-<commit>-arch-x86_64.pkg.tar.zst` | `sudo pacman -U spatialhub*-arch-x86_64.pkg.tar.zst` |
| **Debian 13** | `spatialhub-3.0.2-<commit>-debian-13-x86_64.deb` | `sudo apt install ./spatialhub*-debian-13-x86_64.deb` |
| **Ubuntu 26.04** | `spatialhub-3.0.2-<commit>-ubuntu-26.04-x86_64.deb` | `sudo apt install ./spatialhub*-ubuntu-26.04-x86_64.deb` |
| **Ubuntu 24.04**, Linux Mint 22, Pop!_OS 24.04 | `spatialhub-3.0.2-<commit>-ubuntu-24.04-x86_64.deb` | `sudo apt install ./spatialhub*-ubuntu-24.04-x86_64.deb` |
| **Fedora 45** | `spatialhub-3.0.2-<commit>-fedora-45-x86_64.rpm` | `sudo dnf install ./spatialhub*-fedora-45-x86_64.rpm` |
| **Fedora 44** | `spatialhub-3.0.2-<commit>-fedora-44-x86_64.rpm` | `sudo dnf install ./spatialhub*-fedora-44-x86_64.rpm` |
| **openSUSE Tumbleweed** | `spatialhub-3.0.2-<commit>-opensuse-tumbleweed-x86_64.rpm` | `sudo zypper install --allow-unsigned-rpm ./spatialhub*-opensuse-tumbleweed-x86_64.rpm` |

Next to each one: `spatialhub-workshop-3.0.2-<commit>-<distribution>-x86_64.<ext>` (the optional Qt workshop) and a
`.sha256` for both. Check a download with `sha256sum -c FILE.sha256`. The `spatialhub*` patterns above install both.

- **Source installs and the updater** use the prebuilt archives of the rolling
  **[`paquetes`](https://github.com/the-cave-dweller/SpatialHub/releases/tag/paquetes)** release (`spatialhub-<version>-<commit>-<distribution>-x86_64.tar.zst`).
- **Neural rendering** is the [SpatialHub Neural](https://github.com/the-cave-dweller/spatialhub-neural) plugin:
  [its releases](https://github.com/the-cave-dweller/spatialhub-neural/releases/latest)
  (`spatialhub-neural-<version>-x86_64.tar.zst`), or
  `curl -fsSL https://raw.githubusercontent.com/the-cave-dweller/spatialhub-neural/main/install.sh | sh`.
  Once installed, SpatialHub 3.0.2 keeps it up to date by itself (**Settings › Plugins › Updates**).

### First start

From your **KDE Plasma Wayland** session, start the service once, then open **SpatialHub** from the application menu:

```bash
spatialhub service enable && spatialhub service start
```

### From source

```bash
git clone https://github.com/the-cave-dweller/SpatialHub.git
cd SpatialHub
./install.sh               # installs the build dependencies with your package manager, builds and installs
```

`./install.sh --deps-only` installs only the dependencies; `./install.sh --native PACKAGE` installs a downloaded
package with your distribution's tools. [Build requirements](docs/MANUAL.md#building-and-installing)

### Updates

Open **Version** in the hub, or run `spatialhub update`:

- **Native package:** the updater downloads your distribution's package of the new release, verifies its checksum and
  installs it with pacman, apt, dnf or zypper, with the workshop if you have it.
- **From source:** it uses the prebuilt archive for your distribution from [`paquetes`](https://github.com/the-cave-dweller/SpatialHub/releases/tag/paquetes), installs
  any missing libraries, and builds from source only when there is no archive for your system.

Then restart the service: `systemctl --user restart odysseyvk-serve`. `spatialhub rollback` goes back one version.

### Upgrading from 2.6.x

- Your settings, effects, ReShade folders, downloaded scenes and launch options stay as they are. The hidden
  `odysseyvk` link is still in 3.0, so old Steam, Heroic, Lutris and Faugus lines keep starting games, and the service
  rewrites them to `spatialhub game`.
- The 2.6.29 updater installs only the main package, so the Qt workshop goes missing. If you used it, Settings opens
  with «The workshop is now a separate package» and an **Install** button (your package manager asks for the
  password), or run `spatialhub plugin install-workshop`. From 3.0 on, the updater brings it along when you have it.
- The plugin picker opens once on the first start; **Not now** closes it for good.
- An installed SpatialHub Neural 0.2.0 keeps working in games; update it to 0.5.2 for the viewer pass, faces,
  comparing models and the DLL from Downloads.

### Uninstall

```bash
spatialhub uninstall          # removes the package (or the source install) and cleans Steam's launch options
spatialhub uninstall all      # also MAKO and the downloaded effects; --dry only says what it would do
```

Close Steam first, so its launch options can be cleaned. Your package manager works too:
`sudo pacman -R spatialhub-workshop spatialhub`, `sudo apt remove spatialhub-workshop spatialhub`,
`sudo dnf remove spatialhub-workshop spatialhub` or `sudo zypper remove spatialhub-workshop spatialhub`.

## What works where

| | |
|---|---|
| **Desktop** | KDE Plasma on Wayland: everything. On others, `spatialhub environment` tells you what works. [Details](docs/ESCRITORIOS.md) |
| **Graphics card** | Vulkan 1.3. Built and tested on NVIDIA. On AMD, reading the game's depth is tested with AMD's driver on a test scene, not yet with real games |
| **3D monitor** | Samsung Odyssey 3D G90XF; connect its USB-B cable for the camera and the lens, and `spatialhub doctor` says what it finds. For another glasses-free 3D monitor, the panel has a button to request it |
| **If a game slows down** | Smoke, SpatialHub's crash monitor, watches its own work inside each game. If reading a game's depth slows it badly, it first copies the depth fewer times per second (reduced depth), then switches to the depth network (estimated depth), so the 3D stays. It says so once and remembers it per game. `spatialhub smoke list` shows what it did; `spatialhub smoke on APPID` hands it back; `spatialhub smoke keep APPID` keeps it whole |
| **Windows and macOS** | Not yet. The code is being prepared: [Windows](docs/PORT-WINDOWS.md), [macOS](docs/PORT-MAC.md) · [how the variants are managed](docs/PLATFORMS.md) |

The figures above were measured on an RTX 4090 and an RTX 5080. How they were measured is in [CAMBIOS.md](CAMBIOS.md).

## More

- [Full reference](docs/REFERENCE.md): every feature, setting and shortcut.
- [Short guide](docs/GUIDE.md) · [Full manual](docs/MANUAL.md) ([Español](docs/GUIA.md)) · [Changes](CAMBIOS.md) (Spanish)
- [Contributing](CONTRIBUTING.md): code, comments, log messages and commits in English; interface strings in Spanish.
- [Runtime and UI guidelines](docs/RUNTIME-UI.md) and [performance rules](docs/RUNTIME-PERFORMANCE.md#rules): for developers changing the interface or the runtime.
- [The game's depth without DLSS](docs/PROFUNDIDAD-FSR.md): how it is read and what was measured.

## Credits

Built on the work of [macdissey-3d](https://github.com/Fulviuus/macdissey-3d) and
[Linux_3D_SBS_Player](https://github.com/m-j-tilley/Linux_3D_SBS_Player), with
[Depth Anything V2](https://github.com/DepthAnything/Depth-Anything-V2), [YuNet](https://github.com/opencv/opencv_zoo),
the [Blur Busters CRT Beam Simulator](https://github.com/blurbusters/crt-beam-simulator) as adapted in
[ShaderBeam](https://github.com/mausimus/ShaderBeam), and the look and typeface of
[vkDaedalus](https://github.com/Daaboulex/vkDaedalus) ([Barlow](https://github.com/jpt/barlow), SIL OFL 1.1).
The full list is in the [reference](docs/REFERENCE.md#credits). License: [PolyForm Noncommercial 1.0.0](LICENSE): free for any noncommercial use; the author keeps commercial use, and for that you ask first. Earlier versions keep the license they were published with ([LICENSES](LICENSES/README)).

If SpatialHub is useful to you and you feel like saying thanks, a coffee is welcome at
[paypal.me/thecavedweller](https://paypal.me/thecavedweller). It is entirely optional: the program is the same for everyone.

The drawings and screenshots on this page are made with `python3 tools/graficos-readme.py`.
