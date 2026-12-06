/* compositor_card.cpp — (2.6.20) the compositor's card from zwp_linux_dmabuf_v1's default feedback (see compositor_card.h) */
#include "../compositor_card.h"

#include "../gpus.h"
#include "../util.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <sys/sysmacros.h>
#include <sys/types.h>
#include <unistd.h>

#if defined(HAVE_WAYLAND_WM) && defined(HAVE_LINUX_DMABUF)
#include "linux-dmabuf-v1-client-protocol.h"

#include <poll.h>
#include <wayland-client.h>
#endif

namespace compositorcard {
namespace {

#if defined(HAVE_WAYLAND_WM) && defined(HAVE_LINUX_DMABUF)
struct Query {
  zwp_linux_dmabuf_v1 *dmabuf = nullptr;
  bool done = false, haveDevice = false;
  dev_t device = 0;
};

void onGlobal(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t version) {
  Query *q = static_cast<Query *>(data);
  if (!q->dmabuf && std::strcmp(interface, zwp_linux_dmabuf_v1_interface.name) == 0 && version >= 4)
    q->dmabuf = static_cast<zwp_linux_dmabuf_v1 *>(wl_registry_bind(registry, name, &zwp_linux_dmabuf_v1_interface, 4));
}
void onGlobalRemove(void *, wl_registry *, uint32_t) {}
const wl_registry_listener kRegistry = {onGlobal, onGlobalRemove};

void onDone(void *data, zwp_linux_dmabuf_feedback_v1 *) { static_cast<Query *>(data)->done = true; }
void onFormatTable(void *, zwp_linux_dmabuf_feedback_v1 *, int32_t fd, uint32_t) { ::close(fd); }
void onMainDevice(void *data, zwp_linux_dmabuf_feedback_v1 *, wl_array *device) {
  Query *q = static_cast<Query *>(data);
  if (device && device->size == sizeof(dev_t)) {
    std::memcpy(&q->device, device->data, sizeof(dev_t));
    q->haveDevice = true;
  }
}
void onTrancheDone(void *, zwp_linux_dmabuf_feedback_v1 *) {}
void onTrancheTarget(void *, zwp_linux_dmabuf_feedback_v1 *, wl_array *) {}
void onTrancheFormats(void *, zwp_linux_dmabuf_feedback_v1 *, wl_array *) {}
void onTrancheFlags(void *, zwp_linux_dmabuf_feedback_v1 *, uint32_t) {}
const zwp_linux_dmabuf_feedback_v1_listener kFeedback = {onDone, onFormatTable, onMainDevice, onTrancheDone,
                                                         onTrancheTarget, onTrancheFormats, onTrancheFlags};

/* wl_display_roundtrip with a deadline: a busy or stuck compositor must not hang the hub */
bool roundtrip(wl_display *d, int timeoutMs) {
  bool synced = false;
  wl_callback *cb = wl_display_sync(d);
  static const wl_callback_listener kSync = {[](void *data, wl_callback *c, uint32_t) {
    *static_cast<bool *>(data) = true;
    wl_callback_destroy(c);
  }};
  wl_callback_add_listener(cb, &kSync, &synced);
  const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
  while (!synced) {
    while (wl_display_prepare_read(d) != 0)
      if (wl_display_dispatch_pending(d) < 0) return false;
    if (synced) {
      wl_display_cancel_read(d);
      break;
    }
    wl_display_flush(d);
    const int left = (int)std::chrono::duration_cast<std::chrono::milliseconds>(end - std::chrono::steady_clock::now()).count();
    if (left <= 0) {
      wl_display_cancel_read(d);
      return false;
    }
    pollfd p{wl_display_get_fd(d), POLLIN, 0};
    if (::poll(&p, 1, left) <= 0) {
      wl_display_cancel_read(d);
      return false;
    }
    if (wl_display_read_events(d) < 0 || wl_display_dispatch_pending(d) < 0) return false;
  }
  return true;
}

/* The compositor's main device, or empty */
std::string askWayland(dev_t *node) {
  if (!std::getenv("WAYLAND_DISPLAY")) return {};
  wl_display *d = wl_display_connect(nullptr);
  if (!d) return {};
  Query q;
  wl_registry *reg = wl_display_get_registry(d);
  wl_registry_add_listener(reg, &kRegistry, &q);
  std::string pci;
  if (roundtrip(d, 1000) && q.dmabuf) {
    zwp_linux_dmabuf_feedback_v1 *fb = zwp_linux_dmabuf_v1_get_default_feedback(q.dmabuf);
    zwp_linux_dmabuf_feedback_v1_add_listener(fb, &kFeedback, &q);
    for (int i = 0; i < 4 && !q.done; i++)
      if (!roundtrip(d, 1000)) break;
    if (q.haveDevice) {
      pci = pciOfDevice(major(q.device), minor(q.device));
      if (node) *node = q.device;
    }
    zwp_linux_dmabuf_feedback_v1_destroy(fb);
  }
  if (q.dmabuf) zwp_linux_dmabuf_v1_destroy(q.dmabuf);
  wl_registry_destroy(reg);
  wl_display_disconnect(d);
  return pci;
}
#else
std::string askWayland(dev_t *) { return {}; }
#endif

std::mutex g_mutex;
Card g_card;
dev_t g_node = 0;
bool g_asked = false;
std::chrono::steady_clock::time_point g_askedAt;

/* The cached card is still the one KWin uses: its PCI device and its node are still there */
bool stillThere() {
  namespace fs = std::filesystem;
  std::error_code ec;
  if (g_card.pci.empty() || !fs::exists("/sys/bus/pci/devices/" + g_card.pci, ec)) return false;
  return g_card.source != Source::Wayland || pciOfDevice(major(g_node), minor(g_node)) == g_card.pci;
}

}  // namespace

Card compositorCard() {
  std::lock_guard<std::mutex> lock(g_mutex);
  const auto now = std::chrono::steady_clock::now();
  if (g_asked) {
    if (g_card.source == Source::Wayland && stillThere()) return g_card;
    if (g_card.source != Source::Wayland && now - g_askedAt < std::chrono::seconds(30)) return g_card;
  }
  const Card before = g_card;
  g_asked = true, g_askedAt = now;
  dev_t node = 0;
  Card c;
  c.pci = askWayland(&node);
  if (!c.pci.empty()) {
    c.source = Source::Wayland;
    g_node = node;
  } else if (!(c.pci = gpus::bootCard()).empty()) {
    c.source = Source::BootVga;
  }
  if (c.pci != before.pci || c.source != before.source) {
    std::printf("[compositor] composites on %s (%s)\n", c.pci.empty() ? "an unknown card" : c.pci.c_str(),
                c.source == Source::Wayland ? "linux-dmabuf main device" : c.source == Source::BootVga ? "boot_vga guess" : "-");
    std::fflush(stdout);
  }
  g_card = c;
  return c;
}

}  // namespace compositorcard
