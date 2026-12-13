#pragma once
#include "direct_upload.h"
#include <vulkan/vulkan.h>

namespace directupload {
// Dispatch through the caller's device table, including when used below the game layer.
class Buffer {
 public:
  VkBuffer handle = VK_NULL_HANDLE;
  std::shared_ptr<Region> region;
  Buffer() = default;
  Buffer(const Buffer &) = delete;
  ~Buffer() { reset(); }
  void reset() {
    if (handle) destroy_(device_, handle, nullptr);
    if (memory_) free_(device_, memory_, nullptr);
    handle = VK_NULL_HANDLE; memory_ = VK_NULL_HANDLE;
    region.reset(); // Host pages outlive VkDeviceMemory.
  }
  bool import(const std::shared_ptr<Region> &r, VkDeviceSize alignment, VkInstance inst, VkPhysicalDevice phys, VkDevice dev,
              PFN_vkGetInstanceProcAddr gi, PFN_vkGetDeviceProcAddr gd, VkBufferUsageFlags usage, std::string &error, bool khr10 = false) {
    reset();
    const auto fail = [&](std::string why) { error = std::move(why); reset(); return false; };
    if (!r || !gi || !gd) return fail("missing mapping or dispatch");
    if (!alignment || uintptr_t(r->pages) % alignment || r->bytes % alignment)
      return fail("pointer or size alignment " + std::to_string(alignment));
    const auto type = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;
    auto external = (PFN_vkGetPhysicalDeviceExternalBufferProperties)gi(inst, khr10 ? "vkGetPhysicalDeviceExternalBufferPropertiesKHR"
                                                                                   : "vkGetPhysicalDeviceExternalBufferProperties");
    auto props = (PFN_vkGetPhysicalDeviceMemoryProperties)gi(inst, "vkGetPhysicalDeviceMemoryProperties");
    auto query = (PFN_vkGetMemoryHostPointerPropertiesEXT)gd(dev, "vkGetMemoryHostPointerPropertiesEXT");
    auto req = (PFN_vkGetBufferMemoryRequirements2)gd(dev, khr10 ? "vkGetBufferMemoryRequirements2KHR" : "vkGetBufferMemoryRequirements2");
    auto create = (PFN_vkCreateBuffer)gd(dev, "vkCreateBuffer");
    auto alloc = (PFN_vkAllocateMemory)gd(dev, "vkAllocateMemory");
    auto bind = (PFN_vkBindBufferMemory)gd(dev, "vkBindBufferMemory");
    destroy_ = (PFN_vkDestroyBuffer)gd(dev, "vkDestroyBuffer"); free_ = (PFN_vkFreeMemory)gd(dev, "vkFreeMemory");
    if (!external) return fail(khr10 ? "missing vkGetPhysicalDeviceExternalBufferPropertiesKHR" : "missing vkGetPhysicalDeviceExternalBufferProperties");
    if (!req) return fail(khr10 ? "missing vkGetBufferMemoryRequirements2KHR" : "missing vkGetBufferMemoryRequirements2");
    if (!query) return fail("missing vkGetMemoryHostPointerPropertiesEXT");
    if (!props || !create || !alloc || !bind || !destroy_ || !free_) return fail("incomplete core buffer dispatch");
    VkPhysicalDeviceExternalBufferInfo info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_BUFFER_INFO};
    info.usage = usage; info.handleType = type;
    VkExternalBufferProperties ep{VK_STRUCTURE_TYPE_EXTERNAL_BUFFER_PROPERTIES}; external(phys, &info, &ep);
    const auto &p = ep.externalMemoryProperties;
    if (!(p.compatibleHandleTypes & type) || !(p.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT) ||
        (p.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_DEDICATED_ONLY_BIT))
      return fail("external buffer features=" + std::to_string(p.externalMemoryFeatures) + " compatible=" + std::to_string(p.compatibleHandleTypes));
    VkMemoryHostPointerPropertiesEXT hp{VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT};
    VkResult result = query(dev, type, r->pages, &hp);
    if (result != VK_SUCCESS) return fail("vkGetMemoryHostPointerPropertiesEXT " + std::to_string(result));
    VkExternalMemoryBufferCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO}; ext.handleTypes = type;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.pNext = &ext; bi.size = r->bytes; bi.usage = usage; bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    device_ = dev;
    result = create(dev, &bi, nullptr, &handle);
    if (result != VK_SUCCESS) { handle = VK_NULL_HANDLE; return fail("vkCreateBuffer " + std::to_string(result)); }
    VkBufferMemoryRequirementsInfo2 ri{VK_STRUCTURE_TYPE_BUFFER_MEMORY_REQUIREMENTS_INFO_2}; ri.buffer = handle;
    VkMemoryDedicatedRequirements dedicated{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_REQUIREMENTS};
    VkMemoryRequirements2 mr{VK_STRUCTURE_TYPE_MEMORY_REQUIREMENTS_2}; mr.pNext = &dedicated; req(dev, &ri, &mr);
    VkPhysicalDeviceMemoryProperties mp{}; props(phys, &mp);
    VkImportMemoryHostPointerInfoEXT imp{VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT};
    imp.handleType = type; imp.pHostPointer = r->pages;
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; ai.pNext = &imp; ai.allocationSize = r->bytes;
    const auto coherent = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    if (dedicated.requiresDedicatedAllocation) return fail("buffer requires dedicated memory");
    if (mr.memoryRequirements.size > r->bytes)
      return fail("buffer requires " + std::to_string(mr.memoryRequirements.size) + " bytes, mapped " + std::to_string(r->bytes));
    const uint32_t bits = hp.memoryTypeBits & mr.memoryRequirements.memoryTypeBits;
    result = VK_ERROR_FEATURE_NOT_PRESENT;
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
      if (!(bits & (1u << i)) || (mp.memoryTypes[i].propertyFlags & coherent) != coherent) continue;
      ai.memoryTypeIndex = i;
      result = alloc(dev, &ai, nullptr, &memory_);
      if (result == VK_SUCCESS) break;
      memory_ = VK_NULL_HANDLE;
      if (result == VK_ERROR_DEVICE_LOST) break;
    }
    if (!memory_) return fail("vkAllocateMemory " + std::to_string(result) + " pointerBits=" + std::to_string(hp.memoryTypeBits) +
                              " bufferBits=" + std::to_string(mr.memoryRequirements.memoryTypeBits));
    result = bind(dev, handle, memory_, 0);
    if (result != VK_SUCCESS) return fail("vkBindBufferMemory " + std::to_string(result));
    region = r; return true;
  }
  void ownership(PFN_vkCmdPipelineBarrier barrier, VkCommandBuffer cb, uint32_t family, bool acquire, VkAccessFlags access) const {
    VkBufferMemoryBarrier b{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
    b.srcQueueFamilyIndex = acquire ? VK_QUEUE_FAMILY_FOREIGN_EXT : family;
    b.dstQueueFamilyIndex = acquire ? family : VK_QUEUE_FAMILY_FOREIGN_EXT;
    b.srcAccessMask = acquire ? 0 : access; b.dstAccessMask = acquire ? access : 0;
    b.buffer = handle; b.size = region->pixelsSize();
    barrier(cb, acquire ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_TRANSFER_BIT,
            acquire ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 1, &b, 0, nullptr);
  }
 private:
  VkDevice device_ = VK_NULL_HANDLE;
  VkDeviceMemory memory_ = VK_NULL_HANDLE;
  PFN_vkDestroyBuffer destroy_ = nullptr;
  PFN_vkFreeMemory free_ = nullptr;
};

// The borrowed staging fence is not reset until this particular slot has been returned.
struct ReadSlot {
  Buffer buffer;
  std::weak_ptr<Region> tried;
  VkFence fence = VK_NULL_HANDLE;
  void poll(VkDevice device, PFN_vkWaitForFences wait) {
    if (!fence) {
      if (buffer.region && retired(buffer.region->head)) buffer.reset();
      return;
    }
    const VkResult result = wait(device, 1, &fence, VK_TRUE, 0);
    if (result == VK_TIMEOUT) return;
    auto *head = buffer.region->head;
    if (result == VK_SUCCESS) {
      if (!retired(head)) transition(head, Held, Wanted);
      fence = VK_NULL_HANDLE;
    } else {
      retire(head); // A failed observation cannot grant another write.
    }
  }
};
} // namespace directupload
