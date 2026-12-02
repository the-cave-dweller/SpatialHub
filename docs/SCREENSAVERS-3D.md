# XScreenSaver's screen savers that look good in 3D

Rodolfo, 2026-12-02: «make a list for the original ones listed after the download and check which would look fine for 3d, then
do what you did with the flying toasters, convert them, with an option to dodge windows as default», «non good looking ones like
random screens or low res 3d models need to be ignored», «ve guardando los 45 para ir trabajando con el tiempo en todos».

The downloader of 2.0–2.1 offered 261 of the 299 programs of Arch's `xscreensaver` package. They were judged by what each one
draws. Only these are worth converting: real 3D, with clean geometry made by maths, which looks good at any resolution.

How a conversion is made (the first five, 2.2):

- The solids are our own, made by maths in `tools/screensaver_solids.py`. Nothing of the original's code, models or pictures is
  used; the notice in each `.mesh` names whose idea it was.
- One `.mesh` per scene, in `screensavers/1/`. Its parts fit in a sphere of one, and its first picture is what the metal reflects.
- Its sky goes in `screensavers/NAME.frag`, with `void draw() {}`.
- Its entry goes in `screensavers.h` with folk 7, and its style in `src/solids.h` (size, how many, colours, metal or plain, own axle).
- Its name goes in `saverName` (`src/preferencias.cpp`), with its translations.
- They fly like the toasters, and «Detrás: Tus ventanas» (the default) makes your windows' pictures get out of their way.
- Then `python3 tools/screensavers.py`, and `tools/prueba_meshes.cpp` with the new file.

Scenes that stay on screen all the time (pipes, cities, landscapes) cannot be dodged the same way: something is always in front
of a big window (measured with the pipes: 100 % of the time). They go around the windows instead, which stay: in the planes that
would be seen over a window nothing is put (`pipes::Field::around`), and behind it they go on. The ones that fly can do either
(«Quién esquiva», `solids::goAround`).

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
