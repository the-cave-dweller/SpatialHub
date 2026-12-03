# The game's depth without DLSS: towards FSR and AMD's cards

Status (v1.18): **written and tested on NVIDIA; on AMD, the copy is tested but not with a game.** Until now the Vulkan layer only
found the game's depth when the game used DLSS, that is, with an NVIDIA card. Here is how it is also read without DLSS and with
any card, and what was measured on the way.

## Why DLSS's way does not serve FSR

With Proton, DLSS runs as CUDA kernels launched through Vulkan (`vkCmdCuLaunchKernelNVX`), and the layer looks at which depth image
the game passes them. That only exists on NVIDIA. FSR is ordinary compute shaders of the game's (Direct3D 12, which vkd3d-proton
translates to Vulkan): there is no such point to hook.

## What FSR does let one see

Read in AMD's code:

- FSR2 keeps the game's depth in a texture of its own, `FSR2_DilatedDepth`: `R32_FLOAT`, at the render resolution. It is a colour
  one, not a depth one: it is simply copied.
- FSR3 has its own, `FSR3UPSCALER_DilatedDepth` (this name comes from a summary of the file, not from its literal text).
- The name is always given to it (`SetName` in its Direct3D 12 part, without an `#ifdef`).

## What was measured on 28 Nov (Cyberpunk, menu, with the probe)

`ODYSSEYVK_CAPA_NOMBRES=1` turns on the layer's probe, which only takes notes (in `/tmp/odysseyvk-capa-<uid>/nombres-<pid>.log`).

- **The names do reach Vulkan, but they have to be asked for**: with `VKD3D_CONFIG=debug_utils` in the game's line, vkd3d-proton
  turns `VK_EXT_debug_utils` on and passes the names; without it, none. The option is in GE-Proton's vkd3d-proton.
- **Those of third party libraries arrive**, which is what is needed: XeSS's (`XeSS_i25_pass1`...), those of NVIDIA's Streamline
  (`nv.sl.common.clone.tagVolatile.kBufferTypeDepth.0`...). FSR's did not come out because the game was on DLSS and FSR never got
  created.
- **It costs no frames**: 373 per second with the option and 372 without it.
- **The other way is seen too**: the depth buffer that is drawn to most is, by far, the one at the render resolution (853x480 with
  DLSS on Ultra performance: some 2000 passes per second against the others' 180). It is ReShade's method, and it depends on no
  upscaler nor on vkd3d-proton's option.

## With FSR chosen (28 Nov, second round)

With Rodolfo's permission Cyberpunk's upscaler was put on FSR2 for a moment (its `UserSettings.json`, with a copy; it was given back
and checked to be identical). The menu draws the scene with the upscaler, so the menu is enough.

- **FSR2 runs**: the game goes on to draw at 1506x847 (2560x1440 over 1.7, its balanced mode).
- **Its textures are there, but without their name**: at that resolution there are five `R32_SFLOAT` and four `R32_UINT`, which is
  what FSR2 creates for the depth, and all of them carry the name vkd3d-proton gives them (“Committed Texture (zeroed) (cookie
  6391)”), not `FSR2_DilatedDepth`. This game's FSR DLL (`amd_fidelityfx_upscaler_dx12.dll`) has those names inside, but they do not
  reach Vulkan. **The way of the name does not work in Cyberpunk.**
- **The most used depth buffer is told apart all the same**: the 1506x847 one, with 11 passes per frame, against one of each of the
  others.
- With the value `FSR3` written by hand the game was left without an upscaler (at 2560x1440): which value it expects is not known.

## The two ways

| | By FSR's name | By the most used buffer |
|---|---|---|
| Good for | Direct3D 12 games with FSR2 or FSR3 | any game that goes through Vulkan |
| Needs | `VKD3D_CONFIG=debug_utils` in the line (Integrations can put it) | nothing |
| What is copied | a colour texture already made by FSR | a depth buffer, at the right moment |
| The hard part | little: copying it on presenting | knowing when it is complete and before the game reuses it |

Both serve AMD, Intel and NVIDIA alike: they use nothing of one brand's. **After the second round, the one that stays is the most
used buffer's**: the name's failed in the first game it was looked at in.

## Reading by the most used buffer (done)

In `capa/spatialhub_layer.cpp`, “the depth by use”:

- **Which one**: the depth buffer with the most drawing passes per frame, among those with the screen's shape (the shadows' are
  square) and a single sample. To change the chosen one, the new one has to win three frames.
- **When**: right before the pass that clears it, the first of each frame. There it has the whole depth of the frame that has just
  ended, and the pass says which state the image is in. It arrives one frame late.
- **Where to**: to the same shared memory as DLSS's. The viewer does not change; it only says where it comes from (“its most used
  buffer, without DLSS”).

`ODYSSEYVK_PROF_USO` (since 29 Nov, not set, it goes first, “the native depth”, with DLSS's in reserve; `1` = the earlier way): not
set, it was valid whenever DLSS was not giving its own, with any card; `2` = always (to compare them); `0` = never. In the viewer the
switch of the game's depth turns it off. (Since 1.48 each game keeps its mode: see the depth modes in the [guide](GUIDE.md).)

**In the viewer** the monitor's 3D takes it the same as ShaderHub, and so does the **performance mode**, which used to go with the
image alone: when the game gives its depth it uses it (it is not a model, it is its geometry) and, when it does not, it goes on as
before. Its relief, limits and parallax presets are still its own.

### The mirror: what AMD needed

With AMD's driver (RADV) the layer **could share nothing**: NVIDIA's card writes straight into the shared memory, and RADV does not
let that memory be imported (it is a `/dev/shm` file and it only admits anonymous memory). Measured on the Radeon 610M: “the shared
memory could not be imported in Vulkan”. Now, if the import fails, the card writes into an ordinary buffer of the driver's and a
thread of the layer passes each whole frame to the shared memory, with the protocol's same order. It costs one CPU copy per frame, in
that thread. `ODYSSEYVK_CAPA_ESPEJO=1` forces it where the import does work.

### What was measured (28 Nov)

`tools/lee-capa.py` acts as the viewer: it tells the layer that it reads and keeps the depth it receives.

- **Raji, on the RTX 4090, the menu** (1708x964): the buffer the layer chooses by its use **is the same one DLSS reads** (the same
  image, 15 to 17 passes per frame). The two depths, taken in two starts: same range (0 to 0.0066), same average (0.004705 and
  0.004704) and a median difference of 0.0000016, 0.02 % of the range; to the eye, the same scene. 182 copies per second by use, 191
  by DLSS.
- **Cyberpunk, the menu**: DLSS gives no depth there; by use, 191 copies per second of a coherent ground plane.
- **The Radeon 610M (RADV)**, with `vkcube`'s cube and the layer's test mode: the import fails, the mirror comes in and the cube's
  depth arrives (from 0.956 to 1, the background cleared to 1), at 165 copies per second. On the RTX 4090, forcing the mirror: the
  same as without it.

### What it costs the game (28 Nov, inside a game in progress)

Cyberpunk, in the city, with the RTX 4090 at 97-98 % (300 W): the card full, which is where it would be noticed. With
`tools/lee-capa.py --fases`, which alternates rounds in which the viewer reads (and the layer copies on every frame) with rounds in
which it does not, without touching anything else:

| | frames presented per second | copies per second |
|---|---|---|
| without copying (3 rounds) | 259.9 · 258.0 · 254.4 (average 257.4) | 0 |
| copying (3 rounds) | 256.6 · 255.4 · 259.7 (average 257.2) | 128 to 130 |

**It is not noticed**: the difference (0.1 %) is smaller than what varies from one round to another. It is one 853x480 copy per real
frame (half of those presented are the frame generation's). The depth of the game in progress comes out right: the car's inside near
and the street far. The chosen buffer had 23 to 46 passes per frame.

## What is missing

1. **A real game on AMD.** Cyberpunk and Raji did not get to draw anything on the Radeon 610M in 5 minutes (it is little card), so on
   AMD the copy's path is tested (with the cube), not the choice by use with a game.
2. Comparing it with DLSS's inside a game in progress (in Raji's menu they came out the same).
3. Games that draw with classic render passes (`vkCmdBeginRenderPass`): the layer does not count their passes yet.
4. A game that clears that buffer more than once per frame: it is copied before the first one, which may not be the right one. The log
   says how many clears there were.
5. The panel's labels still say “DLSS depth”.
