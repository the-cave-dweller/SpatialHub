/* Synchronous opt-in observation of depth already present on the CPU.
   No capture requests, GPU transfers, frame copies or persistent map pointers. */
#pragma once

#include <chrono>
#include <dlfcn.h>
#include <memory>

#include "../include/spatialhub/depth.h"
#include "plugin_catalog.h"
#include "version_compare.h"

namespace plugindepth {

class Observers {
  struct Loaded {
    std::string id, dir, config, state, desktop;
    ShpDepthHost host{};
    void *library = nullptr;
    const ShpDepthObserver *api = nullptr;
    void *self = nullptr;
    bool failed = false;

    ~Loaded() {
      if (self) {
        try { api->close(self); } catch (...) {}
      }
      if (library) ::dlclose(library);
    }

    bool load(const plugins::Installed &plugin, const std::string &relative, const std::string &session) {
      namespace fs = std::filesystem;
      if (!plugins::insideFolder(relative)) return false;
      fs::path path = plugin.dir;
      for (const auto &part : fs::path(relative)) {
        path /= part;
        if (fs::is_symlink(fs::symlink_status(path))) return false;
      }
      if (!fs::is_regular_file(path)) return false;
      library = ::dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
      if (!library) return false;
      const auto entry = reinterpret_cast<ShpDepthEntry>(::dlsym(library, SHP_DEPTH_ENTRY_SYMBOL));
      if (!entry || !(api = entry(SHP_DEPTH_ABI_VERSION)) || api->struct_size < sizeof(*api) ||
          api->abi_version != SHP_DEPTH_ABI_VERSION || !api->open || !api->frame || !api->close) return false;
      id = plugin.manifest.id;
      dir = plugin.dir;
      config = plugins::settingsPath(id);
      state = plugins::stateDir(id);
      desktop = session;
      host = {sizeof(host), SHP_DEPTH_ABI_VERSION, id.c_str(), dir.c_str(), config.c_str(), state.c_str(), desktop.c_str()};
      self = api->open(&host);
      return self != nullptr;
    }
  };

  std::vector<std::unique_ptr<Loaded>> loaded_;
  uint64_t sequence_ = 0;

public:
  // Lifetime follows this viewer session. A manifest default never grants access.
  void open(bool monitor3d) {
    if (!loaded_.empty() || plugins::envOr("SPATIALHUB_PLUGINS", "1") == "0") return;
    const auto choices = plugins::choices();
    if (std::none_of(choices.begin(), choices.end(), [](const auto &c) { return c.second.enabled == 1; })) return;
    plugins::Facts facts;
    facts.monitor3d = monitor3d;
    facts.desktop = plugins::desktopId();
    facts.wayland = std::getenv("WAYLAND_DISPLAY") != nullptr;
    for (const auto &plugin : plugins::installed()) {
      const auto &m = plugin.manifest;
      const auto choice = choices.find(m.id);
      const auto observer = m.other.find("depth_observer");
      if (!plugin.abiOk || choice == choices.end() || choice->second.enabled != 1 ||
          observer == m.other.end() || observer->second.empty()) continue;
      for (const auto &req : m.requires_) {
        if (req == "layer") facts.layer = plugins::layerWithEnv("ODYSSEYVK");
        if (req == "gpu:nvidia") facts.nvidia = ::access("/proc/driver/nvidia/version", F_OK) == 0;
        if (req == "gpu:rtx40") facts.rtx40 = plugins::neuralCardHere();
      }
      if (!plugins::unmet(m, facts).empty()) continue;
#ifdef ODYSSEYVK_VERSION
      bool newer = false;
      for (const char *key : {"min_spatialhub", "min_neo"}) {
        const auto min = m.other.find(key);
        if (min != m.other.end() && (versioncmp::fromTag(min->second, "").empty() ||
                                     versioncmp::newer(min->second, ODYSSEYVK_VERSION))) newer = true;
      }
      if (newer) continue;
#endif
      try {
        auto item = std::make_unique<Loaded>();
        if (item->load(plugin, observer->second, facts.desktop)) {
          loaded_.push_back(std::move(item));
          continue;
        }
      } catch (...) {}
      std::fprintf(stderr, "[plugins] %s: depth observer unavailable\n", m.id.c_str());
    }
  }

  bool active() const { return !loaded_.empty(); }

  // The desktop packs depth in byte zero and may store tilt data in byte one.
  // Never pass a color guide, an eye pair or a packed depth/RGB buffer here.
  void submit(ShpDepthSource source, const std::vector<uint8_t> &bytes, int width, int height, bool locked = false) {
    if (!active() || locked || width <= 0 || height <= 0 || source < SHP_DEPTH_DESKTOP || source > SHP_DEPTH_CONVERTER) return;
    const uint32_t stride = source == SHP_DEPTH_DESKTOP ? 2u : 1u;
    const uint32_t row = uint32_t(width) * stride;
    if (uint64_t(row) * uint32_t(height) != bytes.size()) return;
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    const ShpDepthFrame frame{sizeof(ShpDepthFrame), SHP_DEPTH_ABI_VERSION, uint32_t(source), uint32_t(width), uint32_t(height),
                              row, stride, ++sequence_, uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(now).count()),
                              bytes.data()};
    for (auto &item : loaded_) {
      if (item->failed) continue;
      try { item->api->frame(item->self, &frame); }
      catch (...) { item->failed = true; }
    }
  }
};

}  // namespace plugindepth
