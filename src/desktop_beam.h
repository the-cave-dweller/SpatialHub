#pragma once
#include "efectos.h"
#include "overlay.h"
#include "panel.h"
#include "pantallas.h"
#include "wm.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <limits>
#include <map>
#include <optional>
#include <memory>
#include <set>

// The output-rate beam integrates one complete CRT period per refresh. For a flat SDR
// desktop approximate its gain with one translucent black pixel composed over the output.
// Manual CRT and BFI require the real shader. Never substitute a flashing desktop overlay.
class DesktopBeamLayers {
  using Outputs = std::set<std::string>;
  using Defaults = std::map<std::string, bool>;
  Defaults eligible;
  std::future<std::optional<Defaults>> inventory;
  std::vector<std::string> connectors;
  std::filesystem::file_time_type configTime{};
  long long profileStamp = -1;
  haz::Ajustes profile;
  bool dirty = true;
  struct Layer {
    std::unique_ptr<Overlay> overlay;
    int alpha = 0;
    double retry = 0;
  };
  std::map<std::string, Layer> layers;
  double nextProbe = 0, nextCheck = 0;
  static std::optional<Defaults> flatOutputs() {
    Defaults result;
    std::vector<PanelState> states;
    if (!Panel::allOutputs(states) || states.empty()) return std::nullopt;
    const auto monitors = pantallas::lista();
    for (const auto &s : states) {
      if (!s.connected || s.modeRes.empty() || !s.hdrReported || s.hdr ||
          beamRefreshPolicy(s.vrr) != BeamRefreshPolicy::Fixed) continue;
      result[s.name] = std::any_of(monitors.begin(), monitors.end(), [&](const auto &m) {
        return m.conector == s.name && pantallas::digitalFlatPanelForBeam(m);
      });
    }
    return result;
  }
public:
  void suspendOutput(const std::string &name) {
    if (name.empty()) layers.clear();
    else layers.erase(name);
  }
  void step(double now, WindowMonitor &wm, pid_t viewer, const std::string &desktopOutput) {
    if (now < nextCheck) return;
    nextCheck = now + 0.25;
    // KWin replaces this file on output configuration changes, including HDR and VRR.
    // Also invalidate on hotplug. Never keep using the old policy during a refresh.
    static const auto config = [] {
      const char *xdg = std::getenv("XDG_CONFIG_HOME"), *home = std::getenv("HOME");
      return (xdg && *xdg ? std::filesystem::path(xdg) : std::filesystem::path(home ? home : "") / ".config") /
             "kwinoutputconfig.json";
    }();
    std::error_code ec;
    const auto stamp = std::filesystem::last_write_time(config, ec);
    const auto names = wm.outputNames();
    if (names != connectors || stamp != configTime) {
      connectors = names;
      configTime = stamp;
      dirty = true;
      eligible.clear();
      nextProbe = now;
    }
    if (inventory.valid() && inventory.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
      auto result = inventory.get();
      if (!dirty) {
        if (result) eligible = std::move(*result);
        else {
          eligible.clear();
          nextProbe = now + 30;
        }
      }
    }
    if (!inventory.valid() && (dirty || now >= nextProbe)) {
      dirty = false;
      inventory = std::async(std::launch::async, flatOutputs);
      nextProbe = ec ? now + 30 : std::numeric_limits<double>::infinity();
    }
    if (eligible.empty() && layers.empty()) return;
    const auto signature = efectos::firma(efectos::kDesktop);
    if (signature != profileStamp) {
      profile = efectos::cargar(efectos::kDesktop).haz;
      profileStamp = signature;
    }
    const int alpha = std::lround(255 * (1 - std::pow(profile.ganancia, 1.0f / profile.gamma)));
    Outputs wanted;
    if (alpha > 0) {
      const auto windows = wm.windows();
      for (const auto &o : wm.outputs()) {
        const auto found = eligible.find(o.name);
        if (found == eligible.end() || (viewer > 0 && (desktopOutput.empty() || desktopOutput == o.name))) continue;
        const auto beam = profile.forOutput(found->second, false);
        if (!beam.puesto || !beam.followsOutput() || beam.depura) continue;
        const bool covered = std::any_of(windows.begin(), windows.end(), [&](const WindowInfo &w) {
          if (!w.mapped || w.minimized()) return false;
          if (!w.fullscreen() && !(viewer > 0 && w.pid == (uint32_t)viewer) &&
              !o.coveredByDesktopViewer(w, w.pid)) return false;
          return w.w && w.h && w.x < o.x + o.w && w.y < o.y + o.h &&
                 int64_t(w.x) + w.w > o.x && int64_t(w.y) + w.h > o.y;
        });
        if (!covered) wanted.insert(o.name);
      }
    }
    for (auto it = layers.begin(); it != layers.end();) {
      if (!wanted.count(it->first)) it = layers.erase(it);
      else ++it;
    }
    for (const auto &name : wanted) {
      auto &layer = layers[name];
      if (layer.overlay && (layer.alpha != alpha || layer.overlay->waitAndDispatch(0) < 0))
        layer.overlay.reset();
      if (layer.overlay || now < layer.retry) continue;
      auto overlay = std::make_unique<Overlay>();
      if (overlay->openDesktopBeam(name, alpha)) {
        layer.overlay = std::move(overlay);
        layer.alpha = alpha;
      } else layer.retry = now + 5;
    }
  }
};
