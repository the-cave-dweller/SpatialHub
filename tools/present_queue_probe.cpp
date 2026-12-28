// (3.6.30) How many pictures a FIFO swapchain queues, and where it holds the turn: the acquire or the present call. A small
// window of its own, a cleared picture each turn and a turn's work that is only a wait. For what Weft's just-in-time pace does
// once it has stood down (fg_pacing.h, JustInTime; the trial ODYSSEYVK_WEFT_JIT_DOWN_WAIT=N in the viewer): plain FIFO, against
// waiting for the picture `lag + 2`, `lag + 1` and `lag` presents back (`lag`: the refreshes the compositor adds by itself).
//   c++ -O2 -std=c++17 tools/present_queue_probe.cpp -o /var/tmp/present_queue_probe $(pkg-config --cflags --libs glfw3 vulkan)
//   /var/tmp/present_queue_probe [--wsi wayland|x11] [--gpu N] [--extra N] [--seconds S]
// --extra: the images asked for over the surface's minImageCount (1, as the viewer). Run it inside a KWin of its own
// (tools/test_direct_present.sh shows how) to leave the desktop alone: it opens a window.
// Each line: the images, how long the turn was held in the acquire and in the present call, the pictures not yet on screen when
// the turn took its inputs, from there to when the compositor says its picture is shown, and the pictures a second.
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {
double clockNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
void waitUntil(double t) {
  const double left = t - clockNow();
  if (left > 0.0006) std::this_thread::sleep_for(std::chrono::duration<double>(left - 0.0004));
  while (clockNow() < t) {}
}
[[noreturn]] void fail(const char *what, int code = 0) {
  std::printf("FAILED %s (%d)\n", what, code);
  std::exit(1);
}
}  // namespace

int main(int argc, char **argv) {
  std::string wsi = "any";
  int gpu = 0, extra = 1;
  double seconds = 4.0;
  for (int i = 1; i + 1 < argc; i += 2) {
    if (!std::strcmp(argv[i], "--wsi")) wsi = argv[i + 1];
    else if (!std::strcmp(argv[i], "--gpu")) gpu = std::atoi(argv[i + 1]);
    else if (!std::strcmp(argv[i], "--extra")) extra = std::atoi(argv[i + 1]);
    else if (!std::strcmp(argv[i], "--seconds")) seconds = std::atof(argv[i + 1]);
  }
  if (wsi == "wayland") glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_WAYLAND);
  else if (wsi == "x11") glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
  if (!glfwInit()) fail("glfwInit");
  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
  GLFWwindow *win = glfwCreateWindow(640, 360, "present queue probe", nullptr, nullptr);
  if (!win) fail("glfwCreateWindow");
  const GLFWvidmode *vm = glfwGetVideoMode(glfwGetPrimaryMonitor());
  const double hz = vm && vm->refreshRate > 0 ? vm->refreshRate : 60.0, period = 1.0 / hz;

  uint32_t nExt = 0;
  const char **glfwExt = glfwGetRequiredInstanceExtensions(&nExt);
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.apiVersion = VK_API_VERSION_1_2;
  VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ici.pApplicationInfo = &app, ici.enabledExtensionCount = nExt, ici.ppEnabledExtensionNames = glfwExt;
  VkInstance inst;
  if (VkResult r = vkCreateInstance(&ici, nullptr, &inst); r != VK_SUCCESS) fail("vkCreateInstance", r);
  VkSurfaceKHR surface;
  if (VkResult r = glfwCreateWindowSurface(inst, win, nullptr, &surface); r != VK_SUCCESS) fail("glfwCreateWindowSurface", r);
  uint32_t nDev = 0;
  vkEnumeratePhysicalDevices(inst, &nDev, nullptr);
  std::vector<VkPhysicalDevice> devs(nDev);
  vkEnumeratePhysicalDevices(inst, &nDev, devs.data());
  if (gpu < 0 || gpu >= (int)nDev) fail("no such card", gpu);
  const VkPhysicalDevice pd = devs[(size_t)gpu];
  VkPhysicalDeviceProperties props;
  vkGetPhysicalDeviceProperties(pd, &props);
  uint32_t nQ = 0, family = UINT32_MAX;
  vkGetPhysicalDeviceQueueFamilyProperties(pd, &nQ, nullptr);
  std::vector<VkQueueFamilyProperties> qs(nQ);
  vkGetPhysicalDeviceQueueFamilyProperties(pd, &nQ, qs.data());
  for (uint32_t q = 0; q < nQ && family == UINT32_MAX; q++) {
    VkBool32 can = VK_FALSE;
    vkGetPhysicalDeviceSurfaceSupportKHR(pd, q, surface, &can);
    if (can && (qs[q].queueFlags & VK_QUEUE_GRAPHICS_BIT)) family = q;
  }
  if (family == UINT32_MAX) fail("this card cannot present to the window");
  VkPhysicalDevicePresentWaitFeaturesKHR waitF{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR};
  VkPhysicalDevicePresentIdFeaturesKHR idF{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR, &waitF};
  VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &idF};
  vkGetPhysicalDeviceFeatures2(pd, &f2);
  if (!idF.presentId || !waitF.presentWait) fail("the card does not say when a picture is shown (VK_KHR_present_wait)");
  const float prio = 1.0f;
  VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  qci.queueFamilyIndex = family, qci.queueCount = 1, qci.pQueuePriorities = &prio;
  const char *devExt[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME, VK_KHR_PRESENT_ID_EXTENSION_NAME, VK_KHR_PRESENT_WAIT_EXTENSION_NAME};
  f2.features = {};
  VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f2};
  dci.queueCreateInfoCount = 1, dci.pQueueCreateInfos = &qci, dci.enabledExtensionCount = 3, dci.ppEnabledExtensionNames = devExt;
  VkDevice dev;
  if (VkResult r = vkCreateDevice(pd, &dci, nullptr, &dev); r != VK_SUCCESS) fail("vkCreateDevice", r);
  VkQueue queue;
  vkGetDeviceQueue(dev, family, 0, &queue);
  /* by its address: the loader here does not export it */
  const auto waitForPresent = (PFN_vkWaitForPresentKHR)vkGetDeviceProcAddr(dev, "vkWaitForPresentKHR");
  if (!waitForPresent) fail("vkWaitForPresentKHR is not there");

  VkSurfaceCapabilitiesKHR caps;
  vkGetPhysicalDeviceSurfaceCapabilitiesKHR(pd, surface, &caps);
  uint32_t nFmt = 0;
  vkGetPhysicalDeviceSurfaceFormatsKHR(pd, surface, &nFmt, nullptr);
  std::vector<VkSurfaceFormatKHR> fmts(nFmt);
  vkGetPhysicalDeviceSurfaceFormatsKHR(pd, surface, &nFmt, fmts.data());
  if (fmts.empty()) fail("no surface format");
  uint32_t asked = caps.minImageCount + (uint32_t)std::max(0, extra);
  if (caps.maxImageCount > 0 && asked > caps.maxImageCount) asked = caps.maxImageCount;
  const bool clear = (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_DST_BIT) != 0;
  VkSwapchainCreateInfoKHR sci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
  sci.surface = surface, sci.minImageCount = asked, sci.imageFormat = fmts[0].format, sci.imageColorSpace = fmts[0].colorSpace;
  sci.imageExtent = caps.currentExtent.width == 0xFFFFFFFFu ? VkExtent2D{640, 360} : caps.currentExtent;
  sci.imageArrayLayers = 1, sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | (clear ? VK_IMAGE_USAGE_TRANSFER_DST_BIT : 0);
  sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE, sci.preTransform = caps.currentTransform;
  sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, sci.presentMode = VK_PRESENT_MODE_FIFO_KHR, sci.clipped = VK_TRUE;
  if (!(caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)) sci.compositeAlpha = VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR;
  VkSwapchainKHR sc;
  if (VkResult r = vkCreateSwapchainKHR(dev, &sci, nullptr, &sc); r != VK_SUCCESS) fail("vkCreateSwapchainKHR", r);
  uint32_t nImg = 0;
  vkGetSwapchainImagesKHR(dev, sc, &nImg, nullptr);
  std::vector<VkImage> imgs(nImg);
  vkGetSwapchainImagesKHR(dev, sc, &nImg, imgs.data());
  std::printf("PROBE window=%s card=\"%s\" refresh=%.2f min_images=%u max_images=%u asked=%u got=%u\n",
              glfwGetPlatform() == GLFW_PLATFORM_WAYLAND ? "Wayland" : "X11", props.deviceName, hz, caps.minImageCount, caps.maxImageCount, asked, nImg);

  constexpr int kSlots = 12;
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, pci.queueFamilyIndex = family;
  VkCommandPool pool;
  vkCreateCommandPool(dev, &pci, nullptr, &pool);
  VkCommandBuffer cbs[kSlots];
  VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  cai.commandPool = pool, cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, cai.commandBufferCount = kSlots;
  vkAllocateCommandBuffers(dev, &cai, cbs);
  VkSemaphore got[kSlots], drawn[kSlots];
  VkFence fences[kSlots];
  for (int i = 0; i < kSlots; i++) {
    VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    vkCreateSemaphore(dev, &si, nullptr, &got[i]), vkCreateSemaphore(dev, &si, nullptr, &drawn[i]), vkCreateFence(dev, &fi, nullptr, &fences[i]);
  }

  uint64_t id = 0, done = 0;        /* the last picture presented, and the last one said to be shown */
  std::vector<double> startOf(1, 0.0), shownOf(1, 0.0);   /* by present number */
  /* which pictures are on screen by now (without waiting): the moment found is at most a turn after the true one */
  auto look = [&]() {
    const double t = clockNow();
    while (done < id && waitForPresent(dev, sc, done + 1, 0) == VK_SUCCESS) shownOf[++done] = t;
  };
  struct Figures {
    double acquire = 0.0, present = 0.0, queued = 0.0, age = 0.0, perSecond = 0.0;
    long turns = 0, aged = 0;
  };
  /* back: -1 = plain FIFO; else wait first for the picture `lag + back` presents back. kind: the turn's work */
  auto run = [&](int back, int lag, int kind) {
    Figures f;
    uint32_t noise = 12345;
    auto roll = [&]() {
      noise = noise * 1664525u + 1013904223u;
      return (double)(noise >> 16) / 65535.0;
    };
    const double t0 = clockNow(), from = t0 + 1.0, to = from + seconds;
    const uint64_t first = id + 1;
    uint64_t counted = 0;
    while (clockNow() < to) {
      glfwPollEvents();
      if (back >= 0 && id > (uint64_t)(lag + back)) {
        waitForPresent(dev, sc, id - (uint64_t)(lag + back), 100000000ull);
      }
      look();
      const double started = clockNow();
      const double work = kind == 0 ? 0.36 : kind == 1 ? (roll() < 0.2 ? 1.45 : 0.36) : 1.3;
      waitUntil(started + work * period);
      const int slot = (int)((id + 1) % kSlots);
      vkWaitForFences(dev, 1, &fences[slot], VK_TRUE, UINT64_MAX);
      vkResetFences(dev, 1, &fences[slot]);
      uint32_t image = 0;
      const double a0 = clockNow();
      VkResult r = vkAcquireNextImageKHR(dev, sc, 2000000000ull, got[slot], VK_NULL_HANDLE, &image);
      const double a1 = clockNow();
      if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) fail("vkAcquireNextImageKHR", r);
      VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
      vkBeginCommandBuffer(cbs[slot], &bi);
      VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
      b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, b.image = imgs[image];
      b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, b.newLayout = clear ? VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
      b.dstAccessMask = clear ? VK_ACCESS_TRANSFER_WRITE_BIT : 0;
      vkCmdPipelineBarrier(cbs[slot], VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, clear ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0,
                           nullptr, 1, &b);
      if (clear) {
        const float v = (float)((id % 60) / 60.0);
        const VkClearColorValue colour{{0.1f + 0.5f * v, 0.2f, 0.6f - 0.5f * v, 1.0f}};
        vkCmdClearColorImage(cbs[slot], imgs[image], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &colour, 1, &b.subresourceRange);
        b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, b.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, b.dstAccessMask = 0;
        vkCmdPipelineBarrier(cbs[slot], VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
      }
      vkEndCommandBuffer(cbs[slot]);
      const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
      VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
      si.waitSemaphoreCount = 1, si.pWaitSemaphores = &got[slot], si.pWaitDstStageMask = &stage, si.commandBufferCount = 1, si.pCommandBuffers = &cbs[slot];
      si.signalSemaphoreCount = 1, si.pSignalSemaphores = &drawn[slot];
      if (VkResult s = vkQueueSubmit(queue, 1, &si, fences[slot]); s != VK_SUCCESS) fail("vkQueueSubmit", s);
      const uint64_t number = id + 1;
      VkPresentIdKHR pid{VK_STRUCTURE_TYPE_PRESENT_ID_KHR};
      pid.swapchainCount = 1, pid.pPresentIds = &number;
      VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, &pid};
      pi.waitSemaphoreCount = 1, pi.pWaitSemaphores = &drawn[slot], pi.swapchainCount = 1, pi.pSwapchains = &sc, pi.pImageIndices = &image;
      const double p0 = clockNow();
      r = vkQueuePresentKHR(queue, &pi);
      const double p1 = clockNow();
      if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) fail("vkQueuePresentKHR", r);
      id = number, startOf.push_back(started), shownOf.push_back(0.0);
      if (started >= from) {
        f.turns++, f.acquire += a1 - a0, f.present += p1 - p0, f.queued += (double)(id - 1 - done);
        if (counted == 0) counted = id;
      }
      look();
    }
    /* let the last ones reach the screen */
    for (int i = 0; i < 20 && done < id; i++) waitForPresent(dev, sc, done + 1, 50000000ull), look();
    for (uint64_t n = std::max(first, counted); counted != 0 && n <= done; n++) f.age += shownOf[n] - startOf[n], f.aged++;
    if (f.turns > 0) f.acquire /= (double)f.turns, f.present /= (double)f.turns, f.queued /= (double)f.turns;
    if (f.aged > 0) f.age /= (double)f.aged;
    f.perSecond = (double)f.turns / seconds;
    return f;
  };
  /* the compositor's own delay: with each turn waiting for the picture before it, a short turn's picture is taken at the next
     refresh, and said to be shown `lag` refreshes after that */
  const Figures each = run(0, 0, 0);
  const int lag = std::clamp((int)std::lround(each.age / period - 1.0), 0, 3);
  std::printf("PROBE waiting for each picture: %.2f ms from the turn's start to the screen (%.2f refreshes), %.1f pictures a second: the compositor's own delay is %d refresh(es)\n",
              each.age * 1000.0, each.age / period, each.perSecond, lag);
  static const char *const kinds[] = {"turns of 0.36 of a refresh", "one turn in five of 1.45 refreshes", "turns of 1.3 refreshes"};
  static const char *const ways[] = {"plain FIFO", "waiting for the picture lag+2 back", "waiting for the picture lag+1 back", "waiting for the picture lag back"};
  for (int kind = 0; kind < 3; kind++)
    for (int way = 0; way < 4; way++) {
      const Figures f = run(way == 0 ? -1 : 3 - way, lag, kind);
      std::printf("RESULT %-34s | %-34s | images %u | held %.2f ms in the acquire, %.2f ms in the present | %.2f pictures not on screen yet | %.2f ms to the screen (%.2f refreshes) | %.1f pictures a second\n",
                  kinds[kind], ways[way], nImg, f.acquire * 1000.0, f.present * 1000.0, f.queued, f.age * 1000.0, f.age / period, f.perSecond);
      std::fflush(stdout);
    }
  vkDeviceWaitIdle(dev);
  for (int i = 0; i < kSlots; i++) vkDestroySemaphore(dev, got[i], nullptr), vkDestroySemaphore(dev, drawn[i], nullptr), vkDestroyFence(dev, fences[i], nullptr);
  vkDestroyCommandPool(dev, pool, nullptr);
  vkDestroySwapchainKHR(dev, sc, nullptr);
  vkDestroyDevice(dev, nullptr);
  vkDestroySurfaceKHR(inst, surface, nullptr);
  vkDestroyInstance(inst, nullptr);
  glfwDestroyWindow(win);
  glfwTerminate();
  return 0;
}
