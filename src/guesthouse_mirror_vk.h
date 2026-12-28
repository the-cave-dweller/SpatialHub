#pragma once
/* guesthouse_mirror_vk.h — the viewer's copier for a Guesthouse machine's frames (src/guesthouse_link.h): a ring's slots as
   buffers of the monitor's card, and the copies from them into the viewer's source.

   The slots are sealed memfds the VM's card (RTX 4090) writes and this process maps. Each slot becomes a VkBuffer of the
   monitor's card (RTX 5080), once a ring (`MemoryBuffers`), so the viewer's upload is one vkCmdCopyBufferToImage that reads
   the frame where the daemon left it: no CPU copy. Two ways, in this order: a udmabuf the kernel makes of the slot's memfd,
   imported as a dma-buf (what NVIDIA takes: MEASURED on 14 Dec 2026, 1.15 ms for a 4K copy on a free 5080), then the
   mapping by its address (VK_EXT_external_memory_host: on driver 620.85.02 a standalone test at 04:50 was refused for every
   kind of memory, while tools/probe_guesthouse_udmabuf.cpp imports and reads the slots this way; udmabuf stays first either
   way). The pages are written
   outside this device, so the copy takes them from VK_QUEUE_FAMILY_FOREIGN_EXT and gives them back
   (VK_EXT_queue_family_foreign). The slot stays the viewer's until the copy's fence has signalled: `done`.

   When neither way imports the ring, or when a copy from the slot fails, a frame is copied by the CPU into a staging buffer
   of its own copy slot and goes back at once (one CPU copy, as VkWeave::sourceFromMemoria would make). Both ways end in VkWeave::sourceFromBuffer (src/buffer_frame.h), through
   `Submit`: this header knows no VkWeave.

   ON THE VM'S OWN CARD the slots are that card's buffers (dmabufs, src/guesthouse_mirror.h `oneCard`): `CardBuffers` imports
   each one as an image with VkDev's DMA-BUF import (its modifier first, then without), once a slot and layout, and the copy
   reads that image, as VkWeave::sourceFromDma does for a compositor's frame.

   THREE COPY SLOTS, each with its command buffer, fence and staging buffer: a frame from its slot is one at a time (the mirror
   holds one slot), the CPU copies may overlap the card's. A ring's buffers live as long as a copy in flight reads them.

   THE POINTER, while Guesthouse's window draws the guest's cursor and the guest leaves it out of the frames: a frame copied
   with it goes through the CPU, is kept here as it came (`scene_`), and is staged with the cursor drawn over it; `redraw`
   stages the kept frame again with the cursor where it is now. */
#include <vulkan/vulkan.h>

#include <array>
#include <climits>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "buffer_frame.h"
#include "frame.h"
#include "guesthouse_link.h"
#include "guesthouse_mirror.h"
#include "vkdev.h"

namespace ghmirror {

/* The functions of the viewer's device a ring's import calls, as vkGetInstanceProcAddr and vkGetDeviceProcAddr give them:
   tools/probe_guesthouse_udmabuf.cpp brings a device of its own */
struct DeviceCalls {
  VkInstance instance = VK_NULL_HANDLE;
  VkPhysicalDevice phys = VK_NULL_HANDLE;
  VkDevice device = VK_NULL_HANDLE;
  PFN_vkGetInstanceProcAddr gi = nullptr;
  PFN_vkGetDeviceProcAddr gd = nullptr;
};

/* One ring's slots in memory, imported as buffers of the viewer's card, either way:
   - UDMABUF: a dma-buf the kernel makes of each slot's sealed memfd (src/guesthouse_mirror.h, udmabuf), in whole pages,
     imported as the dedicated memory of a VkBuffer (VK_EXT_external_memory_dma_buf). The memory owns the dma-buf, which keeps
     the pages where they are. What NVIDIA's cards take.
   - HOST POINTER: each slot's mapping, by its address (VK_EXT_external_memory_host), aligned as the card asks.
   One object a ring and its generation: a slot's import is made with the ring and kept with it, and the object goes when the
   copier has moved on to another ring and no copy in flight reads it (each copy holds it until its fence) */
class MemoryBuffers {
 public:
  enum class Kind { Udmabuf, HostPointer };
  MemoryBuffers() = default;
  MemoryBuffers(const MemoryBuffers &) = delete;
  MemoryBuffers &operator=(const MemoryBuffers &) = delete;
  ~MemoryBuffers() { reset(); }

  void reset() {
    for (Slot &s : slots_) {
      if (s.buffer) destroy_(device_, s.buffer, nullptr);
      if (s.memory) free_(device_, s.memory, nullptr);   /* with a udmabuf's descriptor */
    }
    slots_.clear();   /* the mappings and files outlive the device memory over them */
  }

  /* Imports every slot of a ring as udmabufs, made on the opened /dev/udmabuf `device`. True when every slot is a buffer now */
  bool importUdmabuf(const std::vector<std::shared_ptr<const SlotMap>> &maps, int device, const DeviceCalls &d, std::string &error) {
    kind_ = Kind::Udmabuf;
    if (!begin(maps, d, error)) return false;
    auto fdProperties = (PFN_vkGetMemoryFdPropertiesKHR)d.gd(d.device, "vkGetMemoryFdPropertiesKHR");
    if (!fdProperties) return fail(error, "VK_KHR_external_memory_fd is not enabled on this device");
    const auto type = VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT;
    const uint64_t page = uint64_t(sysconf(_SC_PAGESIZE));
    for (const auto &map : maps) {
      slots_.emplace_back();
      Slot &slot = slots_.back();
      slot.map = map;
      if (map->file < 0) return fail(error, "a slot's file was not kept");
      if (map->bytes == 0 || map->bytes % page) return fail(error, "a slot of " + std::to_string(map->bytes) + " bytes is not whole pages");
      std::string why;
      const int dmabuf = udmabuf::create(device, map->file, map->bytes, &why);
      if (dmabuf < 0) return fail(error, why);
      VkMemoryFdPropertiesKHR fp{VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR};
      VkResult result = fdProperties(d.device, type, dmabuf, &fp);
      if (result != VK_SUCCESS || fp.memoryTypeBits == 0) {
        ::close(dmabuf);
        return fail(error, "vkGetMemoryFdPropertiesKHR " + std::to_string(result) + ", memory types " + std::to_string(fp.memoryTypeBits));
      }
      if (!makeBuffer(slot, type, map->bytes, error)) return ::close(dmabuf), fail(error, error);
      VkMemoryRequirements mr{};
      requirements_(device_, slot.buffer, &mr);
      const uint32_t bits = mr.memoryTypeBits & fp.memoryTypeBits;
      if (mr.size > map->bytes || bits == 0) {
        ::close(dmabuf);
        return fail(error, "no memory type takes " + std::to_string(mr.size) + " bytes of a dma-buf (types " + std::to_string(bits) + ")");
      }
      VkMemoryDedicatedAllocateInfo dedicated{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
      dedicated.buffer = slot.buffer;
      VkImportMemoryFdInfoKHR import{VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR};
      import.pNext = &dedicated, import.handleType = type, import.fd = dmabuf;
      VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
      ai.pNext = &import, ai.allocationSize = map->bytes;
      result = VK_ERROR_FEATURE_NOT_PRESENT;
      for (uint32_t i = 0; i < 32 && !slot.memory; ++i) {
        if (!(bits & (1u << i))) continue;
        ai.memoryTypeIndex = i;
        result = allocate_(device_, &ai, nullptr, &slot.memory);   /* the memory owns the descriptor once this succeeds */
        if (result != VK_SUCCESS) slot.memory = VK_NULL_HANDLE;
        if (result == VK_ERROR_DEVICE_LOST) break;
      }
      if (!slot.memory) return ::close(dmabuf), fail(error, "vkAllocateMemory of a dma-buf " + std::to_string(result));
      result = bind_(device_, slot.buffer, slot.memory, 0);
      if (result != VK_SUCCESS) return fail(error, "vkBindBufferMemory " + std::to_string(result));
    }
    return true;
  }

  /* Imports every slot's mapping by its address. `alignment` is
     VkPhysicalDeviceExternalMemoryHostPropertiesEXT::minImportedHostPointerAlignment */
  bool importHost(const std::vector<std::shared_ptr<const SlotMap>> &maps, VkDeviceSize alignment, const DeviceCalls &d,
                  std::string &error) {
    kind_ = Kind::HostPointer;
    if (!begin(maps, d, error)) return false;
    const auto type = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;
    auto external = (PFN_vkGetPhysicalDeviceExternalBufferProperties)d.gi(d.instance, "vkGetPhysicalDeviceExternalBufferProperties");
    auto props = (PFN_vkGetPhysicalDeviceMemoryProperties)d.gi(d.instance, "vkGetPhysicalDeviceMemoryProperties");
    auto query = (PFN_vkGetMemoryHostPointerPropertiesEXT)d.gd(d.device, "vkGetMemoryHostPointerPropertiesEXT");
    if (!external || !props || !query) return fail(error, "VK_EXT_external_memory_host is not enabled on this device");
    VkPhysicalDeviceExternalBufferInfo info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_BUFFER_INFO};
    info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT, info.handleType = type;
    VkExternalBufferProperties ep{VK_STRUCTURE_TYPE_EXTERNAL_BUFFER_PROPERTIES};
    external(d.phys, &info, &ep);
    const auto &p = ep.externalMemoryProperties;
    if (!(p.compatibleHandleTypes & type) || !(p.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT) ||
        (p.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_DEDICATED_ONLY_BIT))
      return fail(error, "this card does not import host memory as a buffer");
    VkPhysicalDeviceMemoryProperties mp{};
    props(d.phys, &mp);
    const auto coherent = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (const auto &map : maps) {
      slots_.emplace_back();
      Slot &slot = slots_.back();
      slot.map = map;
      if (!map->base) return fail(error, "a slot is a buffer of a card, not memory");
      if (!alignment || uintptr_t(map->base) % alignment || map->bytes % alignment)
        return fail(error, "a slot of " + std::to_string(map->bytes) + " bytes is not aligned to " + std::to_string(alignment));
      VkMemoryHostPointerPropertiesEXT hp{VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT};
      VkResult result = query(device_, type, map->base, &hp);
      if (result != VK_SUCCESS) return fail(error, "vkGetMemoryHostPointerPropertiesEXT " + std::to_string(result));
      if (!makeBuffer(slot, type, map->bytes, error)) return fail(error, error);
      VkMemoryRequirements mr{};
      requirements_(device_, slot.buffer, &mr);
      if (mr.size > map->bytes) return fail(error, "a slot's buffer needs more memory than the slot has");
      VkImportMemoryHostPointerInfoEXT import{VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT};
      import.handleType = type, import.pHostPointer = const_cast<uint8_t *>(map->base);
      VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
      ai.pNext = &import, ai.allocationSize = map->bytes;
      const uint32_t bits = hp.memoryTypeBits & mr.memoryTypeBits;
      result = VK_ERROR_FEATURE_NOT_PRESENT;
      for (uint32_t i = 0; i < mp.memoryTypeCount && !slot.memory; ++i) {
        if (!(bits & (1u << i)) || (mp.memoryTypes[i].propertyFlags & coherent) != coherent) continue;
        ai.memoryTypeIndex = i;
        result = allocate_(device_, &ai, nullptr, &slot.memory);
        if (result != VK_SUCCESS) slot.memory = VK_NULL_HANDLE;
        if (result == VK_ERROR_DEVICE_LOST) break;
      }
      if (!slot.memory)
        return fail(error, "vkAllocateMemory " + std::to_string(result) + (map->writable ? "" : " (the slot is mapped read-only)"));
      result = bind_(device_, slot.buffer, slot.memory, 0);
      if (result != VK_SUCCESS) return fail(error, "vkBindBufferMemory " + std::to_string(result));
    }
    return true;
  }

  /* The buffer holding this frame, and where its picture starts in it. VK_NULL_HANDLE for a frame of another ring */
  VkBuffer bufferOf(const Frame &f, VkDeviceSize *offset) const {
    if (f.slot >= slots_.size() || slots_[f.slot].map != f.map || !f.map) return VK_NULL_HANDLE;
    *offset = f.offset;
    return slots_[f.slot].buffer;
  }
  size_t size() const { return slots_.size(); }
  Kind kind() const { return kind_; }

 private:
  struct Slot {
    std::shared_ptr<const SlotMap> map;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
  };

  bool fail(std::string &error, std::string why) {
    error = std::move(why);
    reset();
    return false;
  }

  bool begin(const std::vector<std::shared_ptr<const SlotMap>> &maps, const DeviceCalls &d, std::string &error) {
    reset();
    device_ = d.device;
    destroy_ = (PFN_vkDestroyBuffer)d.gd(d.device, "vkDestroyBuffer");
    free_ = (PFN_vkFreeMemory)d.gd(d.device, "vkFreeMemory");
    create_ = (PFN_vkCreateBuffer)d.gd(d.device, "vkCreateBuffer");
    requirements_ = (PFN_vkGetBufferMemoryRequirements)d.gd(d.device, "vkGetBufferMemoryRequirements");
    allocate_ = (PFN_vkAllocateMemory)d.gd(d.device, "vkAllocateMemory");
    bind_ = (PFN_vkBindBufferMemory)d.gd(d.device, "vkBindBufferMemory");
    if (!destroy_ || !free_ || !create_ || !requirements_ || !allocate_ || !bind_) return fail(error, "the device has no buffer calls");
    if (maps.empty()) return fail(error, "no ring to import");
    return true;
  }

  /* A buffer the card copies from, of external memory of this type */
  bool makeBuffer(Slot &slot, VkExternalMemoryHandleTypeFlagBits type, uint64_t bytes, std::string &error) {
    VkExternalMemoryBufferCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO};
    ext.handleTypes = type;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.pNext = &ext, bi.size = bytes, bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    const VkResult result = create_(device_, &bi, nullptr, &slot.buffer);
    if (result == VK_SUCCESS) return true;
    slot.buffer = VK_NULL_HANDLE;
    error = "vkCreateBuffer " + std::to_string(result);
    return false;
  }

  std::vector<Slot> slots_;
  Kind kind_ = Kind::Udmabuf;
  VkDevice device_ = VK_NULL_HANDLE;
  PFN_vkDestroyBuffer destroy_ = nullptr;
  PFN_vkFreeMemory free_ = nullptr;
  PFN_vkCreateBuffer create_ = nullptr;
  PFN_vkGetBufferMemoryRequirements requirements_ = nullptr;
  PFN_vkAllocateMemory allocate_ = nullptr;
  PFN_vkBindBufferMemory bind_ = nullptr;
};

/* One ring of the VM card's own buffers, on that same card: each slot imported as an image the first time a frame says its
   layout, and again only when the layout changes. Destroyed when no copy in flight reads it */
class CardBuffers {
 public:
  CardBuffers(VkDev &dev, size_t slots) : dev_(dev), slots_(slots) {}
  CardBuffers(const CardBuffers &) = delete;
  CardBuffers &operator=(const CardBuffers &) = delete;
  ~CardBuffers() {
    for (Slot &s : slots_) dev_.destroyImg(s.img);
  }

  /* The image of this frame's slot, in its layout; VK_NULL_HANDLE with the reason. Called with no copy of the ring in flight */
  VkImage imageOf(const Frame &f, VkFormat *format, std::string *why) {
    if (f.slot >= slots_.size() || !f.dmabuf()) return *why = "the frame is not in a buffer of the card", VK_NULL_HANDLE;
    if (f.width > INT_MAX || f.height > INT_MAX || f.stride > INT_MAX || f.offset > INT_MAX)
      return *why = "the frame's numbers do not fit an import", VK_NULL_HANDLE;
    Slot &s = slots_[f.slot];
    const Key key{f.map.get(), f.width, f.height, f.stride, f.offset, f.modifier, f.fourcc};
    if (s.img.valid() && s.key == key) return *format = s.format, s.img.img;
    dev_.destroyImg(s.img);
    GpuFrame g;
    g.fd = f.map->dmabuf, g.w = int(f.width), g.h = int(f.height), g.stride = int(f.stride), g.offset = int(f.offset);
    g.modifier = f.modifier, g.fourcc = f.fourcc, g.dmabuf = true;
    std::string withModifier, without;
    if (!dev_.importImage(g, s.img, &withModifier, false)) {   /* the fd is duplicated: the image keeps its own */
      dev_.destroyImg(s.img);
      if (!dev_.importImageImplicit(g, s.img, &without, &without)) {
        dev_.destroyImg(s.img);
        return *why = "with its modifier: " + withModifier + "; without: " + without, VK_NULL_HANDLE;
      }
    }
    s.key = key, s.format = VkDev::vkFormatFor(f.fourcc);
    if (s.format == VK_FORMAT_UNDEFINED) s.format = VK_FORMAT_B8G8R8A8_UNORM;
    return *format = s.format, s.img.img;
  }

 private:
  struct Key {
    const void *map = nullptr;
    uint32_t w = 0, h = 0, stride = 0;
    uint64_t offset = 0, modifier = 0;
    uint32_t fourcc = 0;
    bool operator==(const Key &o) const {
      return map == o.map && w == o.w && h == o.h && stride == o.stride && offset == o.offset && modifier == o.modifier && fourcc == o.fourcc;
    }
  };
  struct Slot {
    VkImg img;
    Key key;
    VkFormat format = VK_FORMAT_UNDEFINED;
  };
  VkDev &dev_;
  std::vector<Slot> slots_;
};

/* The PCI address of a card ("0000:03:00.0"), as oneCard compares it: "" when the card does not say (VK_EXT_pci_bus_info) */
inline std::string pciOf(VkPhysicalDevice phys) {
  uint32_t count = 0;
  vkEnumerateDeviceExtensionProperties(phys, nullptr, &count, nullptr);
  std::vector<VkExtensionProperties> extensions(count);
  vkEnumerateDeviceExtensionProperties(phys, nullptr, &count, extensions.data());
  bool has = false;
  for (const VkExtensionProperties &e : extensions) has = has || std::strcmp(e.extensionName, VK_EXT_PCI_BUS_INFO_EXTENSION_NAME) == 0;
  if (!has) return "";
  VkPhysicalDevicePCIBusInfoPropertiesEXT pci{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PCI_BUS_INFO_PROPERTIES_EXT};
  VkPhysicalDeviceProperties2 properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
  properties.pNext = &pci;
  vkGetPhysicalDeviceProperties2(phys, &properties);
  char text[32];
  std::snprintf(text, sizeof text, "%04x:%02x:%02x.%x", pci.pciDomain, pci.pciBus, pci.pciDevice, pci.pciFunction);
  return text;
}

/* The viewer's card, as the copier needs it */
struct Target {
  VkInstance instance = VK_NULL_HANDLE;
  VkPhysicalDevice phys = VK_NULL_HANDLE;
  VkDevice device = VK_NULL_HANDLE;
  uint32_t family = 0;                /* the viewer's queue family: the copies go on the viewer's queue */
  VkDeviceSize hostAlignment = 0;     /* minImportedHostPointerAlignment; 0 = VK_EXT_external_memory_host is off */
  bool dmaBufMemory = false;          /* VK_KHR_external_memory_fd and VK_EXT_external_memory_dma_buf are on: udmabufs import */
  bool foreign = false;               /* VK_EXT_queue_family_foreign is on */
  VkDev *dev = nullptr;               /* its DMA-BUF import, for the VM card's own buffers; null = none */
};

/* Records and submits one copy into the viewer's source: VkWeave::sourceFromBuffer */
using Submit = std::function<Copier::Result(const BufferFrame &, std::string *)>;

class VkCopier final : public Copier {
 public:
  VkCopier(const Target &target, Submit submit) : t_(target), submit_(std::move(submit)) {}
  VkCopier(const VkCopier &) = delete;
  VkCopier &operator=(const VkCopier &) = delete;
  /* After the viewer's last turn and before its device goes. A copy that will not finish leaves everything as it is: the
     device's end takes it */
  ~VkCopier() override {
    if (udmabuf_ >= 0) ::close(udmabuf_);   /* the dma-bufs made of it live on in their memory */
    if (!finish(1000000000ull)) return;
    ring_.reset(), card_.reset();
    for (CopySlot &s : slots_) {
      s.ring.reset(), s.card.reset();
      if (s.stagePixels) vkUnmapMemory(t_.device, s.stageMemory);
      if (s.stage) vkDestroyBuffer(t_.device, s.stage, nullptr);
      if (s.stageMemory) vkFreeMemory(t_.device, s.stageMemory, nullptr);
      if (s.fence) vkDestroyFence(t_.device, s.fence, nullptr);
    }
    if (pool_) vkDestroyCommandPool(t_.device, pool_, nullptr);   /* with its command buffers */
  }

  /* The order is udmabuf, then the host pointer, then (false) the CPU: MEASURED on 14 Dec 2026 (driver 620.85.02), NVIDIA
     takes udmabufs, and host pointers were refused by the 04:50 test but imported by the probe. Each way passed over says why
     in `why`, /dev/udmabuf's access among them */
  bool importRing(const Source &source, Path *path, std::string *why) override {
    ring_.reset(), card_.reset();
    forgetSlot();
    why->clear();
    if (source.dmabufRing()) {   /* the VM card's own buffers: imported as images when their frames say their layout */
      if (!t_.dev) return *why = "this viewer has no DMA-BUF import", false;
      if (!t_.foreign) return *why = "VK_EXT_queue_family_foreign is off on this card", false;
      card_ = std::make_shared<CardBuffers>(*t_.dev, source.slots().size());
      *path = Path::DmabufZeroCopy;
      return true;
    }
    if (!t_.foreign) return *why = "VK_EXT_queue_family_foreign is off on this card", false;
    const DeviceCalls calls{t_.instance, t_.phys, t_.device, vkGetInstanceProcAddr, vkGetDeviceProcAddr};
    const auto passed = [&](const char *way, const std::string &reason) { *why += (why->empty() ? "" : "; ") + std::string(way) + ": " + reason; };
    std::string error;
    if (!t_.dmaBufMemory) {
      passed("udmabuf", "VK_KHR_external_memory_fd or VK_EXT_external_memory_dma_buf is off on this card");
    } else if (udmabuf_ < 0 && (udmabuf_ = udmabuf::open(&error)) < 0) {
      passed("udmabuf", error);   /* tried again with the next ring: access may be granted meanwhile */
    } else {
      auto ring = std::make_shared<MemoryBuffers>();
      if (ring->importUdmabuf(source.slots(), udmabuf_, calls, error)) {
        ring_ = std::move(ring), *path = Path::Udmabuf;
        return true;
      }
      passed("udmabuf", error);
    }
    if (!t_.hostAlignment) {
      passed("host memory", "VK_EXT_external_memory_host is off on this card");
    } else {
      auto ring = std::make_shared<MemoryBuffers>();
      if (ring->importHost(source.slots(), t_.hostAlignment, calls, error)) {
        ring_ = std::move(ring), *path = Path::HostMemory;
        return true;
      }
      passed("host memory", error);
    }
    return false;
  }

  void dropRing() override { ring_.reset(), card_.reset(), forgetSlot(); }

  Result copy(const Frame &f, bool direct, const Cursor *pointer, Size output, uint64_t *ticket, std::string *why) override {
    if (pointer && (direct || f.dmabuf() || !f.pixels)) return *why = "the pointer is drawn only over a CPU copy", Result::Failed;
    CopySlot *slot = nullptr;
    const Result free = freeSlot(&slot, why);
    if (free != Result::Queued) return free;
    BufferFrame b;
    b.w = int(f.width), b.h = int(f.height);
    fit(b, output);
    b.format = VK_FORMAT_B8G8R8A8_UNORM;   /* XR24 and AR24 are B, G, R and the fourth byte, in memory */
    b.opaque = f.fourcc == ghframes::XR24;
    b.cmd = slot->cmd, b.done = slot->fence;
    if (f.dmabuf()) {
      if (!card_) return *why = "the frame's slot is not one of the imported ring's", Result::Failed;
      b.image = card_->imageOf(f, &b.format, why);
      if (!b.image) return Result::Failed;
      b.foreign = true;
    } else if (direct) {
      VkDeviceSize offset = 0;
      b.buffer = ring_ ? ring_->bufferOf(f, &offset) : VK_NULL_HANDLE;
      if (!b.buffer) return *why = "the frame's slot is not one of the imported ring's", Result::Failed;
      b.offset = offset, b.rowPixels = f.stride / 4, b.foreign = true;
    } else {
      const VkDeviceSize row = VkDeviceSize(f.width) * 4, bytes = row * f.height;
      if (!stage(*slot, bytes, why)) return Result::Failed;
      uint8_t *rows = slot->stagePixels;
      if (pointer) {   /* kept without the pointer, for a redraw of it over a still picture */
        scene_.resize(size_t(bytes));
        rows = scene_.data();
        sceneW_ = f.width, sceneH_ = f.height, sceneOpaque_ = b.opaque;
      }
      if (f.stride == row) {
        std::memcpy(rows, f.pixels, size_t(bytes));
      } else {
        for (uint32_t y = 0; y < f.height; ++y)
          std::memcpy(rows + size_t(y) * size_t(row), f.pixels + size_t(y) * f.stride, size_t(row));
      }
      if (pointer) {
        std::memcpy(slot->stagePixels, scene_.data(), size_t(bytes));
        drawCursor(*pointer, slot->stagePixels, row, f.width, f.height);
      }
      b.buffer = slot->stage, b.offset = 0, b.rowPixels = f.width, b.foreign = false;
    }
    sceneKept_ = pointer != nullptr;   /* a frame copied without the pointer leaves none kept to redraw it over */
    const Result r = submit(*slot, b, direct && !f.dmabuf() ? ring_ : nullptr, f.dmabuf() ? card_ : nullptr, ticket, why);
    if (r != Result::Queued) return r;
    last_ = {};   /* where this frame can be read again, for `again` */
    if (f.dmabuf())
      last_.kind = Last::Card, last_.frame = f, last_.card = card_;
    else if (direct)
      last_.kind = Last::Ring, last_.frame = f, last_.ring = ring_;
    else
      last_.kind = Last::Stage, last_.copySlot = size_t(slot - slots_.data()), last_.w = f.width, last_.h = f.height, last_.opaque = b.opaque;
    return r;
  }

  Result again(const Cursor *pointer, Size output, uint64_t *ticket, std::string *why) override {
    if (sceneKept_) return redraw(pointer, output, ticket, why);   /* the frame kept for the pointer, with it where it is now */
    /* the last copy kept no frame without the pointer, and the ways below copy none over it: the captured window shows it */
    if (pointer) return *why = "the pointer is drawn only over a CPU copy", Result::Failed;
    if (last_.kind == Last::Ring || last_.kind == Last::Card) {
      /* its slot went back to the daemon, and holds this picture until the guest draws again: then a newer frame comes too */
      const bool imported = last_.kind == Last::Ring ? ring_ && last_.ring.lock() == ring_ : card_ && last_.card.lock() == card_;
      if (!imported) return *why = "its ring is no longer imported", Result::Failed;
      const Frame f = last_.frame;
      return copy(f, true, nullptr, output, ticket, why);
    }
    if (last_.kind != Last::Stage) return *why = "no frame was copied", Result::Failed;
    if (!prepare(why)) return Result::Failed;
    CopySlot &slot = slots_[last_.copySlot];   /* its staging buffer still holds the frame: no copy has used it since */
    if (slot.busy) poll(slot);
    if (slot.busy) return Result::Busy;
    const VkDeviceSize bytes = VkDeviceSize(last_.w) * 4 * last_.h;
    if (!slot.stage || slot.stageBytes < bytes) return *why = "its staging buffer has gone", Result::Failed;
    BufferFrame b;
    b.w = int(last_.w), b.h = int(last_.h);
    fit(b, output);
    b.format = VK_FORMAT_B8G8R8A8_UNORM;
    b.opaque = last_.opaque;
    b.cmd = slot.cmd, b.done = slot.fence;
    b.buffer = slot.stage, b.offset = 0, b.rowPixels = last_.w, b.foreign = false;
    return submit(slot, b, nullptr, nullptr, ticket, why);
  }

  Result redraw(const Cursor *pointer, Size output, uint64_t *ticket, std::string *why) override {
    if (!sceneKept_) return *why = "no frame is kept to draw the pointer over", Result::Failed;
    CopySlot *slot = nullptr;
    const Result free = freeSlot(&slot, why);
    if (free != Result::Queued) return free;
    const VkDeviceSize row = VkDeviceSize(sceneW_) * 4, bytes = row * sceneH_;
    if (!stage(*slot, bytes, why)) return Result::Failed;
    std::memcpy(slot->stagePixels, scene_.data(), size_t(bytes));
    if (pointer) drawCursor(*pointer, slot->stagePixels, row, sceneW_, sceneH_);
    BufferFrame b;
    b.w = int(sceneW_), b.h = int(sceneH_);
    fit(b, output);
    b.format = VK_FORMAT_B8G8R8A8_UNORM;
    b.opaque = sceneOpaque_;
    b.cmd = slot->cmd, b.done = slot->fence;
    b.buffer = slot->stage, b.offset = 0, b.rowPixels = sceneW_, b.foreign = false;
    const Result r = submit(*slot, b, nullptr, nullptr, ticket, why);
    if (r == Result::Queued) last_ = {}, last_.kind = Last::Stage, last_.copySlot = size_t(slot - slots_.data()), last_.w = sceneW_, last_.h = sceneH_, last_.opaque = sceneOpaque_;
    return r;
  }

  bool done(uint64_t ticket) override {
    for (CopySlot &s : slots_)
      if (s.busy && s.ticket == ticket) return poll(s), !s.busy;
    return true;
  }

  bool finish(uint64_t timeoutNs) override {
    std::vector<VkFence> fences;
    for (const CopySlot &s : slots_)
      if (s.busy) fences.push_back(s.fence);
    if (fences.empty()) return true;
    const VkResult result = vkWaitForFences(t_.device, uint32_t(fences.size()), fences.data(), VK_TRUE, timeoutNs);
    if (result == VK_TIMEOUT) return false;
    for (CopySlot &s : slots_) s.busy = false, s.ring.reset(), s.card.reset();   /* done, or the device is lost and reads nothing more */
    return true;
  }

 private:
  struct CopySlot {
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    bool busy = false;
    uint64_t ticket = 0;
    std::shared_ptr<MemoryBuffers> ring;   /* the buffers a copy from a slot reads, kept until it is over */
    std::shared_ptr<CardBuffers> card;   /* or the images of the card's own buffers */
    VkBuffer stage = VK_NULL_HANDLE;
    VkDeviceMemory stageMemory = VK_NULL_HANDLE;
    uint8_t *stagePixels = nullptr;
    VkDeviceSize stageBytes = 0;
  };

  /* Where the last frame copied can be read again (`again`): its copy slot's staging buffer, or its slot of an imported ring
     or of the card's own buffers. The frame holds its slot's mapping and file, so it is let go with its ring */
  struct Last {
    enum Kind { None, Stage, Ring, Card } kind = None;
    size_t copySlot = 0;
    uint32_t w = 0, h = 0;
    bool opaque = false;
    Frame frame;
    std::weak_ptr<MemoryBuffers> ring;
    std::weak_ptr<CardBuffers> card;
  };
  void forgetSlot() {
    if (last_.kind == Last::Ring || last_.kind == Last::Card) last_ = {};
  }

  /* A picture of another shape than the output goes into a canvas of the output's shape (fitCanvas) */
  static void fit(BufferFrame &b, Size output) {
    const Fit f = fitCanvas(uint32_t(b.w), uint32_t(b.h), output);
    if (f.canvasW == uint32_t(b.w) && f.canvasH == uint32_t(b.h)) return;
    b.canvasW = f.canvasW, b.canvasH = f.canvasH, b.atX = f.x, b.atY = f.y;
  }

  void poll(CopySlot &s) {
    const VkResult status = vkGetFenceStatus(t_.device, s.fence);
    if (status == VK_NOT_READY) return;
    s.busy = false;   /* over, or the device is lost and reads nothing more */
    s.ring.reset(), s.card.reset();
  }

  /* A copy slot with no copy in flight, once the slots are made. Busy: none now */
  Result freeSlot(CopySlot **slot, std::string *why) {
    if (!prepare(why)) return Result::Failed;
    *slot = nullptr;
    for (CopySlot &s : slots_) {
      if (s.busy) poll(s);
      if (!s.busy && !*slot) *slot = &s;
    }
    return *slot ? Result::Queued : Result::Busy;
  }

  /* Submits `b` with the slot's fence. `ring` or `card`: what the copy reads, kept until it is over */
  Result submit(CopySlot &slot, const BufferFrame &b, std::shared_ptr<MemoryBuffers> ring, std::shared_ptr<CardBuffers> card,
                uint64_t *ticket, std::string *why) {
    VkResult result = vkResetFences(t_.device, 1, &slot.fence);
    if (result != VK_SUCCESS) return *why = "vkResetFences " + std::to_string(result), Result::Failed;
    const Result r = submit_(b, why);
    if (r != Result::Queued) {
      /* nothing was submitted with the fence: made again signalled, as a free slot's is */
      vkDestroyFence(t_.device, slot.fence, nullptr);
      slot.fence = VK_NULL_HANDLE;
      VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
      fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
      if (vkCreateFence(t_.device, &fi, nullptr, &slot.fence) != VK_SUCCESS) slot.fence = VK_NULL_HANDLE, ready_ = false;
      return r;
    }
    slot.busy = true;
    slot.ticket = ++tickets_;
    slot.ring = std::move(ring);
    slot.card = std::move(card);
    *ticket = slot.ticket;
    return Result::Queued;
  }

  /* The pool, command buffers and fences, made on the first copy */
  bool prepare(std::string *why) {
    if (ready_) return true;
    if (!pool_) {
      VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
      pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT | VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
      pi.queueFamilyIndex = t_.family;
      if (vkCreateCommandPool(t_.device, &pi, nullptr, &pool_) != VK_SUCCESS) return pool_ = VK_NULL_HANDLE, *why = "vkCreateCommandPool", false;
    }
    for (CopySlot &s : slots_) {
      if (!s.cmd) {
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandPool = pool_, ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, ai.commandBufferCount = 1;
        if (vkAllocateCommandBuffers(t_.device, &ai, &s.cmd) != VK_SUCCESS) return s.cmd = VK_NULL_HANDLE, *why = "vkAllocateCommandBuffers", false;
      }
      if (!s.fence) {
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        if (vkCreateFence(t_.device, &fi, nullptr, &s.fence) != VK_SUCCESS) return s.fence = VK_NULL_HANDLE, *why = "vkCreateFence", false;
      }
    }
    return ready_ = true;
  }

  /* A host-visible buffer of at least `bytes` for the CPU copies, kept for the next frame of that size */
  bool stage(CopySlot &s, VkDeviceSize bytes, std::string *why) {
    if (bytes <= s.stageBytes) return true;
    if (s.stagePixels) vkUnmapMemory(t_.device, s.stageMemory);
    if (s.stage) vkDestroyBuffer(t_.device, s.stage, nullptr);
    if (s.stageMemory) vkFreeMemory(t_.device, s.stageMemory, nullptr);
    s.stage = VK_NULL_HANDLE, s.stageMemory = VK_NULL_HANDLE, s.stagePixels = nullptr, s.stageBytes = 0;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = bytes, bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT, bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(t_.device, &bi, nullptr, &s.stage) != VK_SUCCESS) return s.stage = VK_NULL_HANDLE, *why = "vkCreateBuffer (staging)", false;
    VkMemoryRequirements mr{};
    vkGetBufferMemoryRequirements(t_.device, s.stage, &mr);
    VkPhysicalDeviceMemoryProperties mp{};
    vkGetPhysicalDeviceMemoryProperties(t_.phys, &mp);
    const auto wanted = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = mr.size;
    VkResult result = VK_ERROR_FEATURE_NOT_PRESENT;
    for (uint32_t i = 0; i < mp.memoryTypeCount && !s.stageMemory; ++i) {
      if (!(mr.memoryTypeBits & (1u << i)) || (mp.memoryTypes[i].propertyFlags & wanted) != wanted) continue;
      ai.memoryTypeIndex = i;
      result = vkAllocateMemory(t_.device, &ai, nullptr, &s.stageMemory);
      if (result != VK_SUCCESS) s.stageMemory = VK_NULL_HANDLE;
    }
    void *pixels = nullptr;
    if (!s.stageMemory || vkBindBufferMemory(t_.device, s.stage, s.stageMemory, 0) != VK_SUCCESS ||
        vkMapMemory(t_.device, s.stageMemory, 0, bytes, 0, &pixels) != VK_SUCCESS) {
      if (s.stageMemory) vkFreeMemory(t_.device, s.stageMemory, nullptr);
      vkDestroyBuffer(t_.device, s.stage, nullptr);
      s.stage = VK_NULL_HANDLE, s.stageMemory = VK_NULL_HANDLE;
      return *why = "the staging buffer: vkAllocateMemory " + std::to_string(result), false;
    }
    s.stagePixels = (uint8_t *)pixels, s.stageBytes = bytes;
    return true;
  }

  Target t_;
  Submit submit_;
  VkCommandPool pool_ = VK_NULL_HANDLE;
  std::array<CopySlot, 3> slots_{};
  std::shared_ptr<MemoryBuffers> ring_;
  std::shared_ptr<CardBuffers> card_;
  int udmabuf_ = -1;   /* /dev/udmabuf, opened with the first ring in memory */
  uint64_t tickets_ = 0;
  bool ready_ = false;
  std::vector<uint8_t> scene_;   /* the last frame copied with the pointer, without it: rows of sceneW_ * 4 bytes */
  uint32_t sceneW_ = 0, sceneH_ = 0;
  bool sceneOpaque_ = false, sceneKept_ = false;
  Last last_;
};

/* The viewer's link and its copier, made on the first window that is a Guesthouse machine's screen, and ended before the
   viewer's device (src/vkview.cpp) */
struct ViewerLink {
  VkCopier copier;
  Link link;
  ViewerLink(const Target &target, Submit submit, Link::Say say) : copier(target, std::move(submit)), link(copier, std::move(say)) {}
};
inline ViewerLink *&viewerLink() {
  static ViewerLink *link = nullptr;   /* never destroyed by itself: its Vulkan objects go before the device, by hand */
  return link;
}

}  // namespace ghmirror
