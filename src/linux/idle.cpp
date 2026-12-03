/* idle.cpp — see idle.h */
#include "../idle.h"

#ifdef HAVE_IDLE_NOTIFY
#include "ext-idle-notify-v1-client-protocol.h"
#endif

#include <algorithm>
#include <cstdint>
#include <map>
#include <poll.h>
#include <string.h>
#include <utility>
#include <wayland-client.h>

struct IdleWatch::Impl {
  bool whoever = false;
#ifdef HAVE_IDLE_NOTIFY
  wl_display *display = nullptr;
  wl_registry *registry = nullptr;
  wl_seat *seat = nullptr;
  ext_idle_notifier_v1 *notifier = nullptr;
  uint32_t version = 0;
  struct Wait {
    ext_idle_notification_v1 *obj = nullptr;
    bool idle = false, resumed = false;
  };
  std::map<int, Wait> waits;

  static void idled(void *w, ext_idle_notification_v1 *) { static_cast<Wait *>(w)->idle = true; }
  static void resumed(void *w, ext_idle_notification_v1 *) {
    auto &wait = *static_cast<Wait *>(w);
    wait.idle = false;
    wait.resumed = true;
  }
  static void global(void *data, wl_registry *r, uint32_t name, const char *iface, uint32_t version) {
    Impl *d = static_cast<Impl *>(data);
    if (!strcmp(iface, wl_seat_interface.name) && !d->seat) d->seat = static_cast<wl_seat *>(wl_registry_bind(r, name, &wl_seat_interface, 1));
    if (!strcmp(iface, ext_idle_notifier_v1_interface.name)) {
      d->version = std::min(version, (uint32_t)ext_idle_notifier_v1_interface.version);
      d->notifier = static_cast<ext_idle_notifier_v1 *>(wl_registry_bind(r, name, &ext_idle_notifier_v1_interface, d->version));
    }
  }
  static void gone(void *, wl_registry *, uint32_t) {}
#endif
};

IdleWatch::IdleWatch() : d(new Impl) {}
IdleWatch::~IdleWatch() {
#ifdef HAVE_IDLE_NOTIFY
  if (!d->display) return;
  for (auto &[ms, w] : d->waits) ext_idle_notification_v1_destroy(w.obj);
  if (d->notifier) ext_idle_notifier_v1_destroy(d->notifier);
  if (d->seat) wl_seat_destroy(d->seat);
  if (d->registry) wl_registry_destroy(d->registry);
  wl_display_disconnect(d->display);
#endif
}

bool IdleWatch::open(std::string *err, bool whoever) {
  d->whoever = whoever;
#ifdef HAVE_IDLE_NOTIFY
  static const wl_registry_listener kRegistry = {Impl::global, Impl::gone};
  d->display = wl_display_connect(nullptr);
  if (!d->display) {
    if (err) *err = "there is no Wayland session";
    return false;
  }
  d->registry = wl_display_get_registry(d->display);
  wl_registry_add_listener(d->registry, &kRegistry, d.get());
  wl_display_roundtrip(d->display);
  if (d->seat && d->notifier) return true;
  if (err) *err = "the compositor does not say when the computer is not used (ext-idle-notify-v1)";
  return false;
#else
  if (err) *err = "built without ext-idle-notify-v1";
  return false;
#endif
}

void IdleWatch::watch(const std::vector<int> &ms) {
#ifdef HAVE_IDLE_NOTIFY
  if (!d->notifier || !d->seat) return;
  static const ext_idle_notification_v1_listener kListener = {Impl::idled, Impl::resumed};
  for (auto it = d->waits.begin(); it != d->waits.end();) {
    if (std::find(ms.begin(), ms.end(), it->first) != ms.end()) {
      ++it;
      continue;
    }
    ext_idle_notification_v1_destroy(it->second.obj);
    it = d->waits.erase(it);
  }
  for (int m : ms) {
    if (d->waits.count(m)) continue;
    Impl::Wait &w = d->waits[m];
#ifdef EXT_IDLE_NOTIFIER_V1_GET_INPUT_IDLE_NOTIFICATION_SINCE_VERSION
    if (d->whoever && d->version >= EXT_IDLE_NOTIFIER_V1_GET_INPUT_IDLE_NOTIFICATION_SINCE_VERSION) w.obj = ext_idle_notifier_v1_get_input_idle_notification(d->notifier, (uint32_t)m, d->seat);
    else
#endif
      w.obj = ext_idle_notifier_v1_get_idle_notification(d->notifier, (uint32_t)m, d->seat);
    ext_idle_notification_v1_add_listener(w.obj, &kListener, &w);
  }
  wl_display_flush(d->display);
#else
  (void)ms;
#endif
}

void IdleWatch::step(int wait) {
#ifdef HAVE_IDLE_NOTIFY
  if (!d->display) return;
  while (wl_display_prepare_read(d->display) != 0)
    if (wl_display_dispatch_pending(d->display) < 0) return;
  wl_display_flush(d->display);
  pollfd p{wl_display_get_fd(d->display), POLLIN, 0};
  if (::poll(&p, 1, wait) > 0 && (p.revents & POLLIN)) wl_display_read_events(d->display);
  else wl_display_cancel_read(d->display);
  wl_display_dispatch_pending(d->display);
#else
  ::poll(nullptr, 0, wait);
#endif
}

bool IdleWatch::takeResumed(int ms) {
#ifdef HAVE_IDLE_NOTIFY
  if (auto it = d->waits.find(ms); it != d->waits.end()) return std::exchange(it->second.resumed, false);
#else
  (void)ms;
#endif
  return false;
}

bool IdleWatch::idle(int ms) const {
#ifdef HAVE_IDLE_NOTIFY
  const auto it = d->waits.find(ms);
  return it != d->waits.end() && it->second.idle;
#else
  (void)ms;
  return false;
#endif
}
