/* vkprobe.h — draws a whole Vulkan pass off screen and reads it back.
   It is used to check, with no window or 3D monitor at hand, that the compositor's DMA-BUF is imported and can be sampled;
   it is then reused to verify the panel's weave. */
#ifndef ODYSSEY_VKPROBE_H
#define ODYSSEY_VKPROBE_H

#include "frame.h"
#include "vkdev.h"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <string>
#include <vector>

struct VkPass {
  const unsigned char *vert = nullptr;
  unsigned vertLen = 0;
  const unsigned char *frag = nullptr;
  unsigned fragLen = 0;
  VkImageView src = VK_NULL_HANDLE; /* input texture (binding 0) */
  VkImage srcImage = VK_NULL_HANDLE; /* its image, for the layout barrier */
  const void *ubo = nullptr;        /* binding 1; if null, a zeroed block is sent */
  size_t uboSize = 0;
  int outW = 0, outH = 0;
  int vertices = 3; /* 3 = triangle covering the screen, 4 = quad (triangle strip) */
  VkPrimitiveTopology topo = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkFormat format = VK_FORMAT_B8G8R8A8_UNORM;
};

/* Runs the pass and returns the pixels (row 0 at the top, RGBA). */
bool vkPassToRgba(VkDev &dev, const VkPass &pass, std::vector<uint8_t> &rgba, std::string *err = nullptr);

/* Imports a frame from the compositor and samples it as it is.
   `info` gets diagnostic text (format, modifier, memory). */
bool vkProbeFrame(VkDev &dev, const GpuFrame &f, std::vector<uint8_t> &rgba, std::string &info,
                  std::string *err = nullptr);

#endif
