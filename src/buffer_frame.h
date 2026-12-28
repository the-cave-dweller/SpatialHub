#pragma once
/* buffer_frame.h — a frame already on the viewer's card, as VkWeave::sourceFromBuffer copies it into the source image: a
   Guesthouse VM's ring slot imported from host memory, a staging copy of one, or, on the VM's own card, the slot's own buffer
   imported as an image (src/guesthouse_mirror_vk.h).

   The caller owns the buffer or image, the command buffer and the fence. The copy goes on the viewer's queue, so drawing
   follows it with no CPU wait, and `done` is signalled once the card has read the frame: until then it must stay as it is. */
#include <vulkan/vulkan.h>

#include <cstdint>

struct BufferFrame {
  VkBuffer buffer = VK_NULL_HANDLE;
  VkDeviceSize offset = 0;   /* where the picture starts, a multiple of 4 */
  uint32_t rowPixels = 0;    /* pixels from one row's start to the next (the stride / 4); 0 = `w` */
  VkImage image = VK_NULL_HANDLE;   /* instead of `buffer`: an image of `format`, in GENERAL, copied whole */
  int w = 0, h = 0;
  /* the source image's size when it is larger than the picture, to keep the output's shape: the picture lies at (atX, atY)
     at its own size and the rest is black, so the output shows it whole instead of stretched. 0 = `w` x `h` */
  uint32_t canvasW = 0, canvasH = 0, atX = 0, atY = 0;
  VkFormat format = VK_FORMAT_B8G8R8A8_UNORM;
  bool opaque = false;    /* the fourth byte means nothing (XR24): the source's view reads it as 1 */
  bool foreign = false;   /* written outside this device's queues: taken from VK_QUEUE_FAMILY_FOREIGN_EXT for the copy */
  VkCommandBuffer cmd = VK_NULL_HANDLE;   /* from a pool of the viewer's queue family that allows resetting it; not in flight */
  VkFence done = VK_NULL_HANDLE;          /* unsignalled; signalled when the copy is over */
};
