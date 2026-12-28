/* forge_sink_vk.cpp — see forge_sink_vk.h.

   Written from Neural Forge's published finished-frame protocol v1 (docs/FINISHED_FRAME_CONSUMER_DESIGN.md); no Neural Forge
   code is used. */
#include "forge_sink_vk.h"

#include <map>

#include "forge_sink_source.h"
#include "vkdev.h"
#include "vkweave.h"

namespace forgesink {

namespace {

std::string failed(const char *step, VkResult r) { return std::string(step) + ": " + vkResultName(r); }

}  // namespace

DeviceSupport deviceSupport(const VkDev &dev) {
  DeviceSupport s;
  std::string missing;
  if (!dev.hasExtension(VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME)) missing += " " VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME;
  if (!dev.hasExtension(VK_KHR_EXTERNAL_SEMAPHORE_FD_EXTENSION_NAME)) missing += " " VK_KHR_EXTERNAL_SEMAPHORE_FD_EXTENSION_NAME;
  if (!dev.timelineSemaphores()) missing += " timelineSemaphore";
  s.ok = missing.empty();
  if (!s.ok) s.why = "the viewer's device lacks" + missing;
  return s;
}

bool imageImportable(VkPhysicalDevice phys, const Config &c, std::string &why) {
  VkPhysicalDeviceExternalImageFormatInfo extInfo{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO};
  extInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
  VkPhysicalDeviceImageFormatInfo2 info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2};
  info.pNext = &extInfo;
  info.format = (VkFormat)c.format;
  info.type = VK_IMAGE_TYPE_2D;
  info.tiling = VK_IMAGE_TILING_OPTIMAL;
  info.usage = (VkImageUsageFlags)c.usage;
  info.flags = 0;
  VkExternalImageFormatProperties extProps{VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES};
  VkImageFormatProperties2 props{VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2};
  props.pNext = &extProps;
  const VkResult r = vkGetPhysicalDeviceImageFormatProperties2(phys, &info, &props);
  if (r != VK_SUCCESS) {
    why = failed("the card does not take this image tuple as an opaque fd", r);
    return false;
  }
  const VkExternalMemoryProperties &m = extProps.externalMemoryProperties;
  if (!(m.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT)) {
    why = "the card cannot import this image tuple as an opaque fd";
    return false;
  }
  if (!(m.compatibleHandleTypes & VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT)) {
    why = "opaque fds are not compatible with this image tuple here";
    return false;
  }
  const VkImageFormatProperties &f = props.imageFormatProperties;
  if (f.maxExtent.width < c.width || f.maxExtent.height < c.height) {
    why = "the card's largest image of this tuple is " + std::to_string(f.maxExtent.width) + "x" + std::to_string(f.maxExtent.height);
    return false;
  }
  if (!(f.sampleCounts & VK_SAMPLE_COUNT_1_BIT)) {
    why = "the tuple has no single-sample image here";
    return false;
  }
  return true;
}

bool timelineImportable(VkPhysicalDevice phys, std::string &why) {
  VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
  type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
  VkPhysicalDeviceExternalSemaphoreInfo info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_SEMAPHORE_INFO};
  info.pNext = &type;
  info.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT;
  VkExternalSemaphoreProperties props{VK_STRUCTURE_TYPE_EXTERNAL_SEMAPHORE_PROPERTIES};
  vkGetPhysicalDeviceExternalSemaphoreProperties(phys, &info, &props);
  if (!(props.externalSemaphoreFeatures & VK_EXTERNAL_SEMAPHORE_FEATURE_IMPORTABLE_BIT) ||
      !(props.compatibleHandleTypes & VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT)) {
    why = "the card cannot import a timeline semaphore as an opaque fd";
    return false;
  }
  return true;
}

bool Pool::begin(VkDev &dev, Ids ids, const Config &c, ErrorCode &code, std::string &why) {
  ids_ = ids, config_ = c;
  code = ErrorCode::Unsupported;
  const DeviceSupport s = deviceSupport(dev);
  if (!s.ok) {
    why = s.why;
    return false;
  }
  const std::string device = uuidHex(dev.deviceUuid()), driver = uuidHex(dev.driverUuid());
  if (c.deviceUuid != device || c.driverUuid != driver) {
    code = ErrorCode::Mismatch;
    why = "the frames are on device " + c.deviceUuid + " driver " + c.driverUuid + ", the viewer is on device " + device +
          " driver " + driver;
    return false;
  }
  return usageAccepted(c.usage, why) && imageImportable(dev.phys(), c, why) && timelineImportable(dev.phys(), why);
}

bool Pool::importImage(VkDev &dev, const ImageInfo &info, UniqueFd fd, std::string &why) {
  if (info.index != (uint32_t)images_ || info.index >= kImages || image_[info.index]) {
    why = "image " + std::to_string(info.index) + " out of order";
    return false;
  }
  const VkDevice d = dev.device();
  VkExternalMemoryImageCreateInfo ext{};
  const VkImageCreateInfo ci = imageCreateInfo(config_, ext);
  VkImage image = VK_NULL_HANDLE;
  VkResult r = vkCreateImage(d, &ci, nullptr, &image);
  if (r != VK_SUCCESS) {
    why = failed("vkCreateImage", r);
    return false;
  }
  VkMemoryRequirements req{};
  vkGetImageMemoryRequirements(d, image, &req);
  VkPhysicalDeviceMemoryProperties mp{};
  vkGetPhysicalDeviceMemoryProperties(dev.phys(), &mp);
  if (!requirementsFit(req, info, mp.memoryTypeCount, why)) {
    vkDestroyImage(d, image, nullptr);
    return false;
  }
  VkImportMemoryFdInfoKHR import{VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR};
  import.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
  import.fd = fd.get();
  VkMemoryDedicatedAllocateInfo dedicated{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
  dedicated.pNext = &import;
  dedicated.image = image;
  VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  alloc.pNext = &dedicated;
  alloc.allocationSize = info.allocationSize;
  alloc.memoryTypeIndex = info.memoryTypeIndex;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  r = vkAllocateMemory(d, &alloc, nullptr, &memory);
  if (r != VK_SUCCESS) {
    vkDestroyImage(d, image, nullptr);
    why = failed("importing the image memory", r);
    return false;  // the fd closes with `fd`
  }
  fd.release();  // the driver owns it now
  r = vkBindImageMemory(d, image, memory, 0);
  if (r != VK_SUCCESS) {
    vkDestroyImage(d, image, nullptr);
    vkFreeMemory(d, memory, nullptr);
    why = failed("vkBindImageMemory", r);
    return false;
  }
  image_[info.index] = image, memory_[info.index] = memory;
  images_++;
  bytes_ += info.allocationSize;
  return true;
}

bool Pool::importSync(VkDev &dev, UniqueFd ready, UniqueFd released, std::string &why) {
  if (images_ != (int)kImages || ready_ || released_) {
    why = "SYNC before the three images, or twice";
    return false;
  }
  const VkDevice d = dev.device();
  auto importFd = (PFN_vkImportSemaphoreFdKHR)vkGetDeviceProcAddr(d, "vkImportSemaphoreFdKHR");
  if (!importFd) {
    why = "vkImportSemaphoreFdKHR is unavailable";
    return false;
  }
  VkSemaphore made[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
  UniqueFd *fds[2] = {&ready, &released};
  for (int k = 0; k < 2; k++) {
    VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
    type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    type.initialValue = 0;
    VkSemaphoreCreateInfo ci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    ci.pNext = &type;
    VkResult r = vkCreateSemaphore(d, &ci, nullptr, &made[k]);
    if (r == VK_SUCCESS) {
      VkImportSemaphoreFdInfoKHR info{VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_FD_INFO_KHR};
      info.semaphore = made[k];
      info.flags = 0;  // permanent, never VK_SEMAPHORE_IMPORT_TEMPORARY_BIT
      info.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT;
      info.fd = fds[k]->get();
      r = importFd(d, &info);
      if (r == VK_SUCCESS) fds[k]->release();  // the driver owns it now
    }
    if (r != VK_SUCCESS) {
      for (VkSemaphore &s : made)
        if (s) vkDestroySemaphore(d, s, nullptr), s = VK_NULL_HANDLE;
      why = failed(k == 0 ? "importing the ready timeline" : "importing the released timeline", r);
      return false;
    }
  }
  ready_ = made[0], released_ = made[1];
  return true;
}

bool Pool::readyCounter(VkDev &dev, uint64_t &value, std::string &why) const {
  const VkResult r = vkGetSemaphoreCounterValue(dev.device(), ready_, &value);
  if (r != VK_SUCCESS) why = failed("reading the ready timeline", r);
  return r == VK_SUCCESS;
}

bool Pool::hostRelease(VkDev &dev, uint64_t value, std::string &why) {
  VkSemaphoreSignalInfo info{VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO};
  info.semaphore = released_;
  info.value = value;
  const VkResult r = vkSignalSemaphore(dev.device(), &info);
  if (r != VK_SUCCESS) why = failed("signalling the released timeline", r);
  return r == VK_SUCCESS;
}

ExternalFrame Pool::frameFor(const FrameInfo &f, uint64_t owner) const {
  ExternalFrame e;
  if (f.index < kImages) e.image = image_[f.index];
  e.w = (int)config_.width, e.h = (int)config_.height;
  e.format = (VkFormat)config_.format;
  e.ready = ready_, e.readyValue = f.readyValue;
  e.released = released_, e.releaseValue = f.releaseValue;
  e.owner = owner;
  return e;
}

void Pool::destroy(VkDev &dev) {
  const VkDevice d = dev.device();
  if (d) {
    for (uint32_t i = 0; i < kImages; i++) {
      if (image_[i]) vkDestroyImage(d, image_[i], nullptr);
      if (memory_[i]) vkFreeMemory(d, memory_[i], nullptr);
    }
    if (ready_) vkDestroySemaphore(d, ready_, nullptr);
    if (released_) vkDestroySemaphore(d, released_, nullptr);
  }
  for (uint32_t i = 0; i < kImages; i++) image_[i] = VK_NULL_HANDLE, memory_[i] = VK_NULL_HANDLE;
  ready_ = released_ = VK_NULL_HANDLE;
  images_ = 0, bytes_ = 0;
}

/* ---------------- the real importer: pools on the viewer's device, copies through VkWeave ---------------- */

namespace {

class VkImporter : public Importer {
 public:
  VkImporter(VkDev &dev, VkWeave &weave) : dev_(dev), weave_(weave) {}
  ~VkImporter() override {
    // whatever is left: wait for its copies (briefly) and free it; a pool still read by a copy is left alone
    for (auto &[owner, pool] : pools_)
      if (weave_.finishExternalCopies(owner, 1000000000ull)) pool.destroy(dev_);
  }
  std::string deviceUuid() const override { return uuidHex(dev_.deviceUuid()); }
  std::string driverUuid() const override { return uuidHex(dev_.driverUuid()); }
  std::string cardName() const override { return dev_.deviceName(); }
  bool begin(uint64_t owner, Ids ids, const Config &c, ErrorCode &code, std::string &why) override {
    Pool pool;
    if (!pool.begin(dev_, ids, c, code, why)) return false;
    pools_[owner] = pool;
    return true;
  }
  bool importImage(uint64_t owner, const ImageInfo &image, UniqueFd fd, std::string &why) override {
    Pool *p = find(owner, why);
    return p && p->importImage(dev_, image, std::move(fd), why);
  }
  bool importSync(uint64_t owner, UniqueFd ready, UniqueFd released, std::string &why) override {
    Pool *p = find(owner, why);
    return p && p->importSync(dev_, std::move(ready), std::move(released), why);
  }
  bool readyCounter(uint64_t owner, uint64_t &value, std::string &why) override {
    Pool *p = find(owner, why);
    return p && p->readyCounter(dev_, value, why);
  }
  Copy copy(uint64_t owner, const FrameInfo &frame, std::string &why) override {
    Pool *p = find(owner, why);
    if (!p || !p->complete() || !p->hasImage(frame.index)) {
      if (why.empty()) why = "the frame names an image that was not imported";
      return Copy::Failed;
    }
    switch (weave_.sourceFromExternal(p->frameFor(frame, owner), &why)) {
      case VkWeave::MemoryUpload::Queued: return Copy::Queued;
      case VkWeave::MemoryUpload::Busy: return Copy::Busy;
      default: return Copy::Failed;
    }
  }
  bool hostRelease(uint64_t owner, uint64_t value, std::string &why) override {
    Pool *p = find(owner, why);
    return p && p->hostRelease(dev_, value, why);
  }
  bool finish(uint64_t owner, uint64_t timeoutNs) override { return weave_.finishExternalCopies(owner, timeoutNs); }
  void destroy(uint64_t owner) override {
    const auto it = pools_.find(owner);
    if (it == pools_.end()) return;
    it->second.destroy(dev_);
    pools_.erase(it);
  }
  void leak(uint64_t owner) override { pools_.erase(owner); }  // its Vulkan objects stay: a copy may still read them
  uint64_t bytes(uint64_t owner) const override {
    const auto it = pools_.find(owner);
    return it == pools_.end() ? 0 : it->second.bytes();
  }

 private:
  Pool *find(uint64_t owner, std::string &why) {
    const auto it = pools_.find(owner);
    if (it == pools_.end()) {
      why = "no pool for that generation";
      return nullptr;
    }
    return &it->second;
  }
  VkDev &dev_;
  VkWeave &weave_;
  std::map<uint64_t, Pool> pools_;
};

}  // namespace

std::unique_ptr<Importer> makeVkImporter(VkDev &dev, VkWeave &weave) { return std::make_unique<VkImporter>(dev, weave); }

}  // namespace forgesink
