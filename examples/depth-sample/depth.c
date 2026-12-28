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
