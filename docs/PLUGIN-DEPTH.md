# Read-only depth observers on Linux

A [depth observer](../include/spatialhub/depth.h) receives a processed CPU depth map when the viewer successfully submits an available map for upload. This interface never requests capture, enables conversion, initiates a GPU readback or supplies an RGB image. A viewer can run an entire session without delivering a map.

## Enable access

Install a [plugin ZIP](PLUGIN-API.md) with the following manifest. The module must be a native shared library for the viewer's architecture.

```ini
id = depth-sample
name = Depth sample
abi = 1
version = 1.0.0
min_spatialhub = 4.0
category = tools
requires = viewer
enabled = 0
depth_observer = depth.so
```

Run `spatialhub plugin enable depth-sample` and start a new viewer session. An observer needs an explicit enabled choice for its plugin ID even if the manifest sets a different default. The viewer checks that choice at startup. Existing settings for the same ID carry over on update. Run `spatialhub plugin disable depth-sample` and restart the viewer to stop delivery. Starting with `SPATIALHUB_PLUGINS=0` skips loading observers.

Only enable trusted code. Native plugins run inside the viewer with its permissions. The read-only contract describes what the host provides and permits. It cannot sandbox native code. Depth can reveal scene structure and window geometry.

## How SpatialHub gets depth

| Input | What reaches SpatialHub | When a plugin can use it |
| --- | --- | --- |
| Game on the Linux host | The [game layer](../capa/protocolo.h) publishes depth from a native render target or the input to DLSS. The [reader](../src/profjuego.h) matches the active game. [DepthNet](../src/depth.cpp) uses a usable scene when game depth is enabled. | The processed map reports `SHP_DEPTH_GAME` when this source was used. A menu or a stale or flat scene can cause a hold or fallback. |
| Windows VM in provider mode | The [provider](../src/provider_depth.h) publishes a 480 × 270 plane. The [Linux receiver](../src/provider_input.h) checks the active session leases and freshness before the converter resamples the plane. | A valid remote map can also report `SHP_DEPTH_GAME`. ABI 1 does not distinguish guest, native and DLSS producers. A connected VM alone is insufficient. |
| Window, game or video without usable game depth | The viewer can derive a relative map from the image with the selected model or performance mode. A window capture supplies color to the host, never a game's render targets. | A successful image conversion reports `SHP_DEPTH_CONVERTER`. On a flat or direct presentation path conversion may be off. |
| Desktop | The [desktop session](../src/linux/desk_session.cpp) composes a map from surfaces, window geometry and available embedded depth. | `SHP_DEPTH_DESKTOP` is delivered on a successful desktop map update while the desktop is unlocked. Installing KDE utilities alone cannot create this path. |
| Fixed map | A map supplied to the [viewer](../src/vkview.cpp) for a fixed-depth scene or test. | Use `SHP_DEPTH_FIXED` to test scaling and indexing. There may be a single delivery. |

For a near-object indicator, sample a small region and smooth several valid maps. For an overlay, discard history on a source or size change, hide it when updates become stale and reinitialize on the next valid map. A center pixel can belong to a subtitle or a menu. Validate the region before acting on it.

Weft has a [separate per-frame reader](../src/game_depth_reader.h) for matching game depth to real frames. This observer is unsuitable for replacing Weft's synchronization, physical measurement, precise occlusion on generated frames or writing into the game's buffers. It never starts a VM, changes a compositor or selects another GPU.

## Understand the map

Each callback describes one map with exactly one `source`. Width and height are map dimensions. They can change and often differ from the image or monitor dimensions.

| Source | Origin | Pixel stride |
| --- | --- | --- |
| `SHP_DEPTH_DESKTOP` | Full 3D desktop composition, including window geometry and any embedded depth | 2 bytes |
| `SHP_DEPTH_FIXED` | A fixed map supplied to the viewer, normally delivered once | 1 byte |
| `SHP_DEPTH_GAME` | The converter used game-provided depth for this map | 1 byte |
| `SHP_DEPTH_CONVERTER` | Other converter output, including image estimates and fallback depth | 1 byte |

The game flag follows the input actually used. A scene in the same game can switch to estimated depth. Converter maps include processing such as overlay corrections and precede color guidance, finer sampling and per-eye distribution. The observer cannot access the original game Z buffer, identify its producer, reconstruct metric distances or assume exact correspondence to a displayed frame.

Read one byte at `samples[(size_t)y * row_stride + (size_t)x * pixel_stride]` from the top left. Both strides are in bytes. Skip all padding, including the desktop's second byte, which may contain a tilt pivot. Values range from 0 (far) to 255 (near). Divide by 255 for a relative value in [0, 1]. No value is reserved for missing data. The support plane and metric scale are unspecified.

The sequence starts at 1 per viewer session. The timestamp uses a monotonic clock in nanoseconds at delivery. Neither identifies a captured or presented frame. Map updates can be irregular. Reusing a previous map, a failed upload, an obsolete conversion, an unsupported GPU-only path or a locked Full 3D desktop produces no new callback. A quiet interval has no reason code. Never assume stale data represents the current scene.

## Implement the callbacks

Export `shp_depth_entry` with C linkage and return a static descriptor for a supported ABI. The observer ABI and the plugin manifest ABI are checked independently. Check structure sizes before reading fields. Return null from `open` to decline startup. Keep exceptions inside the module.

The viewer calls `open`, `frame` and `close` synchronously on its own thread. It keeps the host and its strings valid through `close`. A frame and its sample pointer expire as soon as `frame` returns. Do not write to them, retain them, wait for another thread or perform blocking I/O. Copy only the information needed for deferred work into bounded plugin storage. Stop any workers before returning from `close`. The library may unload immediately.

This small observer remembers the most recent center sample in memory. It is included in [the depth sample](../examples/depth-sample/).

```c
#include <spatialhub/depth.h>
#include <stddef.h>
#include <stdlib.h>

static void *start(const ShpDepthHost *host) {
    if (!host || host->struct_size < sizeof(*host) ||
        host->abi_version != SHP_DEPTH_ABI_VERSION) return NULL;
    return calloc(1, sizeof(uint8_t));
}

static void observe(void *state, const ShpDepthFrame *map) {
    if (!map || map->struct_size < sizeof(*map) ||
        map->abi_version != SHP_DEPTH_ABI_VERSION ||
        !map->samples || !map->width || !map->height) return;
    const size_t y = map->height / 2, x = map->width / 2;
    *(uint8_t *)state = map->samples[y * map->row_stride + x * map->pixel_stride];
}

const ShpDepthObserver *shp_depth_entry(uint32_t abi) {
    static const ShpDepthObserver api = {
        sizeof(ShpDepthObserver), SHP_DEPTH_ABI_VERSION, start, observe, free
    };
    return abi == SHP_DEPTH_ABI_VERSION ? &api : NULL;
}
```

Build from the SDK or source directory. Add your license and any required notices when distributing a package.

```sh
cc -std=c11 -Iinclude -fPIC -shared examples/depth-sample/depth.c -o depth.so
python3 -m zipfile -c depth-sample.zip examples/depth-sample/plugin.conf depth.so
spatialhub plugin install depth-sample.zip
spatialhub plugin doctor depth-sample
spatialhub plugin enable depth-sample
```

Run `python3 tools/test_plugin_depth.py` from the Linux source tree to compile a C module and exercise the production loader using synthetic CPU maps. It tests explicit enablement, ABI rejection, callback lifetime, source selection, stride handling and suppressed delivery. It does not start the viewer or exercise a live capture session.
