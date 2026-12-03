# Runtime performance

The reference for this branch is `9e9957e43fd4`. It includes the desktop controller frame,
window placement, session-scoped guide visibility and settings fixes. Keep the same
display configuration, application settings and controller behavior in comparisons.

## What to measure

The CPU comparison runs without opening a window, with a separate home for each binary.
It reports the initial paint of a complete HUD canvas, excluding PNG encoding. These
numbers are comparable across binaries and do not represent Wayland's cropped repaints.
The optional PNG check detects changes in the rendered interface.

```bash
python3 tools/benchmark_hud.py /path/to/reference/spatialhub /path/to/candidate/spatialhub \
  --samples 9 --require-identical
```

### First comparison

Reference `9e9957e` and candidate `2d90f01`, 11 alternating renders per screen and
resolution. The PNGs matched exactly at 1920×1080 and 3840×2160 in all six cases.

| 3840×2160 CPU paint | Reference median / P95 | Candidate median / P95 |
| --- | ---: | ---: |
| Settings | 15.4 / 17.5 ms | 12.1 / 14.4 ms |
| Desktop effects | 10.6 / 11.7 ms | 7.1 / 7.9 ms |
| Controller launcher | 10.7 / 11.4 ms | 8.0 / 9.7 ms |
| Controller guide | 10.8 / 12.6 ms | 7.4 / 8.4 ms |
| Folded guide | 8.9 / 9.9 ms | 5.6 / 6.4 ms |
| Controller window frame | 12.5 / 16.6 ms | 9.6 / 10.2 ms |

The complete depth-map calculation for a synthetic Full 3D scene with a precalculated
background went from 2.66 ms to 1.56 ms at 1920×1080. The 96 maps used for the comparison
matched exactly. A simulated capture with three DMA-BUF slots reused the descriptors on
93 of 96 frames. These are CPU and simulated capture results. Live presentation and game
frame pacing still need a hardware comparison.

### Display comparison

For a display test, record the source frame rate, gaps between fresh frames and the
time spent acquiring and presenting. Use the same display refresh and the same content
for both binaries. Review slow frames as well as the average.

| Scenario | Comparison |
| --- | --- |
| Full 3D desktop | Drag and resize the same window, cross the panel, and move the head with the windows at rest. Record geometry and depth-map costs. |
| Video | Play the same fullscreen clip, change focus to the other monitor, and return to the desktop. Record the fresh-frame gaps and check visually for a flash. |
| Game | Repeat the same scene with the same renderer and capture settings. Open the launcher and the effects editor and compare the game and viewer separately. |
| Hub | Open and scroll the library and drag a slider in Effects at 4K. Include the compact frame, guide, and controller focus in the visual comparison. |

Run hardware comparisons in an authorized test session. A report from the CPU harness
does not establish the performance of Vulkan presentation, capture, or the compositor.

### Linux capture and desktop follow-up

Set `SPATIALHUB_FRAME_TRACE=1` in the environment of the Vulkan capture viewer. It
reports startup, capture restarts and source changes, KWin window focus, applied
viewer mode, and the viewer's receipt of the desktop-return request. Each line
summarizes up to five seconds or ends when that event is superseded or the
viewer closes. Times are milliseconds from the observed transition. `-1` and
sequence `0` indicate a stage that was not observed. The trace reports the local
receive time of the first usable PipeWire buffer, publication after making it
available to the viewer, the first successful upload or import, and the first
new captured image selected by a successful Vulkan presentation. Each successful
presentation contributes to one count. Captures from before the transition stay
in `old` when shown again. Unidentified non-generated images use `unknown`.
Generated images are counted in `generated` only when both inputs are from
after the transition. Older or unidentified generated images use
`other_generated`. External generators upstream of PipeWire are part of the
captured stream and have no per-image identity here.
These clocks describe the viewer and Vulkan return, with compositor production
time and panel scanout outside the measurement.

The `tools/check_capture_memory.cpp` fixture exercises the real PipeWire
callback and a simulated upload and presentation sequence. A private KWin smoke
can use numbered test frames and `ctl capture-rate` as a preflight. A software
compositor that rejects screencasting can only validate the synthetic path.

Candidate `cb81eb2` keeps owned CPU frame snapshots so a consumer can upload pixels
while PipeWire fills another slot. In a 4K simulation with a consumer blocked for
5 ms, the producer's median fell from 6.73–6.76 ms to 1.63–1.77 ms. With no consumer
holding a frame it rose from 1.44–1.53 ms to 1.61–1.65 ms. The three slots are allocated
on demand and the capture log reports frames dropped when all slots are occupied.

A synthetic desktop drag during a background depth fade took 7.49 ms per map before
and 6.79 ms after. A stable scene with two video maps saved 536,648 bytes of copying
per map with comparable total time. The old and new depth maps were identical.

The background-depth resampler now reuses two horizontally interpolated rows in a
4 KiB workspace. A separate 1920×1080 benchmark included wallpaper depth resampling,
window depth composition and output packing. Median CPU time over 40 paired trials
went from about 6.4 to 1.55 ms per composed map with gaze selection idle and to
1.56 ms with a window selected. The resampler alone went from 5.68 to 0.88 ms.
The benchmark verified depth output byte for byte. These times apply when the
wallpaper depth needs resampling, independently of how often the viewer presents.

The candidate retains the baseline CPU rasterizer. Reusing its worker threads was
faster in a synthetic loop but increased the 4K animated navigation test's full
repaint from 8.16 to 11.51 ms. The retained optimizations reduce preference reads,
library scans, capture requests at startup and unchanged Vulkan descriptor writes.

### Display effects and wallpapers

The fixed-refresh automatic CRT Beam path in `6093fc0` reduces the scan calculation
when one scan fits a display refresh. Across four 4K SDR runs using Vulkan
on llvmpipe, the median render time went from 74.23 to 70.29 ms. Twelve captured
images matched the previous revision pixel for pixel across the tested SDR and HDR
settings, including manual scan and black frame insertion. The HDR comparison
used the existing screen test pattern and rendered the HDR math into an SDR
surface for readback. It verifies the tested pixels, while HDR presentation still
needs a physical display.

In the screensaver settings scan with five virtual outputs, sharing a single settings
read reduced median CPU time from 15.48 to 3.33 µs per scan. For two outputs it
went from 6.22 to 3.16 µs. Steady wallpaper tests with unchanged
files made no further reads of settings contents after the initial load. The
runtime still checks file metadata to detect edits.

## Rendering and capture

- Share the HUD layout and controller focus model. Composite the viewer's HUD on its
  Vulkan output. Keep CPU surfaces available for small and infrequent desktop updates.
- Treat a compositor-owned buffer as busy until its release event. When a surface must
  wait, keep the latest visual state pending.
- Treat buffer ownership and new-frame counts separately from the output's presentation
  rate. Keep the capture handoffs in the comparison.
- Use a separate GPU backend experiment for the large panels. Compare the same interface
  on both paths and include the game's frame pacing before selecting a default.

## Python and native code

The Linux package scripts stage CMake's installed files and native dependencies. The
shipped viewer, compositor capture, ONNX inference, tracking and UI already use native
code. Python under `tools/` serves development and measurement.

| Tools | Decision |
| --- | --- |
| Translation and shader generation (`traducciones.py`, `screensavers.py`, asset generators) | Keep Python. These prepare source assets ahead of time. Benchmark the generated shaders in the runtime. |
| Replay and image analysis (`mide_rastreo.py`, `verifica_weave.py`, `portador_windows.py`, `benchmark_hud.py`) | Keep Python for driving native tests and comparing results, including independent reference implementations. |
| Shared depth producer (`simula-capa.py`) | Keep the Python fixture. The real producer and consumer are the native game layer and viewer. Verify shared frame ordering, ownership and wait times there. |
| Store integrations and wallpaper downloads | Keep their optional external tools isolated from capture and presentation. Measure launch or synchronization separately if users see a delay. |
| Local Windows OpenXR launcher (`windows-port/tools/viewer.py`) | Move its configuration-to-viewer handoff into the shared C++ session code when preparing a Windows package. It duplicates Linux's startup policy and starts another process. Keep `build.py` as development tooling until the Windows target can build in-tree. Bundle the binaries and DLLs with a native installer instead of requiring `install.py`. |

Prefer C++ for frame ownership and scheduling because those paths already share Vulkan,
ONNX Runtime and data types. Measure allocation, copying, synchronization and process
startup before considering a language change. An independent utility can use Rust if
it benefits from an isolated parser or filesystem boundary and has comparable packaging.

## Windows boundary

Keep frame scheduling, HUD layout, controller actions and profile selection common.
Move the platform handles and integration behind capture, input, window and process
adapters. The Linux path should retain DMA-BUF and explicit buffer lifetimes. A Windows
capture backend should start with a GPU texture path and measure the cost of sharing a
frame with Vulkan, alongside any memory fallback. Use the same handoff and HUD scenarios
on both platforms when a Windows candidate exists. See [the platform interfaces](PORT-WINDOWS.md).

In the local Windows prototype, the capture callback copies into a D3D11 texture,
flushes the command stream and waits on a fence for up to 100 ms with the capture mutex
held. It publishes the frame even if this wait times out. Measure fence time and lock
contention first. Any asynchronous replacement must publish a ready frame and protect its
texture until the Vulkan consumer has finished reading. Align the window and monitor
capture entry points and diagnostics before comparing the two platforms.

## Naming and compatibility

Use SpatialHub for the runtime, ShaderHub for the regular-display UI, and English for
new source identifiers, commands and diagnostics. The Linux executables are `spatialhub`,
`spatialhub-panel` and `spatialhub-workshop`. [Public commands and compatibility](../CONTRIBUTING.md#public-commands-and-compatibility)
Renaming internals in small modules keeps their behavioral changes visible in review.

Treat saved settings, Steam launch lines, desktop IDs, service names, environment
variables and Vulkan layer IDs as persistent interfaces. Use a separate change for
each rename that needs compatibility. Verify existing profiles, pinned launchers and
upgrades against a copy of the old layout before changing defaults.
