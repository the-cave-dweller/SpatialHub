/* wgc_probe.cpp — measures the Windows Graphics Capture source (src/windows/capture.h) on one window or monitor for a few
   seconds: frames a second delivered, the copy into the shared textures on the card (D3D11 timestamps), the jitter of the
   frames' stamps (SystemRelativeTime, or Desktop Duplication's LastPresentTime), how long after its stamp each frame reached
   the capture thread, and the Vulkan side: the shared textures and fence imported into a Vulkan device, each frame waited for
   on the fence and one texel read back, as the viewer will do it.

     spatialhub-wgc-probe --list
     spatialhub-wgc-probe --title "Raji" [--seconds 10]
     spatialhub-wgc-probe --window 0x1234AB | --monitor 1 | --foreground [--delay 3]
       [--backend auto|wgc|duplication] [--hdr auto|on|off] [--interval-us N] [--cursor] [--border] [--no-vulkan]

   Vulkan comes from vulkan-1.dll at run time (every Windows GPU driver ships it). Exit code 0 when frames came, 1 when
   none did, 2 for a usage error. */
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include "../../src/windows/capture.h"

#include <vulkan/vulkan_win32.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <string>
#include <utility>
#include <vector>

namespace {

/* ---- picking the target ---------------------------------------------------------------------------------------------- */

std::string narrow(const wchar_t *w) {
  char out[512] = {};
  WideCharToMultiByte(CP_UTF8, 0, w, -1, out, sizeof out - 1, nullptr, nullptr);
  return out;
}

bool listable(HWND w) {
  if (!IsWindowVisible(w) || GetWindow(w, GW_OWNER) || GetWindowTextLengthW(w) == 0) return false;
  return (GetWindowLongW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) == 0;
}

BOOL CALLBACK listWindow(HWND w, LPARAM) {
  if (!listable(w)) return TRUE;
  wchar_t title[256];
  GetWindowTextW(w, title, 256);
  DWORD pid = 0;
  GetWindowThreadProcessId(w, &pid);
  RECT r{};
  GetWindowRect(w, &r);
  std::printf("  window 0x%llx  pid %lu  %ldx%ld  %s\n", (unsigned long long)(uintptr_t)w, (unsigned long)pid, r.right - r.left,
              r.bottom - r.top, narrow(title).c_str());
  return TRUE;
}

std::vector<HMONITOR> g_monitors;
BOOL CALLBACK addMonitor(HMONITOR m, HDC, LPRECT, LPARAM) {
  g_monitors.push_back(m);
  return TRUE;
}

struct TitleSearch {
  std::wstring needle;
  HWND found = nullptr;
};

std::wstring lower(std::wstring s) {
  for (auto &c : s) c = (wchar_t)std::towlower(c);
  return s;
}

BOOL CALLBACK findTitle(HWND w, LPARAM p) {
  auto *s = reinterpret_cast<TitleSearch *>(p);
  if (!listable(w)) return TRUE;
  wchar_t title[256];
  GetWindowTextW(w, title, 256);
  if (lower(title).find(s->needle) == std::wstring::npos) return TRUE;
  s->found = w;
  return FALSE;
}

/* ---- Vulkan, loaded from vulkan-1.dll ------------------------------------------------------------------------------------ */

#define PROBE_VK_INSTANCE(X)                     \
  X(vkDestroyInstance)                           \
  X(vkEnumeratePhysicalDevices)                  \
  X(vkGetPhysicalDeviceProperties)               \
  X(vkGetPhysicalDeviceQueueFamilyProperties)    \
  X(vkGetPhysicalDeviceMemoryProperties)         \
  X(vkEnumerateDeviceExtensionProperties)        \
  X(vkCreateDevice)                              \
  X(vkGetDeviceProcAddr)
#define PROBE_VK_DEVICE(X)       \
  X(vkDestroyDevice)             \
  X(vkGetDeviceQueue)            \
  X(vkDeviceWaitIdle)            \
  X(vkCreateCommandPool)         \
  X(vkDestroyCommandPool)        \
  X(vkAllocateCommandBuffers)    \
  X(vkCreateFence)               \
  X(vkDestroyFence)              \
  X(vkResetFences)               \
  X(vkWaitForFences)             \
  X(vkCreateBuffer)              \
  X(vkDestroyBuffer)             \
  X(vkGetBufferMemoryRequirements) \
  X(vkAllocateMemory)            \
  X(vkFreeMemory)                \
  X(vkBindBufferMemory)          \
  X(vkMapMemory)                 \
  X(vkResetCommandBuffer)        \
  X(vkBeginCommandBuffer)        \
  X(vkEndCommandBuffer)          \
  X(vkCmdPipelineBarrier)        \
  X(vkCmdCopyImageToBuffer)      \
  X(vkQueueSubmit)

struct Vk {
  HMODULE module = nullptr;
  PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr = nullptr;
  PFN_vkCreateInstance vkCreateInstance = nullptr;
#define PROBE_DECLARE(f) PFN_##f f = nullptr;
  PROBE_VK_INSTANCE(PROBE_DECLARE)
  PROBE_VK_DEVICE(PROBE_DECLARE)
#undef PROBE_DECLARE
  VkInstance instance = VK_NULL_HANDLE;
  VkPhysicalDevice physical = VK_NULL_HANDLE;
  VkDevice device = VK_NULL_HANDLE;
  uint32_t family = 0;
  VkQueue queue = VK_NULL_HANDLE;
  VkCommandPool pool = VK_NULL_HANDLE;
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkFence done = VK_NULL_HANDLE;
  VkBuffer buffer = VK_NULL_HANDLE;
  VkDeviceMemory bufferMemory = VK_NULL_HANDLE;
  void *mapped = nullptr;
  std::string name;

  bool up() {
    module = LoadLibraryW(L"vulkan-1.dll");
    if (!module) return std::printf("vulkan: vulkan-1.dll not found\n"), false;
    vkGetInstanceProcAddr =
        reinterpret_cast<PFN_vkGetInstanceProcAddr>(reinterpret_cast<void *>(GetProcAddress(module, "vkGetInstanceProcAddr")));
    if (!vkGetInstanceProcAddr) return false;
    vkCreateInstance = reinterpret_cast<PFN_vkCreateInstance>(vkGetInstanceProcAddr(nullptr, "vkCreateInstance"));
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "spatialhub-wgc-probe", app.apiVersion = VK_API_VERSION_1_2;
    VkInstanceCreateInfo ic{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ic.pApplicationInfo = &app;
    if (!vkCreateInstance || vkCreateInstance(&ic, nullptr, &instance) != VK_SUCCESS)
      return std::printf("vulkan: no Vulkan 1.2 instance\n"), false;
#define PROBE_LOAD_I(f) f = reinterpret_cast<PFN_##f>(vkGetInstanceProcAddr(instance, #f));
    PROBE_VK_INSTANCE(PROBE_LOAD_I)
#undef PROBE_LOAD_I
    const char *exts[] = {VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME, VK_KHR_EXTERNAL_SEMAPHORE_WIN32_EXTENSION_NAME};
    uint32_t n = 0;
    vkEnumeratePhysicalDevices(instance, &n, nullptr);
    std::vector<VkPhysicalDevice> devs(n);
    vkEnumeratePhysicalDevices(instance, &n, devs.data());
    /* a discrete card with both extensions first, then any with them */
    for (int pass = 0; pass < 2 && !physical; pass++)
      for (VkPhysicalDevice d : devs) {
        VkPhysicalDeviceProperties p{};
        vkGetPhysicalDeviceProperties(d, &p);
        if (pass == 0 && p.deviceType != VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) continue;
        if (p.apiVersion < VK_API_VERSION_1_2) continue;
        uint32_t en = 0;
        vkEnumerateDeviceExtensionProperties(d, nullptr, &en, nullptr);
        std::vector<VkExtensionProperties> have(en);
        vkEnumerateDeviceExtensionProperties(d, nullptr, &en, have.data());
        int found = 0;
        for (const char *e : exts)
          for (auto &h : have)
            if (!std::strcmp(h.extensionName, e)) found++;
        if (found == 2) physical = d, name = p.deviceName;
      }
    if (!physical) return std::printf("vulkan: no card with the win32 external memory and semaphore extensions\n"), false;
    uint32_t qn = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &qn, nullptr);
    std::vector<VkQueueFamilyProperties> qf(qn);
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &qn, qf.data());
    family = UINT32_MAX;
    for (uint32_t i = 0; i < qn && family == UINT32_MAX; i++)
      if (qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) family = i;
    if (family == UINT32_MAX) return false;
    const float prio = 1.0f;
    VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    q.queueFamilyIndex = family, q.queueCount = 1, q.pQueuePriorities = &prio;
    VkPhysicalDeviceTimelineSemaphoreFeatures timeline{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES};
    timeline.timelineSemaphore = VK_TRUE;
    VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dc.pNext = &timeline, dc.queueCreateInfoCount = 1, dc.pQueueCreateInfos = &q;
    dc.enabledExtensionCount = 2, dc.ppEnabledExtensionNames = exts;
    if (vkCreateDevice(physical, &dc, nullptr, &device) != VK_SUCCESS) return std::printf("vulkan: could not make the device\n"), false;
#define PROBE_LOAD_D(f) f = reinterpret_cast<PFN_##f>(vkGetDeviceProcAddr(device, #f));
    PROBE_VK_DEVICE(PROBE_LOAD_D)
#undef PROBE_LOAD_D
    vkGetDeviceQueue(device, family, 0, &queue);
    VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pc.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, pc.queueFamilyIndex = family;
    VkFenceCreateInfo fc{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    VkBufferCreateInfo bc{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bc.size = 64, bc.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (vkCreateCommandPool(device, &pc, nullptr, &pool) != VK_SUCCESS || vkCreateFence(device, &fc, nullptr, &done) != VK_SUCCESS ||
        vkCreateBuffer(device, &bc, nullptr, &buffer) != VK_SUCCESS)
      return false;
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ca.commandPool = pool, ca.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, ca.commandBufferCount = 1;
    if (vkAllocateCommandBuffers(device, &ca, &cmd) != VK_SUCCESS) return false;
    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(device, buffer, &req);
    VkPhysicalDeviceMemoryProperties mp{};
    vkGetPhysicalDeviceMemoryProperties(physical, &mp);
    const VkMemoryPropertyFlags want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    uint32_t type = UINT32_MAX;
    for (uint32_t i = 0; i < mp.memoryTypeCount && type == UINT32_MAX; i++)
      if ((req.memoryTypeBits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) type = i;
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size, ai.memoryTypeIndex = type;
    if (type == UINT32_MAX || vkAllocateMemory(device, &ai, nullptr, &bufferMemory) != VK_SUCCESS ||
        vkBindBufferMemory(device, buffer, bufferMemory, 0) != VK_SUCCESS ||
        vkMapMemory(device, bufferMemory, 0, VK_WHOLE_SIZE, 0, &mapped) != VK_SUCCESS)
      return false;
    return true;
  }

  /* what the viewer does with a frame: wait on the shared fence, take the image from the external owner, read one texel at
     the centre, give the image back. Returns the milliseconds from submit to done, or a negative number */
  double roundTrip(const framesrc::Frame &f) {
    vkResetFences(device, 1, &done);
    vkResetCommandBuffer(cmd, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &bi);
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.image = f.image, b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    b.oldLayout = b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    if (f.acquireFromExternal) b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_EXTERNAL, b.dstQueueFamilyIndex = family;
    else b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.srcAccessMask = 0, b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageOffset = {(int32_t)(f.width / 2), (int32_t)(f.height / 2), 0};
    c.imageExtent = {1, 1, 1};
    vkCmdCopyImageToBuffer(cmd, f.image, VK_IMAGE_LAYOUT_GENERAL, buffer, 1, &c);
    if (f.acquireFromExternal) std::swap(b.srcQueueFamilyIndex, b.dstQueueFamilyIndex);
    b.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT, b.dstAccessMask = 0;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    vkEndCommandBuffer(cmd);
    VkTimelineSemaphoreSubmitInfo ts{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
    ts.waitSemaphoreValueCount = 1, ts.pWaitSemaphoreValues = &f.waitValue;
    const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    if (f.wait) si.pNext = &ts, si.waitSemaphoreCount = 1, si.pWaitSemaphores = &f.wait, si.pWaitDstStageMask = &stage;
    si.commandBufferCount = 1, si.pCommandBuffers = &cmd;
    LARGE_INTEGER t0, t1, fq;
    QueryPerformanceFrequency(&fq);
    QueryPerformanceCounter(&t0);
    if (vkQueueSubmit(queue, 1, &si, done) != VK_SUCCESS) return -1.0;
    if (vkWaitForFences(device, 1, &done, VK_TRUE, 1000000000ull) != VK_SUCCESS) return -2.0;
    QueryPerformanceCounter(&t1);
    return (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)fq.QuadPart;
  }

  void down() {
    if (device) {
      vkDeviceWaitIdle(device);
      if (buffer) vkDestroyBuffer(device, buffer, nullptr);
      if (bufferMemory) vkFreeMemory(device, bufferMemory, nullptr);
      if (done) vkDestroyFence(device, done, nullptr);
      if (pool) vkDestroyCommandPool(device, pool, nullptr);
      vkDestroyDevice(device, nullptr);
    }
    if (instance) vkDestroyInstance(instance, nullptr);
    device = VK_NULL_HANDLE, instance = VK_NULL_HANDLE;
  }
};

float half(uint16_t h) {
  const int e = (h >> 10) & 31, m = h & 1023;
  const float s = (h & 0x8000) ? -1.0f : 1.0f;
  if (e == 0) return s * std::ldexp((float)m, -24);
  if (e == 31) return m ? NAN : s * INFINITY;
  return s * std::ldexp((float)(m | 1024), e - 25);
}

std::string texel(const void *p, VkFormat f) {
  char out[96];
  if (f == VK_FORMAT_R16G16B16A16_SFLOAT) {
    const auto *h = static_cast<const uint16_t *>(p);
    std::snprintf(out, sizeof out, "rgba %.3f %.3f %.3f %.3f (linear)", half(h[0]), half(h[1]), half(h[2]), half(h[3]));
  } else if (f == VK_FORMAT_B8G8R8A8_UNORM) {
    const auto *b = static_cast<const uint8_t *>(p);
    std::snprintf(out, sizeof out, "rgba %u %u %u %u", b[2], b[1], b[0], b[3]);
  } else {
    const auto *b = static_cast<const uint8_t *>(p);
    std::snprintf(out, sizeof out, "bytes %02x %02x %02x %02x", b[0], b[1], b[2], b[3]);
  }
  return out;
}

void printSummary(const char *what, const wgc::Summary &s, const char *unit = "ms") {
  if (!s.count) return (void)std::printf("  %-26s none\n", what);
  std::printf("  %-26s median %.3f %s, mean %.3f, p99 %.3f, max %.3f (%zu)\n", what, s.median, unit, s.mean, s.p99, s.max, s.count);
}

/* takes every frame for `seconds`, as the viewer would, and prints what was measured. Returns the exit code */
int measure(wgc::WgcFrameSource &source, Vk &vk, double seconds) {
  std::vector<uint64_t> stamps;
  std::vector<double> lag, vkMs;
  uint64_t lastSeq = 0, imageless = 0, vkFailures = 0;
  std::string firstTexel, lastTexel;
  LARGE_INTEGER fq, t0, t;
  QueryPerformanceFrequency(&fq);
  QueryPerformanceCounter(&t0);
  for (;;) {
    QueryPerformanceCounter(&t);
    const double elapsed = (double)(t.QuadPart - t0.QuadPart) / (double)fq.QuadPart;
    if (elapsed >= seconds || !source.alive()) break;
    WaitForSingleObject(source.frameEvent(), 100);
    framesrc::Frame f;
    while (source.latest(lastSeq, f)) {
      lastSeq = f.timing.seq;
      if (f.timing.presentNs) {
        stamps.push_back(f.timing.presentNs);
        if (f.timing.arrivalNs > f.timing.presentNs) lag.push_back((double)(f.timing.arrivalNs - f.timing.presentNs) * 1e-6);
      }
      if (f.image && vk.device) {
        const double ms = vk.roundTrip(f);
        if (ms >= 0.0) {
          vkMs.push_back(ms);
          lastTexel = texel(vk.mapped, f.format);
          if (firstTexel.empty()) firstTexel = lastTexel;
        } else {
          vkFailures++;
        }
      } else {
        imageless++;
      }
      source.release(f);
    }
  }
  QueryPerformanceCounter(&t);
  const double elapsed = (double)(t.QuadPart - t0.QuadPart) / (double)fq.QuadPart;
  const wgc::Stats s = source.stats();
  const wgc::StampStats ss = wgc::stampStats(stamps);
  std::printf("\n%s for %.1f s: %ux%u, VkFormat %d%s\n", wgc::backendText(s.running), elapsed, s.width, s.height, (int)s.format,
              s.hdr ? " (FP16 scRGB, HDR)" : "");
  std::printf("  session: cursor %s, border %s, MinUpdateInterval %s\n", s.cursorOff ? "off" : "on", s.borderOff ? "off" : "on",
              s.minIntervalSet ? "lowered" : "the system's (60 frames a second at most)");
  std::printf("  frames: %llu arrived, %llu copied, %llu taken (%.1f a second), skipped %llu held + %llu idle, %llu generations\n",
              (unsigned long long)s.arrived, (unsigned long long)s.copied, (unsigned long long)s.taken,
              elapsed > 0 ? (double)s.taken / elapsed : 0.0, (unsigned long long)s.skippedHeld, (unsigned long long)s.skippedIdle,
              (unsigned long long)s.generations);
  if (s.copiesTimed)
    std::printf("  %-26s mean %.3f ms, p99 %.3f, max %.3f (last %llu of %llu timed)\n", "copy on the card", s.copyMeanMs, s.copyP99Ms,
                s.copyMaxMs, (unsigned long long)std::min<uint64_t>(s.copiesTimed, 256), (unsigned long long)s.copiesTimed);
  else
    std::printf("  %-26s not timed\n", "copy on the card");
  std::printf("  stamps: %.2f frames a second\n", ss.fps);
  printSummary("stamp interval", ss.interval);
  printSummary("stamp jitter", ss.jitter);
  printSummary("stamp to capture thread", wgc::summarize(lag));
  if (vk.device) {
    printSummary("vulkan wait + read", wgc::summarize(vkMs));
    std::printf("  vulkan: %llu frames without an image, %llu failed; centre texel first %s, last %s\n", (unsigned long long)imageless,
                (unsigned long long)vkFailures, firstTexel.empty() ? "-" : firstTexel.c_str(), lastTexel.empty() ? "-" : lastTexel.c_str());
  }
  std::printf("  %s\n", source.describe().c_str());
  return s.taken ? 0 : 1;
}

int usage() {
  std::fputs(
      "usage: spatialhub-wgc-probe --list\n"
      "       spatialhub-wgc-probe (--window 0xHWND | --title TEXT | --monitor N | --foreground [--delay S])\n"
      "              [--seconds N] [--backend auto|wgc|duplication] [--hdr auto|on|off] [--interval-us N]\n"
      "              [--cursor] [--border] [--no-vulkan]\n",
      stderr);
  return 2;
}

}  // namespace

int wmain(int argc, wchar_t **argv) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);   /* 1:1 sizes; Desktop Duplication needs it */
  wgc::Options opt;
  double seconds = 10.0, delay = 3.0;
  bool useVulkan = true, foreground = false, list = false;
  std::wstring title;
  int monitorIndex = -1;
  for (int i = 1; i < argc; i++) {
    const std::wstring a = argv[i];
    auto next = [&]() -> const wchar_t * { return i + 1 < argc ? argv[++i] : nullptr; };
    if (a == L"--list") list = true;
    else if (a == L"--window") {
      const wchar_t *v = next();
      if (!v) return usage();
      opt.window = reinterpret_cast<HWND>((uintptr_t)wcstoull(v, nullptr, 16));
    } else if (a == L"--title") {
      const wchar_t *v = next();
      if (!v) return usage();
      title = lower(v);
    } else if (a == L"--monitor") {
      const wchar_t *v = next();
      if (!v) return usage();
      monitorIndex = (int)wcstol(v, nullptr, 10);
    } else if (a == L"--foreground") foreground = true;
    else if (a == L"--delay") {
      const wchar_t *v = next();
      if (!v) return usage();
      delay = wcstod(v, nullptr);
    } else if (a == L"--seconds") {
      const wchar_t *v = next();
      if (!v) return usage();
      seconds = wcstod(v, nullptr);
    } else if (a == L"--backend") {
      const wchar_t *v = next();
      if (!v) return usage();
      const std::wstring b = v;
      opt.backend = b == L"wgc" ? wgc::Backend::Wgc : b == L"duplication" ? wgc::Backend::Duplication : wgc::Backend::Auto;
    } else if (a == L"--hdr") {
      const wchar_t *v = next();
      if (!v) return usage();
      const std::wstring h = v;
      opt.hdr = h == L"on" ? wgc::Hdr::On : h == L"off" ? wgc::Hdr::Off : wgc::Hdr::Auto;
    } else if (a == L"--interval-us") {
      const wchar_t *v = next();
      if (!v) return usage();
      opt.minUpdateIntervalUs = (uint32_t)wcstoul(v, nullptr, 10);
    } else if (a == L"--cursor") opt.cursor = true;
    else if (a == L"--border") opt.border = true;
    else if (a == L"--no-vulkan") useVulkan = false;
    else return usage();
  }
  EnumDisplayMonitors(nullptr, nullptr, addMonitor, 0);
  if (list) {
    std::printf("windows graphics capture: %s\n", wgc::supported() ? "supported" : "not supported");
    for (size_t i = 0; i < g_monitors.size(); i++) {
      MONITORINFOEXW mi{};
      mi.cbSize = sizeof mi;
      GetMonitorInfoW(g_monitors[i], &mi);
      std::printf("  monitor %zu  %s  %ldx%ld at %ld,%ld\n", i, narrow(mi.szDevice).c_str(), mi.rcMonitor.right - mi.rcMonitor.left,
                  mi.rcMonitor.bottom - mi.rcMonitor.top, mi.rcMonitor.left, mi.rcMonitor.top);
    }
    EnumWindows(listWindow, 0);
    return 0;
  }
  if (!title.empty()) {
    TitleSearch s;
    s.needle = title;
    EnumWindows(findTitle, reinterpret_cast<LPARAM>(&s));
    if (!s.found) return std::fprintf(stderr, "no visible window has that in its title (try --list)\n"), 1;
    opt.window = s.found;
  }
  if (foreground) {
    std::printf("bring the window to capture to the front: %.0f s\n", delay);
    Sleep((DWORD)(delay * 1000.0));
    opt.window = GetForegroundWindow();
  }
  if (monitorIndex >= 0) {
    if ((size_t)monitorIndex >= g_monitors.size()) return std::fprintf(stderr, "there is no monitor %d (try --list)\n", monitorIndex), 1;
    opt.monitor = g_monitors[(size_t)monitorIndex];
  }
  if (!opt.window && !opt.monitor) return usage();
  if (opt.window && !IsWindow(opt.window)) return std::fprintf(stderr, "0x%llx is not a window\n", (unsigned long long)(uintptr_t)opt.window), 1;
  if (opt.window) {
    wchar_t t[256] = {};
    GetWindowTextW(opt.window, t, 256);
    std::printf("target: window 0x%llx \"%s\"%s\n", (unsigned long long)(uintptr_t)opt.window, narrow(t).c_str(),
                wgc::exclusiveFullscreen(opt.window) ? " (exclusive fullscreen)" : "");
  } else {
    std::printf("target: monitor %d\n", monitorIndex);
  }

  Vk vk;
  wgc::VulkanDevice dev;
  if (useVulkan) {
    if (vk.up()) {
      dev.instance = vk.instance, dev.physical = vk.physical, dev.device = vk.device, dev.getInstanceProcAddr = vk.vkGetInstanceProcAddr;
      std::printf("vulkan: %s\n", vk.name.c_str());
    } else {
      std::printf("vulkan: not available, measuring the capture alone\n");
      vk.down();
    }
  }

  int exitCode = 1;
  {
    wgc::WgcFrameSource source(dev, opt);
    if (!source.start()) std::fprintf(stderr, "the capture did not start: %s\n", source.error().c_str());
    else exitCode = measure(source, vk, seconds);
  }
  vk.down();
  return exitCode;
}
