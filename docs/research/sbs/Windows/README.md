# Windows SBS check at 1920 × 1080

**Partial verification.** The Windows x64 effect chain generated two
views with depth-dependent displacement. Wine 11.23 ran the test executable
with SwiftShader Device (Subzero) in a separate filesystem namespace.
The experiment used synthetic textures and the same local Depth3D 2.0.7
files as the [Linux check](../Compiler/README.md). It used no physical
GPU, game, display server, camera or Windows VM.

The test built [Windows revision `e754fa7`](https://github.com/the-cave-dweller/SpatialHub/commit/e754fa721939e103eba5f8bc8fbc9a7998e32280).
The executable linked the production Windows device, ReShade FX compiler
and effects chain. A small test harness replaced the viewer shell. The supplied [profile](../Half%20SBS.conf.example)
was mounted read-only and loaded through the Windows settings reader.
The probe checked the viewer route, SBS mode 0, depth mode 1, eye swap off
and theater mode off. Only the control runs changed those settings in memory.

## Observations

At frame four the profile gave **6.169, 13.466, 20.505 and 24.198 pixels**
of offset from near to far. These are right minus left in the 960 × 1080
half-images. The largest difference from the Linux CPU measurement was
0.014 pixels. The geometry checker accepted 216 patches and all 216 aligned
vertically. The 90th minus 10th percentile of the horizontal matches was
18 pixels. Let the chain warm up before comparing frames. Frame one after
changing depth mode included history from the previous mode.

| Frame four | Near | Mid | Far | Sky | Horizontal spread |
| --- | ---: | ---: | ---: | ---: | ---: |
| Depth mode 0 | 10.499 | 8.950 | 8.693 | 8.656 | 1.9 |
| Unchanged profile | 6.169 | 13.466 | 20.505 | 24.198 | 18.0 |
| Eyes swapped | −6.169 | −13.466 | −20.505 | −24.197 | 18.0 |
| No depth map | 24.197 | 24.198 | 24.197 | 24.198 | 0.0 |

All four signs flipped when swapping eyes. Without a map, the checker
correctly reported a uniform shift. A positive checker result alone also
accepts mode 0, whose near-to-far ordering is opposite to the profile.

The device reported no `VK_KHR_external_memory_win32`. This test covers
the effects output before presentation. It cannot confirm import of a
game texture, Windows Graphics Capture, monitor output, native Windows
performance or 4K operation on this backend.

## Reproducing the check

Use Linux with Bash, Git, LLVM MinGW x64, Vulkan headers and an import
library for Windows, SPIR-V headers, glslangValidator, spirv-val, CMake,
Wine, bubblewrap, Python 3, NumPy and Pillow. The test used Clang 23.1.7.
The toolchain header supplies time and process declarations for MinGW.
The application sources remain unchanged.

Export these variables as absolute paths before running the commands.

| Variable | Path |
| --- | --- |
| `SPATIALHUB_REPO` | Local Git repository containing the Windows commit above |
| `SBS_RESEARCH` | The `docs/research/sbs` folder containing this study |
| `LOCAL_SHADER_DIR` | Local folder with Depth3D.fx and both headers |
| `SWIFTSHADER_DIR` | Dedicated folder with the Windows x64 CPU driver and its manifest |
| `CXX` | LLVM MinGW's `x86_64-w64-mingw32-clang++` |
| `WIN_INC` | Windows include directory containing `vulkan/vulkan.h` |
| `VK_IMPORT` | Windows Vulkan import library, e.g. `libvulkan-1.a` |

If a shallow clone lacks the Windows commit, fetch that revision before
running the test. The commands leave synthetic readbacks in a new temporary
folder. Compare the offsets in the final four rows with the table above.
Numeric rounding can vary with the driver.

```bash
set -euo pipefail
scratch=$(mktemp -d)
cd "$scratch"
cp "$SBS_RESEARCH"/Windows/{win-render.cpp,toolchain.hpp,cross.sh,winshaders.sh,winrun.sh} .
mkdir -p wintree winobj winout profile/spatialhub/{reshade/Shaders,effects}
git -C "$SPATIALHUB_REPO" archive e754fa721939e103eba5f8bc8fbc9a7998e32280 \
    src capa third_party/reshadefx shaders/efx_prof.frag shaders/fs.vert cmake | tar -x -C wintree
cp "$LOCAL_SHADER_DIR"/{Depth3D.fx,ReShade.fxh,ReShadeUI.fxh} profile/spatialhub/reshade/Shaders/
cp "$SBS_RESEARCH/Half SBS.conf.example" profile/spatialhub/effects/sbs-probe.conf
bash winshaders.sh
for src in wintree/src/{efectos,efectos_vk,ajuste,util,vkdev,windows/plataforma}.cpp \
           wintree/third_party/reshadefx/*.cpp
do
    bash cross.sh "$src"
done
bash cross.sh link
bash winrun.sh "$SWIFTSHADER_DIR" profile winout 1920
cp "$SBS_RESEARCH/Compiler/measure.py" "$SBS_RESEARCH/check_sbs.py" .
python3 -B measure.py winout/*.rgba > frames.jsonl
python3 -B measure.py --check winout/*-3.rgba > geometry.jsonl
cat geometry.jsonl
pwd
```

The SwiftShader directory must contain the x64 `vk_swiftshader.dll` and
`vk_swiftshader_icd.json`. The harness binds the DLL as the native Vulkan
library in the disposable Wine environment and requires a single CPU
device. It writes raw synthetic images to the scratch output folder.
See [per-frame results](frames.jsonl) and [frame-four geometry](geometry.jsonl).
The tested SwiftShader DLL had SHA-256
`5fc4c1821ae25c818fc686f018cb8a1e29ed1f859798a581d053c4de6156f8a1`.
The [input checksums](../Compiler/compiler.txt) identify the profile and shader files.
No binaries or third-party shaders are included.
