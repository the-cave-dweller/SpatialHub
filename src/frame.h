/* frame.h — a frame as the compositor delivers it: a DMA-BUF and its metadata.
   It serves both OpenGL (eglCreateImageKHR) and Vulkan (importing the fd with the explicit DRM modifier). */
#ifndef ODYSSEY_FRAME_H
#define ODYSSEY_FRAME_H

#include <cstdint>
#include <string>

struct GpuFrame {
  int fd = -1;
  int w = 0, h = 0;
  int stride = 0; /* bytes per line */
  int offset = 0;
  uint64_t modifier = 0;
  uint32_t fourcc = 0;
  bool dmabuf = false;
  bool foreign = false; /* (3.5.14) drawn on another card than the one importing it (the compositor's) */
  bool valid() const { return fd >= 0 && w > 0 && h > 0 && fourcc != 0; }
};

/* DRM FourCC: the characters go in the reverse order of memory. */
constexpr uint32_t fourccOf(char a, char b, char c, char d) {
  return (uint32_t)(uint8_t)a | ((uint32_t)(uint8_t)b << 8) | ((uint32_t)(uint8_t)c << 16) |
         ((uint32_t)(uint8_t)d << 24);
}

inline std::string fourccText(uint32_t f) {
  char b[5] = {static_cast<char>(f & 0xff), static_cast<char>((f >> 8) & 0xff), static_cast<char>((f >> 16) & 0xff),
               static_cast<char>((f >> 24) & 0xff), 0};
  return b;
}

#endif
