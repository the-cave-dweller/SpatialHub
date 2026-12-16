# Depth3D compilation and offscreen SBS measurement

SpatialHub 3.5.4 produced two horizontally displaced views from one colour
image and four known depth levels. The supplied [research profile](../Half%20SBS.conf.example)
worked unchanged. Use the **viewer route with depth**, `Stereoscopic_Mode = 0`,
`Depth_Map = 1`, `Eye_Swap = 0` and `Theater_Mode = 0` for this test. Check
for a valid depth source before accepting a stereo result. The no-depth
control produced a convincing horizontal shift that was constant across
the whole image.

## What ran

The runner extracted SpatialHub commit
`d15e793bd811e757c0dc7e7a13d3388ded36547e` with `git archive` and used
`efectos::compilar` and the bundled ReShade FX compiler. It used unedited
local copies of Depth3D.fx 2.0.7, ReShade.fxh and ReShadeUI.fxh. The
optional DM_Mask.png was absent. No third-party shaders are included here.

At both resolutions the compiler returned **26 controls, no diagnostics
and five modules**. All ten modules passed `spirv-val --target-env vulkan1.3`.
One vertex entry serves four graphics passes. DepthBuffer writes texDM,
zbufferLM writes texzBuffer, AverageLuminance writes a 128 × 128 intermediate,
and StereoOut writes the final image. Both depth intermediates are full
size. There are no compute passes.

The Linux viewer's `CadenaEfectos` processed four frames per condition
using Vulkan on Lavapipe. `efectos::cargar` read the test profile in a
temporary home. Readback used `imagenSalida()` directly after the effects
and before any viewer stereo conversion or monitor interlacing.

## Results

Each number is a horizontal offset in pixels of **one squeezed half**,
measured as right minus left. The table reports frame four. The four strips
run from nearest at the top to farthest at the bottom. The final column is
the 90th minus 10th percentile of integer patch offsets from the independent
geometry checker.

| Full frame | Condition | Near | Mid | Far | Sky | Spread |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| 1920 × 1080 | Default depth mode 0 | 10.50 | 8.95 | 8.69 | 8.66 | 2 |
| 1920 × 1080 | Profile, depth mode 1 | 6.17 | 13.45 | 20.50 | 24.20 | 18 |
| 1920 × 1080 | Profile with eyes swapped | −6.17 | −13.45 | −20.50 | −24.20 | 18 |
| 1920 × 1080 | Profile without a depth map | 24.20 | 24.20 | 24.20 | 24.20 | 0 |
| 3840 × 2160 | Default depth mode 0 | 10.50 | 8.95 | 8.69 | 8.66 | 2 |
| 3840 × 2160 | Profile, depth mode 1 | 6.17 | 13.45 | 20.50 | 24.20 | 18 |
| 3840 × 2160 | Profile with eyes swapped | −6.17 | −13.45 | −20.50 | −24.20 | 18 |
| 3840 × 2160 | Profile without a depth map | 24.20 | 24.20 | 24.20 | 24.20 | 0 |

The profile gave 213 vertically aligned matches out of 213 accepted at
1080p and 215 out of 215 at 2160p. The checker classified both as
`stereo-like`. It also accepted the default depth mode despite its much
smaller spread and opposite depth ordering. The known planes and eye swap
are necessary controls. Both missing-depth outputs were classified as
`flat-or-uniform-shift`.

The second pass reads a luminance texture written later in the chain.
Discard the first frame after changing depth mode for this comparison.
At 1080p the near strip changed from 13.18 to 6.17 pixels between the
first and second frames of mode 1. Frames two through four agreed to
the reported precision. The default divergence of 25 gave essentially
the same offsets in pixels at both resolutions. This halves the relative
disparity at 4K compared with 1080p.

## Input and interpretation

* `src/efectos.cpp` sets ReShade level 60800, Vulkan renderer 0x20000,
  RGBA8 format 28, 8 bits, colour space 1 and the actual buffer dimensions.
  The depth macros select reversed Z, far plane 1000 and multiplier 1
  with no mirroring, vertical flip or logarithmic conversion.
* The source is a deterministic grayscale texture in RGBA8. Its depth
  image is 960 × 540 R8G8 with red samples 255, 32, 4 and 0 from top to
  bottom and green zero. The two-byte refinement switch is off.
  `src/efectos_vk.cpp` and `shaders/efx_prof.frag` prepare a 960 × 540
  RG16F depth texture, near distance 2 and far distance 1000.
  Depth3D reads the raw depth sampler and uses its own depth-mode switch.
* `measure.py` fits horizontal shifts by normalized correlation on the
  interiors of each strip, with parabolic refinement around the best
  integer shift. The separate [checker](../check_sbs.py) measures
  alignment on textured patches across the two halves.
* Half SBS packs 960 × 1080 or 1920 × 2160 pixels per eye. A receiver
  must restore the display aspect ratio and avoid a second depth warp.
  This test does not establish native game stereo, display compatibility,
  frame rate, viewing comfort or performance with a live depth source.

## Reproduction

From this folder on Linux, provide a local Git repository containing the
commit, the local shader directory and the path to the CPU Vulkan library.

```sh
python3 run.py "$SPATIALHUB_REPO" "$LOCAL_SHADER_DIR" "$LAVAPIPE_LIBRARY"
```

The runner needs Python 3.12 or later, NumPy, Pillow, Git, a C++20 compiler
named g++, CMake, Vulkan headers and loader, SPIR-V headers, glslangValidator,
spirv-val and Lavapipe. It creates a temporary build and profile, restricts
Vulkan to the supplied CPU driver, checks for a single CPU device and reads
32 frames without opening a window. It prints the results and removes
that temporary tree on exit.

See [compiler output](compiler.txt), [per-frame measurements](frames.jsonl)
and [frame-four geometry](geometry.jsonl). The condition keys are
`default` for mode 0, `reverse` for the unchanged profile, `swap` for
the reversed eye order and `flat` for missing depth. Frame indices start
at zero. Each strip entry contains offset and peak correlation.
