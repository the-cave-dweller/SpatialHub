/* forge_sink_consumer.cpp — bench stand-in for the viewer: another process on the same GPU that receives forge_sink's images.

   forge_sink (FORGE_SINK_EXPORT=1) exports each image of its swapchain as an opaque fd (VK_KHR_external_memory_fd) and, at
   each present, says which image holds the finished frame once Neural Forge's work on it has ended. This process imports
   those images on its own device of the same GPU, copies the one named into host memory, decodes frame_code_producer's
   number and a hash of the constant picture under it, logs `consumer code N received T body H`, and answers so the layer may
   hand the image out again. Nothing crosses PCIe on the way: the image is the same memory.

   usage: forge_sink_consumer SOCKET VENDOR:DEVICE */
#include <vulkan/vulkan.h>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <time.h>
#include <vector>

static double now() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec + ts.tv_nsec / 1e9;
}

#define CHECK(x)                                                              \
  do {                                                                        \
    VkResult r_ = (x);                                                        \
    if (r_ != VK_SUCCESS) {                                                   \
      std::printf("%s failed: %d (line %d)\n", #x, r_, __LINE__);              \
      std::fflush(stdout);                                                    \
      std::exit(1);                                                           \
    }                                                                         \
  } while (0)

struct Imported {
  VkImage image = VK_NULL_HANDLE;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  uint32_t w = 0, h = 0;
};

int main(int argc, char **argv) {
  if (argc < 3) return 2;
  uint32_t vendor = 0, device = 0;
  std::sscanf(argv[2], "%x:%x", &vendor, &device);
  setvbuf(stdout, nullptr, _IOLBF, 0);

  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.apiVersion = VK_API_VERSION_1_3;
  VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ici.pApplicationInfo = &app;
  VkInstance inst;
  CHECK(vkCreateInstance(&ici, nullptr, &inst));
  uint32_t n = 0;
  vkEnumeratePhysicalDevices(inst, &n, nullptr);
  std::vector<VkPhysicalDevice> pds(n);
  vkEnumeratePhysicalDevices(inst, &n, pds.data());
  VkPhysicalDevice pd = VK_NULL_HANDLE;
  for (VkPhysicalDevice p : pds) {
    VkPhysicalDeviceProperties pp{};
    vkGetPhysicalDeviceProperties(p, &pp);
    if (pp.vendorID == vendor && pp.deviceID == device) pd = p;
  }
  if (!pd) {
    std::printf("GPU not found\n");
    return 1;
  }
  uint32_t fc = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(pd, &fc, nullptr);
  std::vector<VkQueueFamilyProperties> fam(fc);
  vkGetPhysicalDeviceQueueFamilyProperties(pd, &fc, fam.data());
  uint32_t qf = 0;
  for (uint32_t f = 0; f < fc; ++f)
    if (fam[f].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
      qf = f;
      break;
    }
  const float prio = 1.0f;
  VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  qci.queueFamilyIndex = qf;
  qci.queueCount = 1;
  qci.pQueuePriorities = &prio;
  const char *exts[] = {VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME};
  VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  dci.queueCreateInfoCount = 1;
  dci.pQueueCreateInfos = &qci;
  dci.enabledExtensionCount = 1;
  dci.ppEnabledExtensionNames = exts;
  VkDevice dev;
  CHECK(vkCreateDevice(pd, &dci, nullptr, &dev));
  VkQueue queue;
  vkGetDeviceQueue(dev, qf, 0, &queue);
  VkPhysicalDeviceMemoryProperties mp{};
  vkGetPhysicalDeviceMemoryProperties(pd, &mp);
  auto memType = [&](uint32_t bits, VkMemoryPropertyFlags want) {
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i)
      if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) return i;
    return 0u;
  };
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  pci.queueFamilyIndex = qf;
  VkCommandPool pool;
  CHECK(vkCreateCommandPool(dev, &pci, nullptr, &pool));
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.commandPool = pool;
  cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  cai.commandBufferCount = 1;
  VkCommandBuffer cmd;
  CHECK(vkAllocateCommandBuffers(dev, &cai, &cmd));
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VkFence fence;
  CHECK(vkCreateFence(dev, &fi, nullptr, &fence));
  VkBuffer buf = VK_NULL_HANDLE;
  VkDeviceMemory bufMem = VK_NULL_HANDLE;
  uint8_t *px = nullptr;
  VkDeviceSize bufSize = 0;
  std::vector<uint32_t> families(fc);
  for (uint32_t i = 0; i < fc; ++i) families[i] = i;

  ::unlink(argv[1]);
  int ls = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
  sockaddr_un a{};
  a.sun_family = AF_UNIX;
  std::snprintf(a.sun_path, sizeof a.sun_path, "%s", argv[1]);
  if (::bind(ls, (sockaddr *)&a, sizeof a) != 0 || ::listen(ls, 1) != 0) {
    std::printf("cannot listen on %s\n", argv[1]);
    return 1;
  }
  std::printf("consumer ready on %s\n", argv[1]);
  int s = ::accept(ls, nullptr, nullptr);
  std::printf("consumer: the layer connected\n");
  std::vector<Imported> images;
  for (;;) {
    uint64_t msg[5] = {};
    iovec iov{msg, sizeof msg};
    msghdr m{};
    m.msg_iov = &iov;
    m.msg_iovlen = 1;
    alignas(cmsghdr) char ctl[CMSG_SPACE(sizeof(int))] = {};
    m.msg_control = ctl;
    m.msg_controllen = sizeof ctl;
    const ssize_t got = ::recvmsg(s, &m, 0);
    if (got <= 0) break;
    const double t = now();
    const uint32_t kind = (uint32_t)msg[0], index = (uint32_t)msg[1];
    if (kind == 1) {
      int fd = -1;
      for (cmsghdr *c0 = CMSG_FIRSTHDR(&m); c0; c0 = CMSG_NXTHDR(&m, c0))
        if (c0->cmsg_type == SCM_RIGHTS) std::memcpy(&fd, CMSG_DATA(c0), sizeof(int));
      const uint32_t flags = (uint32_t)(msg[1] >> 32), w = (uint32_t)(msg[3] >> 32), h = (uint32_t)msg[3];
      const VkFormat format = (VkFormat)(uint32_t)msg[4];
      const VkImageUsageFlags usage = (VkImageUsageFlags)(msg[4] >> 32);
      if (images.size() <= index) images.resize(index + 1);
      Imported &im = images[index];
      if (im.image) vkDestroyImage(dev, im.image, nullptr), vkFreeMemory(dev, im.memory, nullptr);
      VkExternalMemoryImageCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};
      ext.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
      VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
      ii.pNext = &ext;
      ii.flags = flags;
      ii.imageType = VK_IMAGE_TYPE_2D;
      ii.format = format;
      ii.extent = {w, h, 1};
      ii.mipLevels = 1;
      ii.arrayLayers = 1;
      ii.samples = VK_SAMPLE_COUNT_1_BIT;
      ii.tiling = VK_IMAGE_TILING_OPTIMAL;
      ii.usage = usage;
      ii.sharingMode = fc > 1 ? VK_SHARING_MODE_CONCURRENT : VK_SHARING_MODE_EXCLUSIVE;
      ii.queueFamilyIndexCount = fc > 1 ? fc : 0;
      ii.pQueueFamilyIndices = fc > 1 ? families.data() : nullptr;
      CHECK(vkCreateImage(dev, &ii, nullptr, &im.image));
      VkMemoryRequirements req{};
      vkGetImageMemoryRequirements(dev, im.image, &req);
      VkImportMemoryFdInfoKHR imp{VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR};
      imp.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
      imp.fd = fd;   // owned by the driver after a successful import
      VkMemoryDedicatedAllocateInfo ded{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
      ded.pNext = &imp;
      ded.image = im.image;
      VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
      ai.pNext = &ded;
      ai.allocationSize = msg[2];
      ai.memoryTypeIndex = memType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
      CHECK(vkAllocateMemory(dev, &ai, nullptr, &im.memory));
      CHECK(vkBindImageMemory(dev, im.image, im.memory, 0));
      im.w = w, im.h = h;
      std::printf("consumer: imported image %u %ux%u format %d usage 0x%x (%llu bytes)\n", index, w, h, format, usage,
                  (unsigned long long)msg[2]);
      const VkDeviceSize need = (VkDeviceSize)w * h * 4;
      if (need > bufSize) {
        if (buf) vkDestroyBuffer(dev, buf, nullptr), vkFreeMemory(dev, bufMem, nullptr);
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size = need;
        bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        CHECK(vkCreateBuffer(dev, &bi, nullptr, &buf));
        VkMemoryRequirements br{};
        vkGetBufferMemoryRequirements(dev, buf, &br);
        VkMemoryAllocateInfo bai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        bai.allocationSize = br.size;
        bai.memoryTypeIndex = memType(br.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        CHECK(vkAllocateMemory(dev, &bai, nullptr, &bufMem));
        CHECK(vkBindBufferMemory(dev, buf, bufMem, 0));
        CHECK(vkMapMemory(dev, bufMem, 0, VK_WHOLE_SIZE, 0, (void **)&px));
        bufSize = need;
      }
      continue;
    }
    if (kind != 2 || index >= images.size() || !images[index].image) continue;
    Imported &im = images[index];
    vkResetCommandBuffer(cmd, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    vkBeginCommandBuffer(cmd, &bi);
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    b.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = im.image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = {im.w, im.h, 1};
    vkCmdCopyImageToBuffer(cmd, im.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buf, 1, &c);
    b.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    b.dstAccessMask = 0;
    b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    b.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    vkEndCommandBuffer(cmd);
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    vkResetFences(dev, 1, &fence);
    CHECK(vkQueueSubmit(queue, 1, &si, fence));
    vkWaitForFences(dev, 1, &fence, VK_TRUE, UINT64_MAX);
    const double done = now();
    uint64_t ack = index;
    ::send(s, &ack, sizeof ack, MSG_NOSIGNAL);
    /* decode as forge_sink does */
    int v[24], lo = 255, hi = 0;
    for (int k = 0; k < 24; ++k) {
      const uint8_t *q = px + ((size_t)16 * im.w + k * 32 + 16) * 4;
      v[k] = (q[0] + q[1] + q[2]) / 3;
      lo = v[k] < lo ? v[k] : lo, hi = v[k] > hi ? v[k] : hi;
    }
    long code = -1;
    if (hi - lo >= 60) {
      code = 0;
      for (int k = 0; k < 24; ++k)
        if (v[k] > (lo + hi) / 2) code |= 1l << k;
    }
    uint64_t body = 1469598103934665603ull;
    for (uint32_t y = 40; y < im.h; y += 17)
      for (uint32_t x = 3; x < im.w; x += 13) {
        const uint8_t *q = px + ((size_t)y * im.w + x) * 4;
        body = (body ^ (uint64_t)(q[0] | q[1] << 8 | q[2] << 16)) * 1099511628211ull;
      }
    std::printf("consumer code %ld received %.6f copied %.3f ms body %016llx layer-present %.6f\n", code, t, (done - t) * 1e3,
                (unsigned long long)body, msg[3] / 1e9);
  }
  std::printf("consumer: the layer went away\n");
  return 0;
}
