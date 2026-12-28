#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace depth_guide {
// A full source word is available even at the end of the row. Read it
// without alignment or aliasing assumptions and discard the alpha byte.
inline void pack(const uint8_t *depth, const uint8_t *rgba, uint8_t *out, size_t count) {
  for (size_t i = 0; i < count; ++i) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    uint32_t pixel;
    std::memcpy(&pixel, rgba + 4*i, sizeof pixel);
    pixel = (pixel << 8) | depth[i];
    std::memcpy(out + 4*i, &pixel, sizeof pixel);
#else
    out[4*i] = depth[i];
    std::memcpy(out + 4*i + 1, rgba + 4*i, 3);
#endif
  }
}
} // namespace depth_guide
