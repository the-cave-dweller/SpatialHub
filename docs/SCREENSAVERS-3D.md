# XScreenSaver's screen savers that look good in 3D

(2.8.2) The scenes (`screensavers/` below) now live in the plugins repository, in `backgrounds/scenes` of
https://github.com/the-cave-dweller/spatialhub-plugins; the tools find it through `tools/scenes_dir.py`.

Rodolfo, 2026-12-02: «make a list for the original ones listed after the download and check which would look fine for 3d, then
do what you did with the flying toasters, convert them, with an option to dodge windows as default», «non good looking ones like
random screens or low res 3d models need to be ignored», «ve guardando los 45 para ir trabajando con el tiempo en todos».

The downloader of 2.0–2.1 offered 261 of the 299 programs of Arch's `xscreensaver` package. They were judged by what each one
draws. Only these are worth converting: real 3D, with clean geometry made by maths, which looks good at any resolution.

How a conversion is made (the first five, 2.2):

- The solids are our own, made by maths in `tools/screensaver_solids.py`. Nothing of the original's code, models or pictures is
  used; the notice in each `.mesh` names whose idea it was.
- One `.mesh` per scene, in `screensavers/2/`. Its parts fit in a sphere of one, and its first picture is what the metal reflects.
- Its sky goes in `screensavers/NAME.frag`, with `void draw() {}`.
- Its entry goes in `screensavers.h` with folk 7, and its style in `src/solids.h` (size, how many, colours, metal or plain, own axle).
- Its name goes in `saverName` (`src/preferencias.cpp`), with its translations.
- They fly like the toasters, and «Detrás: Tus ventanas» (the default) makes your windows' pictures get out of their way.
- Then `python3 tools/screensavers.py`, and `tools/prueba_meshes.cpp` with the new file.

Scenes that stay on screen all the time (pipes, cities, landscapes) cannot be dodged the same way: something is always in front
of a big window (measured with the pipes: 100 % of the time). They go around the windows instead, which stay: in the planes that
would be seen over a window nothing is put (`pipes::Field::around`), and behind it they go on. The ones that fly can do either
(«Quién esquiva», `solids::goAround`).

## The wallpaper's video behind a scene

With «Detrás» set to the wallpaper (`screensavers::kSystem`, which is also what the solids fly over while your windows get out of
their way), a scene has behind it whatever the desktop has: the system's picture, or the wallpaper's video when the wallpaper is
one. `screensavers::mediaOf` (`src/saver_media.h`) decides it for the flat screen saver and for the Full 3D viewer alike. The
video plays with the wallpaper's loop setting and without sound.

In Full 3D mode a video of one image keeps its relief there. The drawing gets `mode.y` 2.25 and the video's depth map in `uBack`
(`deepBack()` in `screensavers/head.glsl`). The video stays in the band of depth the wallpaper has on the desktop, 0 to 0.36, and
what the scene draws goes from 0.40 on (`shiftOf`, and `shaders/mesh.vert` and `card.vert` for the solids and the windows'
pictures), so no part of the video is nearer than a figure. A video of two images goes behind as its left image, flat. A drawing
compiled before 2.6.27 reads 2.25 as 2 and shows the same video flat.

`tools/test_saver_backdrop.sh BUILD_DIR [PICTURES_DIR]` renders what each eye sees without a window and checks those shifts.

## Built-in scenes in the Plasma lock screen

`LockScene.qml` is a background item in `org.spatialhub.lockscreen`. It reuses the native `bubbles`, `snow`, `stars`,
`lights`, and `ball` scene bodies and draws their own backgrounds in a flat view with the default density and speed.
The component uses packaged shaders and does not sample the desktop, windows, video, or other processes. Plasma retains
control of the lock screen and its authentication. Optional downloaded scenes and the native stereo renderer are outside
this component. An unknown scene or an unsupported Qt Quick backend displays a dark, static background.

The parent sets `running` from the lock-screen lifecycle and any output power state it has. The component also pauses
when it or its window is hidden. Each window swap schedules at most one scene update, so an output that stops swapping
stops advancing after the pending update. If a platform keeps swapping while its output sleeps, the parent must pass
`running: false` to pause it. The target is at most 30 updates per second. Large outputs use a smaller render target
with the same aspect ratio, bounded to 1920 pixels on the long side and 1200 on the short side.

After changing a built-in scene or the lock-screen adapter, run `python3 tools/lockscreen_shaders.py --qsb /path/to/qsb`
with Qt Shader Tools. The resulting `.qsb` assets ship in the package. The renderer does not bake shaders or write frames
at runtime. `tools/prueba_lock_scene.cpp` exercises the component in an isolated Xvfb window with Qt Quick and Qt Test.
It compares frames in memory and can also check the fallback with Qt Quick's software backend.

## To convert (40; «los 45» was a rough count, these are all of them)

| Group | Original | State |
|---|---|---|
| Gears | gears | **done** (`gears`, Engranajes) |
| | geodesicgears | |
| | moebiusgears | |
| | pinion | |
| Shapes that breathe | superquadrics | **done** (`superquadrics`, Supercuádricas) |
| | spheremonics | |
| | dangerball | **done** (`spikyballs`, Bolas de pinchos) |
| | splodesic | |
| Mathematical surfaces | hypertorus | |
| | klein | |
| | romanboy | |
| | projectiveplane | |
| | etruscanvenus | |
| | sphereeversion | |
| | hopffibration | |
| | cubocteversion | |
| Tubes | glknots | **done** (`knots`, Nudos) |
| | skytentacles | |
| | hydrostat | |
| Solids and fractals | polyhedra | **done** (`polyhedra`, Poliedros) |
| | polytopes | |
| | geodesic | |
| | sierpinski3d | |
| | menger | |
| Structures | hextrail | |
| | hexstrut | |
| | cubestorm | |
| | cubicgrid | |
| | cubetwist | |
| Places with depth (always on screen) | synthwavecity | |
| | unknownpleasures | |
| | cityflow | |
| | crackberg | |
| | wormhole | |
| | gravitywell | |
| | energystream | |
| Others | molecule | |
| | lavalite | |
| | discoball | |
| | glhanoi | |

Before these: pipes and flyingtoasters were already ours (pipes, toast, retro).

## Left out

- **Low-poly models:** atlantis, bouncingcow, sproingies, winduprobot, juggler3d, vigilance, noof, stonerview.
- **Pictures, text or maps:** glplanet, dymaxionmap, timetunnel, gltext, fliptext, glmatrix, starwars, gibson, fontglide.
- **Someone else's design:** companioncube (Portal), headroom (Max Headroom), lament (Hellraiser).
- **An illusion that 3D breaks:** stairs.
- **Flat patterns and random screens (about 190):** abstractile, attraction, bubbles, deco, greynetic, halftone, julia,
  kaleidescope, moire, munch, qix, squiral, truchet, xflame…
