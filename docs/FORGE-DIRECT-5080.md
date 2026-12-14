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
comment also gives SpatialHub's licence (PolyForm Noncommercial 1.0.0). It says the path-tracing mode has been polished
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
