/* hook_source.cpp — the viewer's side of the DirectX hook (hook_source.h). Windows only. */
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include "hook_source.h"

#include "common.h"

#include <vulkan/vulkan_win32.h>

#include <chrono>
#include <cstdio>
#include <cstring>

namespace dxhook {
namespace {

double nowS() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

uint32_t memoryType(VkPhysicalDevice phys, uint32_t bits, VkMemoryPropertyFlags want) {
  VkPhysicalDeviceMemoryProperties mp{};
  vkGetPhysicalDeviceMemoryProperties(phys, &mp);
  for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
    if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) return i;
  for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
    if (bits & (1u << i)) return i;
  return UINT32_MAX;
}

}  // namespace

HookFrameSource::HookFrameSource(const VulkanDevice &vk, long gamePid) : vk_(vk), pid_(gamePid) {
  VkPhysicalDeviceIDProperties id{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
  VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
  p2.pNext = &id;
  vkGetPhysicalDeviceProperties2(vk_.physical, &p2);
  if (id.deviceLUIDValid) {
    LUID l;
    std::memcpy(&l, id.deviceLUID, sizeof l);
    luid_ = (uint64_t)l.LowPart | ((uint64_t)(uint32_t)l.HighPart << 32);
  }
}

HookFrameSource::~HookFrameSource() {
  if (ShDxHeader *h = (ShDxHeader *)region_.data()) {
    shDxReaderRelease(h);
    shDxReaderBeat(h, shregion::monotonicNs(), false, luid_, 0, 0);
  }
  dropImports();
}

void HookFrameSource::beat(bool wants, double refreshHz) {
  const double t = nowS();
  if (!region_.mapped() && t - lastOpen_ > 0.5) {
    lastOpen_ = t;
    region_.open(shDxRegionName(pid_), true, SH_DX_HEADER);
  }
  auto *h = (ShDxHeader *)region_.data();
  if (!h) return;
  /* SHARED only on the game's own adapter; HOST from any */
  const uint32_t paths = SH_DX_TAKES(SH_DX_PATH_HOST) | (luid_ && !importFailed_ ? SH_DX_TAKES(SH_DX_PATH_SHARED) : 0u);
  shDxReaderBeat(h, shregion::monotonicNs(), wants, luid_, paths, 0);
  (void)refreshHz;
}

bool HookFrameSource::alive() const {
  const auto *h = (const ShDxHeader *)region_.data();
  if (!h || h->magic != SH_DX_MAGIC || h->pid != pid_) return false;
  const uint64_t now = shregion::monotonicNs(), beat = h->layerBeat;
  return beat && now >= beat && now - beat < SH_DX_STALE_NS;
}

uint32_t HookFrameSource::path() const {
  const auto *h = (const ShDxHeader *)region_.data();
  return h ? h->path : SH_DX_PATH_NONE;
}

void HookFrameSource::dropImports() {
  for (uint32_t i = 0; i < SH_DX_SLOTS; i++) {
    if (views_[i]) vkDestroyImageView(vk_.device, views_[i], nullptr);
    if (images_[i]) vkDestroyImage(vk_.device, images_[i], nullptr);
    if (memory_[i]) vkFreeMemory(vk_.device, memory_[i], nullptr);
    views_[i] = VK_NULL_HANDLE, images_[i] = VK_NULL_HANDLE, memory_[i] = VK_NULL_HANDLE;
  }
  if (fence_) vkDestroySemaphore(vk_.device, fence_, nullptr);
  fence_ = VK_NULL_HANDLE, generation_ = 0;
}

/* the hook's textures and fence of the current generation, by name */
bool HookFrameSource::importGeneration() {
  auto *h = (ShDxHeader *)region_.data();
  dropImports();
  const uint64_t gen = h->generation;
  const VkExternalMemoryHandleTypeFlagBits memType =
      h->api == SH_DX_API_D3D12 ? VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D12_RESOURCE_BIT : VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT;
  format_ = (VkFormat)h->vkFormat, width_ = h->width, height_ = h->height;
  auto importSemaphore = (PFN_vkImportSemaphoreWin32HandleKHR)vkGetDeviceProcAddr(vk_.device, "vkImportSemaphoreWin32HandleKHR");
  if (!importSemaphore) return false;
  for (uint32_t i = 0; i < SH_DX_SLOTS; i++) {
    VkExternalMemoryImageCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};
    ext.handleTypes = memType;
    VkImageCreateInfo ic{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ic.pNext = &ext;
    ic.imageType = VK_IMAGE_TYPE_2D, ic.format = format_, ic.extent = {width_, height_, 1};
    ic.mipLevels = 1, ic.arrayLayers = 1, ic.samples = VK_SAMPLE_COUNT_1_BIT, ic.tiling = VK_IMAGE_TILING_OPTIMAL;
    ic.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ic.sharingMode = VK_SHARING_MODE_EXCLUSIVE, ic.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(vk_.device, &ic, nullptr, &images_[i]) != VK_SUCCESS) return false;
    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(vk_.device, images_[i], &req);
    const std::wstring name = wide(shDxTextureName(pid_, gen, i));
    VkImportMemoryWin32HandleInfoKHR imp{VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR};
    imp.handleType = memType, imp.handle = nullptr, imp.name = name.c_str();
    VkMemoryDedicatedAllocateInfo ded{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
    ded.pNext = &imp, ded.image = images_[i];
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.pNext = &ded, ai.allocationSize = req.size;
    ai.memoryTypeIndex = memoryType(vk_.physical, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(vk_.device, &ai, nullptr, &memory_[i]) != VK_SUCCESS ||
        vkBindImageMemory(vk_.device, images_[i], memory_[i], 0) != VK_SUCCESS) {
      log("viewer: could not import the hook's texture %u (generation %llu)", i, (unsigned long long)gen);
      return false;
    }
    VkImageViewCreateInfo vc{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vc.image = images_[i], vc.viewType = VK_IMAGE_VIEW_TYPE_2D, vc.format = format_;
    vc.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (vkCreateImageView(vk_.device, &vc, nullptr, &views_[i]) != VK_SUCCESS) return false;
  }
  VkSemaphoreTypeCreateInfo st{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
  st.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE, st.initialValue = 0;
  VkSemaphoreCreateInfo sc{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  sc.pNext = &st;
  if (vkCreateSemaphore(vk_.device, &sc, nullptr, &fence_) != VK_SUCCESS) return false;
  const std::wstring fenceName = wide(shDxFenceName(pid_, gen));
  VkImportSemaphoreWin32HandleInfoKHR is{VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_WIN32_HANDLE_INFO_KHR};
  is.semaphore = fence_, is.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_D3D12_FENCE_BIT, is.name = fenceName.c_str();
  if (importSemaphore(vk_.device, &is) != VK_SUCCESS) {
    log("viewer: could not import the hook's fence (generation %llu)", (unsigned long long)gen);
    return false;
  }
  generation_ = gen;
  log("viewer: imported the hook's frames, generation %llu: %ux%u, VkFormat %d", (unsigned long long)gen, width_, height_, (int)format_);
  return true;
}

bool HookFrameSource::latest(uint64_t after, framesrc::Frame &out) {
  auto *h = (ShDxHeader *)region_.data();
  if (!h || h->path != SH_DX_PATH_SHARED || importFailed_) return false;
  if (h->generation != generation_ && !importGeneration()) {
    dropImports();
    importFailed_ = true;   /* from now on the hook is asked for host memory */
    return false;
  }
  ShDxTaken t{};
  if (!shDxReaderTake(h, after, &t)) return false;
  if (t.generation != generation_) {
    shDxReaderRelease(h);
    return false;
  }
  out = framesrc::Frame{};
  out.kind = framesrc::Kind::Hook;
  out.image = images_[t.slot], out.view = views_[t.slot], out.format = format_;
  out.width = t.width, out.height = t.height;
  out.wait = fence_, out.waitValue = t.fenceValue;
  out.srgb = (t.flags & SH_DX_SLOT_SRGB) != 0;
  out.acquireFromExternal = true;
  out.timing.seq = t.seq, out.timing.presentNs = t.presentNs, out.timing.presentIndex = t.presentIndex;
  out.timing.arrivalNs = shregion::monotonicNs();
  return true;
}

void HookFrameSource::release(const framesrc::Frame &) {
  if (auto *h = (ShDxHeader *)region_.data()) shDxReaderRelease(h);
}

bool HookFrameSource::mapHost() {
  const std::string base = "/spatialhub-direct-" + std::to_string(pid_);
  if (!directHeader_.mapped() && !directHeader_.open(base, true, SH_DIRECT_HEADER)) return false;
  auto *dh = (const ShDirectHeader *)directHeader_.data();
  if (dh->magic != SH_DIRECT_MAGIC) return false;
  const uint64_t gen = __atomic_load_n(&dh->generation, __ATOMIC_ACQUIRE);
  if (directSlots_.mapped() && gen == directGeneration_) return true;
  directSlots_.close();
  if (!directSlots_.open(shDxHostSlotsName(base, gen), false, (uint64_t)SH_DIRECT_SLOTS * dh->slotSize)) return false;
  directGeneration_ = gen;
  return true;
}

bool HookFrameSource::latestPixels(uint64_t after, ShDirectFrame &out) {
  const auto *h = (const ShDxHeader *)region_.data();
  if (!h || h->path != SH_DX_PATH_HOST || !mapHost()) return false;
  return shDirectLatest((const ShDirectHeader *)directHeader_.data(), directSlots_.data(), directSlots_.size(), after, &out) == 1;
}

bool HookFrameSource::pixelsDone(const ShDirectFrame &f) const {
  const auto *dh = (const ShDirectHeader *)directHeader_.data();
  return dh && directSlots_.mapped() && shDirectStill(directSlots_.data(), dh->slotSize, &f) == 1;
}

std::string HookFrameSource::describe() const {
  const auto *h = (const ShDxHeader *)region_.data();
  if (!h || h->magic != SH_DX_MAGIC) return "hook: no region for process " + std::to_string(pid_);
  char line[256];
  std::snprintf(line, sizeof line, "hook: %s, %s, %ux%u, %llu presents, %llu copied, %llu skipped%s%s",
                h->api == SH_DX_API_D3D12 ? "D3D12" : "D3D11", shDxPathText(h->path), h->width, h->height,
                (unsigned long long)h->presents, (unsigned long long)h->copies, (unsigned long long)h->skipped, h->reason ? " · " : "",
                shDxReasonText(h->reason));
  return line;
}

}  // namespace dxhook
