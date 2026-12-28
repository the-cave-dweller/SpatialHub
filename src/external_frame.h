#pragma once
/* external_frame.h — (3.5.6) one finished frame that another process put in an image of this card, as VkWeave copies it
   (sourceFromExternal): Neural Forge's finished-frame pool, imported by forge_sink_vk.h.

   The image is someone else's memory, imported on our device and owned by VK_QUEUE_FAMILY_EXTERNAL between uses, in GENERAL.
   The copy waits `ready` at `readyValue` and signals `released` at `releaseValue` in the same submit. `owner` names the pool
   (one per connection and generation), so that a retired pool waits only for its own copies before it is destroyed. */
#include <vulkan/vulkan.h>

#include <cstdint>

struct ExternalFrame {
  VkImage image = VK_NULL_HANDLE;
  int w = 0, h = 0;
  VkFormat format = VK_FORMAT_UNDEFINED;
  VkSemaphore ready = VK_NULL_HANDLE;
  uint64_t readyValue = 0;
  VkSemaphore released = VK_NULL_HANDLE;
  uint64_t releaseValue = 0;
  uint64_t owner = 0;
};
