#pragma once
#include "../include/spatialhub/desktop.h"
#include "plugin_catalog.h"
#include "version_compare.h"
#include "wm.h"
#include <dlfcn.h>
#include <poll.h>
#include <set>
#include <utility>

namespace desktopplugin {

struct Snapshot {
  std::vector<WindowInfo> windows;
  std::vector<WindowMonitor::Salida> outputs;
  std::map<std::string, int> types;
  std::map<std::string, uint32_t> rates;
  bool valid = true;
  static bool name(const char *s) { return s && *s && strnlen(s, 256) < 256 && !std::strpbrk(s, "\r\n\t"); }
  static bool bounds(int x, int y, int w, int h) {
    return x >= -1000000 && x <= 1000000 && y >= -1000000 && y <= 1000000 &&
           w >= 0 && h >= 0 && w <= 1000000 && h <= 1000000;
  }
  static int window(void *p, const ShdWindow *w) {
    auto &s = *static_cast<Snapshot *>(p);
    if (!w || w->struct_size < sizeof(*w) || !name(w->id) || s.windows.size() >= 4096 ||
        s.types.count(w->id) || !bounds(w->x, w->y, w->width, w->height) ||
        !bounds(w->client_x, w->client_y, w->client_width, w->client_height) ||
        (w->app_id && strnlen(w->app_id, 1025) > 1024) || (w->title && strnlen(w->title, 8193) > 8192))
      return s.valid = false;
    WindowInfo info;
    info.uuid = w->id;
    info.appId = w->app_id ? w->app_id : "";
    info.title = w->title ? w->title : "";
    info.pid = w->pid;
    info.states = w->states & 0x591ffu;
    info.x = w->x; info.y = w->y; info.w = w->width; info.h = w->height;
    info.client = {w->client_x, w->client_y, uint32_t(w->client_width), uint32_t(w->client_height)};
    s.types.emplace(info.uuid, w->window_type);
    s.windows.push_back(std::move(info));
    return 1;
  }
  static int output(void *p, const ShdOutput *o) {
    auto &s = *static_cast<Snapshot *>(p);
    if (!o || o->struct_size < sizeof(*o) || !name(o->name) || s.outputs.size() >= 128 ||
        s.rates.count(o->name) || !bounds(o->x, o->y, o->width, o->height) || !o->width || !o->height ||
        !bounds(0, 0, o->pixel_width, o->pixel_height)) return s.valid = false;
    s.rates.emplace(o->name, o->refresh_millihz);
    s.outputs.push_back({o->name, o->x, o->y, o->width, o->height, o->pixel_width, o->pixel_height});
    return 1;
  }
};

class Adapter {
  void *lib = nullptr, *self = nullptr;
  const ShdDesktop *api = nullptr;
  uint32_t caps = 0;
  int descriptor = -1;
  std::string pluginId;

  bool refresh() {
    Snapshot next;
    ShdSnapshot sink{sizeof sink, &next, Snapshot::window, Snapshot::output};
    if (api->snapshot(self, &sink) != 1 || !next.valid || (!has(SHD_OUTPUTS) && !next.outputs.empty())) return false;
    data = std::move(next);
    return true;
  }
public:
  Snapshot data;
  Adapter() = default;
  Adapter(const Adapter &) = delete;
  Adapter &operator=(const Adapter &) = delete;
  ~Adapter() { reset(); }
  void reset() {
    if (self) api->close(self);
    self = nullptr;
    api = nullptr;
    if (lib) dlclose(lib);
    lib = nullptr;
    caps = 0;
    descriptor = -1;
    pluginId.clear();
    data = {};
  }
  explicit operator bool() const { return self != nullptr; }
  int fd() const { return descriptor; }
  bool has(uint32_t bit) const { return (caps & bit) != 0; }
  const std::string &id() const { return pluginId; }
  bool open(std::string *err = nullptr) {
    reset();
    auto fail = [&](const char *why) { reset(); if (err) *err = why; return false; };
    if (plugins::envOr("SPATIALHUB_PLUGINS", "1") == "0") return fail("Plugins disabled");
    const auto desktop = plugins::desktopId();
    if (desktop.empty() || desktop == "kde") return fail("No alternate desktop selected");
    const auto installed = plugins::installed();
    const auto choices = plugins::choices();
    const plugins::Installed *selected = nullptr;
    for (const auto &i : installed) {
      const auto &m = i.manifest;
      const auto choice = choices.find(m.id);
      if (!i.abiOk || choice == choices.end() || choice->second.enabled != 1 ||
          !m.other.count("desktop_target") || m.other.at("desktop_target") != desktop ||
          !m.other.count("desktop_adapter")) continue;
      plugins::Facts facts;
      facts.desktop = desktop;
      facts.wayland = std::getenv("WAYLAND_DISPLAY") != nullptr;
      facts.layer = plugins::layerWithEnv("ODYSSEYVK");
      facts.nvidia = ::access("/proc/driver/nvidia/version", F_OK) == 0;
      facts.rtx40 = plugins::neuralCardHere();
      if (!plugins::unmet(m, facts).empty()) continue;
#ifdef ODYSSEYVK_VERSION
      bool newer = false;
      for (const char *key : {"min_spatialhub", "min_neo"})
        if (m.other.count(key) && versioncmp::newer(m.other.at(key), ODYSSEYVK_VERSION)) newer = true;
      if (newer) continue;
#endif
      if (selected) return fail("Enable only one adapter for this desktop");
      selected = &i;
    }
    if (!selected) return fail("No enabled adapter matches this desktop");
    const auto &m = selected->manifest;
    const auto module = selected->module(m.other.at("desktop_adapter"));
    if (module.empty() || !(lib = dlopen(module.c_str(), RTLD_NOW | RTLD_LOCAL))) return fail("Cannot load desktop adapter");
    auto entry = reinterpret_cast<ShdDesktopEntry>(dlsym(lib, SHD_ENTRY));
    if (!entry || !(api = entry(SHD_ABI_VERSION)) || api->struct_size < sizeof(*api) ||
        api->abi_version != SHD_ABI_VERSION || !api->open || !api->close || !api->capabilities ||
        !api->fd || !api->dispatch || !api->snapshot) return fail("Incompatible desktop adapter ABI");
    self = api->open(desktop.c_str(), selected->dir.c_str(), plugins::settingsPath(m.id).c_str());
    if (!self) return fail("Desktop adapter declined this session");
    caps = api->capabilities(self);
    descriptor = api->fd(self);
    if (!has(SHD_WINDOWS) || descriptor < 0 || !refresh()) return fail("Invalid desktop snapshot or event descriptor");
    if (!api->request) caps &= ~(SHD_SET_STATE | SHD_CLOSE | SHD_PLACE | SHD_MOVE_OUTPUT | SHD_SHOW_DESKTOP);
    if (!api->capture) caps &= ~(SHD_CAPTURE_WINDOW | SHD_CAPTURE_OUTPUT);
    pluginId = m.id;
    return true;
  }
  int dispatch(int timeout) {
    if (!self) return -1;
    pollfd p{descriptor, POLLIN, 0};
    const int ready = poll(&p, 1, timeout);
    if (ready <= 0) return ready;
    if (!(p.revents & (POLLERR | POLLHUP | POLLNVAL))) {
      const int changed = api->dispatch(self);
      if (!changed) return 0;
      if (changed > 0 && refresh()) return 1;
    }
    reset();
    return -1;
  }
  bool request(uint32_t op, const std::string &id, std::string *err = nullptr, uint32_t flags = 0, bool on = false,
               const std::string &output = {}, int x = 0, int y = 0, int w = 0, int h = 0) const {
    const ShdRequest r{sizeof r, op, id.c_str(), output.c_str(), flags, uint32_t(on), x, y, w, h};
    if (has(op) && (op == SHD_SHOW_DESKTOP || data.types.count(id)) &&
        (op != SHD_MOVE_OUTPUT || data.rates.count(output)) && api->request(self, &r) == 1) return true;
    if (err) *err = "Desktop adapter rejected or does not implement the request";
    return false;
  }
  bool capture(uint32_t op, const std::string &target, ShdStream &out) {
    if (!has(op) || !(op == SHD_CAPTURE_WINDOW ? data.types.count(target) : data.rates.count(target))) return false;
    out = {sizeof out, 0, -1};
    if (api->capture(self, op, target.c_str(), &out) == 1 && out.node_id && out.node_id != UINT32_MAX && out.remote_fd >= -1) return true;
    if (out.remote_fd >= 0) ::close(out.remote_fd);
    out = {sizeof out, 0, -1};
    return false;
  }
};
} // namespace desktopplugin
