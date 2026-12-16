# Side-by-side output for SpatialHub

Feasibility study · Linux viewer and Windows x64 under Wine · 16 December 2026

**Start with Half SBS in the viewer.** The installed Depth3D.fx 2.0.7 produces a pair from a single image and a usable depth map. SpatialHub can run it in the flat capture path, keeping the panel's optical processing out of the output. A compatible receiver must decode the pair. A conventional display in 2D mode will show two pictures next to each other.

The proposed **SBS Output** would be independent of the source selector. A valid pair can come from a game, a video or a depth reconstruction. The destination should handle each pair the same way. Only the game and the live source checks can establish that the game's own stereo mode is active.

## Receiver test without a game

Download [receiver.html](receiver.html) using GitHub's **Download raw file** button and open the saved file in a browser. Its controls are in Spanish. Select the receiver layout and height. Full screen is optional. The page does not change system settings, send data or issue monitor commands. Its PNG control exports an exact-size pattern. Browser scaling can affect the physical signal, so confirm the active input timing at the receiver.

Check one eye at a time. The cyan L belongs to the left eye, the amber R to the right. Both should see a circular centre ring, aligned crosses and all four corners. On an ordinary 2D display the Half layout intentionally shows narrow ellipses. Swap once to confirm the order. The six Half/Full layouts at heights of 720, 1080 and 2160 pixels passed offscreen checks for encoded size, centre position and order in both directions. These are mathematical layouts, not a list of supported monitor timings.

Pre-rendered targets are available in [1080p Half](Patterns/sbs-half-1920x1080-lr.png), [1080p per eye Full](Patterns/sbs-full-3840x1080-lr.png) and [2160p Half](Patterns/sbs-half-3840x2160-lr.png). An independent pixel comparison verified that the two halves are identical outside the eye labels.

If your screen offers 3D through its own menu or a vendor utility, please include the results in a [monitor support request](MONITOR-REQUEST.md). The manual template also works when the settings panel does not offer a request button.

## What we measured

The Linux CPU Vulkan experiment used the actual viewer effect chain from commit `d15e793` (3.5.4), the locally installed shader and four textured planes. Readback was after the last effect, before lens mapping, display presentation, cursor or UI. The test did not involve a running game, an HDMI signal, a camera or a physical display.

| Observation | Consequence |
|---|---|
| All ten emitted shader modules across 1080p and 4K passed SPIR-V validation. The technique has four graphics passes. | This exact shader works in the tested effect compiler. Check other shader versions independently. |
| At 1080p, right-minus-left offsets for near to far planes were about +6.2, +13.5, +20.5 and +24.2 px with reverse depth. | Separation varies with the scene. These are measured sample offsets, not a recommended comfort setting. |
| Without depth, all four planes moved about +24.2 px at 1080p. | A displaced copy can look like a pair. Track the source and freshness of depth. A visual check alone is insufficient. |
| The first frame after a setting change differed from the following frames. | Allow the chain to settle before measuring. Compare multiple distinct scenes for live validation. |
| The fixed preset produced similar absolute offsets at 1080p and 4K. | The relative effect changes with resolution. Compare disparity as a fraction of one displayed eye's width and cap by the receiver's comfort limits. |

The [Linux run](Compiler/README.md) used Lavapipe. The [Windows x64 run](Windows/README.md) used the same effect profile on SwiftShader in Wine at 1080p. The largest difference between the two settled measurements with the test profile was 0.014 px. The Windows software driver lacked the external-memory extension needed to test game texture import. Real-time performance, DirectX capture and a physical receiver remain open tests.

## Try the same settings in an isolated viewer

[Half SBS.conf.example](Half%20SBS.conf.example) is a test profile. This study leaves all installed profiles alone. The effect and its include files must already be present. Keep the effect in the **viewer**, with an SDR input, a depth-capable build, and a flat output that shows the whole frame. Leave the optical weave, camera, lens control, game hooks and any second stereo effect off.

* Select `Stereoscopic_Mode = 0` for Half SBS. Put Depth3D last so later filters do not sample across the centre or treat two eyes as a single scene.
* Select `Depth_Map = 1` for the tested viewer. Version 2.0.7 reads the raw texture and defaults to conventional depth. SpatialHub writes reversed Z. Check a near object and the background after changing the source. Other runtimes can use different conventions.
* Start with `Eye_Swap = 0`. Confirm the view order with labelled eye patterns on the actual receiver. A shader swap and a monitor swap can cancel each other.
* Feed the depth estimator the original 2D image. If a source is already stereo, skip Depth3D and preserve the original pair. Do not run depth estimation over two packed views as if they were one camera image.

The tested local file has SHA-256 `ae9cf20f09a99975df91045dd82e657f29a67a15195834fd008283e3690322d9`. It is not bundled. The current [upstream Depth3D project](https://github.com/BlueSkyDefender/Depth3D) also offers SuperDepth3D. Its [DoubleBuffer_Mode](https://github.com/BlueSkyDefender/Depth3D/wiki/Shader-Adjustments) exposes a wide texture for ReShade add-ons. Consuming that texture would need separate integration and validation in our viewer.

## Choose a destination

| Receiver | Evidence | First test |
|---|---|---|
| [LG D2342P](https://www.lg.com/ir/products/documents/Manual.pdf#page=19) | Its manual lists Half SBS over HDMI video timings, including 1080p at 50/60 Hz. [Page 14](https://www.lg.com/ir/products/documents/Manual.pdf#page=14) describes the monitor setting. | 1920 × 1080 at 60 Hz, two 960 × 1080 halves. Select the monitor's SBS mode. |
| [EIZO DuraVision FDF2301-3D](https://www.eizo.com/products/duravision/fdf2301-3d/) | This glasses-free monitor lists Side by Side among its own input modes. | Verify accepted timing, aspect and eye order for that model first. |
| [ROG XREAL R1](https://tutorials.xreal.com/docs/glasses/r1/osd/3d-mode/?__tutorial_locale=manual) | The instructions distinguish compressed 1920 × 1080 and full-width 3840 × 1080. | Verify Half first, then Full from a full-resolution pair. |
| [Acer SpatialLabs](https://www.acer.com/us-en/spatiallabs) | SpatialLabs Go and Player describe SBS content. | Treat the vendor application as a possible receiver. Verify model, platform and live game input separately. |
| [Epson Home Cinema 5040UB](https://files.support.epson.com/docid/cpd5/cpd51749/source/specifications/reference/plhc5040ub_ube/spex_video_display_format_plhc5040ub.html) | The projector's table lists SBS at specific HDMI video timings. | Test a supported HDMI mode with the projector's 3D setting. |

These are candidates from manufacturer documentation. None has been tested on hardware here. An autostereoscopic panel that takes only pre-mapped pixels will need its own optical mapping or vendor runtime. A display reporting 1920 × 1080 can still lack SBS decoding. Keep the mode opt-in per receiver, connector and timing.

## Integration plan

1. **Identify the source separately from the output.** Keep a synchronized pair from an approved stereo source intact. Apply one conversion to monoscopic content only when the viewer has usable depth. Distinguish game-provided depth, viewer-estimated depth, a reconstructed pair and source-rendered stereo in the UI. One game’s stereo option cannot establish support in other games.
2. **Prepare stereo once.** Choose one of the existing paired input, the final stereo effect, or the viewer's own left and right samples. For the latter, take the samples before crosstalk correction and panel mixing. Derive coordinates from each eye's local pixel centre, constrain filtering to that eye, and use the same source time for both halves. Skip a second stretch, warp, or swap.
3. **Present on the cabled GPU.** Use the monitor selected by the viewer, independently of the GPU that produced the image. Keep the final pass local to the display whenever possible. For VirtualHub, keep user controls on Linux and carry source timing and layout alongside the VM window. Never switch the whole desktop into SBS for a windowed game.
4. **Match the receiver.** Require an explicit mode and a supported operating-system timing. Preserve letterboxing per eye. Render the viewer controls and cursor at matching positions for both eyes at the screen plane. Test readability of baked-in game HUDs, thin edges, transparent surfaces and newly visible background areas.
5. **Handle failure visibly.** With no valid map, a stale frame or a lost target, stop synthesizing stereo. For a receiver already locked in SBS, duplicate a single safe view into both halves until it exits 3D mode. For ordinary output, return to a single flat picture. Restore on focus loss, hot unplug, cancellation or plugin removal. A flat scene alone must not repeatedly toggle modes.
6. **Keep protected games viewer-only.** No process probing, injected effects, game hooks or OEM controls. Use only permitted window capture with viewer-side reconstruction, or an allowed already-packed image. Stop when capture is unavailable.

### Resource estimate

At 3840 × 2160, the two full-size effect targets (RGBA16F and R16F) hold about 79.1 MiB of uncompressed texels. The viewer's two existing RGBA8 buffers at that size hold another 63.3 MiB and the three shared 960 × 540 RG16F depth planes hold about 5.9 MiB. Only some of that storage would be incremental in an existing effects session. These are size estimates. They exclude allocation alignment, smaller textures, capture, inference, frame generation, presentation, and driver overhead. Read RSS and actual GPU allocations separately in a game test.

The prototype's 4K colour output still used 960 × 540 depth. Check thin objects against distant backgrounds, HUD masking and motion before assuming extra output pixels improve boundaries. One full 3840 × 2160 RGBA8 copy per frame at 120 Hz would move 3.98 GB/s of payload. Prefer packing on the destination GPU when feasible. Avoid a second cross-GPU copy of an already packed pair.

### Two separate milestones

* **Half SBS** can reuse the existing effect chain at the source resolution. At 1920 × 1080 this packs two 960 × 1080 views. The receiving display restores their aspect. The tested shader outputs this layout directly.
* **Full SBS** at 3840 × 1080 requires two independent 1920 × 1080 views and a suitable destination timing. Upscaling a half-width view cannot recover the missing detail. Prefer a direct pack of the viewer's existing per-eye samples or a genuine full-width stereo input. Only the CPU layout checks below cover Full SBS.

### Boundaries in the current code

Checked against [the Linux source](https://github.com/the-cave-dweller/SpatialHub/tree/d15e793bd811e757c0dc7e7a13d3388ded36547e) and [the Windows source](https://github.com/the-cave-dweller/SpatialHub/tree/e754fa721939e103eba5f8bc8fbc9a7998e32280). The main test uses Linux and Lavapipe. The Windows comparison uses an x64 test executable under Wine with a software driver. Neither reads a live game surface.

| Source | Relevant behavior |
|---|---|
| `src/vkview.cpp`, `src/shaderhub.h` | The flat capture path can request depth for effects on demand. Builds without the depth converter disable depth-dependent effects. |
| `src/efectos.cpp`, `src/efectos_vk.cpp`, `shaders/efx_prof.frag` | The effect sees reversed depth with a 1000-unit far plane. The viewer's test back buffer is RGBA8. Validate HDR separately. |
| `src/vkweave.cpp`, `shaders/weave.frag` | The effect output becomes the source for display. Flat output can pass the whole frame. The stereo branch exposes L and R before the panel-specific math. Existing SBS input options describe how to read a source. |
| `src/viewer_stages.h`, `include/spatialhub/plugin.h` | The current plugin entry point runs at the frame stage before effects. The viewer owns final presentation. For a general output plugin, add a versioned output selection in the host while keeping old plugins on the current default. |

A profile is enough for the isolated effect experiment. A production integration still needs per-display selection, depth-loss handling, per-eye controls and physical validation. A future plugin could provide receiver profiles through the SpatialHub plugins repository.

## Offline reproduction

Run from this directory with Python 3, NumPy, Pillow, FFmpeg and FFprobe.

```sh
python3 -B verify_results.py
python3 -B check_sbs.py --self-test
python3 -B reference.py ../../../samples/sbs_test.mp4
```

[verify_results.py](verify_results.py) compares all 48 readbacks, the four depth and eye-order conditions and the profile checksum. [reference.py](reference.py) checks pixel placement and reverse-depth ordering. [results.json](results.json) records eight layout cases covering half/full, swapped/normal and two resolutions. The full-width 1920 × 540 sample preserved every decoded luma pixel across eight split-and-rejoin checks. Geometry detection was inconclusive for those eight frames. The sample tests transport only.

[check_sbs.py](check_sbs.py) checks textured patches and horizontal variation. [Five controls](controls.jsonl) cover duplicates, uniform displacement, vertical mismatch, unrelated views and variable displacement. Positive geometry can come from either reconstructed or native stereo. It cannot establish native stereo or identify the producer.

### Acceptance tests still needed

- Use a real SBS receiver and a windowed game in each OS. Confirm a labelled eye pattern, a near occluder, a readable HUD and a distant object. Reverse eyes once, then switch back.
- Measure display cadence and latency at the negotiated timing, including frame generation on and off. Check for asymmetric edge artifacts and transitions between loading, menus and play.
- Try the VM path with a clean paired source and color-only input separately. Check the destination after moving the cable to the other GPU.
- Confirm that losing depth, closing the game or disabling the output restores normal viewing without changing user settings.
