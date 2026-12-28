// A per-window UI heartbeat. No titles, local paths, PIDs or screenshots
// cross the VM boundary. A screen is distinct from a game named screen.exe.
#pragma once
#include "provider_depth.h"
#include <chrono>
#include <map>
#include <utility>

namespace virtualhub {
inline constexpr char prefix[] = "@virtualhub.";
inline bool validKey(const std::string &key) {
  return key == "@screen" || (!key.empty() && key == providerdepth::slug(key));
}
struct View {
  bool shader = false;
  uint32_t rgb = 0;
  uint64_t pulse = 0;
  uint32_t background = 0x0c0f14, surface = 0x18202b;
};
inline constexpr size_t recordSize = 22;
inline providerdepth::Bytes encode(const View &v) {
  providerdepth::Bytes bytes(recordSize);
  std::memcpy(bytes.data(), "VHU1", 4);
  bytes[4] = v.shader ? 1 : 0;
  providerdepth::put(bytes,5,v.rgb,3);
  providerdepth::put(bytes,8,v.pulse,8);
  providerdepth::put(bytes,16,v.background,3);
  providerdepth::put(bytes,19,v.surface,3);
  return bytes;
}
inline bool decode(const providerdepth::Bytes &bytes, View &v) {
  if (bytes.size() != recordSize || std::memcmp(bytes.data(),"VHU1",4) || bytes[4] > 1) return false;
  v = {bytes[4] == 1, uint32_t(providerdepth::get(bytes,5,3)), providerdepth::get(bytes,8,8),
       uint32_t(providerdepth::get(bytes,16,3)), uint32_t(providerdepth::get(bytes,19,3))};
  return v.pulse != 0;
}

// The clocks on either side of a share can differ. Only a changing
// record proves that the viewer is still alive, including after login.
class Windows {
  struct Entry { View view; double changed; bool active; };
  std::map<std::string, Entry> observations_;
public:
  using List = std::map<std::string, View>;
  List refresh(const List &sample, double now) {
    List current;
    for (const auto &p : sample) {
      if (!validKey(p.first) || !p.second.pulse) continue;
      auto &e = observations_[p.first];
      if (e.view.pulse != p.second.pulse) {
        const bool live = e.view.pulse != 0 && now >= e.changed && now - e.changed <= 3.0;
        e = {p.second, now, live};
      }
    }
    for (auto it = observations_.begin(); it != observations_.end();) {
      const auto &e = it->second;
      if (now < e.changed || now - e.changed > 3.0) it = observations_.erase(it);
      else {
        if (e.active) current.emplace(it->first, e.view);
        ++it;
      }
    }
    return current;
  }
};
} // namespace virtualhub
