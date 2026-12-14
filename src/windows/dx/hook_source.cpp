/* hook_source.cpp — the viewer's side of the DirectX hook (hook_source.h). Windows only. */
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include "hook_source.h"

#include "common.h"

#include <vulkan/vulkan_win32.h>

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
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

/* to the hook's log (common.h) and to the viewer's own output, with its tag */
void say(const char *fmt, ...) {
  char line[1024];
  va_list a;
  va_start(a, fmt);
  std::vsnprintf(line, sizeof line, fmt, a);
  va_end(a);
  log("viewer: %s", line);
  std::printf("[hook] %s\n", line);
  std::fflush(stdout);
}

}  // namespace

bool hostable(VkFormat f) { return f == VK_FORMAT_R8G8B8A8_UNORM || f == VK_FORMAT_B8G8R8A8_UNORM; }

long gamePidOfWindow(const std::string &uuid) {
  if (const char *e = std::getenv("SPATIALHUB_DX_PID"); e && *e) return std::atol(e);
  if (uuid.empty()) return 0;
  char *end = nullptr;
  const unsigned long long v = std::strtoull(uuid.c_str(), &end, 0);   /* the HWND as a number, decimal or 0x hex */
  if (!end || *end || !v) return 0;
  DWORD pid = 0;
  GetWindowThreadProcessId((HWND)(uintptr_t)v, &pid);
  return (long)pid;
}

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
  if (!beat || now < beat || now - beat >= SH_DX_STALE_NS) return false;
  /* a hook that cannot give this viewer frames is not a source (framesrc::choose then takes WGC): a back buffer format it does
     not copy, no path for these cards, or shared textures this card could not import with no host path for their format */
  const uint32_t path = h->path, why = h->reason;
  if (path == SH_DX_PATH_NONE && (why == SH_DX_WHY_FORMAT || why == SH_DX_WHY_NO_PATH || why == SH_DX_WHY_DEVICE)) return false;
  return !(importFailed_ && !hostable(format_));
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

/* the hook's textures and fence of generation `gen` (the one of a frame just taken), by name. Not Done: importError_ says
   which step failed and why (the viewer's log and describe()). NotYet: an object of that generation could not be opened by
   name (VK_ERROR_INVALID_EXTERNAL_HANDLE) or the header already moved on; latest() tries again on a later turn */
HookFrameSource::Import HookFrameSource::importGeneration(uint64_t gen) {
  auto *h = (ShDxHeader *)region_.data();
  dropImports();
  const bool d3d12 = h->api == SH_DX_API_D3D12;
  const VkExternalMemoryHandleTypeFlagBits memType =
      d3d12 ? VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D12_RESOURCE_BIT : VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT;
  format_ = (VkFormat)h->vkFormat, width_ = h->width, height_ = h->height;
  /* the size and format above belong to `gen` only while the header still says `gen` */
  if (__atomic_load_n(&h->generation, __ATOMIC_ACQUIRE) != gen) {
    importError_ = "the hook made generation " + std::to_string((unsigned long long)h->generation) + " while this one was opened";
    return Import::NotYet;
  }
  const auto fail = [&](const std::string &why) {
    importError_ = why;
    return Import::Failed;
  };
  const auto notYet = [&](const std::string &why) {
    importError_ = why;
    return Import::NotYet;
  };
  const auto result = [](const char *step, VkResult r) { return std::string(step) + " returned " + std::to_string((int)r); };
  auto importSemaphore = (PFN_vkImportSemaphoreWin32HandleKHR)vkGetDeviceProcAddr(vk_.device, "vkImportSemaphoreWin32HandleKHR");
  if (!importSemaphore) return fail("the viewer's device was made without VK_KHR_external_semaphore_win32");
  if (format_ == VK_FORMAT_UNDEFINED || !width_ || !height_) return fail("the hook gave no format or size");
  {   /* can this card take such a texture at all: the answer says why when it cannot */
    VkPhysicalDeviceExternalImageFormatInfo extInfo{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO};
    extInfo.handleType = memType;
    VkPhysicalDeviceImageFormatInfo2 info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2};
    info.pNext = &extInfo, info.format = format_, info.type = VK_IMAGE_TYPE_2D, info.tiling = VK_IMAGE_TILING_OPTIMAL;
    info.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    VkExternalImageFormatProperties ext{VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES};
    VkImageFormatProperties2 props{VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2};
    props.pNext = &ext;
    const VkResult r = vkGetPhysicalDeviceImageFormatProperties2(vk_.physical, &info, &props);
    if (r != VK_SUCCESS) return fail(result("the card's format query for this shared texture", r) + " (VK_ERROR_FORMAT_NOT_SUPPORTED is -11)");
    if (!(ext.externalMemoryProperties.externalMemoryFeatures & VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT))
      return fail("the card says this shared texture cannot be imported");
    if (props.imageFormatProperties.maxExtent.width < width_ || props.imageFormatProperties.maxExtent.height < height_)
      return fail("the texture is larger than the card takes for this format");
  }
  for (uint32_t i = 0; i < SH_DX_SLOTS; i++) {
    VkExternalMemoryImageCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};
    ext.handleTypes = memType;
    VkImageCreateInfo ic{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ic.pNext = &ext;
    ic.imageType = VK_IMAGE_TYPE_2D, ic.format = format_, ic.extent = {width_, height_, 1};
    ic.mipLevels = 1, ic.arrayLayers = 1, ic.samples = VK_SAMPLE_COUNT_1_BIT, ic.tiling = VK_IMAGE_TILING_OPTIMAL;
    ic.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ic.sharingMode = VK_SHARING_MODE_EXCLUSIVE, ic.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkResult r = vkCreateImage(vk_.device, &ic, nullptr, &images_[i]);
    if (r != VK_SUCCESS) return fail(result(("vkCreateImage for texture " + std::to_string(i)).c_str(), r));
    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(vk_.device, images_[i], &req);
    const std::string objectName = shDxTextureName(pid_, gen, i);
    const std::wstring name = wide(objectName);
    VkImportMemoryWin32HandleInfoKHR imp{VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR};
    imp.handleType = memType, imp.handle = nullptr, imp.name = name.c_str();
    VkMemoryDedicatedAllocateInfo ded{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
    ded.pNext = &imp, ded.image = images_[i];
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.pNext = &ded, ai.allocationSize = req.size;
    ai.memoryTypeIndex = memoryType(vk_.physical, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (ai.memoryTypeIndex == UINT32_MAX) return fail("no memory type of the card fits texture " + std::to_string(i));
    r = vkAllocateMemory(vk_.device, &ai, nullptr, &memory_[i]);
    if (r == VK_ERROR_INVALID_EXTERNAL_HANDLE)
      return notYet(result(("opening " + objectName + " (vkAllocateMemory)").c_str(), r) +
                    ": no such shared object, or it belongs to another adapter or session");
    if (r != VK_SUCCESS) return fail(result(("opening " + objectName + " (vkAllocateMemory)").c_str(), r));
    r = vkBindImageMemory(vk_.device, images_[i], memory_[i], 0);
    if (r != VK_SUCCESS) return fail(result(("vkBindImageMemory for texture " + std::to_string(i)).c_str(), r));
    VkImageViewCreateInfo vc{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vc.image = images_[i], vc.viewType = VK_IMAGE_VIEW_TYPE_2D, vc.format = format_;
    vc.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    r = vkCreateImageView(vk_.device, &vc, nullptr, &views_[i]);
    if (r != VK_SUCCESS) return fail(result(("vkCreateImageView for texture " + std::to_string(i)).c_str(), r));
  }
  VkSemaphoreTypeCreateInfo st{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
  st.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE, st.initialValue = 0;
  VkSemaphoreCreateInfo sc{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  sc.pNext = &st;
  VkResult r = vkCreateSemaphore(vk_.device, &sc, nullptr, &fence_);
  if (r != VK_SUCCESS) return fail(result("vkCreateSemaphore (timeline; the device needs timeline semaphores on)", r));
  const std::string fenceObject = shDxFenceName(pid_, gen);
  const std::wstring fenceName = wide(fenceObject);
  VkImportSemaphoreWin32HandleInfoKHR is{VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_WIN32_HANDLE_INFO_KHR};
  is.semaphore = fence_, is.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_D3D12_FENCE_BIT, is.name = fenceName.c_str();
  r = importSemaphore(vk_.device, &is);
  if (r != VK_SUCCESS) {
    const std::string why = result(("opening the shared fence " + fenceObject + " (vkImportSemaphoreWin32HandleKHR)").c_str(), r);
    return r == VK_ERROR_INVALID_EXTERNAL_HANDLE ? notYet(why) : fail(why);
  }
  generation_ = gen;
  importError_.clear();
  say("imported the hook's frames, generation %llu: %ux%u, VkFormat %d", (unsigned long long)gen, width_, height_, (int)format_);
  return Import::Done;
}

bool HookFrameSource::latest(uint64_t after, framesrc::Frame &out) {
  auto *h = (ShDxHeader *)region_.data();
  if (!h || h->path != SH_DX_PATH_SHARED || importFailed_) return false;
  /* Take first, import after: the hook bumps the generation before it makes the new textures and fence, and publishes a frame
     of that generation only once it has copied into them, so a taken frame's objects exist by name */
  ShDxTaken t{};
  if (!shDxReaderTake(h, after, &t)) return false;
  if (t.generation != generation_) {
    if (missGeneration_ != t.generation) missGeneration_ = t.generation, importMisses_ = 0;
    const Import r = importGeneration(t.generation);
    if (r != Import::Done) {
      shDxReaderRelease(h);
      dropImports();
      if (r == Import::NotYet && ++importMisses_ < kImportTries) return false;   /* again on a later turn */
      importFailed_ = true;   /* from now on the hook is asked for host memory */
      say("could not import the hook's frames, generation %llu (%ux%u, VkFormat %d, %s textures): %s; %s",
          (unsigned long long)t.generation, width_, height_, (int)format_, h->api == SH_DX_API_D3D12 ? "D3D12" : "D3D11",
          importError_.c_str(),
          hostable(format_) ? "the hook is asked for host memory instead (slower: each frame crosses the processor)"
                            : "this format has no host path (8-bit back buffers only), so the game shows no frames until it changes");
      return false;
    }
  }
  /* The hook's copy runs on the game's queue after the game's frame, so its fence may not have reached the frame's value when
     the frame is published. Such a frame is not handed out yet: the viewer's queue would wait for the game's card in the
     middle of its own work. It is taken on a later turn (or a newer one is) */
  uint64_t reached = 0;
  if (vkGetSemaphoreCounterValue(vk_.device, fence_, &reached) == VK_SUCCESS && reached < t.fenceValue) {
    shDxReaderRelease(h);
    notReady_++;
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
  return importError_.empty() ? std::string(line) : std::string(line) + " · shared textures not imported: " + importError_;
}

}  // namespace dxhook
