# The legacy mode (v0.57)

**What it is.** A switch in the *General* sheet of the settings window (and its equivalent on the command line) that changes **how
the picture is put together**, not the session. With the mode on, the viewer takes for granted that **the video already arrives with
its two views** (native stereo of the monitor / of the player) and turns off everything that serves to get two views out of an
ordinary video: the depth network, the 2D→3D converter and the weave's fine numbers, which go back to their starting values. The
overlay's pill is left only with what is used there.

> In the interface the mode is called only **“legacy mode”**. This file and `CAMBIOS.md` do say where the idea comes from: the
> imitation of the method of the official Mac client for the same monitor, `~/Descargas/macdissey-3d-0.10.0` (Swift/C++), which is
> our local reference.

---

## 1. Four ways of setting it and taking it off

| where | how |
|---|---|
| settings window | **General** sheet → *App mode* group → **“legacy mode”** checkbox |
| the viewer's command line | `odysseyvk play --legado …` |
| a live order | `odysseyvk ctl legado encender \| apagar \| alternar \| estado` |
| for the next session | `legado = si` / `legado = no` in `~/.config/odysseyvk/serve.conf` |

The window's checkbox and `ctl legado` write **both things at once**: the order through the channel (`~/.local/state/odysseyvk/ajuste`,
key `legado`) for the viewer that is open, and `serve.conf` for the next start. That is why the change is seen at once without
restarting anything (`src/main.cpp`, `cmdLegado`; `src/vkview.cpp:1639-1654`). If the viewer is launched by the watcher
(`odysseyvk-serve`), it reads that line of `serve.conf` again right before launching it (`src/main.cpp:2864-2875`): up to v0.57 the
service read the file only once on starting, so the mode changed from the window did not reach the next session.

## 2. What it touches inside (with the exact place in the code)

- **Live change, without touching the session.** `cambioLegado()` (`src/vkview.cpp:251-276`) keeps the numbers the weave had
  (`ajusteActual`), applies the **factory values** and, on turning the mode off, gives back those that were in use. The video, the
  screen, the lens and ON/OFF do not move.
- **Factory values** (`src/ajuste.cpp:309-333`, `valoresFabrica()`): `fase 0`, `paso 1`, `filtro 10`, `crosstalk 0`, `conv 0`, ramps
  `0`, `fondo 1`, `frente 1`, pushes `0`, `planos 0`, `muestras 0`, `temblor 0,25`, `canto 0,004`, and on top of that what `serve.conf`
  says. On entering the mode **all of them but `relieve` and `apoyo`** are copied, which are the only two numbers the pill lets one
  move (`src/vkview.cpp:263-264`).
- **A door to the fine numbers.** `aplicarAjuste()` rejects any key other than `relieve` or `apoyo` while the mode is on, and says so
  on the console with the current value (`src/vkview.cpp:202-210`). The fine tuning keys (`C`, `1`/`2`, and those of the `g`/`v`
  boxes) are refused with a notice (`src/vkview.cpp:596-603`); so are the converter's key (`C`) and the change of network (`1`/`2`)
  (`src/vkview.cpp:545-546`, `582-585`).
- **Without network or converter.** At the start of the tracking the network's fine hints (`--track-campo` / `--track-cara`) are not
  asked for, nor is the forced mono: `fo.fuerzaMono = 0` (the two views of the monitor's camera, always) and
  `fo.set.maxReprojectionPx = 40` (`src/vkview.cpp:1374-1380`).
- **The camera rules over the picture.** If the camera stops seeing the face the weave is dropped and the video is seen as it is, and
  shortly afterwards the lens is turned off; on recovering the face they come back (`src/vkview.cpp:2219-2222`, `2488-2510`): the weave
  is cut at **0.5 s** without a fresh pose, the lens at **0.75 s**. With the mode off this does not happen (the weave holds, as always).
- **The pill, trimmed** (`src/vkui.cpp`, the `if (leg)` branch): without the network button, without `Tab`'s notice and with the two
  sliders relabelled as **“3D Output”** and **“Rest plane”**.

## 3. Numbers inherited from the reference, and where they were checked

| thing | reference (Mac client) | here |
|---|---|---|
| fixed uniforms of the “original” weave | `r = .0128535`, `m = .05`, `s = 10`, `z = 1` — `Sources/OdysseyGL/Renderer.cpp:68-71` | the same constants of the weave's shader, without levers on top |
| reprojection error admitted when triangulating the face | `maximumError: 40` — `Sources/OdysseyCore/StereoTracking.swift:82` | `maxReprojectionPx = 40.0` in legacy (`src/vkview.cpp:1380`); outside legacy it is still `10.0` (`src/track.h:16`) |
| minimum depth when triangulating | `minimumDepth: 200` — same line | `minDepthMillimetres = 200` (`src/track.h:19`, already the same) |
| the camera's two views for the triangulation | `eye0`/`eye1` with the 68 marks — `StereoTracking.swift:71-90` | `fuerzaMono = 0` in legacy |

**Not verified here:** the exact curves with which that client turns the interface's number into those uniforms, and its screen
formats (16 modes against our SBS/TAB/flat 2D). They are noted as pending in `CAMBIOS.md`.

## 4. A deliberate difference with the reference

**Here the command of the monitor's scaler is still sent** (the one that puts the panel in 3D mode and turns the lens on,
`src/session.h:25-29`). The Mac client does not need it because it uses another screen path; on Linux, without that command the panel
does not go into 3D and nothing is seen. That is why the legacy mode changes *what is woven*, but not *how the monitor is woken up*.

## 5. The pill measured in the two modes

Self-test without a screen: `./odysseyvk ctl hud --w 1440 --h 900 [--legado]`.

| | full mode | legacy mode |
|---|---|---|
| pill drawn | **824 × 134 px** | **648 × 134 px** |
| the interface's vertices | 2784 | **2580** (−204) |
| mouse cells of the network button | 1458 | **0** (it does not exist) |
| sliders (first mouse cell, in the window's x) | `3D Profundidad` x = 1116 · `3D Salida` x = 1266 (923 cells each) | `Plano de apoyo` x = 1110 · `3D Salida` x = 1260 (923 cells each) |
| `Tab`'s notice | yes | a short note, “Tab entrega la pantalla” (Tab hands the screen over) |
| the hardware's text | “lente y scaler activos” (lens and scaler on) | “lente activa” / “sin lente” (the lens only) |

Letters measured inside their gap (width used / gap): `ON` 22.5 / 70 · `OFF` 28.8 / 70 · `Plano de apoyo` 96.9 / 120 · `3D Salida`
60.0 / 120 · `Ctrl+Shift+3 / 4` 92.2 / 120 · `Tab  entrega la pantalla` 140.0 / 272 · `lente activa` 66.0 / 220 · `sin lente` 48.7 /
220. They all fit. Facetracking's note takes 306 px and leaves 498 px (full) / 322 px (legacy).

## 6. What the legacy mode does **not** do (declared as pending)

- **OpenGL path (`--gl`)**: there the legacy mode **is not implemented**; the flag is accepted but changes nothing. Only the Vulkan
  path applies it.
- **It neither closes nor opens the session**, and it does not change the screen, the network or the video's format.
- **The other client's stereo formats** (the 16 modes of its `Docs/DirectStereo.md`), not implemented.
- **A correction that applies to both modes**: `src/posix/lens.cpp:180,186` sends a fixed `0x07` where byte 14 of the `SEChipID` would
  go; still pending.

## 7. How it is checked by hand

```
odysseyvk ctl legado estado          # what is asked for in serve.conf + what the viewer says
odysseyvk ctl legado alternar        # changes it live
tail -f ~/.local/state/odysseyvk/estado | grep legado
odysseyvk ctl hud --w 1440 --h 900 --legado | grep pastilla
```

In the settings window, with the mode on, the **“Advanced editing” tab comes out dimmed** (disabled) and the *App mode* group's state
says which mode the open viewer is in and gives notice if what was asked for and what is live do not match.
