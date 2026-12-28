#pragma once
/* forge_sink_vk.h — (3.5.6) Neural Forge's finished-frame pool, imported on the viewer's own device (the monitor's card).

   One Pool per generation: three images whose memory Neural Forge exported as opaque fds (dedicated allocations, bound at
   offset 0) and two timeline semaphores, `ready` (Neural Forge signals a frame's sequence once its pixels are final) and
   `released` (the viewer signals it once its copy has read them). The viewer recreates each image with exactly CONFIG's
   tuple, checks the memory requirements against IMAGE's allocation size and memory type, and imports them verbatim; the
   memory is never mapped and no view is made: VkWeave::sourceFromExternal copies the frame into a private image of ours.

   `released` is cumulative: value N says every offered sequence up to N is finished, skipped frames included. pickOffer
   takes the oldest ready frame and leaves at most one newer ready frame waiting; the copied frame's release value covers
   any older one it skips. The ledger keeps the values strictly rising and never above the newest FRAME received. A
   generation that retires with frames never copied gets one host signal of its last sequence, after the viewer's own copies
   of that pool are done.

   The support checks run before anything is imported: the extensions and the timeline feature, the same deviceUUID and
   driverUUID as CONFIG (ERROR 2 otherwise), a usage the viewer can copy from (usageAccepted), and the exact image tuple and the
   timeline as importable opaque fds on this card (ERROR 3 otherwise). A failed import is ERROR 4. The pure helpers at the top
   need only the Vulkan headers.

   Written from Neural Forge's published finished-frame protocol v1 (docs/FINISHED_FRAME_CONSUMER_DESIGN.md); no Neural Forge
   code is used.

   Test (CPU, headers only):
     c++ -std=c++17 -O1 -Wall -Wextra -Isrc tools/test_forge_sink_vk_pure.cpp -o /tmp/test_forge_sink_vk_pure && /tmp/test_forge_sink_vk_pure */
#include <vulkan/vulkan.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <string>

#include "external_frame.h"
#include "forge_sink_socket.h"
#include "forge_sink_wire.h"

class VkDev;

namespace forgesink {

/* ---------------- pure helpers ---------------- */

// CONFIG's image tuple, exactly as Neural Forge made it; `ext` is chained (OPAQUE_FD) and must outlive the use.
inline VkImageCreateInfo imageCreateInfo(const Config &c, VkExternalMemoryImageCreateInfo &ext) {
  ext = VkExternalMemoryImageCreateInfo{};
  ext.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
  ext.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
  VkImageCreateInfo ci{};
  ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
  ci.pNext = &ext;
  ci.flags = 0;
  ci.imageType = VK_IMAGE_TYPE_2D;
  ci.format = (VkFormat)c.format;
  ci.extent = {c.width, c.height, 1};
  ci.mipLevels = 1;
  ci.arrayLayers = 1;
  ci.samples = VK_SAMPLE_COUNT_1_BIT;
  ci.tiling = VK_IMAGE_TILING_OPTIMAL;
  ci.usage = (VkImageUsageFlags)c.usage;
  ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  ci.queueFamilyIndexCount = 0;
  ci.pQueueFamilyIndices = nullptr;
  ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  return ci;
}

/* CONFIG's usage (an untrusted u32) before it reaches Vulkan: not zero, only the bits an image of the pool can have, and
   TRANSFER_SRC, because VkWeave copies the frame out of the imported image. The value itself still goes to Vulkan verbatim, so
   the memory requirements match the exporter's. Neural Forge's 0x17 and a TRANSFER_SRC-only producer pass. */
constexpr VkImageUsageFlags kUsageAllowed = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                            VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
inline bool usageAccepted(uint32_t usage, std::string &why) {
  char hex[16];
  std::snprintf(hex, sizeof hex, "0x%x", usage);
  if (usage & ~(uint32_t)kUsageAllowed) {
    why = std::string("usage ") + hex + " has bits the viewer does not take";
    return false;
  }
  if (!(usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT)) {
    why = std::string("usage ") + hex + " lacks TRANSFER_SRC, which the viewer's copy needs";
    return false;
  }
  return true;
}

/* IMAGE's memory type and size against what this card needs for the recreated image. The size must be exactly the image's
   requirement: an OPAQUE_FD import has to name the size the payload was allocated with, and with the same deviceUUID, driverUUID
   and image tuple (checked by CONFIG and Pool::begin) the exporter's dedicated allocation is that requirement. Any other value,
   above all an untrusted huge one, would go into vkAllocateMemory as an import of the wrong size. */
inline bool requirementsFit(const VkMemoryRequirements &req, const ImageInfo &image, uint32_t memoryTypeCount, std::string &why) {
  if (image.memoryTypeIndex >= memoryTypeCount || image.memoryTypeIndex >= 32) {
    why = "memory type " + std::to_string(image.memoryTypeIndex) + " does not exist on this card";
    return false;
  }
  if (!(req.memoryTypeBits & (1u << image.memoryTypeIndex))) {
    why = "memory type " + std::to_string(image.memoryTypeIndex) + " cannot hold this image";
    return false;
  }
  if (image.allocationSize != req.size) {
    why = "allocation of " + std::to_string(image.allocationSize) + " bytes is not the " + std::to_string(req.size) +
          " the image needs here";
    return false;
  }
  return true;
}

// a + b, held at the top instead of wrapping.
inline uint64_t addSaturating(uint64_t a, uint64_t b) { return b > UINT64_MAX - a ? UINT64_MAX : a + b; }

// Whether one more image of `size` bytes (IMAGE's untrusted u64) keeps the pools within `budget`, with `held` bytes in the
// live pool and `leaked` in pools left to copies still in flight; compared without wrapping.
inline bool budgetAllows(uint64_t held, uint64_t leaked, uint64_t size, uint64_t budget) {
  return size <= budget && addSaturating(held, leaked) <= budget - size;
}

// The values the viewer signals on `released`, per generation: strictly rising, never above the newest FRAME received.
class ReleaseLedger {
 public:
  bool canSignal(uint64_t v) const { return v > queued_ && v > signalled_ && v <= lastOffered_; }
  void offered(uint64_t sequence) {
    if (sequence > lastOffered_) lastOffered_ = sequence;
  }
  // A copy that signals `v` was submitted.
  void queuedSignal(uint64_t v) {
    if (v > queued_) queued_ = v;
  }
  // The host signalled `v` (a retiring generation's skipped frames).
  void hostSignalled(uint64_t v) {
    if (v > signalled_) signalled_ = v;
  }
  // What RETIRE(L) needs signalled on the host: L when no copy already covers it, else 0 (nothing).
  uint64_t retireValue(uint64_t last) const { return last > queued_ && last > signalled_ ? last : 0; }
  uint64_t queued() const { return queued_; }
  uint64_t signalled() const { return signalled_; }
  uint64_t lastOffered() const { return lastOffered_; }
  void reset() { *this = ReleaseLedger(); }

 private:
  uint64_t signalled_ = 0, queued_ = 0, lastOffered_ = 0;
};

/* The pending FRAME to copy, or npos when none is ready: the oldest ready frame, or the middle one when all three are
   ready. A busy card often finishes two queued frames microseconds apart; the older one is copied now and the newer one
   on the viewer's next turn. (3.6.2) The newest ready frame used to be taken, which dropped the older one of such a pair.
   The 3.6 viewer spun and usually saw the two signals apart; the idle sleep looks every 0.25 ms and sees both. MEASURED
   on 14 Dec 2026 on the RTX 5080 bench (tools/forge_sink/viewer_bench.sh, 60 Hz, the card at 97 %): 44-50 of 58-60
   frames a second taken with the newest, 52-57 of 52-58 with this rule (3.6: 48-56 of 53-58), each frame about 6 ms
   later. Leaving at most one ready frame waiting keeps the extra delay to one frame when frames come faster than the
   viewer takes them. */
inline size_t pickOffer(const std::deque<FrameInfo> &pending, uint64_t readyCounter) {
  size_t newest = std::string::npos, before = std::string::npos;
  for (size_t i = 0; i < pending.size(); i++)
    if (pending[i].readyValue <= readyCounter) before = newest, newest = i;
  return before != std::string::npos ? before : newest;
}

/* ---------------- what the card can do ---------------- */

struct DeviceSupport {
  bool ok = false;
  std::string why;  // what is missing
};
DeviceSupport deviceSupport(const VkDev &dev);
bool imageImportable(VkPhysicalDevice phys, const Config &c, std::string &why);
bool timelineImportable(VkPhysicalDevice phys, std::string &why);

/* ---------------- one generation's pool ---------------- */

class Pool {
 public:
  // The checks before any import; on failure `code` is Mismatch (another card or driver) or Unsupported.
  bool begin(VkDev &dev, Ids ids, const Config &c, ErrorCode &code, std::string &why);
  // One IMAGE: the fd goes to the driver only after a successful allocation; on any failure it is closed and nothing stays.
  bool importImage(VkDev &dev, const ImageInfo &info, UniqueFd fd, std::string &why);
  // SYNC: ready, then released, both imported permanently (never TEMPORARY).
  bool importSync(VkDev &dev, UniqueFd ready, UniqueFd released, std::string &why);
  bool readyCounter(VkDev &dev, uint64_t &value, std::string &why) const;
  bool hostRelease(VkDev &dev, uint64_t value, std::string &why);
  ExternalFrame frameFor(const FrameInfo &f, uint64_t owner) const;
  bool complete() const { return images_ == (int)kImages && released_ != VK_NULL_HANDLE; }
  bool hasImage(uint32_t index) const { return index < kImages && image_[index] != VK_NULL_HANDLE; }
  uint64_t bytes() const { return bytes_; }
  Ids ids() const { return ids_; }
  const Config &config() const { return config_; }
  // Only once the viewer's copies of this pool are done (VkWeave::finishExternalCopies).
  void destroy(VkDev &dev);

 private:
  Ids ids_;
  Config config_;
  VkImage image_[kImages] = {};
  VkDeviceMemory memory_[kImages] = {};
  int images_ = 0;
  uint64_t bytes_ = 0;
  VkSemaphore ready_ = VK_NULL_HANDLE, released_ = VK_NULL_HANDLE;
};

}  // namespace forgesink
