# SpatialHub detailed guide

SpatialHub is a 3D and depth runtime for Linux, built into the desktop, the game launchers
and the tools around games; ShaderHub is the same runtime on a display without 3D.

> It is the long manual, with the story of each thing and the measurements. To install and start, see the
> [README](../README.md) ([Español](../README.es.md)) and the [full reference](REFERENCE.md); the short guide is
> [GUIDE.md](GUIDE.md), and this one in Spanish is [GUIA.md](GUIA.md). Each version's changes are in
> [CAMBIOS.md](../CAMBIOS.md) (Spanish).


A Linux port of the **macdissey-3d** viewer/player (Swift/Metal for macOS), made from scratch in C++17 to work on **Wayland** (KDE
Plasma / CachyOS) with the **Samsung Odyssey G90XF** monitor (27", with a switchable lenticular lens and eye tracking).

What it does:

1. it turns the **lenticular lens** on and puts the panel in the mode the weave needs;
2. it turns the **scaler's 3D mode** of the monitor on;
3. it **interlaces by columns** (weave) the two views of a stereo video, so that the left eye gets one column and the right eye the
   next;
4. on leaving, it **turns off the lens and the scaler and gives the panel back its previous configuration**.

The interlacing uses the analytical model of Dimenco's oracle (`FillAttributes`), captured and validated in the
`Linux_3D_SBS_Player` repository, reimplemented in C++ and checked against it (deviation < 2e-6 in the corners' four attributes, at
the working eye position and displaced). Since 1.63 the lens's numbers (pitch, slant, height and
index) are by default the factory ones of the unit the program is made with; the phase at the corner, per channel, is still the one captured
from **another** G90XF. Whoever knows their unit's puts them in `serve.conf` (`lente = pitch slant d n`). The ones used before are
`lente = 5,415783 0,288933 0,222743 1,515519`.

## Requirements

* Linux with **Wayland** (tested on KDE Plasma + NVIDIA RTX 4090, driver 620.x).
* Packages: `cmake`, `gcc`, `pkgconf`, `glfw` (>= 3.4), `openssl`, `libpng`, **Vulkan** (`vulkan-icd-loader` + `vulkan-headers` +
  `glslang` to compile the shaders) and `freetype2` for the interface. For the window service and the capture: `wayland`,
  `plasma-wayland-protocols`, `libpipewire`, `systemd-libs`. `mpv` is optional (only `play`). The converter of ordinary video to 3D
  also needs `onnxruntime-cuda` (or plain `onnxruntime`, which goes on the CPU and much slower) and, at run time, `cuda` and `cudnn`.
  Since 1.17, with an AMD card, `onnxruntime-rocm` instead (it brings ROCm and the MIGraphX engine; still not tested on a real AMD).
  On CachyOS/Arch:

  ```sh
  sudo pacman -S --needed cmake gcc pkgconf glfw openssl libpng freetype2 \
      vulkan-icd-loader vulkan-headers glslang \
      wayland plasma-wayland-protocols libpipewire systemd-libs mpv       onnxruntime-cuda cuda cudnn
  ```

* A GPU with **Vulkan 1.3 or later** (tested on RTX 4090, RTX 5080 and AMD with RADV). All the drawing —the 3D weave and the
  interface— is done with Vulkan; the old OpenGL path is still alive with `--gl` in case it has to be compared.

* The monitor with its **USB-B cable** connected (the lens, the scaler and the camera go through that cable).

## Building and installing

```sh
./install.sh            # builds and asks for sudo to install the binary + the udev rule
```

or by hand:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
sudo cmake --install build
```

The build produces the `spatialhub` executable at `build/spatialhub`. Use `spatialhub-panel` for the hub and `spatialhub-workshop` for the optional Qt 6 workshop. [Public commands and compatibility](../CONTRIBUTING.md#public-commands-and-compatibility)

SpatialHub looks for the camera's calibration and the
panel's correction maps in `~/.config/spatialhub/calib`; if they are not there, it uses the default ones, which come with the program (`calib/`).
They are from the factory, per unit: your own monitor's camera's is read by `spatialhub ctl calib`, once.

### The v0.57 naming migration

In v0.57 the project adopted the name **OdysseyVK** (previously `odyssey3d`). That installation used the repository name `odysseyvk-linux`, the binaries `odysseyvk`
and `odysseyvk-ajustes`, the unit `odysseyvk-serve.service`, the udev rule `70-odysseyvk.rules` and the data `~/.config/spatialhub`,
`~/.local/state/odysseyvk` and `~/.local/share/odysseyvk`. In that layout, `install.sh` put in the **icon**
(`assets/hicolor/…/apps/odysseyvk.png`, eight sizes from 16 to 512) and **two launchers** in `~/.local/share/applications`:
`odysseyvk.desktop`, which opens the settings window when clicked (`Exec=spatialhub-workshop`), and `odysseyvk-play.desktop`
(`NoDisplay=true`, it does not come out in the menu), which opens a video with `spatialhub play %f`. The menu's launcher can no longer
be `spatialhub play %F`: without a file behind it the `%F` is left empty and the viewer answers that the file is missing and leaves
with code 2, so the menu's icon opened nothing. `install.sh` also **cleans up the old name's**: it turns off and deletes
`odyssey3d-serve.service`, removes `odyssey3d.desktop` and the rule `/etc/udev/rules.d/70-odyssey-3d.rules`, and moves the old
binaries to `/usr/local/bin/viejo-odyssey3d/` instead of deleting them.

The program itself migrates the data on starting: it copies (does not move) what there is in the old folders to the new ones, without
stepping on what already exists. That is why, while the old part is not deleted, the models are duplicated: here **237 MB in
`~/.local/share/odyssey3d/modelos` and the same 237 MB in `~/.local/share/odysseyvk/modelos`**. Checked on 2026-11-25, with the 3D and
the tracking already working under the new name: the three old folders (`~/.local/share/odyssey3d`, `~/.config/odyssey3d` and
`~/.local/state/odyssey3d`) were compared file by file with the new ones —the same sizes— and moved to a bin folder that can be deleted
at any time. The old environment names (`ODYSSEY3D_*`) are still valid: the fallback is in `entornoOdyssey()` (`src/util.cpp`), tested
with the new variable too.

### Permissions (only once)

The lens is a serial port (`/dev/ttyACM0`), the scaler is a vendor SCSI device (`/dev/sgN`) and the camera is a V4L2 one. The rule
`udev/70-odysseyvk.rules` (installed by `install.sh`) opens them with `TAG+="uaccess"`, so there is no need to add the user to groups.

> **Important:** after installing the rule, `udevadm trigger` must **not** be run on the `GCREADER` device nor on `ttyACM0`: that
> resets the monitor's internal hub and **disconnects** lens, scaler and camera until the USB cable is plugged in again or the
> monitor is turned off and on. To apply the permissions, `sudo udevadm control --reload-rules` and reconnecting the monitor's cable
> is enough.

Check it with:

```sh
./build/spatialhub doctor
```

It has to list the lens (`/dev/ttyACM0`), the scaler (`/dev/sgN` with vendor `GCREADER`), the camera (`04e8:20d7`) and the panel's
output with its 4K mode.

## Use

```sh
spatialhub doctor                       # diagnosis of hardware, permissions and panel
spatialhub test                         # calibration pattern, fullscreen
spatialhub play film.mkv                # mpv full screen on the 3D monitor; the service puts it in 3D
spatialhub ctl lens auth                # only authenticate the lens
spatialhub ctl scaler off               # only turn the scaler's 3D mode off
spatialhub ctl panel status             # see the panel's modes (kscreen-doctor)
spatialhub ctl panel snapshot           # keep the panel's current state on disk
spatialhub ctl panel restore            # give the panel back its kept state
spatialhub serve                        # watch for fullscreen windows (the service)
spatialhub ctl overlay                    # shows the question card in the corner
spatialhub ctl windows                    # lists the windows and detects the fullscreen one
spatialhub ctl moveto DP-7                # the open game goes to that screen (as clicking it in the settings)
spatialhub ctl gamescope [WxH]            # the size the game of each gamescope sees (or change it)
spatialhub ctl outputs                    # each screen with its logical position and size
spatialhub ctl stacking                # the above/below order the compositor sees
spatialhub ctl window above --uuid <id>  # on top of everything / below / free / output DP-4
spatialhub capture3d --uuid <id>        # weaves in 3D the window KWin captures
spatialhub ctl capture-rate --uuid <id>        # measure whether the compositor sends that window's frames
```

On starting, `test` and `play` do everything by themselves: they put the panel at `3840x2160@120`, scale 1 and normal rotation,
authenticate and turn the lens on and turn the scaler's 3D on. On leaving (ESC) they undo it and restore the previous mode, scale and
rotation.

Before touching the panel they keep the state there was in `~/.local/state/odysseyvk/panel.state` and delete it on restoring it. If the
program dies halfway (a signal, a hang, Kill), the file stays there and the next start gives notice; it is recovered with
`spatialhub ctl panel restore`. Add `--dry` to `apply` or `restore` to see the `kscreen-doctor` command that would run without touching
the screen.

### Video formats

`spatialhub play FILE` hands the file to the **mpv** player (an optional package: without it the command says how to install it),
full screen and without borders on the 3D monitor, and the service shows that window in 3D at once, as any video: no card, with the
depth, relief and Weft settings of Videos. If the service is not running, the command starts it (with systemd or on its own). The
command returns when mpv closes; it is also the «Open with» entry of the file manager (`odysseyvk-play.desktop`). **Anything mpv
plays** is played:

* The viewer looks at the first seconds and decides: ordinary video, side-by-side or top/bottom. `--sbs` or `--tb` fix the format.
  `--output OUTPUT` chooses another monitor.
* HDR goes through to the compositor where mpv can (0.40 or later: `--vo=gpu-next --target-colorspace-hint=auto`).
* With GPU decoding (`--hwdec auto-safe` by default, NVDEC on NVIDIA). *Known exception:* 10-bit VP9 with NVDEC hangs on some drivers; transcode to HEVC:

  ```sh
  ffmpeg -i input.webm -c:v hevc_nvenc -preset p5 -rc vbr -cq 21 -pix_fmt p010le -c:a copy output.mkv
  ```

  If you see artefacts or freezes, try `--hwdec no` (CPU decoding).

### Ordinary video (2D) to 3D

For what does not come side-by-side: an ordinary video or page. The viewer estimates each frame's depth and shifts each eye a few tens
of pixels according to it, so that what is near comes out in front of the screen and what is far stays inside. It is what Samsung calls
**“3D Re-Mastering”** in its Windows program; here it is done on the machine, with two honest differences: the depth is deduced by a
neural network from a single image (there are no two cameras), so it gets reflections, fences and loose hair wrong, and it has to be
computed, so the relief appears a fraction of a second after the video.

```sh
spatialhub capture3d --uuid '<id>' --convert            # ordinary video, with the network on GPU 0
spatialhub capture3d --uuid '<id>' --convert --net-gpu 1    # the network on GPU 1 (if 0 is full)
spatialhub capture3d --uuid '<id>' --convert --net-gpu auto # (since 1.18) the heavy part, the network, on the secondary card
```

* `red = auto` (since 1.18, the factory value in `serve.conf`): the network goes to a secondary card, never to the one that draws the 3D
  and the game unless there is no other. In order: a dedicated one that is not the viewer's (with one, there, without measuring
  anything); otherwise the viewer's and the integrated ones, which are measured against each other; otherwise the CPU. If the network
  can go to more than one, the viewer measures them with the network that runs (A B A, 3 s each time) and keeps the one that takes the
  least from the game; it stores it in `~/.local/state/odysseyvk/tarjeta_red` (deleting a line measures it again). `red = 0` or `red = 1`
  fixes it by hand, as before.
* A test on each change of layer (since 1.18): when what gives the depth changes (another network, the video one, DLSS's arriving or
  leaving, or another DLSS preset in the game) and it holds for 1.5 s, the viewer measures for 3 s what runs and notes it in the log
  (`[prueba]`) and in its `estado` (`prueba =`): the game's FPS, the layer's copies, the maps per second and how long each one takes,
  the missed refreshes and how busy each card is.

* `--convert` (or `--convert`) starts with the converter already on; without that option it is turned on with the `C` key or with the
  card's “Ordinary video” tile.
* The depth network is the open one, *Depth Anything V2 Small* in ONNX (95 MB), in `~/.local/share/odysseyvk/models/` (up to 1.15,
  `modelos/`: 1.16 changes its name on starting). Since 1.16 the 3D tab lists the networks with their checkbox: the FP32 one (99 MB, the
  recommended one since 1.18), the FP16 one (50 MB, both from Hugging Face) and any `.onnx` put in that folder; since 1.17, apart, *Videos
  only* (experimental): small Video Depth Anything, which looks at the last 32 frames (only with videos, only on the card). The two lists
  go side by side and a side with more than two networks is a drop-down; the *Debug view* checkbox, above, leaves only the lists in a
  column on the left, with the depth live (that of `Ctrl+Shift+9`) and how long the network takes, to try them while watching the video.
  One has to be downloaded once: while it is missing, the service opens the settings panel on starting (and so does the viewer, if the
  3D of ordinary video is asked of it), which explains that without it there is no depth data and brings the **Download (95 MB)** button.
  On ending, the open video goes to 3D by itself and the panel closes. From the terminal it is the same:

  ```sh
  spatialhub ctl net download
  ```

  It is downloaded from <https://huggingface.co/XnetShadow/depth_anything_v2_small>. If there is an `mde_large.onnx` in that same folder
  (the Windows program's network, which gives the same edge, measured, and takes 9–11 ms per map instead of 13–16), the service starts
  with it and leaves the open one in the viewer's key 2; without touching anything. `--model PATH` (or `modelo =` in `serve.conf`) forces
  another.
* `--every N` computes the depth every `N` frames (3 by default). With a moving camera 2 is better; if the GPU is short, 4 or 5.
* `--text-on-panel yes|no` sticks signs to the screen plane or lets them go (stuck by default; live it is the `R` key, and
  `ODYSSEYVK_TEXTO=0` turns it off to compare without rebuilding).
* `--net-gpu N` puts the network on GPU `N` (`0` by default). The program looks at how much free memory each card has: if ~1.1 GB do not fit
  in the one asked for it sends it to the one with the most and gives notice. If it fits in none, the network **goes to the CPU** (it takes
  150 ms instead of 9) and then the depth is computed again every 10 frames instead of every 3; `--every N` changes it. The estimation runs
  in its own thread, so not even on the CPU is the video cut.

It is seen in the log: `[conversor] video normal a 3D encendido con NVIDIA`; one estimation takes ~9 ms on an RTX 4090. The strength of the
relief is still moved by **3D Output** and the base depth by **3D Depth**, the same as with stereo
video.

### Fine edges: each object's border in its place (since v0.89)

The depth map measures 518 × 518: one point every 7 pixels, and at an object's border it brings a ramp of two or three points. Up to
v0.88 that map was widened 3 points around what is near (so that the object did not leave its border behind) and spread per eye on the
CPU; in exchange, each object carried a strip of background of some 4 mm stuck to it, and where that strip ended the background was seen
double: a “ghost” of 1 to 1.5 mm next to the planes, more visible on moving the head.

Now, before the weave, a previous pass goes over the image and changes that ramp for a step put where the **colour** says so: each pixel
goes with the background or with the object depending on which one it resembles, and the cut is left less than 2 pixels from the image's
border (measured on real frames: a median of 0.7; before, 26). Then each eye looks for its view over that depth, and what the object
uncovers on shifting is filled with the background next to it. There is nothing to adjust.

* `cantos = viejo` in `serve.conf` goes back to the earlier way, to compare on the panel. Removing the line goes back to the fine edges.
* It costs 0.4 to 0.7 ms more per frame on an RTX 4090 at 3840 × 2160 (1.0–1.4 ms against 0.66).
* In the log: `[conversor] cantos: finos …` on starting and, every 20 s, `[cantos] finos: el mapa se afinó en N de M cuadros`.
* To try it without a panel: `tools/prueba-aparte.sh ODYSSEYVK_FUENTE_PNG=frame.png ODYSSEYVK_PRUEBA=15 -- --convert --model NET.onnx
  --dump output` leaves in `output-trama-vulkan.png` the depth already refined (probe 15); with `ODYSSEYVK_PRUEBA=1` or `2`, each eye's view.

### Two planes per frame, like on the Nintendo 3DS (since v0.48)

Continuous relief is beautiful in good shots and dirty in bad ones: a football match or a series with a lot of blur give a stained depth
map, and there the relief becomes a mass without borders. The Nintendo 3DS solved it the other way round: the screen did not decide the
layers, the **game** did, which drew two or three planes and a potentiometer that only took them more or less apart. Now there is the same
here: the converter can close the map into **two flat sheets**, one behind and one in front, and the relief slider takes them apart.

```sh
spatialhub capture3d --uuid '<id>' --convert --planes 0,6    # two planes from the start
```

* `--planes 0..1` (or `planos = 0,6` in `serve.conf`) is the **hardness**: `0` is the starting value and leaves the relief continuous,
  pixel by pixel, exactly as it was; `1` leaves two perfectly flat sheets. Live it goes up and down with `g`/`v`.
* Where the cut falls is decided **neither by a fixed parameter nor by a new network**: the frame itself decides it with an Otsu over the
  histogram of the already clean map, and of each group its average is taken. If the frame does not have two clear groups (the two peaks
  are less than 0.15 apart or one of them takes less than 6 % of the frame) it stays continuous and nothing is cut.
* The two cuts are **followed over time** with a slow moving average (0.08) and a dead band, and computed again at once on a shot change or
  when the sheets stick together. This is what keeps the seam from flickering frame by frame: measured over fourteen real video frames,
  with hardness 1 only **0.20 % of the points** change sheet from one frame to the next.
* At the seam there is a **soft strip** of width `min(0.33 · separation, 0.05)` with `smoothstep`, not a dry cut; even so, in a badly
  segmented still shot the cut will be noticed: that is why the hardness starts at 0 and is raised to each one's liking.
* **An intermediate sample between the two sheets (since v0.50)**: with the soft strip above, the middle portion of the frame comes out as a
  **continuous ramp** — each point with its shift — and that reads as a gradient between layer and layer. With `--samples 1` (or
  `muestras = 1` in `serve.conf`) the centre stretch gets **its own level**, nailed exactly halfway between the two sheets, with its plateau:
  it looks solid. Going from one level to the next is still the usual `smoothstep`, only squeezed into a narrow strip, so the edge is neither
  cut nor flickers. `--samples 2` or `3` add two or three levels (up to five in all); `0` is the usual continuous ramp. Measured over eight
  real frames: the seam's flicker **does not go up** (0.21 % with and without the sample) and the frame in front moves one point. Live:
  **`n`** adds a sample and **`x`** removes it. As the sample is applied before mixing by hardness, with `planos = 0,3` only 30 % of the way
  to the plateau is covered: to see it solid the hardness has to be raised with `g`.
* All this happens **in the converter, over the 518 × 518 map**, not in the shader: it touches neither the weave's numbers nor the limits per
  eye, which still rule (+12.67 outwards and 9.98 inwards over 3840). A frame with the two sheets may look more abrupt in relief, never more
  expensive.

It is checked without looking at the panel:

```sh
spatialhub depthmap photo.png           # real photo -> PGM map, without panel and without viewer
spatialhub depth-planes map.pgm           # where the two planes are and how much they flicker
ODYSSEYVK_MEDIR=1 odysseyvk ...    # prints [planos] hardness · behind · in front · % of the frame in front
```

`spatialhub depth-planes` accepts several maps in a row (a sequence) and with `--hist` prints the histogram's 32 boxes with bars, which is the
quick way of seeing whether a frame really has two planes or only one; `--hardness 0,6` writes the map already closed into sheets (`--out`)
to compare it byte by byte. With `--fixed-map MAP.pgm --support-plane 0,4 --relief 50` the viewer starts with that map set and without a network,
so the same weave can be measured twice and come out identical: it is the only way of comparing A/B without the panel and the network
putting noise in.

## Fine tuning (keys)

| key | effect |
|-------|--------|
| `ESC` | leave (restores the panel, turns off lens and scaler) |
| `Tab` | **hand the screen over**: turns off the panel's 3D and minimises this window, so the mouse and the keyboard go back to what is behind. Giving it the focus back (`Meta+Alt+Tab`, which does list the minimised ones, or a click in the task bar) sets lens, scaler and 3D mode again |
| `PB` (Pause/Break) | **the pill always in sight** (since v0.23): if it was hidden it comes back, and if the window manager minimised our window, it is given back. If the video has the focus the key does not reach the viewer: bind `spatialhub ctl show-viewer` to a global shortcut (below, in “The mouse goes through the viewer”) |
| `P` | pause / resume the browser's video (over MPRIS, without taking the layer off) |
| `3` | 2D pass (without weaving) / 3D |
| `F` | invert the depth (if it looks pseudoscopic: the inside outside) |
| `M` | change the video's format: side by side → top and bottom → flat 2D → ordinary video (2D to 3D) |
| `C` | turn the converter of **ordinary video to 3D** on / off (the same as the card's “Ordinary video” tile) |
| `R` | **stick / let go signs and subtitles** to the screen plane (with the converter on; below) |
| `←` `→` | phase of the weave (±0.002 cycles) |
| `PgUp` `PgDn` | lens pitch (±0.0002); it is used if the real pitch differs from the nominal one |
| `[` `]` | **rampa_x** of the written grid (±0.0004 cycles per pixel), on top of `serve.conf`'s `rampa_x`. It is the fine key of the horizontal beat: if the pitch we write is not the lens's, thick vertical stripes come out over the whole image (v0.43). **With Shift, a fine step of ±0.00002** (v0.59, Vulkan only): the coarse one runs the phase 1.5 cycles from edge to edge and skips the good point |
| `;` `'` | **rampa_y**, the same vertically: it tilts the written grid and takes away the almost horizontal stripes (v0.43). With Shift, the same fine step |
| `b` | **one eye's pattern** (v0.59, Vulkan only): white to the left view and black to the right one → the other way round → normal image. With one eye closed, if the written pitch is the lens's the whole screen is seen in one tone; if not, diagonal bands. See “Calibrating the pitch against the lens” |
| `↑` `↓` | dynamic crosstalk (±0.002) |
| `,` `.` | slope of the weave's filter (±0.5) |
| `9` `0` | horizontal convergence (∓0.0005) |
| `j` `k` | **background layer** (0.20–2.00, in steps of 0.05): how much further back what is **behind** the rest plane goes, without touching the foreground (v0.45) |
| `u` `i` | **front layer**: the same with what comes out **in front** of the screen. Both at 1.00 is exactly how it behaved before |
| `h` `l` | **push of the background** (−12…+12 panel points, in steps of 0.5): it moves the whole layer behind to a given plane, whatever its depth (v0.46) |
| `y` `o` | **push of the front**: the same with the layer in front; it is the way of bringing subtitles, banners and windows to the front (positive = further out of the screen) |
| `g` `v` | **hardness of the two planes** (0…1, in steps of 0.1): 0 leaves the usual continuous relief; on raising it the frame is left in two flat sheets, one behind and one in front, like the Nintendo 3DS (v0.48). It only has an effect with the converter of ordinary video on |
| `n` `x` | **intermediate samples** between the two sheets (v0.50): `n` adds a level nailed halfway, with its plateau, so that the centre looks solid instead of a gradient (up to 3); `x` removes it and at 0 the continuous ramp comes back. First raise the hardness with `g` |
| `8` | reset the tuning to the nominal values (the ramps go back to `serve.conf`'s) |
| `Ctrl+Shift+1` | 3D on / off (like the official Odyssey 3D Hub). **Since v0.75 `Ctrl+Shift+1…8` and `Ctrl+Shift+F1` are global shortcuts of the desktop** (KDE): they are valid even if the video or a game has the keyboard. They are only active while there is a 3D session; they are changed in System Settings → Shortcuts → “OdysseyVK”; `atajos_globales = no` in `serve.conf` removes them; `spatialhub ctl shortcuts test` checks them without a keyboard |
| `Ctrl+Shift+F1` | hide / show the interface's pill (it does not free the mouse: `Tab` is for that). Hidden, it comes back by itself as soon as the pointer enters the top right corner of its usual place. `Ctrl+Shift+2` is still valid; if another fullscreen window has the keyboard, `spatialhub ctl pill off` does the same through a file |
| Configurable in Settings | lower / raise **3D Depth** (0–100) |
| Configurable in Settings | lower / raise **3D Output** (−50…+50) |
| `Ctrl+Shift+7` `8` | shrink / enlarge the pill (0.5× … 3×, useful when going from the desktop to 3D mode) |
| `--ui-scale X` | start with the pill already at that size (`1` small, `2` large; by default 2 in 4K) |

The keys go **by position**, with the names of the US keyboard (that is how GLFW gives them): on a Latin American keyboard `[` `]` are the
two to the right of `P` and `;` `'` the two to the right of `L` (`ñ` and the one next to it). In `spatialhub play` the video's
keys (space, seek, frame by frame) are mpv's own; the weave's keys are the viewer's, as in any session of the watcher's.

Each change prints a line with the current values; you can start from them with `--align`, `--pitch` and `--eye-x/--eye-y/--eye-z`, or leave
them written in `serve.conf` (`fase`, `paso`, `filtro`; below, in “A service that starts with the session”).

### Calibrating the pitch against the lens (v0.59)

The thick stripes that cross the screen without following what is in the image are the weave beating against the lens, not the depth
network: an error of **pitch** gives them tilted like the lens (some 20° from the vertical) and one of **slant** almost horizontal. An error
of the network looks different: object edges that stretch or come unstuck, always tied to the contents. For not a single band to be left on
the screen the phase has to drift less than 0.1 cycles from one edge to the other, that is an error of pitch below 0.1/3840 ≈ 2.6·10⁻⁵ cycles
per pixel. The Windows photo `rampa_x`/`rampa_y` were refined with gives 0.450 ± 0.006: some 200 times coarser than that. The only reference
with that precision is the lens itself, and it is measured like this:

1. `spatialhub test` (or the settings window's button, which launches it with tracking). Sit centred under the camera and check that the pill
   says that the face is in sight: the phase follows the eye.
2. `b`: one eye gets everything white and the other everything black. Close one eye.
3. If diagonal bands are seen, `Shift+]` or `Shift+[` towards where the bands **widen**, until the screen is left in a single tone (or with the
   widest possible band). Then `Shift+'` / `Shift+;` for the slant. Each press prints `rampa_x +0.000380 sobre la config (fino)`.
4. Change eyes: the other one has to see the opposite tone over the whole screen. If an eye sees the wrong tone **evenly**, that is phase
   (`←` `→`) or the eyes' order (`F`), not pitch.
5. Note in `serve.conf` the sum: the config's `rampa_x` + that of the keys (`estado` gives `rampa_x` and `rampa_x_teclas`). `b` again goes back
   to the image; `8` turns everything off.

It is worth doing it **from zero** too: comment `rampa_x`/`rampa_y` in `serve.conf` and see whether with the factory model's weave (ramp 0) the
bands are wider or narrower than with the current ones.

### How to align

1. `spatialhub test` and place yourself at the normal working distance (the height of the eyes over the panel's centre is `--eye-y` ≈ 8.4 cm,
   distance `--eye-z` ≈ 65 cm).
2. Look at the pattern's row of nine squares with disparity: they have to look **floating at different depths, without duplicates or double
   edges**.
3. If a band is seen that “dances” or splits: `←`/`→` until the columns fit.
4. If the effect is only good at the screen's centre and breaks towards the sides: adjust the pitch with `PgUp`/`PgDn`.
5. If the depth is inverted (what is near looks far): press `F`.
6. To check that the lens and the scaler are right: `3` (2D) has to look normal and flat, `3` again has to give volume.

### If fine vertical stripes are left over the whole screen

With the weave already aligned some light and dark vertical lines may be left, very close together (one to three millimetres). There are three
origins and they are told apart by measuring, not by eye:

**1. The harmonics of the weave itself (what was measured on this unit: this is what is seen).** The change from one view to the other with the
factory filter slope (10) is almost a step, and a step sampled on the panel's grid folds: its 5th, 7th, 9th and 11th harmonics fall at **4.34 ·
8.17 · 10.73 panel px**, which with this panel's pixel pitch (0.1554 mm) are **0.67 · 1.27 · 1.67 mm**: very fine stripes over the whole screen.
Measured on the weave's dump (`tools/mide_franjas.py`), the peaks come out at **4.3 · 8.2 · 10.9 px** with an enhancement of ×4.4 · ×4.3 · ×2.9 and
0.4–1.7 grey levels: exactly what is seen and nothing to do with a badly adjusted lens pitch. The live test: with `PgUp`/`PgDn` the period does
**not** move 0.02 %, it moves fifteen times more (at `paso = 1,005` the 4.34 px line goes to ~5 px). And with `,` (lowering the filter's slope) it
goes down a lot, because the harmonics go from 134 % of the fundamental to ~27 % with slope 3.

**2. Reducing 3D Output can leave visible relief.** With `3D Output` at 0 the gain is not 0:
`gananciaRelieve(0) = 0.00104`, that is **4.0 px of separation between the eyes** (two and a half periods of the lens). As long as the two views are
not completely identical, the weave has something to make the lines with. For a clean A/B use `relieve = 0` in `serve.conf` (it leaves the image
really flat).

* **3. The contour lines of the depth map.** The map arrives at 518×518 (7.4 panel px per cell), and after the guided filter, the dilation and the
  shot cut it is left in plateaus: measured, a median plateau of **30 panel px** with jumps of up to **255 levels**, which with Samsung's limit are
  the 22.65 px of travel from one jump to another. At the edges the shift sweeps the weave at once and the border comes out bitten (the “cracks” and
  “scratches” of the borders); in areas of gentle slope the contour lines are seen as vertical lines. Samsung's program covers it with its depth
  *dither* (`depth.dither`, 0.25 px: here `temblor`, which already came set).

On Windows they are not noticed because its mix between the two views is softer and besides the pattern's own phase trembled. Both can be tried
here: `,`/`.` for the slope and `fase_temblor = 0,1` in `serve.conf` for the phase's tremble (measured on the shader's formula: with ±0.1 of a cycle
the harmonics at 4.34 and 8.17 px go down some five times and the fundamental, which is the one that makes the 3D, loses only 7 %).

First of all, `3` (flat 2D): if they are seen in 2D too, it is none of this; it would be scaling (look at `[aviso] la ventana es WxH … la trama
necesita pixel a pixel` in the viewer's output) or the panel itself.

To measure it from outside, `volcado = /tmp/chk` in `serve.conf` leaves the session running and keeps `/tmp/chk-trama-vulkan.png` (the whole weave as
it goes out to the panel), `/tmp/chk-trama-con-mapa.png` and `/tmp/chk-trama-sin-releve.png` (the **same frame** with the relief on and off, to compare
without the trouble of the video having changed in between), `/tmp/chk-profundidad.pgm` (the depth map) and `/tmp/chk-chico.ppm` (what the network
saw). And `python3 tools/mide_franjas.py /tmp/chk` measures it and translates it: each stripe's period in pixels with its amplitude, how many phase
jumps per thousand pixels the weave's little line has and how far apart, whether that stripe is in the weave with relief and not in the flat one (it
comes from the map) or in both (it comes from the weave), and how many pixels the map's plateaus measure.



## The settings window: another process that sends numbers to the viewer (since v0.51)

The viewer keeps the keyboard of the panel's screen, so up to v0.50 the numbers were only moved with that window's keys or by touching `serve.conf`
and restarting the service. Now there is a separate window, `spatialhub-workshop`, which **shares nothing with the viewer**: it does not link its
libraries, it has no socket, it cannot touch the weave. It talks to it through files in `~/.local/state/odysseyvk`:

| file | what it is |
| --- | --- |
| `ajuste` | the **order**: loose numbers and a line `modelo = /path.onnx`. The viewer looks at it every 0.1 s and only acts if the file changed |
| `estado` | the **viewer's truth**, rewritten every 0.5 s: version, weave and converter on or not, which network and on which card, and the 20 numbers |
| `preferencias.log` | the **account of what was changed**: time, value before → after, network set and who asked for it |
| `hub` | the **watcher's truth** (`spatialhub serve`), rewritten every 1 s: whether there is a session, whether it is a `video` or an `escritorio` (desktop) one, on which screen, with which mode and which network. The hub writes it and deletes it on stopping |
| `camara.jpg` | the **last raw frame** of the camera, dumped by whoever has it open: the viewer (once every 2 s, or some 8 per second if the window sent it `vista = 1`) or the child `spatialhub ctl camera-preview` the window itself raises when there is no session. The settings window shows it without opening the camera a second time |

In `estado` there are two new keys (v0.58) so that the **Preview** checkbox and a 3D session do not fight for the camera: `camara_pedida = si|no` says
whether the open session **wants** the camera for the tracking, even if right now it does not have it open, and `camara_vista = rapida|normal` says how
often it is dumping `camara.jpg`. With the first one, the child `ctl camera-preview` steps aside by itself as soon as the viewer claims the device; with the
second one, the window checks that the viewer heeded it.

```sh
spatialhub-workshop                       # the window (it can be on the other monitor)
spatialhub ctl tuning                    # see the channel and the viewer's state
spatialhub ctl tuning planos 0,6 fase 0,004     # send numbers by hand (fase=0,004 works too)
spatialhub ctl tuning model=/path/mde_large_fp32.onnx   # change networks live
spatialhub ctl tuning clear            # removes the order: the keys rule again
spatialhub ctl status                    # what the viewer is using now
spatialhub ctl models                   # the .onnx files on disk, with the one that is set marked
spatialhub ctl preferences --last 20 # what has been changed
spatialhub ctl desktop on          # the weave ON TOP OF THE DESKTOP, without a video (the window's same button)
spatialhub ctl desktop off         # and down: the viewer says goodbye giving the panel back
spatialhub ctl desktop status         # which session the watcher has open right now
spatialhub ctl pill off               # hide / show / toggle the pill through a file (state: `ctl pill`)
spatialhub ctl 3d off                 # the same as the pill's ON/OFF switch (state: `ctl 3d`)
spatialhub ctl legacy on           # set legacy mode (off / toggle / status)
```

Numbers the channel admits (with limits, the same the keys adjust): `fase`, `paso`, `filtro`, `crosstalk`, `conv`, `rampa_x`, `rampa_y`,
`rampa_x_teclas`, `rampa_y_teclas`, `fondo`, `frente`, `empuje_fondo`, `empuje_frente`, `planos`, `muestras`, `temblor`, `canto`, `fase_temblor`,
`relieve`, `apoyo`. Commas are accepted (`planos 0,6`).

Besides numbers, the channel admits **an order**: `overlay = 1` asks for the weave to be put **on top of the monitor's desktop**, without waiting for
anyone to go fullscreen, and `overlay = 0` takes it away. It is not the viewer that attends to it but the hub (it is the only one that can launch and
dispatch a session), and the window's button puts it and takes it away with one click each:

- One click launches `spatialhub test --always`: panel to 3D, scale, lens, pill, tracking and ramps as in a normal session, but weaving its **weave
  pattern** instead of a video. It serves to look at and refine the weave, the stripes and the ramps without opening anything, and to leave the 3D on
  while you work.
- Another click (or `ctl desktop off`, or ESC/Tab on the viewer) sends SIGTERM to the viewer, which gives the panel back through the front
  door. While it is on, the hub does **not** offer the video 3D: there is an open session.
- We do not capture the monitor's output to put the desktop inside the 3D: our own window would be in that image and the weave would weave itself. The
  weave pattern is what is woven.
- The order only acts when the number **changes** in the file; the first reading on starting the service is ignored, so that an `overlay = 1`
  forgotten from when the computer was turned off does not put the weave by itself.

Since v0.57 the window has **two sheets**: *General* and **Advanced editing** (that is the name of what until now was *Weave and networks*, the above
as it is). In *General* there is the app's short part —the mode, the open session and the **camera**, which moved whole from the *Camera* sheet there
was— and in *Advanced editing* the 20 numbers and the networks. With the **legacy mode** on, the *Advanced editing* sheet **comes out dimmed**: there
is nothing to move there.

*General*'s *App mode* group carries the **“legacy mode”** checkbox with its explanation and a line the 0.5 s timer refreshes with the truth: which mode
the open viewer is in, and if what was asked for the next session does not match what is live, it gives notice (`Ojo: …`). Below, the *The open session*
group sums up in three controls what used to be spread: `3D: turn the weave on` / `3D: turn the weave off`, `pill: show` / `pill: hide` and the
Facetracking checkbox. The two buttons are disabled if there is no open viewer.

The legacy mode is fully explained in `docs/metodo-legado.md`. In short: the weave is left with its **factory numbers** (only *3D Output* and *Rest
plane* can be moved), no depth network nor 2D→3D converter is opened, the face is always measured with the two views of the monitor's camera
(admitted reprojection error 40 px, as in the reference), and if the camera stops seeing the face the weave is dropped at 0.5 s and the lens turned
off at 0.75 s. The pill is trimmed to what is needed (see *The interface*). It is also set with `ctl legacy` or with
`legado = si` in `serve.conf`. **On the `--gl` path it is not implemented.** (`play --legacy` went to that path and did nothing; since 2.8.5
`play` refuses it and says where to set the mode.)

The window's checkbox and `ctl legacy` send the live order to the open viewer **and** write `legado` in `serve.conf` (what there was is left in
`serve.conf.auterior`). Since v0.57 the watcher reads that line again right before launching a viewer, so the new mode is noticed in the next session
without restarting the service; the rest of `serve.conf`'s numbers still need a restart.

Since v0.54 the window showed the face tracking in its own sheet:

- a coloured stamp with the truth of the moment: `FACETRACKING ACTIVO · Stereo (3D Studio, camara integrada del monitor)`, or `· Externa (webcam
  aparte, via fallback por el ancho de la cara)`, or `FACETRACKING PARADO: …` with the reason. It comes from the new keys the viewer writes in
  `estado`: `facetracking`, `camara`, `camara_tipo`, `camara_cara` and `camara_nota`.
- the combo of the `/dev/video*` that give a frame: the name the driver announces, the USB id (`04e8:20d7` is the Odyssey's), whether it is the
  monitor's stereo one (it announces a 2×high mode, 1280x480), the capture mode it would give, and whether another process has it open. The *metadata*
  node of the monitor's camera (`/dev/video1`) does not appear: it gives no frame. The list is counted again every 4 s, not twenty times per second.
- the **view**: `camara.jpg`'s raw JPEG decoded by Qt (1280x480 with the two views side by side, measured on the camera's machine). The window does not
  open the camera directly: the monitor does not admit two openings and its UVC port gets stubborn if a second process touches it.
- the **“Preview (the camera here, live)”** checkbox (v0.58), which is what makes the view **stay** on screen moving while it is ticked. Who sends the
  frames depends on who has the camera:
  * if there is a 3D session and that session wants the camera (in `estado`, `camara_pedida = si`), the window sends it `vista = 1` through the usual
    channel and the viewer dumps a frame **eight times per second** instead of one every two. It can be checked in `estado`: it says
    `camara_vista = rapida`;
  * if there is no session, or the session does not use the camera, the window raises `spatialhub ctl camera-preview --fps 8 --seconds 60 [--dev /dev/videoN]`
    as its child: it opens the camera **loose**, without tracking, and keeps saving the frame. It lasts 60 s and the window raises it again by itself,
    without hurry, so nothing has to be touched to go on seeing.
  The child looks at `estado` on each turn and, as soon as it sees that the open session wants the camera, lets it go and leaves with **code 3**
  (without fights or brute retries); the viewer, for its part, retries opening the camera a couple of times every 2 s if it found it busy on starting,
  so the tracking joins in the middle of a session. On unticking the checkbox the source is closed and **the last frame** that arrived stays in the
  box, with a notice next to it of how old it is (`ojo: lo del recuadro es un cuadro de hace 12 s`). With `spatialhub-workshop --preview` the window starts
  with the checkbox already ticked.
- the `Use this camera in the tracking` button, which writes `camara = /dev/videoN` (and `mono = si|no` if how to read it was chosen) in `serve.conf`
  —the previous line is left in `serve.conf.auterior`— and sends the same live order through the usual channel. It is valid for the **next** session:
  the camera the current session has open is not closed on anyone.

The networks come in **a single list**, without separators, and each one carries its mark according to the file's name: Samsung's are recognised by what
they are called (`mde_*` and `Disp_*`) and come out as **Samsung replicate**; the rest, **Native**. The names stay simple (the file's name, with its size
and what we know of it —`mde_tiny` warns that it did not open here, and `face_detection_yunet` that it is not a depth one but the tracking's face—).
Measured with `--test` on this machine: 10 networks, `mde_large.onnx → Samsung replicate`, `depth_anything_v2_small.onnx → Native`.

Three things worth knowing:

- **The order is for one time only.** Each write replaces the whole file, so a number you then moved with the keys inside the viewer does not go back when
  you send a different one. To see what the viewer really has, look at `ctl status`, not at the `ajuste` file.
- **Changing networks may need closing and opening the viewer.** If an `.onnx` does not open, ONNX Runtime is left useless in that process (it is v0.33's
  fix so that the viewer does not crash without giving the panel back): the errand stays written in `ajuste` and the network opens by itself in the next
  session. The viewer says so in the log and in the pill.

Without Qt installed the window simply is not built (`cmake -DODYSSEYVK_UI=OFF` or without `Qt6Widgets`) and all the rest —viewer, hub, `ctl` verbs— stays
the same.

## Updating and uninstalling (v0.95)

Every six hours the service looks at the `VERSION` of <https://github.com/the-cave-dweller/SpatialHub>. With a new version a card comes out at the edge
with **Update**, **Later** and a small “Don't notify about updates”; and in the settings panel, next to the cross, the button goes yellow (click it to
install; green = up to date, grey = not looked at; with the mouse over it says so). The **Program** tab has the same plus “Update automatically” (off from
the factory) and **Uninstall**.

Updating downloads the main branch to `~/.local/share/odysseyvk/fuente`, builds, installs (polkit asks for your password in a window: it is the only thing
it cannot do by itself) and restarts the service; the video or game that was in 3D is reopened. From the terminal: `spatialhub update` (log in
`~/.local/state/odysseyvk/actualizar.log`) and `spatialhub uninstall` (since 1.93, `uninstall all` also removes MAKO, MAKO FG and the effects of the sources, `--dry` only says it, and Steam's lines are cleaned first, with Steam closed; up to 1.22, `actualizar` and `desinstalar`, which are still valid). In `serve.conf`:
`actualizaciones = no` turns the card off, `actualizar_auto = si` installs without asking.

## Which is the corner's indicator

**There is none.** The coloured square at the top left of the video (green with lens and scaler, orange or red if one was missing) was removed from the
shader in v0.78, and with it the `lente y scaler activos` sign that was written above the pill. If the lens, the scaler or the camera do **not** answer, a
notice hanging below the pill says so (the 3D lens did not respond, the monitor's scaler did not respond, no camera: the weave goes with the factory
position); with everything in order nothing is painted. The full detail is still in `spatialhub ctl status` or
`tail -f ~/.local/state/odysseyvk/estado`.

## The settings panel and the games (v0.84)

`spatialhub-panel` opens a translucent card with rounded corners at the centre of the screen. You can also open it from the SpatialHub menu entry or the gear on the pill during 3D video.
Opening it again closes it, as does the close button. With a video in 3D below it is drawn at
double size, because it is seen through the lens. It is moved by dragging its header (v0.86). Three tabs (the third one, **Performance**: frames per second,
how long the converter takes and each graphics card's use, memory and temperature):

* **Settings**, only everyday ones:
  * what to do on seeing a fullscreen video: ask, ordinary video or split video (`modo`);
  * smoothing split videos (`dividido_suavizado = si | auto | no`): always, only if needed (v0.88: the video is seen with its own relief as long as the
    nearest and the farthest do not go past 8 mm of separation; past it the smoothing comes in, and it leaves when it has been 4 s below 5 mm) or never;
  * the strength of the converter's relief (`relieve`) and reducing the ghost (`crosstalk_base`, noticed at once with an open video);
  * following the head with the camera (`rastreo`) and keyboard shortcuts over the whole desktop (`atajos_globales`); HDR is no longer chosen: the 3D leaves
    the desktop's;
  * the applications that go through without asking (`auto = app:mode`), with a cross to forget each one.
* **Games**: Steam's library, read from its own files (`libraryfolders.vdf` and each library's `appmanifest_*.acf`; without Proton or the Steam Linux
  Runtimes), the most recently played first, in a grid with their cover (that of Steam's cache, `appcache/librarycache`). A cover is clicked and the game
  starts (`steam steam://rungameid/ID`). Each game's **3D / 2D** little pill (since v0.91 a switch with the ball on the left in 2D and on the right in 3D)
  says whether it goes into 3D by itself on going fullscreen or is left as it is: it is stored as `auto = steam_app_ID:conv` or `:flat`, which is what a Steam
  game's window is called.

Everything is written in `~/.config/spatialhub/serve.conf` and the service reads it again by itself when it changes (it no longer has to be restarted for those
keys). The usual window, with the weave's twenty numbers, the profiles per network and the camera's view, still exists as a workshop bench:
`spatialhub-workshop`, or right click on the icon → “Workshop settings”.

## The interface (pill with the mouse)

The viewer draws a pill at the top right, with an arrow cursor and handled with the mouse. Since v0.78 it is **a single row** (462 × 76 px of the virtual
canvas; 651 with the checkbox; before, 824 × 134), and since v0.79 it carries **the card's tone**: almost black grey background and the landscape's purple
accent (before, green):

* **3D ON/OFF switch** (`Ctrl+Shift+1`): green track with the ball on the left and `ON`, grey track with the ball on the right and `OFF`. It is clicked at any
  point of the track;
* **Depth** 0…100 — in legacy mode it is called **Rest plane**;
* **Output** −50…+50 — brings the image nearer to or farther from the screen;
* two **icon-only buttons**, with the drawing of the card's tiles. The one that is set comes out lit and with an edge; the other one is clicked and the viewer
  changes the kind of 3D without leaving the video. If the application was stored, it stays stored with the new kind. In legacy mode they do not come out:
  * a whole image = **ordinary video** (the converter gives it the relief);
  * the other = **split video**. Normally it goes **smoothed** (an image with the dashed line in the middle: only one of its two images and the converter's
    relief; see “When the split video looks double”). The smoothing is only removed in the settings panel (v0.84); removed, the button carries the two
    separate images and weaves the video with the relief it brings;
* the **gear** (v0.84), at the end: opens the settings panel on top of the video;
* below, the **Don't ask again** checkbox, which only comes out when the service launched the video: it is the same as the card's at the edge, but inside the
  video. Ticked, that application goes straight to 3D next time; **unticked, the service asks again**. The change is noted in `serve.conf`
  (`auto = app:mode`) and the answer comes out for a few seconds below the pill;
* a line with the keys: `Ctrl+Shift+ 1 the 3D · 3/4 depth · 5/6 output · F1 hides · Esc leaves`.

These left the pill (v0.78): the **network button** (Samsung's is always used, as it is the one that measures best; the loose keys `1` and `2` still change it,
and `ctl tuning model=PATH`), the **Facetracking** row (it informed, it did not command), the scattered key notices and the hardware's sign. The pill keeps
its square corners (v0.56); the only curves are the track and the ball.

The **frame generation menu** (since 1.69) comes out on touching the right edge of the screen with the mouse: a vertical panel against it, at the height that was
touched, which hides when the mouse leaves it (or is left still on it for 8 s). 0.1 s on the edge is enough, or 0.35 s with another monitor on that side, so that
crossing to it does not count. Over a video it carries the generation, the multiplier and the upscaling; over a game, MAKO's. Hidden, the viewer only keeps a strip
4 points wide on that edge, free at the top and at the bottom: the clicks are still the video's or the game's. A game that locks the mouse lends it with the key
that takes it to the pill; one that only confines it to its window (strategy games, which scroll the map at the edge) loses it on touching the edge:
`borde_fg_juegos = no` in `serve.conf` leaves the edge, over games, for when the mouse has been taken with the key. The FPS box is no longer clicked; below it, in
games, it only says “DLSS” while that depth is in use.

**ShaderBeam's debug view** for videos (since 1.69) is ticked in the column on the left: Effects → *Preview*, over the video, → *Other effects*. In the games' menu
it is where it was.

**ShaderBeam by itself** (since 1.70, the default): the CRT follows the frames that come out, the video's times the generated ones; below 58 a second each frame is
lit several times, and if almost as many come out as the monitor has refreshes the beam steps aside (there is no trail to remove, and the brightness goes back
to the usual one). Turned off, the CRT's Hz and the gamma are set by hand. With a film at 24, generating ×3 (72) or ×4 (96) lights each frame once; with a video of 60
at ×3 or ×4 the screen already gets one frame per refresh.

**Games** (since 1.75): the favourites and the last played at the top, then all of them by letter, with a strip of letters outside the right edge that takes you to each one, and the
hidden ones at the end. On a cover's gear the star (favourite), the effects and the eye (hide) come out. In `serve.conf`: `juegos_favoritos` and `juegos_ocultos`.

**The covers at the front** (since 1.72): after 8 s without touching the panel in Games (only there, never on the other pages) the interface hides and the covers come to the front
until the mouse moves. `caratulas_reposo = no|5…300` (seconds) in `serve.conf`; set at the bottom of Games with the stopwatch and its arrows (wheel or controller left/right, 5 s at a time; “Nunca” at the bottom). On the 3D monitor they tilt with the head if “Follow
the head” is on; on other screens, with `caratulas_camara = si`. Inside a game (since 1.81) only its cover comes out, with “Now playing”. Ctrl+Shift+Space, with no session, opens and closes the settings.

**With frame generation** (since 1.78), a video of 24, 25 or 30 on a monitor at 165 takes the CRT to half of it (82.5 Hz), with one frame generated for each pass of the beam, at its own moment: it does
not tremble. Before, by 2, it went at 96 Hz and the light trembled at 27 Hz. At 165 by hand the beam darkens nothing, which is why it does not flicker.

**The panel's width and order** (since 1.79): the tabs go at the top and the quick options (Depth, HUD, Head, FPS monitor, Version and Language) at the bottom, both rows as wide as the interface. The short lines at its sides make it wider or narrower (double
click on one: the initial width) and the tabs adapt: icons alone, or icon and name. What each tab and each option has comes out with the mouse on it; a new version is always seen. The options are dragged to the order you like. The initial width comes from the size of the screen and
the one you set is that monitor's (`~/.config/spatialhub/panel-ancho`, a line for each monitor); the order goes in `panel-opciones`, and that of the tabs, which are dragged too (since 1.86), in `panel-pestanas`. Deleting those files brings the defaults back. In Settings → Keyboard shortcuts, a shortcut's little cross leaves it without a key (`atajo_… = no`) and the arrow gives it its own back.

**The monitor's Hz with ShaderBeam** (since 1.71): with a whole number of refreshes each time the picture is lit, the light does not tremble. Over a video, if the monitor has a mode of the
same size that gives it, the viewer sets it (a video of 60 or 30, or one of 60 generated ×2: 119.88 Hz on the G90XF) once it has kept its pace for 4 s, and gives the earlier
one back on turning ShaderBeam off, on changing video or on leaving; the screen goes black for a moment at each change. A film at 24 does not come out whole in any of its modes (at
119.88 each frame lasts five refreshes, which do not split into flashes of two): the monitor stays at 165, the CRT goes at half of it (82.5) and each frame is lit three or
four times. With “Movie Mode · 120 Hz” the beam steps aside. It is turned off in Effects → *Other effects* → “Monitor Hz to fit the
video” (`shaderbeam.monitor = no`). Over games and in ShaderHub the monitor is not touched.

The **card at the edge** (bottom right, the one the service puts on seeing a fullscreen video) has looked like the official application's since v0.78: a dark
card with rounded corners with the question “What kind of video are you watching?”, the window's name in small letters, two tiles with their drawing —**Ordinary
video** (a single image: the 2D to 3D converter) and **Split video** (two images side by side)—, the checkbox “Keep the kind of video and don't ask again” and, at
the top right, a `?` that explains the two options on hovering and the cross, which closes without touching anything (what used to be the “flat 2D” tile). Top and
bottom stereo stays only on the command line (`--tb`).

**The player's bar in a split video** (v0.81). With the split video each eye gets one half of the frame, and what the player paints on top across the window
(progress bar, buttons, title) was split in two as well. Now the viewer looks at the frame once every four new frames: in the video's rows the two halves match
(they are the same image, shifted by the relief); where the player painted its bar, they do not. Those rows —at the top and bottom of the screen— are woven in 2D
with the whole frame: the bar comes out in one piece and is clicked where it is seen; the rest stays in 3D. To put it, two analyses that see it within half a second
are needed; to keep it much less is enough, and it is removed 0.6 s after the player hides its controls (v0.82: before, it flickered). Since v0.90, in that strip
**the video goes on** (the left image alone, in 2D, soft and dimmed as behind frosted glass, which the 3D image reaches by fading) and on top go only the player's
**controls**, sharp and where they really are: they are cut out of the frame for being light, standing out from their surroundings and not being repeated in the
other half. Before, the video's two halves were seen behind the bar, one next to the other. And the strip no longer stays on with videos of a lot of relief: the
detector matches the two halves up to 12 % of the width (before, 3 %, and a very near object was taken for a bar). `barra_2d = entera` in `serve.conf` goes back to
the earlier strip (in case some control of a player were missing) and `barra_2d = no` turns it off altogether. To try the detector with captures: `spatialhub
barra-detect [--rows] FRAME.png …`. With a split video open, `spatialhub ctl player-bar save [N]` asks the viewer to leave N small copies of the frame (518 × 518) in
`~/.local/state/odysseyvk/barra/`, to refine the detector with the real player; the log also carries a report every 20 s (`[barra] 20 s: …`).

**When the split video looks double** (v0.83). In a split video the distance between the image and its ghost is the one the video itself puts between its two images
at that depth. This panel's converter never separates more than some 4 mm; a split video may bring much more (measured by Rodolfo: 2–3 mm in the ordinary, almost 4
cm in very near objects), and no calibration fixes that: 4 cm at a distance of 67 cm are 3.4°, which do not fuse. For those videos there is the third split video
button, which since v0.84 goes smoothed from the factory: the viewer keeps the left image, stretched to the whole width, and the relief is put by the converter of
ordinary video, inside the panel's budget. The video's own relief is lost (the one the network estimates stays); with the 3D off a real 2D is seen instead of the two
halves. In `serve.conf` it is stored as `auto = app:suave`. Every 20 s the log says how far apart the video's images are: `[relieve] el video dividido separa sus dos
imagenes: lo normal +2,1 mm · lo mas cercano +38,0 mm · lo mas lejano -3,2 mm`.

What is a matter of calibration is **how much** that ghost is seen: the part of one eye's image that slips into the other (crosstalk). From the factory the shader
subtracts 1.29 % of the other image over the whole screen; since v0.83 that number is moved live with `spatialhub ctl tuning crosstalk_base=0,03` (0 … 0.25) and
left fixed with `crosstalk_base = 0,03` in `serve.conf`. (`crosstalk`, the usual key, only weighs towards the screen's edges: at the centre it is worth zero.)

**Trying the viewer without opening any window** (v0.82): `tools/prueba-aparte.sh` runs `spatialhub test` inside a separate compositor without output (gamescope in
*headless* mode), with its own state folder and a copy of the settings (`-e FOLDER` keeps them). Nothing appears on the desktop nor is an open 3D session touched, so the weave can be measured (dump, `ODYSSEY_GOLPE`,
`ODYSSEYVK_FUENTE_PNG`) while watching a video.

To look at the interface without the panel: `ODYSSEYVK_HUD_PNG=/path/output.png spatialhub ctl hud --w 3840 --h 2160 [--legacy]` leaves it painted in a file with a
transparent background (the same CPU painting the card uses), besides measuring that each label fits in its box. `ODYSSEYVK_HUD_RATON=x,y` leaves the pointer at a
point, `ODYSSEYVK_HUD_RECORDAR=0|1|2` removes, ticks or unticks the checkbox.

The pill is computed in a virtual canvas 1080 px high and scaled with the panel's height, so it keeps the official application's proportions at 3840x2160. It is
turned off by starting with `--no-hud`, or at any moment with `Ctrl+Shift+F1` (`spatialhub ctl pill off` if another window kept the keyboard). The fine
alignment keys (`3`, `F`, arrows, `PgUp`…) go on working the same.

### Tracking without the monitor's camera: any webcam as a fallback (since v0.31)

The good camera is **the monitor's own stereo infrared one** (`3D Stereo Webcam`, `04e8:20d7`): it comes calibrated from the factory, gives two views of the same and
from there comes the eyes' position with an error of few millimetres. If that camera does not appear or is busy, the viewer **uses the first webcam it finds** (an HP
320 FHD, for example) and measures the head by the size of the face in the frame:

* estimated focal length `f = (0.5·width) / tan(0.5·field)` with the horizontal field the webcam announces (`--track-fov`, `campo =` in `serve.conf`);
* distance `z = f · face / facewidth`, with `face = 150 mm` from ear to ear (`--track-face`, `cara =`);
* `x` and `y` come from the centre of the face's box, in centimetres of the panel.

It is approximate: if someone measures half the face, the distance comes out twice as far, and from there the error in `x`. Even so it still serves to move the relief
with the head. The tracking is **not offered to be turned on or off**: the pill's `Facetracking` row says which camera feeds it (`3D Studio` the monitor's built-in
one, `fallback` a separate webcam). The behaviour can be forced with `--track-mono yes|no|auto` (`auto` = look at which camera it is: if the name says “stereo”/“3D” or
the mode is 2× high, the calibrated way is tried; otherwise, the face's).

To check it without sitting in front:

```
spatialhub ctl track --mono-simulated              # the sums, without a camera: it has to say "la cuenta cuadra"
spatialhub ctl track --dev /dev/video0 --seconds 8  # live: face yes · panel x y z in cm
spatialhub ctl track --photo frame.jpg --dump annotated.jpg   # a stored frame, without touching the camera
spatialhub ctl track --seconds 5 --dump-raw /tmp/ab     # dumps raw frame + annotated + A/B
spatialhub ctl track --seconds 20 --record DIR              # records the camera as it is (DIR already created)
spatialhub ctl track --repeat DIR --csv pose.csv [--fine no]   # the same recording through the tracking, without a camera
```

Since v0.74 the distance does not come from subtracting the eyes YuNet gives in each view (a slow bias of ±4 cm, measured), but from comparing the image of the eyes'
strip between the two views, and the middle point of the eyes is followed with a template. `rastreo_fino = no` in `serve.conf` goes back to the earlier one, and
`tools/mide_rastreo.py` compares both on a recording.

And the **loose camera, without tracking**, which is what the settings window's Preview checkbox raises when there is no open 3D session (v0.58):

```
spatialhub ctl camera-preview --dev /dev/video0 --fps 8 --seconds 60   # what the checkbox raises
```

It opens the camera in the mode that suits it best (MJPG before YUYV, and nothing above 1920x1200), keeps the raw frame in `~/.local/state/odysseyvk/camara.jpg` eight
times per second and **gives the camera up**: if a session that wants it appears in `estado` (`camara_pedida = si`), it lets it go and leaves with **code 3**; if its
standard input is closed —the window that raised it was closed— it leaves too, and if the camera sends no frame in two seconds it says so and leaves with code 1. It
leaves by itself when `--seconds` runs out. The monitor's camera (`04e8:20d7`) does not admit two open processes, so this is never used at the same time as the
viewer's tracking: what the window does is turn the child off as soon as the viewer claims the camera.

The live probe closes with the account of why the pose did not come out, which are three different things:

```
careos       sin cara 512, cara descartada por los ojos 3, geometria rechazada 7 (a las 41 las saco el reintento con CLAHE)
```

(no face; face discarded because of the eyes; geometry rejected; and how many the retry with CLAHE got out.)

The detection recipe is the Mac client's: the view goes into YuNet with **letterbox** (proportion kept, padding 114) instead of squashed, face threshold **0.5**, and if
the first pass sees nobody it is **retried with CLAHE** (`clipLimit 40`, `tile 8x8`) —it is turned off with `--enhance no`, it is only paid on frames without a face—. The
triangulation admits up to **10 px** of reprojection error (before, 3 px; the Mac one admits 40). Sitting in front, the 8 s probe with the monitor's camera gives **465
valid poses of 467 frames**, with 0.5-2.1 px of reprojection error and 3.6-4.6 ms of YuNet per frame. Two things to know: the frame arrives as **two 640x480 views side
by side**, and they have to be cropped with `clone()` (a region of a frame 1280 wide is not contiguous: copying it to flat bytes without cloning mixes the two views and
the detector sees nothing); and the **first frame** after turning the streaming on arrives burnt by the automatic exposure (57.5 % of pixels above 250), which settles
towards frame 30, some half a second.

If instead you want the calibrated way with the monitor's camera, `--track-mono no` (it requires the calibration: `spatialhub ctl calib`).

### Subtitles do not slide: signs resting on the screen (since v0.32)

The symptom: with the tracking on, subtitles and any text go from side to side on moving the head, whereas on Windows they stay still. It is not a fault of the tracking. A
**flat** area of the weave never moves, because the two views come out identical and the weave does not depend on the eye (it is the proof written in
`shaders/weave.frag`: with zero disparity the output changes neither with the phase nor with the crosstalk). What slides is what the converter brought outwards, and a
depth network takes a letter's edge for real relief, so the text ends up floating a couple of millimetres in front of the panel. Once it floats, the weave's window takes
it from one side to the other: with 15 cm of head and 2 cm of relief the travel is ~30 panel points, some 5 mm. The Windows viewer and the Odyssey 3D Hub put the text on
the panel's plane, and that is why it does not come unstuck there.

What the viewer does now: each time the network gives the map, `anclarTexto()` (`src/depth.cpp`) looks at the **same photo** that generated it, looks for the areas that
are a sign and takes their value to the map's own rest plane. There the left/right shift is worth zero, the two views come out the same and the sign is welded to the glass;
the rest of the relief stays where the network put it.

How it recognises a sign without reading it: a grid of 8×8 points (≈65×65), and per cell it measures the contrast, the share of pixels with an edge, the share without one,
the fineness of the detail (a letter's stroke leaves a fine, antialiased Laplacian) and the share of stroke area; and above all the **averages of the neighbourhood**, which
is where it is seen whether the detail is loose over a clear background (letters) or fills everything (a fabric, a thicket, gravel): measuring cell by cell both things are
identical. In the bottom strip (subtitles) and in the top one (tickers and clocks) the thresholds are lowered. In the test photos: a white subtitle over a plain background
10 % of the grid, both lines whole; a white ticker over a red band 2.9 %; thicket with fine detail, thicket with coarse detail and plain background, 0 % in all three, so
that texture keeps its relief.

It is tried live with the `R` key: the viewer prints `[rotulos] apoyados en la pantalla: 10,0% del mapa 518 x 518` and, on letting them go, `[rotulos] sueltos: cada rotulo
con la profundidad que le dio la red`. If on watching a film the text looks sunk or the relief of an area with a lot of letters is cut, let it go with `R`.

To adjust the thresholds without sitting in front of the panel (with a photo from `--volcado`, or any):

```
spatialhub text-detect photo.ppm                                  # what it believes is text, in ASCII
spatialhub text-detect photo.ppm --map map.pgm --plane 0.45      # and how the map is left
ODYSSEYVK_TEXTO_CONTRASTE=45 ODYSSEYVK_TEXTO_FINO=0.20 spatialhub text-detect photo.ppm
```

With `--map` it writes `mapa-apoyado.pgm` and says how many points it moved and how much; without it, it only prints the grid, row by row. The resting costs some 15 ms in the
network's thread, so it does not cut the video.

### The mouse goes through the viewer (since v0.22)

The viewer's window covers the whole screen, but **it does not keep the mouse**: it declares the pill (and the notice, if it is on) as its input region, so the clicks and the
wheel that fall outside those boxes go through the viewer and reach the window behind. One can pause the video, move the progress bar or handle the browser without taking the
3D off. The service's notice card does the same: only its box can be clicked and the rest of the canvas lets the mouse through.

Two details:

* while a slider is being dragged the viewer does keep the whole mouse, so that the drag does not stop halfway through the box;
* the keyboard stays with the active window. A click on the video takes the focus, and from there the fine keys (`3`, `F`, arrows, `9`/`0`…) command the browser until the pill
  is clicked, which gives the command back to the viewer. `Tab` and `ESC` are still the session's clean exit.

With `--no-mouse-passthrough` the window keeps all the clicks again, which was the behaviour up to v0.21. On X11 there are no input regions: the viewer keeps the clicks and says so
(`[raton] el compositor no dio wl_compositor: el visor seguira tragando los clics`).

### The pill always comes back (`PB` key, since v0.23)

* **`PB`** (the Pause/Break key): the pill in sight even if it was hidden, the window given back if the window manager minimised it, and the focus asked for the viewer.
* **A corner that can always be clicked.** With the pill hidden the input region was left empty, so the pointer had no way of calling it back. Now the right tip of its usual
  place is left (170 × 84 px of window) and as soon as the pointer enters there the pill reappears by itself (`[pastilla] el puntero llego al rincon de arriba a la derecha: la
  pastilla vuelve`).
* **The service watches the window.** If there is an open session and its window appears minimised without `Tab` having handed it over, the service orders the compositor to give
  it back (`[ventana] el gestor minimizo el visor: lo devolvemos`). The viewer announces its voluntary minimisings by writing `~/.local/state/odysseyvk/entregada` with its process
  number —as long as that process lives, the service leaves the window hidden for as long as you want—. This is what cuts the case of “the image vanished and the monitor was left
  in a 3D mesh”: the weave comes back, or one leaves with `ESC` and everything is restored.

If the video has the focus, `PB` does not reach the viewer (the active window keeps the keyboard). For the key to work from any window, bind a global shortcut: **System Settings →
Keyboard shortcuts → Add new… → custom action**, with the command `/usr/local/bin/spatialhub ctl show-viewer` and pressing `Pause` as the trigger. This KWin protocol brings no order to
activate windows, so the window comes back in sight but without the focus; a click on the pill gives the command back to the viewer. From the console it is tried with `spatialhub ctl
show-viewer`, and one can play with any window's state in `ctl window [minimize|unminimize|above|below|free|output DP-4] --uuid …`.

### The viewer comes back in front of the video and without broken graphics (since v0.24)

Giving the window back in sight was not enough: KWin left it **behind the video** and shrunk, with the weave full of loose pieces. They are two different things, and each has its fix.

* **Behind the video.** In Plasma's window protocol the request “bring to front” does not exist, and on removing the minimised state KWin does not activate the window: it comes back
  with the order it had and the video —active and fullscreen— is left on top. Since v0.24 the service also asks for `KeepAbove` and reasserts it every 5 s if the compositor loses it.
  Measured with `ctl stacking`: the compositor's list goes from bottom to top, and with `Encima` the window jumps to the last place.
* **The broken graphics.** On Wayland GLFW does not find out that the window was minimised, so the viewer went on presenting frames against a swapchain without a surface; on coming
  back, the window was shrunk and on another output (in the log: 3840×2160 → 2560×1440 → 2015×869) and the weave was no longer pixel to pixel. The service writes
  `~/.local/state/odysseyvk/ventana` with `oculta`/`visible` and its clock; with `oculta` the viewer **stops drawing**, and on coming back it asks for fullscreen on its output,
  remakes the swapchain and rearms the capture. The panel is only given back to 2D if the service stopped writing the mark (hub down); as long as the service breathes, the window
  comes back by itself and the monitor does not flicker 3D→2D→3D.
* **The output is asked for too.** `ctl show-viewer` and the service send the viewer's window to the panel's output (`send_to_output`, with the names and the logical positions
  `zxdg_output_v1` gives) and watch the video's window: if it loses fullscreen or leaves that output's rectangle, they give it back (`[ventana] el video (…) lo devolvemos a pantalla
  completa en DP-4`).

* **And without being left without a video (since v0.25).** On rearming the capture the flag “PipeWire stream already connected” stayed on, so the new stream was never created: the
  pill came back but with the last frame frozen, and the retries were no use. Now `stop()` clears that flag and the previous node's name/serial. Measured: with the viewer stuck, `ctl
  capture-rate --uuid <video>` still measured **65.6 frames per second** on that window —the compositor did repaint—, and after the fix the viewer's count went on rising (797 → 968 → 1217 →
  1366) through three minimisings in a row, without a single notice of a cut.

To see what the compositor sees, without guessing: `ctl outputs` (names and logical rectangles) and `ctl stacking` (the order from above and below).


## A service that starts with the session

`install.sh` enables a **systemd user** unit that comes up with the graphical session and stays waiting (without a window, without consuming GPU):

```sh
systemctl --user status odysseyvk-serve      # it has to say "active (running)"
journalctl --user -u odysseyvk-serve -f      # see what it does live
systemctl --user stop odysseyvk-serve        # pause it
systemctl --user edit odysseyvk-serve        # change it if needed
```

What it does: it listens to KWin's `org_kde_plasma_window_management`; when a window goes **fullscreen** it draws in the corner a **card of its own** (the viewer's same interface) with
two tiles (ordinary video and split video; see “The interface”). It goes in an `overlay` layer of `zwlr_layer_shell_v1`, so **it is seen on top of the fullscreen video**, which KDE's
notifications do not manage (KWin draws them behind, and with “Do not disturb” they do not even appear). If the compositor does not expose that protocol it goes back to KDE's notice. On
pressing a button it launches `spatialhub capture3d --uuid …`, which sets lens + scaler + the panel's mode and weaves in 3D the frame the compositor itself captures (KWin's **DMA-BUF** →
Vulkan image, without a CPU copy). The **flat 2D** button **launches nothing**: it leaves the video as it is (without lens, without scaler and without changing the panel's mode) and, if
there was an open 3D session, closes it giving the panel back to its normal mode. Leaving the video is the normal way of turning the session off: if the video's window closes, is
minimised or is no longer fullscreen, the service tells the viewer to leave through the front door —it gives the panel back to its normal mode, turns off the lens and the scaler— and the
pill is no longer left behind the active window; it takes some three seconds. On changing the monitor's mode KWin leaves the video's window with the size it had in 2D —it is small inside
the canvas and the weave looks wrong—, so the service gives it back as soon as the session starts (in the log: `[ventana] el cambio de modo dejó al video sin cubrir el lienzo … lo
reacomodamos`). While the session lasts the service also leaves the video's window **below** the viewer: KWin brings to the front the fullscreen window that gets the focus, so a click on
YouTube's time bar put the video back on top of the weave and the screen was seen in 2D again (`ctl stacking` checks it: the viewer above, the video below). On ending the session it
takes that mark off and the video goes back to its place. If the viewer dies suddenly (or the service is stopped), the service recovers the panel with the copy that was kept.

It is configured in `~/.config/spatialhub/serve.conf`: `ignore` (applications that are never offered; our own window always goes in the list, with the new name and with the old one, so
that the watcher does not offer 3D to itself), `espera` (seconds the card stays), `modo` (`ask`, `sbs`, `tb`, `flat`, `conv`), `red` (which GPU the converter's network runs on), `cada`
(every how many frames the depth is computed), `rastreo` (`si` so that the monitor's IR camera follows your eyes and the weave is recomputed; `no` for the factory nominal position) and
`suavizado` (`0,35`: how much that following is damped; smaller answers sooner and moves more; since v0.60 it only counts with the One-Euro off, see below). For the camera: `camara`
(`/dev/video0`, empty = choose the best one), `mono` (`auto`, `si`, `no`; below), `campo` (the webcam's horizontal field in degrees, 65 by default) and `cara` (width of the face from ear
to ear in millimetres, 150 by default); for the converter also `texto` (`no` leaves the signs with the depth the network gives them instead of resting them on the screen). The two depth
networks are chosen with `modelo` (button **1**, Samsung's: any `.onnx` called `mde_*` or `disp_*`) and `nuestra` (button **2**, ours: `depth_anything_v2_small.onnx`); in the viewer one
goes from one to the other with the loose keys `1` and `2` without closing anything (the pill's button went in v0.78), and the choice is kept in `~/.config/spatialhub/red-elegida`,
although **on starting it always goes back to Samsung's** (since v0.34): the file remembers your last change, but the start begins with 1.

And for the weave, four more keys (since v0.40), which are the same that is moved live with the keys but is kept for every session: `fase` (cycles, keys `←` `→`), `paso` (multiplier of
the lens pitch, keys `PgUp` `PgDn`; `1,004` is +0.4 %), `filtro` (the filter's slope, keys `,` `.`; without this key the factory one is used, 10) and `calib` (a folder with **this** panel's
`3DStackCorrection_A/B.png`). Besides, `volcado = /tmp/chk` makes each session keep `/tmp/chk-trama-vulkan.png`, `/tmp/chk-trama-con-mapa.png`, `/tmp/chk-trama-sin-releve.png`,
`/tmp/chk-profundidad.pgm` and `/tmp/chk-chico.ppm` without closing, which is how the stripes above are measured.

And six to measure without rebuilding (the first four since v0.41), because no key reaches them: `relieve` (scale of the relief; `0` leaves the image **completely flat**, which `3D Output =
0` does not do because 4 px of separation between the eyes are left there), `temblor` (pixels of the shift's tremble, 0.25 from the factory; `0` turns it off to see the little lines without
disguise), `canto` (width of the edge's bridge, 0.004 from the factory; raising it leaves the borders without bites but takes relief from them) and `fase_temblor` (tremble of the weave's own
phase, in cycles; `0,1` lowers some five times the harmonics at 4.3 and 8.2 px and hardly touches the 3D). These four are applied on restarting the service, not live.

The other two are `rampa_x` and `rampa_y` (since v0.42): they tighten or loosen the **pitch of the grid we write**, in carrier cycles per panel pixel. They serve to match our pitch with that of
this unit's lens: measured on the written frame, ours came out 0.6 % longer (2.2358 px against the 2.2217 px Windows writes), and two weaves whose pitches differ by 0.6 % beat at 353 panel px, that
is **55 mm**: those are the thick vertical stripes. With `rampa_x = -0,00283` it is nailed (2.2219 px = 0.34529 mm) without touching the slant or the colour. **It is not the same as `paso`**: `paso`
scales the whole lens's ramp, and the offsets between the red, green and blue channels are inside that ramp, so it displaces the colour and loosens the slant; that is why `paso` stays at 1.
`tools/paso_rejilla.py` measures the written pitch and proposes the ramp's value, and on starting the service prints the weave numbers it loaded.

The last two (v0.45) are `fondo` and `frente`: **how much the relief is stretched on each side of the rest plane**. `fondo = 1,4` sets the background back 40 % more without moving the foreground;
`frente = 1,3` brings nearer what is already out of the screen. Both at `1` (or without writing the line) is the earlier behaviour, pixel by pixel. It is the key to “send something to the front or
to the back” that did not exist before: the relief only had one scale for the whole image. In the Windows converter this comes from inside, in the bands of its decrypted configuration
(`near_diff_scale −0,5`, `far_diff_scale 1,0`, `far_diff_popup −1,0` in `scene_dspr`, and the signs `dspr_scale(−)` / `dspr_scale(+)` in `camera`); here we expose it loose because it does not
appear in the Windows Hub. The scaling is applied **before** Samsung's limits per eye (+12.67 points outwards and 9.98 inwards over 3840), so however much it is raised we do not leave the budget
its program considers healthy. Live they are adjusted with `j`/`k` and `u`/`i`; written down, they are left to compare a whole afternoon without touching keys.

And in v0.46, each layer's **push**: `empuje_fondo` and `empuje_frente`, in panel points (positive = outwards from the screen). Stretching the scale only moves what already has relief, so an almost
flat object does not notice; the push gives a fixed shift to the whole band and lets it be taken to a given plane even if the rest plane is elsewhere — which is exactly what is needed to put
subtitles, banners and windows in front of the video, or to sink a whole shot's background. In the Windows config that is `far_diff_popup −1,0` in `scene_dspr` and `depth_offset 0,0` in `degraph`'s
`overlay` layer. It is interpolated over a soft zone of 1.5 points around the rest plane, so an object that crosses it does not break; and it goes through the limits per eye again, which still rule.
Keys `h`/`l` (background) and `y`/`o` (front), in steps of 0.5, limit ±12 points.

And in v0.48, **`planos`**: the hardness with which the converter closes the map into **two flat sheets** instead of leaving it continuous (`0` … `1`; without writing the line, or `0`, it is the usual
behaviour, pixel by pixel). `0,3` is the soft one: the two layers are hinted without cutting the edges, and in sports, series with blur and any stained map it looks much cleaner than the continuous
one; `1` are two perfectly flat sheets. The frame itself gives the place of the cut and it is followed over time, so no threshold has to be refined; raising or lowering the hardness (`g`/`v`) is
enough. It is written like the rest of the config's numbers, with a comma or a point (`planos = 0,3`), and live it is the same with `g`/`v`.

And in v0.51, **`devolver_fullscreen`**: `si` (so) or `no`. With `si`, when the 3D session closed **because the video left** —the video's window left fullscreen, or the browser said “Stopped” / “no
player” over MPRIS— fullscreen is taken away from **that browser window**, so that the desktop is not left taken by a fullscreen page with nothing to see. Mind the order: at the moment we close the
session the window **already is** at its normal size (that is why we close it) and **a second later** the page sets it again —measured with Firefox and with mpv—, so the watcher stays looking **for up
to 20 seconds** to see whether it is set again; if it is, it is taken away, with pauses of 1.2 s and a **limit of 3 attempts**. If even so the page insists, it is noted **only once** in the log and the
browser is left in peace. **During a session nothing is touched**, nor when the session was closed by choice (`flat 2D`, `Tab`, `ESC`): there the video goes on playing and the fullscreen is yours. It is
valid for any browser that goes fullscreen (Firefox, Chrome, Zen, Brave, mpv).

And in v0.50, **`muestras`**: how many **intermediate samples** are put between the two sheets (`0` … `3`; without writing the line, or `0`, it is v0.48's continuous ramp). With `muestras = 1` the
frame's centre has its own level, nailed halfway between the background and the foreground, with a plateau: the middle portion looks **solid** instead of a gradient, and going between levels is still
smooth so that the edge is not cut. With `2` or `3` there are two or three intermediate levels. Live it is tried at once with `n` (add) and `x` (remove), and it is combined with the hardness: with
`planos = 0,3` the plateau is only hinted, with `planos = 0,6` or more it stands. It is written with a comma or a point, like the rest of the numbers (`muestras = 1`).

And in v0.49, **`video_parado`**: how many seconds the browser has to say “Stopped” for the weave to be removed (seconds; `4` without writing the line, `0` turns it off). It is the way out of a YouTube
video: fullscreen is held by **the page**, not by the video, so on leaving the video Firefox's window stays fullscreen and there is no way of finding out through the window that there is nothing left to
weave. Firefox (and Chrome, Zen, Brave) publish the video's state over MPRIS, and that is enough: “Stopped” for some seconds, or the player disappearing from the bus, close the session through the front
door. **“Paused” closes nothing**, because a pause is a pause and there the weave goes on being seen. The watcher only listens to the browser's own player, so a stopped music player does not turn the
session off.

**The place of the outputs is taken care of too** (v0.49). `Panel` reads the `Geometry:` kscreen reports and, if on setting the panel to scale 1 its logical area grows over the monitor next to it, that
monitor **is moved in the same atomic order** as the mode change and given back on leaving (`[panel] DP-7 pasa a 3840,624` / `[panel] DP-7 devuelta a 2560,624`). Without this the panel's right area was
seen duplicated on the two screens and KWin changed the size of the video's window in the middle of the session. `ctl panel status` prints each output's place and `ctl panel apply --dry` prints the full
command, positions included. If you want nothing to be moved: `--no-layout` in the viewer or `ODYSSEYVK_LAYOUT=0`. On this computer the panel was already left **at scale 1 for good** and the other
monitor on the right, so in a normal session nothing changes.

**Since v0.76 the 3D does not change the panel's scale.** Before, it took it to scale 1 and gave it back on leaving; KWin keeps how each window was in each screen configuration and sets it again on going
back to it, so on entering it took the video out of fullscreen and on leaving it put it back. There was no need: with the desktop at 1.5 the viewer's window measures 2560×1440 logical and its canvas is
the panel's 3840×2160 points, and the video's window reaches 3840×2160 all the same. `escala_3d = 1` in `serve.conf` goes back to the earlier way, in case the weave did not come out point to point with the
desktop's scale.

**The correction maps are from the factory, per unit.** Each G90XF has its own, written on its assembly line, and from outside they are identical (480×270, a greyscale PNG). Measuring
two units', map A's correlation is 0.39. The viewer looks for yours first, in `~/.config/spatialhub/calib`, and if they are not there it uses the default ones, those of the unit the program is made with. The
output says where they came from (`the default ones`) and what they are like:

```
[correccion] from ~/.config/spatialhub/calib/3DStackCorrection_A.png and …B.png
[correccion] mapas 480x270 y 480x270
[correccion] mapa A: 0..255 media 23,5
[correccion] mapa B: 117..136 media 127,2
```

Samsung's program for Windows leaves yours in `C:\ProgramData\Simulated Reality\Devices\SERIAL\`: copy the two `3DStackCorrection_*.png` to `~/.config/spatialhub/calib/`. If the default ones are missing too, the weave goes with flat
ones, set at the factory average (A 27, B 128). MEASURED with the two units that are known, the phase error the flat ones leave is 0.028 and 0.032 cycles on average (p95 0.094 and 0.082); what the other
unit's maps leave, 0.037 (0.087). With A at 0, which is what was used before when they were missing, it was 0.086 and 0.118.

**Button 1 with the graphics card short of memory** (fixed in v0.33): Samsung's network **only** starts on the graphics card. Asking for it on the CPU does not get to create the session —measured on 24 Nov
with `mde_large.onnx`: more than **4 minutes** burning CPU without ending, and in the viewer it ended in `SIGABRT`—, so pressing `1` with the VRAM full killed the viewer and left the panel in 3D without a
video. Now, if no card has 1550 MB free (1100 MB the network asks for + 450 of cushion), Samsung's network is rejected with a clear notice and **the previous network goes on working**; on starting, if the
network asked for does not open ours is tried, which does go on the CPU (1 s to open and 190 ms per map). To experiment: `ODYSSEYVK_GPU=-1` forces the CPU and `ODYSSEYVK_GPU=1` forces the second card.

If the card's checkbox is ticked and a button pressed, a line `auto = app:mode` is kept in that file and from then on that application goes straight through without asking. It is undone **from inside the
video**, unticking “Don't ask again” on the pill (v0.78), or deleting that line by hand. `conv` is ordinary video turned to 3D: with `auto = zen:conv` the browser goes straight into conversion. If the card
does not appear:

1. `systemctl --user is-active odysseyvk-serve` → it has to be `active`;
2. the window has to be **really fullscreen** (not maximised) and its `app_id` must not be in `ignore` (players under XWayland appear as `xwayland` and are ignored by default: take them off the list if you
   want to use them);
3. in `journalctl`, `[serve] tarjeta puesta por <app_id> | <title>` and then `[serve] tarjeta -> <mode>` have to appear; to try the card without any video: `spatialhub ctl overlay --seconds 8` (it accepts
   `--dump CARD.png` to dump it to a file).

If during a session **the image freezes**, the viewer says so in the log and that lets one know whose fault it is:

* `[captura] N s sin fotogramas nuevos del compositor (flujo: streaming)` + the window in a good state → the browser/player stopped painting (it usually happens with online videos: press play again);
* `(flujo: paused …)` or `el compositor cerró el flujo` → the capture was cut; the viewer retries the stream by itself up to four times;
* `la ventana del video cerro` → the session closes and the panel goes back to 2D.

Since 1.48, over a game that gives its depth, the capture is nudged as soon as the image stops with the game drawing (`[captura] the image stopped with the game drawing`).

To look at the stream without opening anything on top: `spatialhub ctl capture-rate --uuid <id> --seconds 10` prints how many frames the compositor sends each second (an ordinary video gives 24-25).

> KWin 6.8 only exposes KDE's own portal (`zkde_screencast_unstable_v1`, version 6). It is what the port uses; there is no Wlr-Fragment-Capture nor ext-image-copy-capture in this compositor.

## Limitations and differences with macdissey-3d

* Capturing **another application** is only possible through KDE's capture portal (`zkde_screencast_unstable_v1` + PipeWire), which is unstable between Plasma versions: if KWin changes the interface, `serve`
  stops seeing the frames (`journalctl --user -u odysseyvk-serve` says so). `spatialhub play` goes through the same capture since 2.8.5: it opens mpv and the service captures its window.
* The **eye tracking is active** if `serve.conf` says `rastreo = si` (the hub says so on starting: `rastreo activo (la camara IR sigue los ojos)`). The overlay's pill has said it since v0.54 without offering
  anything to click: the word `Facetracking` and next to it the two little pills `3D Studio` and `fallback`; the one feeding the tracking is tinted and with a dot, the other in grey. `3D Studio` is the
  monitor's built-in camera (USB `04e8:20d7`, “3D Stereo WebCam”: two views in a 1280x480 MJPG frame @ 60, the distance comes from the two views); `fallback` is the separate webcam, which measures the distance
  by the width of the face. Below, the note with the mode and whether there is a face. **There is no button or key to turn it off** (the `Rastreo` button and the `T` key were removed): if `serve.conf` says
  `rastreo = si` and the camera opens, the camera rules; if it does not open, the row says so and the weave goes with the factory pose. Without it, the weave is computed for the nominal eye position (the
  G90XF's factory values), the same as the X11 port's “static” mode, and that is why the sweet spot is the normal working position. Moving the head horizontally gives a phase change you can follow with
  `←`/`→`. The tracking is implemented (`--track`, `ctl track`: IR camera + YuNet + triangulation with the factory calibration `SR+CALCAM` reads), but it needs two things from the camera:
  * **the calibration on disk**. It is got from the monitor itself with `spatialhub ctl calib`, once (it talks to `/dev/ttyACM0`, it does not touch the screen), and stays in `~/.config/spatialhub/calib`:
    `SR+CALCAM.bin` and `SR+CALET.bin`, the ones the tracking uses, and `SR+CAL3D.bin` and `chip.bin`. They are **from the factory, per unit**; whoever does not read them goes with the default
    ones, those of the unit the program is made with (the log says so: `[calib] the camera's default calibration…`). How far off the tracking is with another unit's is not measured: only one unit's are known.
    They are looked for, both in the same folder, in `~/.config/spatialhub/calib`, `~/.config/odyssey3d/calib`, `~/calib` (where they stayed if `ctl calib` was run from the home folder, until 1.62) and the
    default ones. If there are none, the camera is not opened, the weave goes with the factory position and the pill, the panel's “Camera” row, `spatialhub doctor` and the log say so. `doctor` warns if yours
    were read from another monitor.
  * that its UVC controls answer: if `ctl camera` fails with `VIDIOC_S_FMT ... Input/output error`, in `dmesg` you will see `Failed to set UVC probe control : -110`: the camera's streaming interface stopped
    answering the UVC controls. It usually starts with a USB suspend (the kernel suspends it after 2 s and the resume does not arrive behind the hubs of the monitor's cable), which is why the rule
    `udev/70-odysseyvk.rules` sets `power/control=on` on the camera and on the lens. `spatialhub doctor` and `ctl camera` say the state (`control=... estado=...`). Since v0.44 the tracking thread **reopens the
    device by itself** if frames stop arriving for 3 s, and lets the stream go if it cannot start (a stream set up and without a reader is what leaves the `S_FMT` hung for the next session). We never send a USB
    bus reset, because that leaves the camera really dead:
  * once the camera no longer enumerates (`device descriptor read/64, error -110`) there is no software reset that raises it: the monitor has to be **turned off and on** (or its USB-B unplugged). On turning it on
    the lens's authentication is lost, which the program does again by itself.
* On Windows the loop is closed by Samsung's software at another pace: the IR cameras at 60-90 fps and its tracker publishing poses at up to 240 Hz, with the interlacing **15.6 ms ahead** to make up for the camera's
  20.7 ms of delay (`configs/leiasr/tracker-ft_user.ini` in the analysis of that installation). Here the tracking goes at some tens of Hz with a median of 3 + a **One-Euro** filter (v0.60: minimum cutoff 0.6 Hz, β
  0.01; `ODYSSEYVK_EURO=0` goes back to `--track-smoothing`'s moving average, `ODYSSEYVK_EURO="0,6;0,01"` changes both) and without anticipating anything, so the adjustment is noticed later. The One-Euro was chosen
  with `tools/prueba_euro.cpp`: at 60 cm the weave's phase trembles 0.015 cycles at the centre and 0.033 at the edge (before, 0.034 and 0.066), against a margin of ±0.04 before the red or the blue subpixel slips
  into the eye that is not its own.
* 2D→3D converter, `serve.conf`'s keys for the depth (v0.64–v0.68; each has its variable `ODYSSEYVK_…` and its entry in `CAMBIOS.md`): `relieve` (scale of the gain; 1.2 ≈ the Hub), `saliencia = si|no` (choosing the
  subject like the Hub; `si` by default), `pivote` (0–0.9: how much the subject comes out of the screen; 0 = on the screen), `relieve_local` (enhancement of the relief inside objects; it yields little), `paralaje`
  (gain of the parallax on moving the head; 0 = off, negative = inverted; over a video, since 1.50, `paralaje_video` in percent, the slider in the relief menu; in the OEM mode, since 1.56, `paralaje_oem`, 150, and `alcance_margen_oem`, 15; over a game in the other modes, since 1.58, `paralaje_juego`, 150, and `alcance_margen_juego`, 15; since 1.68 the strength in Auto, `relieve_fuerza` and `relieve_fuerza_juego`, 100, from 60 to 150, which the relief menu's presets set), `alcance_margen` (since 1.50: how much more reach videos
  have, in percent, 0 to 50; 15 from the factory), `detalle` (enhancement of the subject's sharpness; 0.4 from the factory), `foco_iir` (how long the plane takes to follow the subject). To
  measure loose photos: `spatialhub depthmap PHOTOS… --separate`.
* 2D→3D converter: since v0.89 the **fine edges** go (see above); what follows is valid for `cantos = viejo`. Since v0.62 the map is enlarged **guided by the image** (Windows' `jbu`) instead of with the cubic, so that
  the edges do not come out as a comb. `ODYSSEYVK_JBU=0` goes back to the earlier way; `ODYSSEYVK_JBU_COLOR` (0.06) changes how alike the colour has to be. To try it without a video: `ODYSSEYVK_FUENTE_PNG=frame.png
  spatialhub test ... --fixed-map map.pgm --dump output` (see CAMBIOS v0.62). When the camera works again the real pace is measured (`cameraFps`, `latencyMs`) and adjusted.
* The panel has to be at **scale 1 and normal rotation** during the 3D (the weave needs pixel to pixel); the program changes it and gives it back. If your desktop uses scale 1.5, on leaving it will go back to 1.5.
  (Since v0.76, see above, the desktop's scale is left as it is.)
* Plasma 6's `kscreen-doctor` does not expose VRR: if you have it on, turn it off in Settings → Display before the 3D (interlacing with a variable rate produces bands).
* **The legacy mode (v0.57) only exists on the Vulkan path.** With `--gl` the `--legacy` flag is accepted and does nothing; the window's *Advanced editing* sheet is not turned off there either, because the OpenGL
  viewer does not write `legado` in `estado`. It is left pending, as are the **16 stereo formats** the reference client uses (here we go on with side by side, top and bottom and flat 2D) and the exact curves with
  which that client turns its interface's number into uniforms. What is copied and measured: the fixed uniforms `r = 0.0128535`, `m = 0.05`, `s = 10` (`Sources/OdysseyGL/Renderer.cpp:68-71`) and the pair
  `minimumDepth: 200` / `maximumError: 40` when triangulating the face (`Sources/OdysseyCore/StereoTracking.swift:82`). And a **deliberate** difference: here the legacy mode **does** go on sending the command of the
  monitor's scaler, because on Linux without that command the panel does not go into 3D.
* The lens's authentication uses the firmware's fixed key and **lasts until the monitor is turned off**, so `ctl lens auth` once per power-on is enough.

## Diagnosis

```sh
spatialhub doctor                      # what it sees, what it touches, what is missing
spatialhub weave [--solid] [--out f.png]  # writes a PNG with the weave (it does not touch the panel)
spatialhub attrs                       # the weave's attributes (to debug the model)
spatialhub ctl hud --w 1920 --h 1080   # tries the interface without opening a window (atlas, mouse)
spatialhub ctl status                  # which network, which card and which numbers the live viewer is using
spatialhub ctl tuning fase 0,004       # send the viewer a number without touching the panel
spatialhub ctl preferences            # the account of what has been changed (preferencias.log)
spatialhub ctl desktop status       # which session the watcher has: none, of video or of the desktop
spatialhub ctl pill status             # pill set or hidden; `ctl 3d status`, the weave
spatialhub ctl capture-gl --out p.png  # a real capture of the window, to see the interface without looking at the screen
spatialhub-workshop --test            # the window without a screen: networks with their mark, state, watcher, cameras and their view
spatialhub ctl vkprobe                 # imports KWin's frame and draws it as it is in Vulkan
spatialhub test --windowed --no-panel --no-lens --no-scaler --dump chk
                                      # keeps chk-trama.png and chk-origen.png of the pattern and leaves
```

`--dump` is useful to see the interlacing without the hardware: `chk-trama.png` is literally what is sent to the panel; seen up close the diagonal stripes have to be noticed (pitch 1.8 px with the nominal slant of 0.29).

### The viewer comes out an even grey, without an image

With `--dump` the viewer checks its own woven frame: if almost everything comes out with the same value it warns `[aviso] el tramado pintó una imagen plana: 98% de los puntos estan en 125,5` and keeps next to it
`chk-trama-cruda.png`, which is the SAME texture without weaving. With the raw one fine and the woven one grey, the problem is the weave's numbers (contrast, the filter's slope or a crazy number), not the capture nor the
network. To see it without touching the panel:

```sh
spatialhub test --windowed --no-panel --no-lens --no-scaler --dump /tmp/prueba
```

If `[aviso] algo pise los numeros de la trama entre cuadros` appears, there is a write out of its place: say which field the notice says and it is looked for there. To follow the calculation's steps inside the shader,
`ODYSSEYVK_PRUEBA=1..11` brings to the screen a given piece of the calculation (1 left eye, 2 right eye, 3 2D coordinate, 4 filter weight, 5 crosstalk, 6 base phase, 7 grid, 8 corners, 9 corrections and pitch, 10 and 11 the
mix); `0` or without the variable is the normal thing. To see the numbers that go out to the card, `ODYSSEY_UBO=1` prints one line `[ubo …]` per frame.

### The monitor stays vertical on closing the video

Cause: **kscreen-doctor numbers the rotation with KScreen's enum, not with Wayland's transform**. The port read that number and on restoring wrote the wrong word. The real table, checked on this machine by changing the
rotation and reading again:

| `Rotation:` in `kscreen-doctor -o` | orientation | word for `kscreen-doctor` |
|---|---|---|
| 1 | horizontal (normal) | `rotation.none` |
| 2 | turned to the left | `rotation.left` |
| 4 | upside down | `rotation.inverted` |
| 8 | turned to the right | `rotation.right` |

On Wayland `1` means 90°, which is what the port assumed: it kept your horizontal state as `1` and on leaving sent `rotation.left`, leaving the panel vertical. Corrected in `src/panel.*` (`RotNone = 1`, `RotLeft = 2`,
`RotInverted = 4`, `RotRight = 8`; an unrecognised value no longer touches the rotation) and covered with `tools/prueba_rotacion.py`.

If it was left vertical and you do not want to go through KDE's settings:

```sh
kscreen-doctor output.DP-4.rotation.none     # replace DP-4 with the name of your output
spatialhub ctl panel status                   # it has to say "rotacion: 1 (none)"
```

### Only the panel's grid is seen, without the video

Symptom: one goes into 3D and the video does not appear, only the panel's weave; or on leaving some horrible seconds are seen before it closes.

Cause, measured on 23 Nov in `odysseyvk-serve`'s journal:

    [vulkan] intercambio 3840x2160 · 3 imágenes
    [conversor] no hay 1100 MB libres en ninguna grafica: la red se hara con la CPU, mas despacio
    [conversor] la grafica no dio para abrir el modelo (.../cuda_call.cc:154 ...): se intentara con la CPU

and right after it `SIGABRT` with a 298 MB dump. The notice said that it would be done with the CPU but CUDA was opened all the same through the old path; with the session failed, the *retry* aborted inside
`libonnxruntime.so` (the whole stack inside the library). The viewer died before drawing the first frame, with the panel already in 3D mode (`[lente] estado: 3D`, `[scaler] /dev/sg1: modo 3D activado`), so only the grid was
left on the screen. And the hub did not find out until 22 s later: systemd-coredump was collecting the 300 MB dump and that is why the `waitpid` that triggers giving the panel back took so long to return.

What was changed in v0.30:

* with little free VRAM CUDA is no longer touched (before, the notice “it goes on the CPU” was a lie: CUDA was opened through the old door and crashed there);
* the threshold of “it does fit” carries a cushion of 450 MB: 1.1 GB announced as free were not enough;
* after a failed CUDA attempt **no other session is opened in the same process** (it is what aborted): the converter is left off, the video is seen without relief and the panel is given back properly. The `C` key does not
  raise it again in that same session; with the card freer, the next session does convert;
* `LimitCORE=0` in the service's unit: without a memory dump the hub finds out about the viewer's death at once and gives the panel back, instead of leaving the grid for 22 seconds;
* when the video stops covering the canvas, the hub writes the “hidden” mark at once and the viewer stops drawing (before, the weave stayed 2.5 s scratched over the desktop) and the closing wait goes down from 2.5 s to 1.2 s.

To check it: `journalctl --user -u odysseyvk-serve | grep conversor` and `nvidia-smi`. With both cards below ~1.6 GB free the converter is left off on purpose.

### The browser's video freezes while the viewer is on top

Symptom: with a YouTube video open, on choosing a 3D mode the image stays still until the layer is closed. The viewer warns of it:

```
[captura] 2 s sin fotogramas nuevos del compositor (flujo: streaming)
[captura] ventana capturada: zen · pantalla completa · 3840x2160
[captura] el navegador dejo de pintar porque el compositor ya no le manda el sincronismo (la tapamos por completo).
```

What it means: KWin only sends the synchronisation notice to the windows that paint. When the browser stops getting it —because the window was covered by our fullscreen layer— its internal compositor stops producing frames,
and without new frames there is nothing to interlace. **It is not a problem of the viewer's**: with mpv, VLC or similar players the stream is never cut, and with local videos in the browser (1080p and 4K60 tested) neither.

Before touching anything in the browser, check who is broken: `spatialhub ctl capture-rate --uuid <id> --seconds 5` measures the stream with a new connection. On KWin 6.8 that measurement gave **65.6 frames per second** on a window
completely covered by the viewer, so if the notice appears with `flujo: sin estado` or `flujo: paused` the one that is cut is ours, not the browser's (that was the case fixed in v0.24).

It is checked in two seconds, without opening the layer:

```sh
spatialhub ctl windows                                  # find the video's window
spatialhub ctl capture-rate --uuid '{...}' --seconds 5        # frames per second KWin sends
```

If it shows 0 frames/s with the video playing, the one that stopped painting is the browser. It has a fix on the browser's side:

- **Firefox or Zen**: in `about:config`, set `gfx.vsync.compositor.unobserve-count` to `0` and restart the browser. Measured with a looping YouTube video, the panel in 3D mode (3840x2160 at 119.88 Hz) and our layer on top:
  **30.9 f/s** with the preference, against 0.1 f/s without it. Zen only keeps the change if it is set in `about:config`; the project also leaves a note in the profile (`user.js`) so that it is not lost.
- **Do not use `widget.wayland.vsync.enabled = false`**: tried on this machine, it makes things worse (with the panel in 3D mode the browser itself went down to 0.4 f/s, with a layer or without it). The default value, `true`, is
  the one to leave.
- **Chrome or Chromium**: start them with `--disable-gpu-vsync` (not tested on this machine).
- **mpv, VLC, haruna, toc**: nothing has to be touched. Recommended to watch in 3D: `spatialhub play file.mp4` opens mpv and the stream holds (60-63 f/s with the hardware running).

The second thing the browser does is **pause the video by itself** on changing the monitor's mode or on being covered: KWin's stream goes on arriving (51 f/s were measured) but the image does not advance. So as not to depend on
hitting the player's pause button with the viewer on top, the viewer does it over MPRIS (Zen, Firefox and Chrome publish a player in the session):

- on starting the session, if the video was stopped it resumes it by itself (`[video] el navegador habia parado el video (Paused): se reanuda solo`);
- **`P` or space** pause and resume the video without taking the layer off (the viewer has to have the focus: a click on the pill gives it back);
- from a terminal, at any moment: `spatialhub ctl video status|pause|play|toggle`.

If the mouse has to be used on the player (changing the quality, looking along the time line), since v0.22 clicking **outside the pill** is enough: the click goes through the viewer and the window behind gets it, which also keeps
the keyboard. The clean exit is still `Tab` or `ESC`: it closes the session, gives the panel back to 2D and the hub's card appears again.

The viewer does what it can on its side: if the stream is cut it asks for it again and again as long as the session lasts, it does not spend GPU again presenting the same frame (`--always` recovers the panel's pace of 120 presents
per second), and if you closed the video's window it leaves by itself and gives the panel back to 2D.

## Verification without hardware

`tools/verifica_weave.py` checks pixel by pixel the C++ interlacing against the Python oracle of `Linux_3D_SBS_Player` (at the factory eye position, a 360x16 px crop at 3840x2160):

```
$ python3 tools/verifica_weave.py
recorte 360x16 px   mayor desviación = 1.28 LSB   media = 0.026 LSB        OK
$ python3 tools/verifica_weave.py --corr
recorte 360x16 px   mayor desviación = 23.86 LSB  media = 0.448 LSB        OK
```

With neutral correction maps the difference is ~1 LSB (the filter's float32 rounding). With the real maps it goes up to ~24 LSB in few pixels because the linear filtering of 8-bit textures is done by the GPU in fixed point (~1/256 of a
phase cycle); it is the same path Dimenco's Hub and the X11 port follow, so it is left as it is.

`tools/prueba_rotacion.py` checks `kscreen-doctor`'s table of rotations (the one that left the monitor vertical on leaving). It changes nothing: it writes a fake snapshot and looks at the command `ctl panel restore --dry` would
generate.

`spatialhub ctl hud --w 1920 --h 1080` checks the interface without opening a window: it builds the font atlas, counts the vertices and sweeps the whole screen every 2 px to check that the mouse hits the button, the slider or the tile it
should, and then moves the sliders and the buttons.

Vulkan weave against OpenGL weave, the same pattern and the same parameters (`--cpu-pattern` so that the source is identical on both paths):

```sh
./build/spatialhub weave --w 1350 --h 900 --cpu-pattern --out /tmp/glc      # OpenGL
./build/spatialhub test --windowed --no-panel --no-lens --no-scaler \
    --w 900 --h 600 --no-hud --dump /tmp/vkn                        # Vulkan (read back from the GPU)
python3 -c "d=[[abs(a-b) for a,b in zip(x,y)] for x,y in zip(__import__('PIL.Image',fromlist=['x']).open('/tmp/glc').convert('RGB').load(),__import__('PIL.Image',fromlist=['x']).open('/tmp/vkn-trama-vulkan.png').convert('RGB').load())]"
```

The two weaves match (average difference ~10/255, concentrated in the correction maps).

The weave can also be looked at by hand: `spatialhub weave --solid` produces a 3840x2160 image in which the left half of the file is red and the right one green; measuring with autocorrelation a pitch of **1.806 px** and a slant of **0.29 px
per row** come out, which are the G90XF's nominal values.

## Structure

```
src/lens.*     CDC-ACM serial, SR+* ASCII protocol, HMAC-SHA3-256 authentication
src/sha3.*     SHA3/HMAC-SHA3 through OpenSSL libcrypto
src/scaler.*   vendor SCSI through ioctl SG_IO (CDB 0xE9 0x61 …) over /dev/sgN
src/ircam.*    UVC extension unit: IR illuminator (unit 3, selector 2)
src/panel.*    the panel's mode/scale/rotation through kscreen-doctor (kept and restored)
src/weave.*    interlacing shader + Dimenco oracle's analytical model
src/testsrc.*  SBS calibration pattern (disparities, marks, RGB bars)
src/session.*  start/stop sequence of panel+lens+scaler, common keys, SBS pattern
src/viewer.*   GLFW/Wayland window and drawing with **OpenGL** (`--gl`, the fallback path)
src/vkview.*   GLFW/Wayland window and drawing with **Vulkan** (the normal path)
src/vkdev.*    instance, device, DMA-BUF, uploads, barriers, descriptor pool
src/vkweave.*  Vulkan drawing chain: weave + interface passes with *dynamic rendering*
src/vkui.*     the interface's overlay (FreeType font atlas + vertices)
shaders/       GLSL 450 of the weave and of the interface (compiled to SPIR-V when building)
src/wm.*       watching fullscreen windows (plasma-window-management)
src/capture.*  KWin's frames through zkde-screencast + PipeWire (DMA-BUF)
src/notify.*   KDE notices through the notifications portal (sd-bus)
src/vkprobe.*  diagnosis: importing a DMA-BUF and drawing it in Vulkan
systemd/       the `odysseyvk-serve.service` unit (starts with the session)
assets/        the app's icon: `spatialhub-icon.png` (608x608) and the eight sizes of `hicolor/`
docs/          `odyssey-3d-hub-ui.md` (the official interface analysed) and `metodo-legado.md` (the legacy mode)
config/        `serve.conf`, the template of ~/.config/spatialhub/serve.conf
src/main.*     subcommands and flags
tools/         numerical verification of the weave against the oracle
calib/         the default calibration: the camera and the correction maps of one unit
udev/          permissions rule
```

## Licence

From this version (3.0.30) on, this code is delivered under the PolyForm Noncommercial License 1.0.0
(`PolyForm-Noncommercial-1.0.0`, text in `LICENSE`): it may be used, shared and changed for any noncommercial purpose, keeping its
text and the "Required Notice" line; the author keeps all rights, including commercial use. Earlier versions stay under the license
they were published with: CC BY-NC-SA 4.0 from 1.98 to 3.0.28, and MIT before 1.98. The original work of reverse
engineering the lens's protocol and the weave's oracle comes from `Fulviuus/macdissey-3d` and from `m-j-tilley/Linux_3D_SBS_Player`, under
MIT: their notice is kept in `LICENSES/MIT-origins.txt`, and what comes from others, with its own (`LICENSES/README`).
