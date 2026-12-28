/* probe_guesthouse_udmabuf.cpp — the viewer's own udmabuf import (src/guesthouse_mirror_vk.h, MemoryBuffers) on a real card,
   with no window and no VM: compute and copies only.

   It makes ring slots as Guesthouse's daemon does (sealed memfds of a 4K BGRX picture, whole pages), imports them with
   MemoryBuffers::importUdmabuf exactly as the viewer's copier does, and copies each slot's picture into a device-local image
   as VkWeave::sourceFromBuffer does (taken from VK_QUEUE_FAMILY_FOREIGN_EXT and given back), then reads the image back and
   compares it with the slot. The CPU then changes every slot and the copy runs again: the card must read the slot's pages as
   they are now. The card's clock times each copy. It also tries the host-pointer import (MemoryBuffers::importHost), which a
   standalone test refused on 14 Dec 2026 at 04:50 but this probe imports on the same driver (620.85.02), and says what
   happened.

   tools/probe_guesthouse_udmabuf.sh builds and runs it under the bench lock:
     tools/probe_guesthouse_udmabuf.sh [/dev/dri/renderD129] [ROUNDS] */
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../src/guesthouse_mirror_vk.h"

namespace {

constexpr uint32_t Width = 3840, Height = 2160, Stride = Width * 4;
constexpr uint64_t SlotBytes = uint64_t(Stride) * Height;   /* 8100 pages: whole pages, as the daemon's 4K slots */
constexpr uint32_t Slots = 3;

int fail(const std::string &why) {
  std::printf("probe: FAILED: %s\n", why.c_str());
  return 1;
}

/* The PCI address of a render node, as /sys says it */
std::string pciOfNode(const std::string &node) {
  const std::string name = node.substr(node.rfind('/') + 1);
  char target[512];
  const ssize_t n = readlink(("/sys/class/drm/" + name + "/device").c_str(), target, sizeof target - 1);
  if (n <= 0) return "";
  const std::string link(target, size_t(n));
  return link.substr(link.rfind('/') + 1);
}

/* What slot `slot` holds in round `round` at a byte: a pattern that differs between slots, rounds and places */
uint8_t pattern(uint32_t slot, uint32_t round, uint64_t at) {
  return uint8_t((at * 131u + at / Stride * 7u + slot * 61u + round * 29u) & 0xff);
}

void fill(uint8_t *base, uint32_t slot, uint32_t round) {
  for (uint64_t at = 0; at < SlotBytes; ++at) base[at] = pattern(slot, round, at);
}

}  // namespace

int main(int argc, char **argv) {
  const std::string node = argc >= 2 ? argv[1] : "/dev/dri/renderD129";
  const int rounds = argc >= 3 ? std::max(2, std::atoi(argv[2])) : 20;
  const std::string wanted = pciOfNode(node);
  if (wanted.empty()) return fail("no PCI address for " + node);

  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.pApplicationName = "probe_guesthouse_udmabuf", app.apiVersion = VK_API_VERSION_1_2;
  VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ici.pApplicationInfo = &app;
  VkInstance instance = VK_NULL_HANDLE;
  if (vkCreateInstance(&ici, nullptr, &instance) != VK_SUCCESS) return fail("vkCreateInstance");
  uint32_t count = 0;
  vkEnumeratePhysicalDevices(instance, &count, nullptr);
  std::vector<VkPhysicalDevice> physicals(count);
  vkEnumeratePhysicalDevices(instance, &count, physicals.data());
  VkPhysicalDevice phys = VK_NULL_HANDLE;
  for (VkPhysicalDevice p : physicals)
    if (ghmirror::pciOf(p) == wanted) phys = p;
  if (!phys) return fail("no Vulkan device at " + wanted + " (" + node + ")");
  VkPhysicalDeviceProperties props{};
  vkGetPhysicalDeviceProperties(phys, &props);

  uint32_t extensionCount = 0;
  vkEnumerateDeviceExtensionProperties(phys, nullptr, &extensionCount, nullptr);
  std::vector<VkExtensionProperties> available(extensionCount);
  vkEnumerateDeviceExtensionProperties(phys, nullptr, &extensionCount, available.data());
  const auto has = [&](const char *name) {
    return std::any_of(available.begin(), available.end(), [&](const VkExtensionProperties &e) { return std::strcmp(e.extensionName, name) == 0; });
  };
  std::vector<const char *> extensions;
  for (const char *name : {VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME, VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME,
                           VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME, VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME})
    if (has(name)) extensions.push_back(name);
  const bool dmaBuf = has(VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME) && has(VK_EXT_EXTERNAL_MEMORY_DMA_BUF_EXTENSION_NAME);
  const bool foreign = has(VK_EXT_QUEUE_FAMILY_FOREIGN_EXTENSION_NAME);
  const bool host = has(VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME);

  /* a queue that computes (the viewer's graphics family computes and copies too), with timestamps */
  uint32_t families = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(phys, &families, nullptr);
  std::vector<VkQueueFamilyProperties> family(families);
  vkGetPhysicalDeviceQueueFamilyProperties(phys, &families, family.data());
  uint32_t queueFamily = UINT32_MAX;
  for (uint32_t i = 0; i < families && queueFamily == UINT32_MAX; ++i)
    if ((family[i].queueFlags & VK_QUEUE_COMPUTE_BIT) && family[i].timestampValidBits) queueFamily = i;
  if (queueFamily == UINT32_MAX) return fail("no compute queue with timestamps");
  const float priority = 1.0f;
  VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  qci.queueFamilyIndex = queueFamily, qci.queueCount = 1, qci.pQueuePriorities = &priority;
  VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  dci.queueCreateInfoCount = 1, dci.pQueueCreateInfos = &qci;
  dci.enabledExtensionCount = uint32_t(extensions.size()), dci.ppEnabledExtensionNames = extensions.data();
  VkDevice device = VK_NULL_HANDLE;
  if (vkCreateDevice(phys, &dci, nullptr, &device) != VK_SUCCESS) return fail("vkCreateDevice");
  VkQueue queue = VK_NULL_HANDLE;
  vkGetDeviceQueue(device, queueFamily, 0, &queue);
  /* NVIDIA packs its driver version as major << 22, minor << 14, patch << 6 (620.85.02), not as VK_MAKE_VERSION */
  const uint32_t v = props.driverVersion;
  char driver[32];
  if (props.vendorID == 0x10de)
    std::snprintf(driver, sizeof driver, "%u.%u.%02u", v >> 22, (v >> 14) & 0xff, (v >> 6) & 0xff);
  else
    std::snprintf(driver, sizeof driver, "%u.%u.%u", VK_VERSION_MAJOR(v), VK_VERSION_MINOR(v), VK_VERSION_PATCH(v));
  std::printf("probe: %s at %s (%s), driver %s, extensions: dma-buf %s, foreign %s, host pointer %s\n", props.deviceName,
              wanted.c_str(), node.c_str(), driver, dmaBuf ? "yes" : "no", foreign ? "yes" : "no", host ? "yes" : "no");

  /* the daemon's slots: sealed memfds, mapped as the viewer's Source maps them, each keeping its file */
  std::vector<std::shared_ptr<const ghmirror::SlotMap>> maps;
  for (uint32_t i = 0; i < Slots; ++i) {
    const int fd = memfd_create("guesthouse-slot", MFD_CLOEXEC | MFD_ALLOW_SEALING);
    if (fd < 0 || ftruncate(fd, off_t(SlotBytes)) != 0) return fail("memfd");
    fcntl(fd, F_ADD_SEALS, F_SEAL_GROW | F_SEAL_SHRINK | F_SEAL_SEAL);
    void *m = mmap(nullptr, SlotBytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (m == MAP_FAILED) return fail("mmap");
    fill((uint8_t *)m, i, 0);
    maps.push_back(std::make_shared<const ghmirror::SlotMap>((const uint8_t *)m, SlotBytes, true, fd));
  }

  const ghmirror::DeviceCalls calls{instance, phys, device, vkGetInstanceProcAddr, vkGetDeviceProcAddr};
  auto hostRing = std::make_shared<ghmirror::MemoryBuffers>();
  if (host) {
    VkPhysicalDeviceExternalMemoryHostPropertiesEXT hp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_MEMORY_HOST_PROPERTIES_EXT};
    VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    p2.pNext = &hp;
    vkGetPhysicalDeviceProperties2(phys, &p2);
    std::string error;
    const bool took = hostRing->importHost(maps, hp.minImportedHostPointerAlignment, calls, error);
    std::printf("probe: host-pointer import of %u slots (alignment %llu): %s\n", Slots,
                (unsigned long long)hp.minImportedHostPointerAlignment, took ? "imported" : ("refused: " + error).c_str());
    if (!took) hostRing.reset();
  } else {
    hostRing.reset();
  }
  if (!dmaBuf) return fail("the card has no VK_EXT_external_memory_dma_buf");
  std::string error;
  const int udmabufDevice = ghmirror::udmabuf::open(&error);
  if (udmabufDevice < 0) return fail(error);
  auto ring = std::make_shared<ghmirror::MemoryBuffers>();
  const uint64_t t0 = ghmirror::nowNs();
  if (!ring->importUdmabuf(maps, udmabufDevice, calls, error)) return fail("udmabuf import: " + error);
  std::printf("probe: udmabuf import of %u slots of %llu bytes: imported in %.2f ms\n", Slots, (unsigned long long)SlotBytes,
              double(ghmirror::nowNs() - t0) / 1e6);

  /* the viewer's source image: device-local, as VkDev::createImage makes it; and a buffer to read it back */
  VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  ii.imageType = VK_IMAGE_TYPE_2D, ii.format = VK_FORMAT_B8G8R8A8_UNORM, ii.extent = {Width, Height, 1};
  ii.mipLevels = 1, ii.arrayLayers = 1, ii.samples = VK_SAMPLE_COUNT_1_BIT, ii.tiling = VK_IMAGE_TILING_OPTIMAL;
  ii.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
  VkImage image = VK_NULL_HANDLE;
  if (vkCreateImage(device, &ii, nullptr, &image) != VK_SUCCESS) return fail("vkCreateImage");
  VkPhysicalDeviceMemoryProperties mp{};
  vkGetPhysicalDeviceMemoryProperties(phys, &mp);
  const auto memoryOf = [&](VkMemoryRequirements mr, VkMemoryPropertyFlags flags) {
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i)
      if ((mr.memoryTypeBits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & flags) == flags) return i;
    return UINT32_MAX;
  };
  VkMemoryRequirements mr{};
  vkGetImageMemoryRequirements(device, image, &mr);
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ai.allocationSize = mr.size, ai.memoryTypeIndex = memoryOf(mr, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
  VkDeviceMemory imageMemory = VK_NULL_HANDLE;
  if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(device, &ai, nullptr, &imageMemory) != VK_SUCCESS ||
      vkBindImageMemory(device, image, imageMemory, 0) != VK_SUCCESS)
    return fail("the image's memory");
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size = SlotBytes, bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT, bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  VkBuffer readback = VK_NULL_HANDLE;
  if (vkCreateBuffer(device, &bi, nullptr, &readback) != VK_SUCCESS) return fail("vkCreateBuffer");
  vkGetBufferMemoryRequirements(device, readback, &mr);
  ai.allocationSize = mr.size, ai.memoryTypeIndex = memoryOf(mr, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  VkDeviceMemory readbackMemory = VK_NULL_HANDLE;
  void *readbackBytes = nullptr;
  if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(device, &ai, nullptr, &readbackMemory) != VK_SUCCESS ||
      vkBindBufferMemory(device, readback, readbackMemory, 0) != VK_SUCCESS ||
      vkMapMemory(device, readbackMemory, 0, SlotBytes, 0, &readbackBytes) != VK_SUCCESS)
    return fail("the readback buffer's memory");

  VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, pi.queueFamilyIndex = queueFamily;
  VkCommandPool pool = VK_NULL_HANDLE;
  vkCreateCommandPool(device, &pi, nullptr, &pool);
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.commandPool = pool, cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, cai.commandBufferCount = 1;
  VkCommandBuffer cb = VK_NULL_HANDLE;
  vkAllocateCommandBuffers(device, &cai, &cb);
  VkQueryPoolCreateInfo qpi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
  qpi.queryType = VK_QUERY_TYPE_TIMESTAMP, qpi.queryCount = 2;
  VkQueryPool timestamps = VK_NULL_HANDLE;
  vkCreateQueryPool(device, &qpi, nullptr, &timestamps);
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VkFence fence = VK_NULL_HANDLE;
  vkCreateFence(device, &fi, nullptr, &fence);

  /* one copy of a slot's picture into the image, as sourceFromBuffer records it, timed; then the image read back */
  const auto copySlot = [&](const ghmirror::MemoryBuffers &from, bool foreign, uint32_t slot, double *gpuMs) -> bool {
    ghmirror::Frame f;
    f.generation = 1, f.slot = slot, f.width = Width, f.height = Height, f.stride = Stride, f.fourcc = ghframes::XR24;
    f.map = maps[slot], f.pixels = maps[slot]->base;
    VkDeviceSize offset = 0;
    const VkBuffer source = from.bufferOf(f, &offset);
    if (!source) return false;
    vkResetCommandBuffer(cb, 0);
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cb, &begin);
    vkCmdResetQueryPool(cb, timestamps, 0, 2);
    VkImageMemoryBarrier toDst{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    toDst.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, toDst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    toDst.srcQueueFamilyIndex = toDst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toDst.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, toDst.image = image;
    toDst.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkBufferMemoryBarrier own{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
    own.buffer = source, own.size = VK_WHOLE_SIZE;
    own.srcQueueFamilyIndex = foreign ? VK_QUEUE_FAMILY_FOREIGN_EXT : VK_QUEUE_FAMILY_IGNORED;   /* the lambda's `foreign` */
    own.dstQueueFamilyIndex = foreign ? queueFamily : VK_QUEUE_FAMILY_IGNORED;
    own.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 1, &own, 1, &toDst);
    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, timestamps, 0);
    VkBufferImageCopy region{};
    region.bufferOffset = offset, region.bufferRowLength = Stride / 4;
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {Width, Height, 1};
    vkCmdCopyBufferToImage(cb, source, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, timestamps, 1);
    if (foreign) {   /* given back, as the viewer gives the slot back after its copy */
      own.srcQueueFamilyIndex = queueFamily, own.dstQueueFamilyIndex = VK_QUEUE_FAMILY_FOREIGN_EXT;
      own.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT, own.dstAccessMask = 0;
      vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 1, &own, 0, nullptr);
    }
    VkImageMemoryBarrier toSrc = toDst;
    toSrc.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, toSrc.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    toSrc.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, toSrc.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &toSrc);
    VkBufferImageCopy back = region;
    back.bufferOffset = 0, back.bufferRowLength = 0;
    vkCmdCopyImageToBuffer(cb, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback, 1, &back);
    VkMemoryBarrier toHost{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    toHost.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, toHost.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &toHost, 0, nullptr, 0, nullptr);
    vkEndCommandBuffer(cb);
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1, si.pCommandBuffers = &cb;
    vkResetFences(device, 1, &fence);
    if (vkQueueSubmit(queue, 1, &si, fence) != VK_SUCCESS) return false;
    if (vkWaitForFences(device, 1, &fence, VK_TRUE, 5000000000ull) != VK_SUCCESS) return false;
    uint64_t ticks[2] = {};
    vkGetQueryPoolResults(device, timestamps, 0, 2, sizeof ticks, ticks, sizeof ticks[0], VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
    *gpuMs = double(ticks[1] - ticks[0]) * double(props.limits.timestampPeriod) / 1e6;
    return std::memcmp(readbackBytes, maps[slot]->base, SlotBytes) == 0;
  };

  /* each way in turn, the guest drawing again into every slot before each round: the card must read them as they are now */
  int matched = 0, copies = 0;
  const auto measure = [&](const char *way, const ghmirror::MemoryBuffers &from, bool foreignTransfer) {
    std::vector<double> times;
    int same = 0, made = 0;
    for (int round = 0; round < rounds; ++round) {
      for (uint32_t i = 0; i < Slots; ++i) fill(const_cast<uint8_t *>(maps[i]->base), i, uint32_t(copies + made + round + 1));
      for (uint32_t i = 0; i < Slots; ++i) {
        double ms = 0.0;
        const bool ok = copySlot(from, foreignTransfer, i, &ms);
        made++, same += ok ? 1 : 0;
        times.push_back(ms);
        if (!ok) std::printf("probe: %s, round %d slot %u: the image does not match the slot\n", way, round, i);
      }
    }
    std::sort(times.begin(), times.end());
    std::printf("probe: %s: %d copies of a 4K slot into a device-local image, %d matched the slot as it was then; card time "
                "median %.2f ms, best %.2f ms, worst %.2f ms\n",
                way, made, same, times[times.size() / 2], times.front(), times.back());
    copies += made, matched += same;
  };
  measure(foreign ? "udmabuf, taken from the foreign queue family (as the viewer does)" : "udmabuf", *ring, foreign);
  if (foreign) measure("udmabuf, no queue family transfer", *ring, false);
  if (hostRing) measure(foreign ? "host pointer, taken from the foreign queue family" : "host pointer", *hostRing, foreign);

  vkDeviceWaitIdle(device);
  ring.reset(), hostRing.reset();   /* the imports, with their dma-bufs, before the device */
  close(udmabufDevice);
  vkDestroyFence(device, fence, nullptr);
  vkDestroyQueryPool(device, timestamps, nullptr);
  vkDestroyCommandPool(device, pool, nullptr);
  vkDestroyBuffer(device, readback, nullptr);
  vkFreeMemory(device, readbackMemory, nullptr);
  vkDestroyImage(device, image, nullptr);
  vkFreeMemory(device, imageMemory, nullptr);
  vkDestroyDevice(device, nullptr);
  vkDestroyInstance(instance, nullptr);
  maps.clear();
  return matched == copies ? 0 : 1;
}
