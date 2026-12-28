/* SpatialHub Linux depth observer ABI 1. See docs/PLUGIN-DEPTH.md.
   This file contains the public interface covered by LICENSE section 6.1. */
#ifndef SPATIALHUB_DEPTH_H
#define SPATIALHUB_DEPTH_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SHP_DEPTH_ABI_VERSION 1u
#define SHP_DEPTH_ENTRY_SYMBOL "shp_depth_entry"

/* Exactly one source per map. All four carry processed relative depth,
   never a raw device buffer or a distance in physical units. */
enum ShpDepthSource {
  SHP_DEPTH_DESKTOP = 1,   /* desktop composition, including window geometry */
  SHP_DEPTH_FIXED = 2,     /* fixed depth map supplied to the viewer */
  SHP_DEPTH_GAME = 3,      /* converter used game-provided depth */
  SHP_DEPTH_CONVERTER = 4  /* converter used other input, including image-based estimates */
};

typedef struct ShpDepthHost {
  uint32_t struct_size, abi_version;
  const char *plugin_id, *plugin_dir, *config_path, *state_dir, *desktop;
} ShpDepthHost;

typedef struct ShpDepthFrame {
  uint32_t struct_size, abi_version;
  uint32_t source;                    /* one ShpDepthSource */
  uint32_t width, height;             /* map dimensions, in samples */
  uint32_t row_stride, pixel_stride;  /* bytes */
  uint64_t sequence;                  /* first delivered map is 1 */
  uint64_t monotonic_ns;              /* delivery time, not capture time */
  /* Top left first. Read samples[y * row_stride + x * pixel_stride].
     One unsigned byte per sample, 0 far to 255 near. Skip padding.
     The frame and storage are borrowed only for the duration of frame(). */
  const uint8_t *samples;
} ShpDepthFrame;

typedef struct ShpDepthObserver {
  uint32_t struct_size, abi_version;
  /* All three callbacks are mandatory, synchronous and on the viewer thread.
     The host remains valid through close. Return NULL from open to decline. */
  void *(*open)(const ShpDepthHost *host);
  void (*frame)(void *observer, const ShpDepthFrame *frame);
  void (*close)(void *observer);
} ShpDepthObserver;

typedef const ShpDepthObserver *(*ShpDepthEntry)(uint32_t host_abi);
/* A module exports this symbol and returns a static descriptor or NULL. */
const ShpDepthObserver *shp_depth_entry(uint32_t host_abi);

#ifdef __cplusplus
}
#endif
#endif
