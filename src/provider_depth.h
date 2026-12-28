// Wire format v1. A producer replaces one file per game in a dedicated
// RAM-backed share. Never serialize a struct, pointer or platform clock.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace providerdepth {
constexpr int width = 480, height = 270;
constexpr size_t pixels = width * height, header = 40, packetSize = header + pixels;
using Bytes = std::vector<uint8_t>;

inline std::string slug(const std::string &stem) {
  std::string key;
  bool gap = false;
  for (unsigned char ch : stem) {
    if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
    if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) {
      if (gap && !key.empty()) key += '-';
      gap = false;
      key += char(ch);
    } else gap = true;
  }
  return key.size() <= 96 ? key : std::string();
}

inline void put(Bytes &b, size_t off, uint64_t val, unsigned count) {
  for (unsigned i = 0; i < count; ++i) b[off+i] = uint8_t(val >> (8*i));
}
inline uint64_t get(const Bytes &b, size_t off, unsigned count) {
  uint64_t val = 0;
  for (unsigned i = 0; i < count; ++i) val |= uint64_t(b[off+i]) << (8*i);
  return val;
}
inline uint32_t checksum(const Bytes &b) {
  uint32_t sum = 2166136261u;
  for (size_t i = 4; i < b.size(); ++i) sum = (sum ^ b[i]) * 16777619u;
  return sum;
}
inline bool encode(Bytes &out, uint64_t stream, uint64_t seq, const Bytes &map) {
  if (!seq || !stream || map.size() != pixels) return false;
  out.resize(packetSize);
  std::memcpy(out.data()+4, "SHD1", 4);
  put(out, 8, width, 4);
  put(out, 12, height, 4);
  put(out, 16, pixels, 4);
  put(out, 20, 1, 4); // unsigned, normalized near depth, 0 = far
  put(out, 24, stream, 8);
  put(out, 32, seq, 8);
  std::copy(map.begin(), map.end(), out.begin()+header);
  put(out, 0, checksum(out), 4);
  return true;
}
inline bool valid(const Bytes &b) {
  return b.size() == packetSize && !std::memcmp(b.data()+4, "SHD1", 4) &&
         get(b,8,4) == width && get(b,12,4) == height && get(b,16,4) == pixels &&
         get(b,20,4) == 1 && get(b,24,8) && get(b,32,8) && get(b,0,4) == checksum(b);
}

// Windows and Linux clocks need not agree. Require two different frames
// from one stream before use. Reopening the same file never renews it.
struct Freshness {
  uint64_t stream = 0, seq = 0;
  double changed = 0;
  bool live = false;
  bool advance(uint64_t id, uint64_t next, double now) {
    if (id != stream || next < seq || now < changed || now - changed > 0.2) live = false;
    else if (next > seq) live = true;
    if (stream != id || next != seq) changed = now;
    stream = id;
    seq = next;
    return live;
  }
};
} // namespace providerdepth
