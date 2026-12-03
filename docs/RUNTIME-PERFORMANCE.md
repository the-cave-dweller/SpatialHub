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

## Naming and compatibility

Use SpatialHub for the runtime, ShaderHub for the regular-display UI, and English for
new source identifiers, commands and diagnostics. New public commands use `spatialhub`.
Renaming internals in small modules keeps their behavioral changes visible in review.

Treat saved settings, Steam launch lines, desktop IDs, service names, environment
variables and Vulkan layer IDs as persistent interfaces. Use a separate change for
each rename that needs compatibility. Verify existing profiles, pinned launchers and
upgrades against a copy of the old layout before changing defaults.
