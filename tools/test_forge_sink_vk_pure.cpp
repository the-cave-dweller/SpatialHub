// CPU-only check of the pure helpers of the finished-frame import (src/forge_sink_vk.h): the image tuple, the memory
// requirements, the release ledger and the newest-ready choice. Only the Vulkan headers: no libvulkan, no device.
//   c++ -std=c++17 -O1 -Wall -Wextra -Isrc tools/test_forge_sink_vk_pure.cpp -o /tmp/test_forge_sink_vk_pure && /tmp/test_forge_sink_vk_pure
// Written from Neural Forge's published finished-frame protocol v1 (docs/FINISHED_FRAME_CONSUMER_DESIGN.md); no Neural Forge
// code is used.
#include "../src/forge_sink_vk.h"

#include <cstdio>
#include <stdexcept>
#include <string>

using namespace forgesink;

namespace {
int checks = 0;
void require(bool ok, const std::string &message) {
  checks++;
  if (!ok) throw std::runtime_error(message);
}
FrameInfo frame(uint64_t seq, uint32_t index = 0) {
  FrameInfo f;
  f.index = index, f.sequence = f.readyValue = f.releaseValue = seq, f.sourcePresent = 100 + seq;
  return f;
}
}  // namespace

int main() {
  try {
    // the image tuple, field by field
    {
      Config c;
      c.width = 3840, c.height = 2160, c.format = kFormatRgba8, c.usage = kUsageProduction;
      VkExternalMemoryImageCreateInfo ext{};
      const VkImageCreateInfo ci = imageCreateInfo(c, ext);
      require(ci.sType == VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO && ci.pNext == &ext, "the external info is chained");
      require(ext.sType == VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO && ext.pNext == nullptr &&
                  ext.handleTypes == VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT,
              "OPAQUE_FD only");
      require(ci.flags == 0 && ci.imageType == VK_IMAGE_TYPE_2D && ci.format == VK_FORMAT_R8G8B8A8_UNORM, "flags, type, format");
      require(ci.extent.width == 3840 && ci.extent.height == 2160 && ci.extent.depth == 1, "extent");
      require(ci.mipLevels == 1 && ci.arrayLayers == 1 && ci.samples == VK_SAMPLE_COUNT_1_BIT, "mips, layers, samples");
      require(ci.tiling == VK_IMAGE_TILING_OPTIMAL && ci.usage == 0x17, "tiling and CONFIG's usage verbatim");
      require(ci.sharingMode == VK_SHARING_MODE_EXCLUSIVE && ci.queueFamilyIndexCount == 0 && ci.pQueueFamilyIndices == nullptr,
              "exclusive, no family list");
      require(ci.initialLayout == VK_IMAGE_LAYOUT_UNDEFINED, "initial layout");
      c.format = kFormatBgra8, c.usage = 0x3;
      require(imageCreateInfo(c, ext).format == VK_FORMAT_B8G8R8A8_UNORM && imageCreateInfo(c, ext).usage == 0x3,
              "B8G8R8A8 and another usage pass through");
      require(VK_FORMAT_B8G8R8A8_UNORM == kFormatBgra8 && VK_FORMAT_R8G8B8A8_UNORM == kFormatRgba8 &&
                  VK_COLOR_SPACE_SRGB_NONLINEAR_KHR == kColorSpaceSrgbNonlinear,
              "the wire's numbers are Vulkan's");
      require((VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
               VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) == kUsageProduction,
              "the production usage");
    }

    // CONFIG's usage, before it reaches Vulkan
    {
      std::string why;
      require(usageAccepted(kUsageProduction, why), "Neural Forge's 0x17: " + why);
      require(usageAccepted(VK_IMAGE_USAGE_TRANSFER_SRC_BIT, why), "the probe's TRANSFER_SRC only");
      require(usageAccepted(kUsageProduction | VK_IMAGE_USAGE_STORAGE_BIT, why), "storage as well");
      require(!usageAccepted(0, why) && why.find("TRANSFER_SRC") != std::string::npos, "zero is refused");
      require(!usageAccepted(0xFFFFFFFFu, why) && why.find("bits") != std::string::npos, "unknown and reserved bits are refused");
      require(!usageAccepted(VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, why), "depth attachment");
      require(!usageAccepted(VK_IMAGE_USAGE_TRANSFER_SRC_BIT | 0x80000000u, why), "a high bit");
      require(!usageAccepted(VK_IMAGE_USAGE_SAMPLED_BIT, why) && why.find("0x4") != std::string::npos, "sampled without TRANSFER_SRC");
      require(!usageAccepted(VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, why), "no copy source");
    }

    // memory requirements
    {
      VkMemoryRequirements req{};
      req.size = 33177600, req.alignment = 65536, req.memoryTypeBits = 0b0110;
      std::string why;
      ImageInfo exact{0, 33177600, 1};
      require(requirementsFit(req, exact, 4, why), "the exact size fits: " + why);
      require(requirementsFit(req, ImageInfo{0, 33177600, 2}, 4, why), "on the other allowed type too");
      require(!requirementsFit(req, ImageInfo{0, 33177600, 4}, 4, why) && !why.empty(), "index out of range");
      require(!requirementsFit(req, ImageInfo{0, 33177600, 40}, 64, why), "index above 31");
      require(!requirementsFit(req, ImageInfo{0, 33177600, 0}, 4, why), "bit not set");
      require(!requirementsFit(req, ImageInfo{0, 33177599, 1}, 4, why), "a short size");
      require(!requirementsFit(req, ImageInfo{0, 33554432, 1}, 4, why), "a larger size than the requirement is not the exporter's");
      require(!requirementsFit(req, ImageInfo{0, UINT64_MAX - (10ull << 20), 1}, 4, why) && why.find("not the") != std::string::npos,
              "a huge untrusted size never reaches the import");
    }

    // the pools' budget, without wrapping
    {
      const uint64_t budget = 640ull << 20, image = 33177600;
      require(budgetAllows(0, 0, image, budget) && budgetAllows(image, 0, image, budget), "two 4K images fit");
      require(budgetAllows(budget - image, 0, image, budget) && !budgetAllows(budget - image + 1, 0, image, budget), "up to the budget exactly");
      require(!budgetAllows(image, 0, UINT64_MAX - (10ull << 20), budget), "a size that would wrap the total is refused");
      require(!budgetAllows(0, 0, UINT64_MAX, budget) && !budgetAllows(0, 0, budget + 1, budget), "a single size above the budget");
      require(!budgetAllows(UINT64_MAX, 1, 0, budget) && !budgetAllows(1, UINT64_MAX, 0, budget), "held and leaked bytes never wrap");
      require(budgetAllows(0, budget, 0, budget) && !budgetAllows(0, budget, 1, budget), "leaked bytes count");
      require(addSaturating(UINT64_MAX - 1, 5) == UINT64_MAX && addSaturating(2, 3) == 5, "saturating sum");
    }

    // the release ledger
    {
      ReleaseLedger l;
      require(!l.canSignal(1), "nothing offered: nothing to signal");
      l.offered(1), l.offered(2);
      require(l.canSignal(1) && l.canSignal(2) && !l.canSignal(3), "never above the newest FRAME");
      l.queuedSignal(2);
      require(!l.canSignal(2) && !l.canSignal(1), "strictly rising after a queued signal");
      l.offered(3), l.offered(4);
      require(l.canSignal(4) && !l.canSignal(5), "up to 4");
      l.queuedSignal(4);
      require(l.retireValue(4) == 0, "RETIRE(4) after a copy that signals 4: nothing on the host");
      l.offered(5);
      require(l.retireValue(5) == 5, "RETIRE(5) with 5 never copied: signal 5 on the host");
      l.hostSignalled(5);
      require(l.retireValue(5) == 0 && !l.canSignal(5) && l.signalled() == 5, "host signal recorded");
      require(l.retireValue(0) == 0, "RETIRE(0): nothing");
      l.queuedSignal(3);
      require(l.queued() == 4, "a lower value never lowers the ledger");
      l.reset();
      require(l.queued() == 0 && l.signalled() == 0 && l.lastOffered() == 0 && !l.canSignal(1), "reset per generation");
      l.offered(1);
      require(l.canSignal(1), "a new generation starts at 1");
    }

    // (3.6.2) the oldest ready frame, with at most one ready frame left waiting
    {
      std::deque<FrameInfo> pending;
      require(pickOffer(pending, 99) == std::string::npos, "empty: none");
      pending = {frame(1), frame(2, 1), frame(3, 2)};
      require(pickOffer(pending, 0) == std::string::npos, "none ready");
      require(pickOffer(pending, 1) == 0, "only the first ready");
      require(pickOffer(pending, 2) == 0, "two ready: the older one, the newer one waits for the next turn");
      require(pickOffer(pending, 3) == 1 && pickOffer(pending, 50) == 1, "all three ready: the middle one, one left waiting");
      // after taking index 1, everything up to it is dropped and the release covers the older one
      pending.erase(pending.begin(), pending.begin() + 2);
      require(pending.size() == 1 && pending.front().sequence == 3 && pickOffer(pending, 2) == std::string::npos, "older entries dropped");
      require(pickOffer(pending, 3) == 0, "then the one left waiting");
      pending = {frame(2, 1), frame(3, 2)};
      require(pickOffer(pending, 3) == 0, "two ready after a take: the older one");
    }

    std::printf("PASS forge sink vk pure (%d checks)\n", checks);
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "FAIL: %s\n", e.what());
    return 1;
  }
}
