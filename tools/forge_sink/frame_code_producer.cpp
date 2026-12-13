/* frame_code_producer.cpp — bench producer for forge_sink: a Vulkan window (XCB) whose every frame carries its own number.

   Each frame is a horizontal grey gradient (something for Neural Forge's network to work on) with a row of 24 blocks of
   32 × 32 at the top left: white for a 1, black for a 0, the frame number's bits from the lowest. The blocks survive a tone
   edit (white stays the brightest, black the darkest), so a reader after the network still decodes the number.

   It paces itself at FPS (the swapchain may be a layer's own and never block), logs `frame N present T` with CLOCK_MONOTONIC
   for each present, and stops after SECONDS.

   usage: frame_code_producer VENDOR:DEVICE FPS SECONDS LOGFILE */
#include <xcb/xcb.h>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_xcb.h>

#include <algorithm>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <time.h>
#include <vector>

static uint64_t nowNs() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

#define CHECK(x)                                                    \
  do {                                                              \
    VkResult r_ = (x);                                              \
    if (r_ != VK_SUCCESS) {                                         \
      std::fprintf(stderr, "%s failed: %d (line %d)\n", #x, r_, __LINE__); \
      std::exit(1);                                                 \
    }                                                               \
  } while (0)

static const uint32_t W = 1280, H = 720, BLOCK = 32, BITS = 24;

static void paint(uint8_t *px, uint32_t n) {
  for (uint32_t y = 0; y < BLOCK; ++y)
    for (uint32_t b = 0; b < BITS; ++b) {
      const uint8_t v = (n >> b) & 1 ? 255 : 0;
      uint8_t *row = px + ((size_t)y * W + b * BLOCK) * 4;
      for (uint32_t x = 0; x < BLOCK; ++x) row[x * 4 + 0] = row[x * 4 + 1] = row[x * 4 + 2] = v, row[x * 4 + 3] = 255;
    }
}

int main(int argc, char **argv) {
  if (argc < 5) {
    std::fprintf(stderr, "usage: %s VENDOR:DEVICE FPS SECONDS LOGFILE\n", argv[0]);
    return 2;
  }
  uint32_t vendor = 0, device = 0;
  std::sscanf(argv[1], "%x:%x", &vendor, &device);
  const double fps = std::atof(argv[2]);
  const double seconds = std::atof(argv[3]);
  FILE *log = std::fopen(argv[4], "w");
  if (!log) return 2;

  xcb_connection_t *c = xcb_connect(nullptr, nullptr);
  if (xcb_connection_has_error(c)) {
    std::fprintf(stderr, "no X display\n");
    return 1;
  }
  xcb_screen_t *screen = xcb_setup_roots_iterator(xcb_get_setup(c)).data;
  xcb_window_t win = xcb_generate_id(c);
  xcb_create_window(c, XCB_COPY_FROM_PARENT, win, screen->root, 0, 0, W, H, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT, screen->root_visual, 0, nullptr);
  xcb_map_window(c, win);
  xcb_flush(c);

  const char *iexts[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_XCB_SURFACE_EXTENSION_NAME};
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.pApplicationName = "frame_code_producer";
  app.apiVersion = VK_API_VERSION_1_3;
  VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ici.pApplicationInfo = &app;
  ici.enabledExtensionCount = 2;
  ici.ppEnabledExtensionNames = iexts;
  VkInstance inst;
  CHECK(vkCreateInstance(&ici, nullptr, &inst));
  VkXcbSurfaceCreateInfoKHR sci{VK_STRUCTURE_TYPE_XCB_SURFACE_CREATE_INFO_KHR};
  sci.connection = c;
  sci.window = win;
  VkSurfaceKHR surface;
  CHECK(vkCreateXcbSurfaceKHR(inst, &sci, nullptr, &surface));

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
    std::fprintf(stderr, "GPU %04x:%04x not found\n", vendor, device);
    return 1;
  }
  uint32_t fc = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(pd, &fc, nullptr);
  std::vector<VkQueueFamilyProperties> fam(fc);
  vkGetPhysicalDeviceQueueFamilyProperties(pd, &fc, fam.data());
  uint32_t qf = UINT32_MAX;
  for (uint32_t f = 0; f < fc && qf == UINT32_MAX; ++f) {
    VkBool32 ok = VK_FALSE;
    vkGetPhysicalDeviceSurfaceSupportKHR(pd, f, surface, &ok);
    if ((fam[f].queueFlags & VK_QUEUE_GRAPHICS_BIT) && ok) qf = f;
  }
  if (qf == UINT32_MAX) {
    std::fprintf(stderr, "no queue presents to the window\n");
    return 1;
  }
  const float prio = 1.0f;
  VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  qci.queueFamilyIndex = qf;
  qci.queueCount = 1;
  qci.pQueuePriorities = &prio;
  const char *dexts[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
  VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  dci.queueCreateInfoCount = 1;
  dci.pQueueCreateInfos = &qci;
  dci.enabledExtensionCount = 1;
  dci.ppEnabledExtensionNames = dexts;
  VkDevice dev;
  CHECK(vkCreateDevice(pd, &dci, nullptr, &dev));
  VkQueue queue;
  vkGetDeviceQueue(dev, qf, 0, &queue);

  VkSurfaceCapabilitiesKHR caps{};
  vkGetPhysicalDeviceSurfaceCapabilitiesKHR(pd, surface, &caps);
  VkSwapchainCreateInfoKHR swci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
  swci.surface = surface;
  swci.minImageCount = std::max(3u, caps.minImageCount);
  swci.imageFormat = VK_FORMAT_B8G8R8A8_UNORM;
  swci.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
  swci.imageExtent = {W, H};
  swci.imageArrayLayers = 1;
  swci.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
  swci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
  swci.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
  swci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
  swci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
  swci.clipped = VK_TRUE;
  VkSwapchainKHR swap;
  CHECK(vkCreateSwapchainKHR(dev, &swci, nullptr, &swap));
  uint32_t ic = 0;
  vkGetSwapchainImagesKHR(dev, swap, &ic, nullptr);
  std::vector<VkImage> images(ic);
  vkGetSwapchainImagesKHR(dev, swap, &ic, images.data());

  VkPhysicalDeviceMemoryProperties mp{};
  vkGetPhysicalDeviceMemoryProperties(pd, &mp);
  const uint32_t K = 3;   // frames in flight
  struct Slot {
    VkBuffer buf;
    VkDeviceMemory mem;
    uint8_t *px;
    VkCommandBuffer cmd;
    VkFence fence;
    VkSemaphore acquired, rendered;
  } slots[K];
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  pci.queueFamilyIndex = qf;
  VkCommandPool pool;
  CHECK(vkCreateCommandPool(dev, &pci, nullptr, &pool));
  for (Slot &s : slots) {
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = (VkDeviceSize)W * H * 4;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    CHECK(vkCreateBuffer(dev, &bi, nullptr, &s.buf));
    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(dev, s.buf, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i)
      if ((req.memoryTypeBits & (1u << i)) &&
          (mp.memoryTypes[i].propertyFlags & (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) ==
              (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) {
        ai.memoryTypeIndex = i;
        break;
      }
    CHECK(vkAllocateMemory(dev, &ai, nullptr, &s.mem));
    CHECK(vkBindBufferMemory(dev, s.buf, s.mem, 0));
    CHECK(vkMapMemory(dev, s.mem, 0, VK_WHOLE_SIZE, 0, (void **)&s.px));
    for (uint32_t y = 0; y < H; ++y)
      for (uint32_t x = 0; x < W; ++x) {
        uint8_t *p = s.px + ((size_t)y * W + x) * 4;
        const uint8_t g = (uint8_t)(40 + 160 * x / W);
        p[0] = (uint8_t)(g * 3 / 4), p[1] = g, p[2] = (uint8_t)(40 + 120 * y / H), p[3] = 255;
      }
    VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cai.commandPool = pool;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = 1;
    CHECK(vkAllocateCommandBuffers(dev, &cai, &s.cmd));
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    CHECK(vkCreateFence(dev, &fi, nullptr, &s.fence));
    VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    CHECK(vkCreateSemaphore(dev, &si, nullptr, &s.acquired));
    CHECK(vkCreateSemaphore(dev, &si, nullptr, &s.rendered));
  }

  const uint64_t start = nowNs(), period = (uint64_t)(1e9 / fps);
  uint64_t due = start;
  for (uint32_t frame = 1; nowNs() - start < (uint64_t)(seconds * 1e9); ++frame) {
    Slot &s = slots[frame % K];
    vkWaitForFences(dev, 1, &s.fence, VK_TRUE, UINT64_MAX);
    vkResetFences(dev, 1, &s.fence);
    paint(s.px, frame);
    uint32_t idx = 0;
    VkResult r = vkAcquireNextImageKHR(dev, swap, UINT64_MAX, s.acquired, VK_NULL_HANDLE, &idx);
    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) {
      std::fprintf(stderr, "acquire: %d\n", r);
      break;
    }
    vkResetCommandBuffer(s.cmd, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    vkBeginCommandBuffer(s.cmd, &bi);
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = 0;
    b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = images[idx];
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(s.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    VkBufferImageCopy cp{};
    cp.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    cp.imageExtent = {W, H, 1};
    vkCmdCopyBufferToImage(s.cmd, s.buf, images[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
    b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    b.dstAccessMask = 0;
    b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    vkCmdPipelineBarrier(s.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    vkEndCommandBuffer(s.cmd);
    const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.waitSemaphoreCount = 1;
    si.pWaitSemaphores = &s.acquired;
    si.pWaitDstStageMask = &stage;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &s.cmd;
    si.signalSemaphoreCount = 1;
    si.pSignalSemaphores = &s.rendered;
    CHECK(vkQueueSubmit(queue, 1, &si, s.fence));
    VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &s.rendered;
    pi.swapchainCount = 1;
    pi.pSwapchains = &swap;
    pi.pImageIndices = &idx;
    const uint64_t t = nowNs();
    r = vkQueuePresentKHR(queue, &pi);
    std::fprintf(log, "frame %u present %.6f result %d\n", frame, t / 1e9, r);
    due += period;
    const uint64_t now = nowNs();
    if (due > now) {
      timespec ts{(time_t)(due / 1000000000ull), (long)(due % 1000000000ull)};
      clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, nullptr);
    } else if (now - due > period * 4) {
      due = now;
    }
  }
  vkDeviceWaitIdle(dev);
  std::fclose(log);
  return 0;
}
