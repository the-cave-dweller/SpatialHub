# Neural Forge's finished frame, received on the monitor's GPU

Bench verification of 13 December 2026. The game draws on the RTX 4090 and the monitor is on the RTX 5080. Rodolfo asked
whether our viewer can receive Neural Forge's finished frame directly on the 5080. Neural Forge 4.7.0 already runs its
network there. Its round trip then returns every frame to the 4090 one frame late, and our bridge copies it to the 5080
again. The answer is **yes**. A layer of ours below Neural Forge takes the frame that Forge's no-return mode ("Second GPU
shows the frame") presents on the 5080. A separate process on the 5080 then reads the same image memory without a PCIe
copy. Neural Forge stays blocked in the build whenever the route uses two GPUs, until this path is integrated.

## Why Forge's no-return mode fell back

Forge creates its 5080 device through the loader's layer device callback, so only the layers below Forge see that device.
Our layer sits above Forge. Before it builds a swapchain on the 5080, Forge asks whether the 5080 can present to the game's
window. In the earlier bench Xwayland drew on the 4090. Forge logged that the desktop drew the game's window on the 4090,
answered no, and fell back to the round trip (`second_gpu_present_line` in `neural-forge-cli shmctl status`).

## The probe

The probe sources are in `tools/forge_sink/`. None of them is built or installed with SpatialHub.

- `forge_sink_layer.cpp` is an explicit layer enabled with `VK_INSTANCE_LAYERS`. The loader places it below every implicit
  layer; its log shows it inserted first, closest to the driver. On the GPU named by `FORGE_SINK_GPU`, it answers the surface
  support query with yes and builds a swapchain of its own, so nothing goes to the window. On each present it takes the
  finished image after Forge's semaphores. `FORGE_SINK_EXPORT=1` exports each image as an opaque fd and names the ready image
  at every present. `FORGE_SINK_WATCH=1` reads back what the other GPU really presents, to measure the round trip.
- `frame_code_producer.cpp` is a Vulkan window on the 4090. It writes its frame number as 24 white or black blocks and paces
  itself at 60 FPS. The rest of the picture is a constant gradient, so any change in it is Forge's edit.
- `forge_sink_consumer.cpp` stands in for the viewer. It is a separate process on the 5080. It imports the exported images,
  copies the named one, decodes the number and acknowledges the image.
- `launch.sh MODE` runs a virtual KWin drawn by the 5080 under the bench lock, with its own HOME and XDG folders.
  `session.sh` sets Forge through `neural-forge-cli shmctl`. `analyze.py` and `steady.py` match each received number with the
  producer's present of that number.

Setup: 1280 × 720 SDR, the official full model, placement on the finished frame, driver 620.85.02. Rodolfo's Full 3D session
kept the 5080 at about 84 % SM throughout, so absolute times include that contention.

## Results

Every decoded number was correct, with no frame lost in decoding. Forge's edit reached the frames 13–18 s after start in
both routes, once its model was up. Before that both routes passed the frames unedited. Steady state, counting edited frames
from 25 s until the end:

| Route | Game | Edited frames received | Game present → frame received, median (p10–p90) |
|---|---:|---:|---:|
| Round trip, frame on the 4090 (it still has to cross to the 5080) | 17.4 / 19.2 FPS | 17.4 / 19.2 FPS | 94.5 / 82.1 ms (66–155) |
| No-return + our layer, read back on the 5080 | 60 FPS | 11.8 FPS | 88.9 ms (60–138) |
| No-return + our layer + separate process on the 5080 (opaque fd) | 60 FPS | 21.3 / 17.3 FPS | 53.3 / 62.8 ms (27–126) |

The first two rows share a run; the pairs are two runs per mode. Forge's own status in the no-return runs read "second GPU
shows the frames: RTX 5080", with 50–70 % of the game's frames skipped. The network evaluation took 35–62 ms.

- In the round trip the game waits for each answer and drops from 60 to 17–19 FPS.
- With no return the game keeps 60 FPS. The finished frames reach the other process on the 5080 at 17–21 FPS, 53–63 ms after
  the game's present. The consumer's own copy of the imported image took 0.5 ms.
- Forge's no-return presenter is serial. It uploads the newest slot, waits for the upload, then runs the network and
  presents, so its throughput is about 1 / (upload + network). The upload waits behind the 5080's queue: it read 12–34 ms here
  against a measured 0.14 ms for a 720p copy into the 5080 from host memory.
- With Forge's model switched off, the no-return route still passed only 43 of 60 FPS, with a 26 ms median. That is worse than
  our own bridge. When our renderer is chosen, the frames should keep using our bridge.

## Not shown yet

- No real game was used, no HDR, and no resolution above 720p.
- No depth: the color reaches the viewer 50–90 ms after the game's present, three to five frames behind the depth that our
  game layer publishes. 3D needs the source frame's identity on each frame that Forge presents on the 5080, so that the
  matching depth can be chosen. Forge does not carry it today. The 2D viewer does not need it.
- The probe answers the surface support query for the 5080 on Forge's behalf. A supported way from Forge to declare that a
  layer below consumes the second GPU's swapchain would be sturdier.
- Steam's container must offer the explicit layer manifest to Proton games. This was not tested.

## Plan for the product

Rodolfo prefers that Neural Forge provide the connection, so that SpatialHub does not carry the workaround. The request is
in [issue 63](https://github.com/labj1987/neural-forge/issues/63#issuecomment-7682822126). It asks for an opt-in consumer for
the second-GPU presenter: exported output images, a release signal per frame and the consumer's release before reuse. It also
asks for the source frame's number on each present, and offers a lighter fallback that only skips the surface refusal. The
comment also gives SpatialHub's licence at that time (PolyForm Noncommercial 1.0.0). It says the path-tracing mode has been polished
further, and that Neural Forge may use anything from the project.

- Until upstream answers, Neural Forge stays blocked whenever the route uses two GPUs (`integ::forgeUsesTwoCards`). It stays
  available when the whole route uses one GPU.
- The probe in `tools/forge_sink/` stays a bench tool. It checks an upstream build against the same numbers. Its
  surface answer and its own swapchain do not go into the product.
- What SpatialHub will need once the hand-off exists:
  1. The viewer imports the exported images on its own device and copies the ready one into the texture it uploads into
     today. With the source frame's number it picks the depth of the same frame.
  2. `spatialhub game` points Neural Forge's hand-off at the viewer when Forge is chosen and the game and the monitor are on
     different GPUs.
  3. Live switching between our renderer and Neural Forge. Switching to Forge turns on its model and the hand-off, and our
     layer stops taking the frames. Switching back reverses both. Our layer asks the game for a new swapchain with
     `VK_ERROR_OUT_OF_DATE_KHR`, as `capa/direct_present.h` already does, and each side takes its route. With our renderer
     chosen, the frames keep using our bridge, which costs less than Forge's no-return path with its model off.

## Product route (Neural Forge 4.8 sink)

Neural Forge answered issue 63 with the finished-frame hand-off (PR #107, test build `test-gpu2-sink-171`): with
`NEURAL_FORGE_SECOND_GPU_SINK=<socket>`, `second_gpu_present=1` and the finished-frame placement, its second-GPU presenter
writes into a pool of three exported images instead of a swapchain, and offers each frame to a viewer that listens on that
socket. SpatialHub 3.5.6 implements the viewer's side from the published protocol description
(`docs/FINISHED_FRAME_CONSUMER_DESIGN.md` in Neural Forge); no Neural Forge code is used. The bench tools above stay as they
were.

- **Wire and order** (`src/forge_sink_wire.*`, `src/forge_sink_handshake.h`): AF_UNIX SOCK_SEQPACKET, one JSON object of at
  most 16 KiB and three descriptors per packet, parsed strictly (exact keys, exact integers up to u64, the CONFIG constants).
  HELLO, CONFIG, three IMAGEs, SYNC, READY, FRAMEs from sequence 1, RETIRE with the next CONFIG before RETIRED, END, ERROR.
- **Socket** (`src/forge_sink_path.h`, `src/forge_sink_socket.*`): `/tmp/spatialhub-forge-<euid>/viewer.sock` in a 0700
  directory of ours, the node 0600, only peers of our user (SO_PEERCRED) and only the shown game's pid.
- **Import** (`src/forge_sink_vk.*`, `VkWeave::sourceFromExternal`): the viewer's device checks the deviceUUID and
  driverUUID, recreates each image with CONFIG's tuple, imports the memory as a dedicated opaque fd and both timelines
  permanently. Each copy acquires the image from `VK_QUEUE_FAMILY_EXTERNAL` in GENERAL, copies it into a private image,
  gives it back, waits `ready` and signals `released` in one submit, only after the host saw `ready` reach the frame. The
  oldest ready frame is copied, or the middle one when all three are ready (3.6.2; the newest one before, which dropped the
  older of two frames the card finished together); its release value releases any older one. A retiring generation's
  frames that were never copied are released on the host after the pool's own copies finish. RETIRE never holds the
  viewer's loop: the old pool waits aside (its copy fences polled each turn, 1 s at most, then leaked) while the next
  generation is imported and shown, and RETIRED goes out when it is freed; pools aside count against the 640 MiB budget.
- **Frame source** (`src/forge_sink_source.*`, `src/forge_sink_choice.h`): the viewer listens only for a game the launcher
  armed. While Forge's frames are the source our bridge stays idle so that every present reaches Forge below our layer; in a
  game with both renderers the switch file's `frames` line decides. The bridge stays armed on this route too: when the game
  presents down to Forge for 5 s (the layer's beat, the bridge not holding its swapchain) without Forge's frames flowing — a
  swapchain its sink refuses, or Forge turned off by the watcher — the viewer gives up on them for that game and asks for the
  bridge, instead of reading the window across cards. Forge's sink gives the game's window only the first frame of each
  swapchain, so while its frames are the source and it is connected the viewer does not hand the screen over (Tab, the
  controller's desktop button: it stays and says why), and when the viewer stops showing the game the connection is kept,
  paused, instead of being dropped after 5 s. Because that window stands still on purpose and Forge's frames come at the
  model's pace, the window stream's watchdog, its stall nudges, the Gamescope compose request and the switch to the monitor's
  stream stay off while Forge's frames are the source, as with our bridge; when the source goes back to the window, its
  watchdog counts from that moment. The state file says `forge_sink = …`.
- **Depth** (`capa/present_map.h`, `src/present_map_reader.h`, `src/profjuego.cpp`): with `SPATIALHUB_PRESENT_MAP=1` our
  layer counts presents per swapchain lineage like Forge does and writes, for each present, the newest depth copy into
  `/dev/shm/spatialhub-present-<pid>`. Only the presents that go down to Forge count: those of a swapchain our bridge takes
  do not (but the window's first frame, which the bridge presents down). `SPATIALHUB_DEPTH_SLOTS=8` lengthens the depth ring,
  so the depth of the very present that a finished frame names is still there when the colour arrives 3–5 frames later.
  When the counts disagree (ours behind Forge's, or ahead of it with a fresh frame whose number is missing from the map) the
  depth is paired by the image's edges again, with a log line. `SPATIALHUB_FORGE_DEPTH_OFFSET` (−2..2) and
  `SPATIALHUB_FORGE_DEPTH_TRACE=1` calibrate it live.
- **Launch** (`launchdecision::forgeRoute`, `integ::forgeRoute`, `src/forge_sink_launch.h`): with two GPUs Neural Forge is
  allowed only on this route, when its layer has the sink, outside gamescope, without HDR or a generator in the game, with
  the viewer's work on the monitor's NVIDIA card and a viewer showing the game. Once it is settled that Forge goes into the
  game (after SpatialHub's own neural decision, and without a crash marker) the launcher sets `NEURAL_FORGE_OFFLOAD_GPU` (the
  monitor's card), `NEURAL_FORGE_OFFLOAD_TRIAL=off`, the sink, the present map and the depth ring, and Forge's
  `second_gpu_present=1` and `placement=present` for the game; a game Forge does not go into gets none of the five. One GPU
  keeps the old rules.
- **Live switch and watcher** (`src/neural_switch.h`, `spatialhub game`): to Forge, its route settings first, then its model
  on, and only then `frames = forge`; back to ours, `frames = ours` first. If Forge's status says the second GPU does not show
  the frames (an sRGB or 10-bit swapchain, HDR, its pool's budget), ours takes over or Forge is turned off for the game.

CPU tests: `tools/test_forge_sink_wire.cpp`, `test_forge_sink_handshake.cpp`, `test_forge_sink_socket.cpp`,
`test_forge_sink_vk_pure.cpp`, `test_present_map.cpp`, `test_present_count.cpp`, `test_forge_sink_source.cpp`, `test_forge_sink_choice.cpp`,
`test_forge_route.cpp`, `test_neural_switch_sink.sh`, and the 8-slot and present-map cases of
`test_game_depth_alignment.cpp`. `tools/forge_sink/v1_producer.cpp` is a bench producer written from the protocol, for the
live tests; with `--window` it has an X11 window of its own, so the viewer shows it as the game, and with `--present-map`
it publishes the present map as our layer would.

**Bench on the RTX 5080** (`tools/forge_sink/viewer_bench.sh BUILD`, 2026-12-14, a private virtual KWin at 1920x1080 and
60 Hz composing on the RTX 4090, viewer and producer on the 5080, no game): the handshake, the import (3 images and both
timelines), the copies with their ownership barriers, the cumulative release (the producer never ran out of images while the
viewer skipped frames), a resize 1280x720 → 1920x1080 (RETIRE answered 2.6–2.8 ms after it, once the copy in flight was done;
in one run generation 3 was imported before generation 2's RETIRED, both pools alive), a producer killed without END (EOF,
listening again) and a stalled `ready` (ERROR 4 after 5 s) all behaved. The validation layer said nothing while the frames
were taken; at exit it reports 8 buffers and 8 memory objects left on the device, the same without any Neural Forge frame
(pre-existing, not the pools). The 10 s line read 55.6–60.0 frames a second taken of 57.5–59.9 offered, 6–14 ms after the
producer's present. While a frame is offered but not ready yet the viewer's loop does not nap (60k–88k turns a second
waiting for ready, 0.35–1.4 cores): `vkview.cpp`'s `continue` for "nothing new within 1/30 s of the last present" skips the
1.5 ms nap, for every capture source.

**Not tried yet in a game**: Neural Forge's own producer, the swapchain formats real games choose, the game window and its
input, both switch directions, the depth offset, pressure-vessel and Flatpak Steam (Flatpak's private `/tmp` is not
covered).
