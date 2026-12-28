/* SpatialHub desktop adapter ABI 1 for Linux. See docs/PLUGIN-DESKTOP.md.
   This file contains the public interface covered by LICENSE section 6.1. */
#ifndef SPATIALHUB_DESKTOP_H
#define SPATIALHUB_DESKTOP_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define SHD_ABI_VERSION 1u
#define SHD_ENTRY "shd_desktop_entry"

/* Capabilities are independent. Only window tracking is mandatory. */
enum ShdCapability {
  SHD_WINDOWS = 1u, SHD_OUTPUTS = 2u, SHD_STACK = 4u,
  SHD_SET_STATE = 8u, SHD_CLOSE = 16u, SHD_PLACE = 32u, SHD_MOVE_OUTPUT = 64u,
  SHD_SHOW_DESKTOP = 128u, SHD_CAPTURE_WINDOW = 256u, SHD_CAPTURE_OUTPUT = 512u
};
enum ShdWindowState {
  SHD_ACTIVE = 1u, SHD_MINIMIZED = 2u, SHD_MAXIMIZED = 4u, SHD_FULLSCREEN = 8u,
  SHD_ABOVE = 16u, SHD_BELOW = 32u, SHD_ALL_DESKTOPS = 64u, SHD_ATTENTION = 128u,
  SHD_CLOSEABLE = 256u, SHD_SKIP_TASKBAR = 4096u, SHD_MOVABLE = 32768u,
  SHD_RESIZABLE = 65536u, SHD_SKIP_SWITCHER = 262144u
};
typedef struct ShdWindow {
  uint32_t struct_size;
  const char *id, *app_id, *title;
  uint32_t pid, states;
  int32_t x, y, width, height;
  int32_t client_x, client_y, client_width, client_height;
  int32_t window_type; /* NETWM type, -1 if unknown */
} ShdWindow;
typedef struct ShdOutput {
  uint32_t struct_size;
  const char *name;
  int32_t x, y, width, height, pixel_width, pixel_height;
  uint32_t refresh_millihz;
} ShdOutput;
typedef struct ShdSnapshot {
  uint32_t struct_size;
  void *context;
  int (*window)(void *, const ShdWindow *); /* bottom to top if SHD_STACK */
  int (*output)(void *, const ShdOutput *);
} ShdSnapshot;
typedef struct ShdRequest {
  uint32_t struct_size, operation; /* exactly one SHD_* action */
  const char *id, *output;
  uint32_t states, enabled;
  int32_t x, y, width, height;
} ShdRequest;
typedef struct ShdStream {
  uint32_t struct_size, node_id;
  int32_t remote_fd; /* transfer an authorized PipeWire remote, or -1 for the session server */
} ShdStream;
typedef struct ShdDesktop {
  uint32_t struct_size, abi_version;
  void *(*open)(const char *desktop, const char *plugin_dir, const char *config_path);
  void (*close)(void *);
  uint32_t (*capabilities)(void *);
  int (*fd)(void *); /* borrowed poll descriptor */
  int (*dispatch)(void *); /* nonblocking, 1 changed, 0 quiet, -1 disconnected */
  int (*snapshot)(void *, const ShdSnapshot *); /* synchronous, 1 complete */
  int (*request)(void *, const ShdRequest *); /* optional, 1 accepted */
  int (*capture)(void *, uint32_t operation, const char *target, ShdStream *); /* optional, 1 granted */
} ShdDesktop;
typedef const ShdDesktop *(*ShdDesktopEntry)(uint32_t host_abi);
#ifdef __cplusplus
}
#endif
#endif
