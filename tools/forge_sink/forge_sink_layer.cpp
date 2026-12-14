/* forge_sink_layer.cpp — bench probe: can a layer of ours receive Neural Forge's finished frame on the second GPU?

   The question (Rodolfo, 13 Dec 2026): with the game on the 4090 and the monitor on the 5080, Neural Forge 4.7 already runs its
   network on the 5080, but its "second GPU shows the frame" mode fell back to returning each frame to the 4090 one frame late,
   because the game's window was not presentable from the 5080. The viewer lives on the 5080 too. Can the finished frame be
   taken on the 5080 itself, with no return trip?

   How Forge makes its 5080 side (crates/layer/src/preupscale/offload.rs, gpu2_present.rs, device.rs at 4.7.0): the device is
   made through the loader's layer-create-device callback, so it goes through the layers BELOW Forge only; the surface queries
   and the swapchain calls of that device are the next layer's. This probe is an explicit layer, enabled with
   VK_INSTANCE_LAYERS, which the loader puts below every implicit layer (Forge, SpatialHub's own). On the GPU named by
   FORGE_SINK_GPU (vendor:device, hex):
     - vkGetPhysicalDeviceSurfaceSupportKHR answers VK_TRUE for a graphics family, and the capability, format and present-mode
       queries are answered by the GPU that really presents the surface;
     - vkCreateSwapchainKHR makes a swapchain of the probe's own (plain images, shared by every queue family): nothing goes to
       the window;
     - vkAcquireNextImageKHR hands out an image whose readback ended and signals the caller's semaphore and fence from a queue
       of the probe's own;
     - vkQueuePresentKHR copies the finished image (Forge's edit already in it) into host memory, and a worker logs its arrival
       time and colour statistics; FORGE_SINK_DUMP=DIR writes frame 120 as a PPM.
   With FORGE_SINK_WATCH=1 the real swapchains of the other GPUs are read back too at each present (TRANSFER_SRC added to
   them): what the game's GPU shows in Forge's round trip, for the comparison. The producer frame_code_producer.cpp writes its
   frame number in blocks, decoded here as `code N`.
   With FORGE_SINK_EXPORT=1 the readback is replaced by an exportable image on the same GPU (VK_KHR_external_memory_fd, opaque
   fd), handed to a consumer process over a Unix socket (FORGE_SINK_SOCKET): what the viewer would do.

   Bench only: it is never installed, and nothing of SpatialHub loads it. */
#include <vulkan/vk_layer.h>
#include <vulkan/vulkan.h>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <time.h>
#include <unordered_map>
#include <vector>

#define EXPORT extern "C" __attribute__((visibility("default")))

namespace {

uint64_t nowNs() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

std::mutex g_logMx;
FILE *logFile() {
  static FILE *f = [] {
    const char *p = std::getenv("FORGE_SINK_LOG");
    FILE *o = p && *p ? std::fopen(p, "a") : nullptr;
    return o ? o : stderr;
  }();
  return f;
}
void note(const char *fmt, ...) {
  std::lock_guard<std::mutex> g(g_logMx);
  FILE *f = logFile();
  std::fprintf(f, "[forge-sink] %.3f ", nowNs() / 1e9);
  va_list ap;
  va_start(ap, fmt);
  std::vfprintf(f, fmt, ap);
  va_end(ap);
  std::fputc('\n', f);
  std::fflush(f);
}

void *key(const void *dispatchable) { return *(void *const *)dispatchable; }

bool parseTarget(uint32_t &vendor, uint32_t &device) {
  const char *e = std::getenv("FORGE_SINK_GPU");
  return e && std::sscanf(e, "%x:%x", &vendor, &device) == 2;
}

/* ------------------------------------------------------------------------------------------------------------------ */
struct Inst {
  VkInstance handle = VK_NULL_HANDLE;
  PFN_vkGetInstanceProcAddr gipa = nullptr;
  PFN_vkDestroyInstance destroy = nullptr;
  PFN_vkEnumeratePhysicalDevices enumerate = nullptr;
  PFN_vkGetPhysicalDeviceProperties props = nullptr;
  PFN_vkGetPhysicalDeviceMemoryProperties memProps = nullptr;
  PFN_vkGetPhysicalDeviceQueueFamilyProperties families = nullptr;
  PFN_vkGetPhysicalDeviceSurfaceSupportKHR support = nullptr;
  PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR caps = nullptr;
  PFN_vkGetPhysicalDeviceSurfaceFormatsKHR formats = nullptr;
  PFN_vkGetPhysicalDeviceSurfacePresentModesKHR modes = nullptr;
  PFN_vkGetPhysicalDeviceSurfaceCapabilities2KHR caps2 = nullptr;
  PFN_vkGetPhysicalDeviceSurfaceFormats2KHR formats2 = nullptr;
  uint32_t vendor = 0, device = 0;
  bool haveTarget = false;
};

std::mutex g_mx;
std::unordered_map<void *, std::shared_ptr<Inst>> g_inst;   // by dispatch key: the instance and its physical devices

std::shared_ptr<Inst> instOf(const void *h) {
  std::lock_guard<std::mutex> g(g_mx);
  auto it = g_inst.find(key(h));
  return it == g_inst.end() ? nullptr : it->second;
}

bool isTarget(const Inst &in, VkPhysicalDevice pd) {
  if (!in.haveTarget) return false;
  VkPhysicalDeviceProperties p{};
  in.props(pd, &p);
  return p.vendorID == in.vendor && p.deviceID == in.device;
}

/* The GPU that really presents `surface`: the first other one the driver says yes for */
VkPhysicalDevice presenterOf(const Inst &in, VkSurfaceKHR surface) {
  uint32_t n = 0;
  in.enumerate(in.handle, &n, nullptr);
  std::vector<VkPhysicalDevice> all(n);
  in.enumerate(in.handle, &n, all.data());
  for (VkPhysicalDevice pd : all) {
    if (isTarget(in, pd)) continue;
    uint32_t fc = 0;
    in.families(pd, &fc, nullptr);
    for (uint32_t f = 0; f < fc; ++f) {
      VkBool32 ok = VK_FALSE;
      if (in.support(pd, f, surface, &ok) == VK_SUCCESS && ok) return pd;
    }
  }
  return VK_NULL_HANDLE;
}

/* ------------------------------------------------------------------------------------------------------------------ */
struct Dev;

struct Image {
  VkImage image = VK_NULL_HANDLE;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  VkBuffer buffer = VK_NULL_HANDLE;            // readback
  VkDeviceMemory bufferMemory = VK_NULL_HANDLE;
  void *mapped = nullptr;
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkFence done = VK_NULL_HANDLE;
  enum State { Free, Acquired, Copying } state = Free;
  uint64_t presentedAt = 0;
  uint64_t frame = 0;
  int exportFd = -1;
  VkSemaphore copied = VK_NULL_HANDLE;   // watched swapchains: the copy's end, which the real present waits for
  uint32_t family = UINT32_MAX;          // the family `cmd` was allocated for
};

struct Swap {
  Dev *dev = nullptr;
  bool watched = false;                  // a real swapchain of another GPU, read back at each present
  VkSwapchainKHR real = VK_NULL_HANDLE;
  VkFormat format = VK_FORMAT_UNDEFINED;
  VkExtent2D extent{};
  std::vector<Image> images;
  uint32_t next = 0;
  uint64_t presents = 0;
  std::mutex mx;
  std::condition_variable freed;
};

struct Dev {
  VkDevice handle = VK_NULL_HANDLE;
  VkPhysicalDevice physical = VK_NULL_HANDLE;
  std::shared_ptr<Inst> inst;
  bool target = false;
  PFN_vkGetDeviceProcAddr gdpa = nullptr;
  PFN_vkSetDeviceLoaderData setLoaderData = nullptr;
  VkPhysicalDeviceMemoryProperties mem{};
  uint32_t familyCount = 0;
  uint32_t ownFamily = 0, ownIndex = 0;
  VkQueue ownQueue = VK_NULL_HANDLE;
  std::mutex ownMx;
  VkCommandPool pool = VK_NULL_HANDLE;
  bool exportFd = false;
  std::mutex queueMx;
  std::unordered_map<VkQueue, uint32_t> queueFamily;
  std::unordered_map<uint32_t, VkCommandPool> pools;   // watched presents, by the present queue's family

#define F(name) PFN_##name name = nullptr
  F(vkDestroyDevice);
  F(vkGetDeviceQueue);
  F(vkCreateImage);
  F(vkDestroyImage);
  F(vkGetImageMemoryRequirements);
  F(vkAllocateMemory);
  F(vkFreeMemory);
  F(vkBindImageMemory);
  F(vkCreateBuffer);
  F(vkDestroyBuffer);
  F(vkGetBufferMemoryRequirements);
  F(vkBindBufferMemory);
  F(vkMapMemory);
  F(vkCreateCommandPool);
  F(vkDestroyCommandPool);
  F(vkAllocateCommandBuffers);
  F(vkBeginCommandBuffer);
  F(vkEndCommandBuffer);
  F(vkResetCommandBuffer);
  F(vkCmdPipelineBarrier);
  F(vkCmdCopyImageToBuffer);
  F(vkQueueSubmit);
  F(vkCreateFence);
  F(vkDestroyFence);
  F(vkWaitForFences);
  F(vkResetFences);
  F(vkQueueWaitIdle);
  F(vkGetMemoryFdKHR);
  F(vkQueuePresentKHR);
  F(vkDestroySwapchainKHR);
  F(vkGetSwapchainImagesKHR);
  F(vkAcquireNextImageKHR);
  F(vkCreateSwapchainKHR);
  F(vkSetHdrMetadataEXT);
  F(vkCreateSemaphore);
  F(vkDestroySemaphore);
  F(vkGetDeviceQueue2);
#undef F
};

std::unordered_map<void *, std::shared_ptr<Dev>> g_dev;           // by dispatch key: the device and its queues
std::unordered_map<uint64_t, std::shared_ptr<Swap>> g_swap;       // the probe's swapchain handles
std::unordered_map<uint64_t, std::shared_ptr<Swap>> g_watch;      // real swapchains of other GPUs, read back (FORGE_SINK_WATCH)

bool watchOn() {
  static const bool k = [] {
    const char *e = std::getenv("FORGE_SINK_WATCH");
    return e && std::strcmp(e, "1") == 0;
  }();
  return k;
}

std::shared_ptr<Dev> devOf(const void *h) {
  std::lock_guard<std::mutex> g(g_mx);
  auto it = g_dev.find(key(h));
  return it == g_dev.end() ? nullptr : it->second;
}
std::shared_ptr<Swap> swapOf(VkSwapchainKHR s) {
  std::lock_guard<std::mutex> g(g_mx);
  auto it = g_swap.find((uint64_t)s);
  return it == g_swap.end() ? nullptr : it->second;
}
std::shared_ptr<Swap> watchOf(VkSwapchainKHR s) {
  std::lock_guard<std::mutex> g(g_mx);
  auto it = g_watch.find((uint64_t)s);
  return it == g_watch.end() ? nullptr : it->second;
}

int memoryType(const Dev &d, uint32_t bits, VkMemoryPropertyFlags want) {
  for (uint32_t i = 0; i < d.mem.memoryTypeCount; ++i)
    if ((bits & (1u << i)) && (d.mem.memoryTypes[i].propertyFlags & want) == want) return (int)i;
  return -1;
}

/* ---- the consumer side of FORGE_SINK_EXPORT: one connection, fds passed with SCM_RIGHTS ---- */
struct Exporter {
  int sock = -1;
  bool tried = false;
  bool connect() {
    if (sock >= 0) return true;
    if (tried) return false;
    tried = true;
    const char *path = std::getenv("FORGE_SINK_SOCKET");
    if (!path || !*path) return false;
    sock = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    std::snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
    if (sock < 0 || ::connect(sock, (sockaddr *)&a, sizeof a) != 0) {
      note("export: no consumer on %s", path);
      if (sock >= 0) ::close(sock);
      sock = -1;
      return false;
    }
    note("export: connected to the consumer on %s", path);
    return true;
  }
  /* kind 1: an image (fd, its allocation size), kind 2: a frame ready in image `index` */
  void send(uint32_t kind, uint64_t index, uint64_t a, uint64_t b, uint64_t c, int fd) {
    if (!connect()) return;
    uint64_t msg[5] = {kind, index, a, b, c};
    iovec iov{msg, sizeof msg};
    msghdr m{};
    m.msg_iov = &iov;
    m.msg_iovlen = 1;
    alignas(cmsghdr) char ctl[CMSG_SPACE(sizeof(int))] = {};
    if (fd >= 0) {
      m.msg_control = ctl;
      m.msg_controllen = sizeof ctl;
      cmsghdr *c0 = CMSG_FIRSTHDR(&m);
      c0->cmsg_level = SOL_SOCKET;
      c0->cmsg_type = SCM_RIGHTS;
      c0->cmsg_len = CMSG_LEN(sizeof(int));
      std::memcpy(CMSG_DATA(c0), &fd, sizeof(int));
    }
    if (::sendmsg(sock, &m, MSG_NOSIGNAL) < 0) {
      note("export: the consumer went away");
      ::close(sock);
      sock = -1;
    }
  }
  /* the consumer's answer that it finished with the image (at most 200 ms) */
  bool ack() {
    if (sock < 0) return false;
    timeval tv{0, 200000};
    ::setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    uint64_t v = 0;
    return ::recv(sock, &v, sizeof v, 0) == (ssize_t)sizeof v;
  }
} g_export;

/* ---- the worker: waits for each readback, logs it, frees the image ---- */
struct Job {
  std::shared_ptr<Swap> swap;
  uint32_t index;
};
std::mutex g_jobMx;
std::condition_variable g_jobCv;
std::deque<Job> g_jobs;
std::once_flag g_workerOnce;

/* frame_code_producer's number: 24 blocks of 32 x 32 at the top left, white = 1; -1 when the blocks are not there */
long decode(const Swap &s, const uint8_t *p, bool bgr) {
  if (s.extent.width < 24 * 32 || s.extent.height < 32) return -1;
  int v[24], lo = 255, hi = 0;
  for (int b = 0; b < 24; ++b) {
    const uint8_t *t = p + ((size_t)16 * s.extent.width + b * 32 + 16) * 4;
    v[b] = (t[0] + t[1] + t[2]) / 3;
    lo = std::min(lo, v[b]), hi = std::max(hi, v[b]);
  }
  (void)bgr;
  if (hi - lo < 60) return -1;
  long code = 0;
  for (int b = 0; b < 24; ++b)
    if (v[b] > (lo + hi) / 2) code |= 1l << b;
  return code;
}

void stats(Swap &s, Image &im) {
  const bool bgr = s.format == VK_FORMAT_B8G8R8A8_UNORM || s.format == VK_FORMAT_B8G8R8A8_SRGB;
  const uint8_t *p = (const uint8_t *)im.mapped;
  double sum[3] = {0, 0, 0};
  uint64_t hash = 1469598103934665603ull;
  int n = 0;
  for (uint32_t y = s.extent.height / 72; y < s.extent.height; y += s.extent.height / 36 + 1)
    for (uint32_t x = s.extent.width / 128; x < s.extent.width; x += s.extent.width / 64 + 1) {
      const uint8_t *t = p + ((size_t)y * s.extent.width + x) * 4;
      const int r = bgr ? t[2] : t[0], g = t[1], b = bgr ? t[0] : t[2];
      sum[0] += r, sum[1] += g, sum[2] += b, ++n;
      hash = (hash ^ (uint64_t)(r | g << 8 | b << 16)) * 1099511628211ull;
    }
  /* the picture below the code row: constant in frame_code_producer, so any change there is the network's */
  uint64_t body = 1469598103934665603ull;
  for (uint32_t y = 40; y < s.extent.height; y += 17)
    for (uint32_t x = 3; x < s.extent.width; x += 13) {
      const uint8_t *q = p + ((size_t)y * s.extent.width + x) * 4;
      body = (body ^ (uint64_t)(q[0] | q[1] << 8 | q[2] << 16)) * 1099511628211ull;
    }
  const uint64_t t = nowNs();
  note("%s body %016llx frame %llu image %u presented %.6f readback %.3f ms code %ld mean %.2f %.2f %.2f hash %016llx", s.watched ? "watched" : "sink",
       (unsigned long long)body, (unsigned long long)im.frame, (unsigned)(&im - s.images.data()), im.presentedAt / 1e9, (t - im.presentedAt) / 1e6,
       decode(s, p, bgr), sum[0] / n, sum[1] / n, sum[2] / n, (unsigned long long)hash);
  static const char *dump = std::getenv("FORGE_SINK_DUMP");
  static const uint64_t dumpFrame = std::getenv("FORGE_SINK_DUMP_FRAME") ? std::strtoull(std::getenv("FORGE_SINK_DUMP_FRAME"), nullptr, 10) : 120;
  if (dump && *dump && im.frame == dumpFrame) {
    const std::string path = std::string(dump) + (s.watched ? "/watched-frame" : "/frame") + std::to_string(dumpFrame) + ".ppm";
    if (FILE *f = std::fopen(path.c_str(), "wb")) {
      std::fprintf(f, "P6\n%u %u\n255\n", s.extent.width, s.extent.height);
      for (size_t i = 0; i < (size_t)s.extent.width * s.extent.height; ++i) {
        const uint8_t *q = p + i * 4;
        const uint8_t rgb[3] = {bgr ? q[2] : q[0], q[1], bgr ? q[0] : q[2]};
        std::fwrite(rgb, 1, 3, f);
      }
      std::fclose(f);
      note("wrote %s", path.c_str());
    }
  }
}

void worker() {
  for (;;) {
    Job j;
    {
      std::unique_lock<std::mutex> g(g_jobMx);
      g_jobCv.wait(g, [] { return !g_jobs.empty(); });
      j = g_jobs.front();
      g_jobs.pop_front();
    }
    Swap &s = *j.swap;
    Image &im = s.images[j.index];
    Dev &d = *s.dev;
    d.vkWaitForFences(d.handle, 1, &im.done, VK_TRUE, UINT64_MAX);
    if (s.watched) {
      stats(s, im);
      continue;
    }
    if (d.exportFd) {
      const uint64_t t = nowNs();
      g_export.send(2, j.index, im.frame, im.presentedAt, t, -1);
      const bool answered = g_export.ack();
      note("export frame %llu image %u presented %.6f handed over %.3f ms, consumer %s after %.3f ms", (unsigned long long)im.frame, j.index,
           im.presentedAt / 1e9, (t - im.presentedAt) / 1e6, answered ? "done" : "silent", (nowNs() - t) / 1e6);
    } else {
      stats(s, im);
    }
    {
      std::lock_guard<std::mutex> g(s.mx);
      im.state = Image::Free;
    }
    s.freed.notify_all();
  }
}

void queueJob(std::shared_ptr<Swap> s, uint32_t index) {
  std::call_once(g_workerOnce, [] { std::thread(worker).detach(); });
  {
    std::lock_guard<std::mutex> g(g_jobMx);
    g_jobs.push_back({std::move(s), index});
  }
  g_jobCv.notify_one();
}

/* ------------------------------------------------------------------------------------------------------------------ */
/* instance */

VKAPI_ATTR VkResult VKAPI_CALL CreateInstance(const VkInstanceCreateInfo *ci, const VkAllocationCallbacks *a, VkInstance *out) {
  auto *link = (VkLayerInstanceCreateInfo *)ci->pNext;
  while (link && !(link->sType == VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO && link->function == VK_LAYER_LINK_INFO))
    link = (VkLayerInstanceCreateInfo *)link->pNext;
  if (!link) return VK_ERROR_INITIALIZATION_FAILED;
  PFN_vkGetInstanceProcAddr gipa = link->u.pLayerInfo->pfnNextGetInstanceProcAddr;
  link->u.pLayerInfo = link->u.pLayerInfo->pNext;
  auto create = (PFN_vkCreateInstance)gipa(VK_NULL_HANDLE, "vkCreateInstance");
  const VkResult r = create(ci, a, out);
  if (r != VK_SUCCESS) return r;
  auto in = std::make_shared<Inst>();
  in->handle = *out;
  in->gipa = gipa;
#define L(member, name) in->member = (decltype(in->member))gipa(*out, name)
  L(destroy, "vkDestroyInstance");
  L(enumerate, "vkEnumeratePhysicalDevices");
  L(props, "vkGetPhysicalDeviceProperties");
  L(memProps, "vkGetPhysicalDeviceMemoryProperties");
  L(families, "vkGetPhysicalDeviceQueueFamilyProperties");
  L(support, "vkGetPhysicalDeviceSurfaceSupportKHR");
  L(caps, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
  L(formats, "vkGetPhysicalDeviceSurfaceFormatsKHR");
  L(modes, "vkGetPhysicalDeviceSurfacePresentModesKHR");
  L(caps2, "vkGetPhysicalDeviceSurfaceCapabilities2KHR");
  L(formats2, "vkGetPhysicalDeviceSurfaceFormats2KHR");
#undef L
  in->haveTarget = parseTarget(in->vendor, in->device);
  {
    std::lock_guard<std::mutex> g(g_mx);
    g_inst[key(*out)] = in;
  }
  note("instance %p (target GPU %04x:%04x)", (void *)*out, in->vendor, in->device);
  return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL DestroyInstance(VkInstance i, const VkAllocationCallbacks *a) {
  auto in = instOf(i);
  if (!in) return;
  in->destroy(i, a);
  std::lock_guard<std::mutex> g(g_mx);
  g_inst.erase(key(i));
}

VKAPI_ATTR VkResult VKAPI_CALL GetSurfaceSupport(VkPhysicalDevice pd, uint32_t family, VkSurfaceKHR surface, VkBool32 *out) {
  auto in = instOf(pd);
  if (!in) return VK_ERROR_INITIALIZATION_FAILED;
  if (isTarget(*in, pd)) {
    uint32_t n = 0;
    in->families(pd, &n, nullptr);
    std::vector<VkQueueFamilyProperties> f(n);
    in->families(pd, &n, f.data());
    *out = family < n && (f[family].queueFlags & VK_QUEUE_GRAPHICS_BIT) ? VK_TRUE : VK_FALSE;
    static std::atomic<bool> said{false};
    if (!said.exchange(true)) note("surface support on the target GPU, family %u: answered %s (the probe takes its frames)", family, *out ? "yes" : "no");
    return VK_SUCCESS;
  }
  return in->support(pd, family, surface, out);
}

VKAPI_ATTR VkResult VKAPI_CALL GetSurfaceCaps(VkPhysicalDevice pd, VkSurfaceKHR s, VkSurfaceCapabilitiesKHR *out) {
  auto in = instOf(pd);
  if (!in) return VK_ERROR_INITIALIZATION_FAILED;
  if (isTarget(*in, pd)) {
    VkPhysicalDevice real = presenterOf(*in, s);
    if (real) pd = real;
  }
  return in->caps(pd, s, out);
}

VKAPI_ATTR VkResult VKAPI_CALL GetSurfaceFormats(VkPhysicalDevice pd, VkSurfaceKHR s, uint32_t *n, VkSurfaceFormatKHR *out) {
  auto in = instOf(pd);
  if (!in) return VK_ERROR_INITIALIZATION_FAILED;
  if (isTarget(*in, pd)) {
    VkPhysicalDevice real = presenterOf(*in, s);
    if (real) pd = real;
  }
  return in->formats(pd, s, n, out);
}

VKAPI_ATTR VkResult VKAPI_CALL GetSurfaceModes(VkPhysicalDevice pd, VkSurfaceKHR s, uint32_t *n, VkPresentModeKHR *out) {
  auto in = instOf(pd);
  if (!in) return VK_ERROR_INITIALIZATION_FAILED;
  if (isTarget(*in, pd)) {
    VkPhysicalDevice real = presenterOf(*in, s);
    if (real) pd = real;
  }
  return in->modes(pd, s, n, out);
}

VKAPI_ATTR VkResult VKAPI_CALL GetSurfaceCaps2(VkPhysicalDevice pd, const VkPhysicalDeviceSurfaceInfo2KHR *info, VkSurfaceCapabilities2KHR *out) {
  auto in = instOf(pd);
  if (!in || !in->caps2) return VK_ERROR_INITIALIZATION_FAILED;
  if (isTarget(*in, pd)) {
    VkPhysicalDevice real = presenterOf(*in, info->surface);
    if (real) pd = real;
  }
  return in->caps2(pd, info, out);
}

VKAPI_ATTR VkResult VKAPI_CALL GetSurfaceFormats2(VkPhysicalDevice pd, const VkPhysicalDeviceSurfaceInfo2KHR *info, uint32_t *n,
                                                  VkSurfaceFormat2KHR *out) {
  auto in = instOf(pd);
  if (!in || !in->formats2) return VK_ERROR_INITIALIZATION_FAILED;
  if (isTarget(*in, pd)) {
    VkPhysicalDevice real = presenterOf(*in, info->surface);
    if (real) pd = real;
  }
  return in->formats2(pd, info, n, out);
}

/* ------------------------------------------------------------------------------------------------------------------ */
/* device */

VKAPI_ATTR VkResult VKAPI_CALL CreateDevice(VkPhysicalDevice pd, const VkDeviceCreateInfo *ci, const VkAllocationCallbacks *a, VkDevice *out) {
  auto in = instOf(pd);
  auto *link = (VkLayerDeviceCreateInfo *)ci->pNext;
  while (link && !(link->sType == VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO && link->function == VK_LAYER_LINK_INFO))
    link = (VkLayerDeviceCreateInfo *)link->pNext;
  auto *cb = (VkLayerDeviceCreateInfo *)ci->pNext;
  while (cb && !(cb->sType == VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO && cb->function == VK_LOADER_DATA_CALLBACK))
    cb = (VkLayerDeviceCreateInfo *)cb->pNext;
  if (!in || !link) return VK_ERROR_INITIALIZATION_FAILED;
  PFN_vkGetInstanceProcAddr gipa = link->u.pLayerInfo->pfnNextGetInstanceProcAddr;
  PFN_vkGetDeviceProcAddr gdpa = link->u.pLayerInfo->pfnNextGetDeviceProcAddr;
  link->u.pLayerInfo = link->u.pLayerInfo->pNext;
  auto create = (PFN_vkCreateDevice)gipa(in->handle, "vkCreateDevice");

  auto d = std::make_shared<Dev>();
  d->inst = in;
  d->physical = pd;
  d->target = isTarget(*in, pd);
  d->setLoaderData = cb ? cb->u.pfnSetDeviceLoaderData : nullptr;
  in->memProps(pd, &d->mem);
  in->families(pd, &d->familyCount, nullptr);
  std::vector<VkQueueFamilyProperties> fam(d->familyCount);
  in->families(pd, &d->familyCount, fam.data());

  /* the target's device gets one queue more, the probe's own, in a graphics family */
  VkDeviceCreateInfo mine = *ci;
  std::vector<VkDeviceQueueCreateInfo> queues(ci->pQueueCreateInfos, ci->pQueueCreateInfos + ci->queueCreateInfoCount);
  std::vector<std::vector<float>> priorities;
  std::vector<const char *> exts(ci->ppEnabledExtensionNames, ci->ppEnabledExtensionNames + ci->enabledExtensionCount);
  if (d->target) {
    uint32_t g = UINT32_MAX;
    for (uint32_t f = 0; f < d->familyCount; ++f)
      if (fam[f].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
        g = f;
        break;
      }
    bool added = false;
    priorities.reserve(queues.size() + 1);
    for (auto &q : queues) {
      priorities.emplace_back(q.pQueuePriorities, q.pQueuePriorities + q.queueCount);
      if (!added && q.queueFamilyIndex == g && q.queueCount < fam[g].queueCount) {
        d->ownFamily = g, d->ownIndex = q.queueCount;
        priorities.back().push_back(1.0f);
        q.queueCount += 1;
        added = true;
      }
      q.pQueuePriorities = priorities.back().data();
    }
    if (!added && g != UINT32_MAX) {
      priorities.push_back({1.0f});
      VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
      q.queueFamilyIndex = g;
      q.queueCount = 1;
      q.pQueuePriorities = priorities.back().data();
      queues.push_back(q);
      d->ownFamily = g, d->ownIndex = 0;
      added = true;
    }
    mine.queueCreateInfoCount = (uint32_t)queues.size();
    mine.pQueueCreateInfos = queues.data();
    if (std::getenv("FORGE_SINK_EXPORT") && std::strcmp(std::getenv("FORGE_SINK_EXPORT"), "1") == 0) {
      bool has = false;
      for (const char *e : exts) has |= std::strcmp(e, VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME) == 0;
      if (!has) exts.push_back(VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME);
      d->exportFd = true;
    }
    mine.enabledExtensionCount = (uint32_t)exts.size();
    mine.ppEnabledExtensionNames = exts.data();
  }
  const VkResult r = create(pd, &mine, a, out);
  if (r != VK_SUCCESS) {
    note("vkCreateDevice failed (%d)%s", r, d->target ? " on the target GPU" : "");
    return r;
  }
  d->handle = *out;
  d->gdpa = gdpa;
#define L(name) d->name = (PFN_##name)gdpa(*out, #name)
  L(vkDestroyDevice);
  L(vkGetDeviceQueue);
  L(vkCreateImage);
  L(vkDestroyImage);
  L(vkGetImageMemoryRequirements);
  L(vkAllocateMemory);
  L(vkFreeMemory);
  L(vkBindImageMemory);
  L(vkCreateBuffer);
  L(vkDestroyBuffer);
  L(vkGetBufferMemoryRequirements);
  L(vkBindBufferMemory);
  L(vkMapMemory);
  L(vkCreateCommandPool);
  L(vkDestroyCommandPool);
  L(vkAllocateCommandBuffers);
  L(vkBeginCommandBuffer);
  L(vkEndCommandBuffer);
  L(vkResetCommandBuffer);
  L(vkCmdPipelineBarrier);
  L(vkCmdCopyImageToBuffer);
  L(vkQueueSubmit);
  L(vkCreateFence);
  L(vkDestroyFence);
  L(vkWaitForFences);
  L(vkResetFences);
  L(vkQueueWaitIdle);
  L(vkGetMemoryFdKHR);
  L(vkQueuePresentKHR);
  L(vkDestroySwapchainKHR);
  L(vkGetSwapchainImagesKHR);
  L(vkAcquireNextImageKHR);
  L(vkCreateSwapchainKHR);
  L(vkSetHdrMetadataEXT);
  L(vkCreateSemaphore);
  L(vkDestroySemaphore);
  L(vkGetDeviceQueue2);
#undef L
  if (d->target) {
    d->vkGetDeviceQueue(*out, d->ownFamily, d->ownIndex, &d->ownQueue);
    if (d->setLoaderData) d->setLoaderData(*out, d->ownQueue);
    VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pci.queueFamilyIndex = d->ownFamily;
    d->vkCreateCommandPool(*out, &pci, nullptr, &d->pool);
    VkPhysicalDeviceProperties p{};
    in->props(pd, &p);
    note("device %p on the target GPU %s: own queue %u of family %u%s", (void *)*out, p.deviceName, d->ownIndex, d->ownFamily,
         d->exportFd ? ", images exported as opaque fds" : "");
  }
  std::lock_guard<std::mutex> g(g_mx);
  g_dev[key(*out)] = d;
  return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL DestroyDevice(VkDevice dev, const VkAllocationCallbacks *a) {
  auto d = devOf(dev);
  if (!d) return;
  if (d->pool) d->vkDestroyCommandPool(dev, d->pool, nullptr);
  d->vkDestroyDevice(dev, a);
  std::lock_guard<std::mutex> g(g_mx);
  g_dev.erase(key(dev));
}

/* ---- the probe's swapchain ---- */

void destroySwap(Swap &s) {
  Dev &d = *s.dev;
  for (Image &im : s.images) {
    if (im.done) d.vkWaitForFences(d.handle, 1, &im.done, VK_TRUE, UINT64_MAX), d.vkDestroyFence(d.handle, im.done, nullptr);
    if (im.buffer) d.vkDestroyBuffer(d.handle, im.buffer, nullptr);
    if (im.bufferMemory) d.vkFreeMemory(d.handle, im.bufferMemory, nullptr);
    if (im.image) d.vkDestroyImage(d.handle, im.image, nullptr);
    if (im.memory) d.vkFreeMemory(d.handle, im.memory, nullptr);
  }
  s.images.clear();
}

VKAPI_ATTR void VKAPI_CALL GetDeviceQueue(VkDevice dev, uint32_t family, uint32_t index, VkQueue *out) {
  auto d = devOf(dev);
  if (!d) return;
  d->vkGetDeviceQueue(dev, family, index, out);
  std::lock_guard<std::mutex> g(d->queueMx);
  d->queueFamily[*out] = family;
}

VKAPI_ATTR void VKAPI_CALL GetDeviceQueue2(VkDevice dev, const VkDeviceQueueInfo2 *info, VkQueue *out) {
  auto d = devOf(dev);
  if (!d || !d->vkGetDeviceQueue2) return;
  d->vkGetDeviceQueue2(dev, info, out);
  std::lock_guard<std::mutex> g(d->queueMx);
  d->queueFamily[*out] = info->queueFamilyIndex;
}

void destroyWatched(Swap &s) {
  Dev &d = *s.dev;
  for (Image &im : s.images) {
    if (im.done) d.vkWaitForFences(d.handle, 1, &im.done, VK_TRUE, UINT64_MAX), d.vkDestroyFence(d.handle, im.done, nullptr);
    if (im.copied) d.vkDestroySemaphore(d.handle, im.copied, nullptr);
    if (im.buffer) d.vkDestroyBuffer(d.handle, im.buffer, nullptr);
    if (im.bufferMemory) d.vkFreeMemory(d.handle, im.bufferMemory, nullptr);
  }
  s.images.clear();
}

/* a real swapchain of another GPU, with TRANSFER_SRC so each present can be read back (FORGE_SINK_WATCH) */
VkResult createWatched(Dev &d, const VkSwapchainCreateInfoKHR *ci, const VkAllocationCallbacks *a, VkSwapchainKHR *out) {
  VkSwapchainCreateInfoKHR mine = *ci;
  mine.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
  VkResult r = d.vkCreateSwapchainKHR(d.handle, &mine, a, out);
  if (r != VK_SUCCESS) {
    note("watched swapchain: TRANSFER_SRC refused (%d), made as asked and not read back", r);
    return d.vkCreateSwapchainKHR(d.handle, ci, a, out);
  }
  auto s = std::make_shared<Swap>();
  s->dev = &d;
  s->watched = true;
  s->real = *out;
  s->format = ci->imageFormat;
  s->extent = ci->imageExtent;
  uint32_t n = 0;
  d.vkGetSwapchainImagesKHR(d.handle, *out, &n, nullptr);
  std::vector<VkImage> imgs(n);
  d.vkGetSwapchainImagesKHR(d.handle, *out, &n, imgs.data());
  s->images.resize(n);
  for (uint32_t i = 0; i < n; ++i) {
    Image &im = s->images[i];
    im.image = imgs[i];
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = (VkDeviceSize)ci->imageExtent.width * ci->imageExtent.height * 4;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    d.vkCreateBuffer(d.handle, &bi, nullptr, &im.buffer);
    VkMemoryRequirements br{};
    d.vkGetBufferMemoryRequirements(d.handle, im.buffer, &br);
    VkMemoryAllocateInfo bai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    bai.allocationSize = br.size;
    int t = memoryType(d, br.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
    if (t < 0) t = memoryType(d, br.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    bai.memoryTypeIndex = (uint32_t)t;
    d.vkAllocateMemory(d.handle, &bai, nullptr, &im.bufferMemory);
    d.vkBindBufferMemory(d.handle, im.buffer, im.bufferMemory, 0);
    d.vkMapMemory(d.handle, im.bufferMemory, 0, VK_WHOLE_SIZE, 0, &im.mapped);
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    d.vkCreateFence(d.handle, &fi, nullptr, &im.done);
    VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    d.vkCreateSemaphore(d.handle, &si, nullptr, &im.copied);
  }
  std::lock_guard<std::mutex> g(g_mx);
  g_watch[(uint64_t)*out] = s;
  note("watched swapchain on a GPU that is not the target: %ux%u format %d, %u images, read back at each present", ci->imageExtent.width,
       ci->imageExtent.height, ci->imageFormat, n);
  return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL CreateSwapchain(VkDevice dev, const VkSwapchainCreateInfoKHR *ci, const VkAllocationCallbacks *a,
                                               VkSwapchainKHR *out) {
  auto d = devOf(dev);
  if (!d) return VK_ERROR_INITIALIZATION_FAILED;
  if (!d->target) return watchOn() ? createWatched(*d, ci, a, out) : d->vkCreateSwapchainKHR(dev, ci, a, out);
  auto s = std::make_shared<Swap>();
  s->dev = d.get();
  s->format = ci->imageFormat;
  s->extent = ci->imageExtent;
  const uint32_t count = std::max(3u, ci->minImageCount);
  std::vector<uint32_t> families(d->familyCount);
  for (uint32_t i = 0; i < d->familyCount; ++i) families[i] = i;
  const VkImageFormatListCreateInfo *list = nullptr;
  for (auto *p = (const VkBaseInStructure *)ci->pNext; p; p = p->pNext)
    if (p->sType == VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO) list = (const VkImageFormatListCreateInfo *)p;
  s->images.resize(count);
  for (uint32_t i = 0; i < count; ++i) {
    Image &im = s->images[i];
    VkExternalMemoryImageCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};
    ext.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
    VkImageFormatListCreateInfo fl{};
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    const void *chain = d->exportFd ? &ext : nullptr;
    if (list) {
      fl = *list;
      fl.pNext = chain;
      chain = &fl;
    }
    ii.pNext = chain;
    if (ci->flags & VK_SWAPCHAIN_CREATE_MUTABLE_FORMAT_BIT_KHR) ii.flags |= VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT | VK_IMAGE_CREATE_EXTENDED_USAGE_BIT;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = ci->imageFormat;
    ii.extent = {ci->imageExtent.width, ci->imageExtent.height, 1};
    ii.mipLevels = 1;
    ii.arrayLayers = ci->imageArrayLayers;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = ci->imageUsage | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | (d->exportFd ? VK_IMAGE_USAGE_SAMPLED_BIT : 0);
    ii.sharingMode = d->familyCount > 1 ? VK_SHARING_MODE_CONCURRENT : VK_SHARING_MODE_EXCLUSIVE;
    ii.queueFamilyIndexCount = d->familyCount > 1 ? d->familyCount : 0;
    ii.pQueueFamilyIndices = d->familyCount > 1 ? families.data() : nullptr;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkResult r = d->vkCreateImage(dev, &ii, nullptr, &im.image);
    if (r != VK_SUCCESS) {
      note("creating image %u failed (%d)", i, r);
      destroySwap(*s);
      return r;
    }
    VkMemoryRequirements req{};
    d->vkGetImageMemoryRequirements(dev, im.image, &req);
    VkExportMemoryAllocateInfo exa{VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO};
    exa.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
    VkMemoryDedicatedAllocateInfo ded{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
    ded.image = im.image;
    ded.pNext = d->exportFd ? &exa : nullptr;
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.pNext = &ded;
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = (uint32_t)memoryType(*d, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if ((r = d->vkAllocateMemory(dev, &ai, nullptr, &im.memory)) != VK_SUCCESS || (r = d->vkBindImageMemory(dev, im.image, im.memory, 0)) != VK_SUCCESS) {
      note("image memory %u failed (%d)", i, r);
      destroySwap(*s);
      return r;
    }
    if (d->exportFd) {
      VkMemoryGetFdInfoKHR gi{VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR};
      gi.memory = im.memory;
      gi.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
      if (d->vkGetMemoryFdKHR && d->vkGetMemoryFdKHR(dev, &gi, &im.exportFd) == VK_SUCCESS) {
        g_export.send(1, i | (uint64_t)ii.flags << 32, req.size, ((uint64_t)ci->imageExtent.width << 32) | ci->imageExtent.height,
                      (uint64_t)ci->imageFormat | (uint64_t)ii.usage << 32, im.exportFd);
        ::close(im.exportFd);
        im.exportFd = -1;
      } else {
        note("exporting image %u failed", i);
      }
    } else {
      VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
      bi.size = (VkDeviceSize)ci->imageExtent.width * ci->imageExtent.height * 4;
      bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
      d->vkCreateBuffer(dev, &bi, nullptr, &im.buffer);
      VkMemoryRequirements br{};
      d->vkGetBufferMemoryRequirements(dev, im.buffer, &br);
      VkMemoryAllocateInfo bai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
      bai.allocationSize = br.size;
      int t = memoryType(*d, br.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
      if (t < 0) t = memoryType(*d, br.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
      bai.memoryTypeIndex = (uint32_t)t;
      d->vkAllocateMemory(dev, &bai, nullptr, &im.bufferMemory);
      d->vkBindBufferMemory(dev, im.buffer, im.bufferMemory, 0);
      d->vkMapMemory(dev, im.bufferMemory, 0, VK_WHOLE_SIZE, 0, &im.mapped);
    }
    VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cai.commandPool = d->pool;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = 1;
    d->vkAllocateCommandBuffers(dev, &cai, &im.cmd);
    if (d->setLoaderData) d->setLoaderData(dev, im.cmd);
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    d->vkCreateFence(dev, &fi, nullptr, &im.done);
  }
  if (ci->oldSwapchain) {
    /* retired: the caller destroys it */
  }
  *out = (VkSwapchainKHR)(uint64_t)(uintptr_t)s.get();
  {
    std::lock_guard<std::mutex> g(g_mx);
    g_swap[(uint64_t)*out] = s;
  }
  note("swapchain of the probe's own on the target GPU: %ux%u format %d, %u images, usage 0x%x, flags 0x%x", ci->imageExtent.width,
       ci->imageExtent.height, ci->imageFormat, count, ci->imageUsage, ci->flags);
  return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL DestroySwapchain(VkDevice dev, VkSwapchainKHR sc, const VkAllocationCallbacks *a) {
  auto s = swapOf(sc);
  if (!s) {
    auto d = devOf(dev);
    if (auto w = watchOf(sc)) {
      destroyWatched(*w);
      std::lock_guard<std::mutex> g(g_mx);
      g_watch.erase((uint64_t)sc);
    }
    if (d) d->vkDestroySwapchainKHR(dev, sc, a);
    return;
  }
  destroySwap(*s);
  std::lock_guard<std::mutex> g(g_mx);
  g_swap.erase((uint64_t)sc);
  note("swapchain destroyed after %llu presents", (unsigned long long)s->presents);
}

VKAPI_ATTR VkResult VKAPI_CALL GetSwapchainImages(VkDevice dev, VkSwapchainKHR sc, uint32_t *n, VkImage *out) {
  auto s = swapOf(sc);
  if (!s) return devOf(dev)->vkGetSwapchainImagesKHR(dev, sc, n, out);
  if (!out) {
    *n = (uint32_t)s->images.size();
    return VK_SUCCESS;
  }
  const uint32_t k = std::min<uint32_t>(*n, (uint32_t)s->images.size());
  for (uint32_t i = 0; i < k; ++i) out[i] = s->images[i].image;
  *n = k;
  return k < s->images.size() ? VK_INCOMPLETE : VK_SUCCESS;
}

VkResult signal(Dev &d, VkSemaphore sem, VkFence fence) {
  if (!sem && !fence) return VK_SUCCESS;
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.signalSemaphoreCount = sem ? 1 : 0;
  si.pSignalSemaphores = &sem;
  std::lock_guard<std::mutex> g(d.ownMx);
  return d.vkQueueSubmit(d.ownQueue, 1, &si, fence);
}

VKAPI_ATTR VkResult VKAPI_CALL AcquireNextImage(VkDevice dev, VkSwapchainKHR sc, uint64_t timeout, VkSemaphore sem, VkFence fence, uint32_t *index) {
  auto s = swapOf(sc);
  if (!s) return devOf(dev)->vkAcquireNextImageKHR(dev, sc, timeout, sem, fence, index);
  {
    std::unique_lock<std::mutex> g(s->mx);
    auto freeOne = [&]() -> int {
      for (uint32_t k = 0; k < s->images.size(); ++k) {
        const uint32_t i = (s->next + k) % s->images.size();
        if (s->images[i].state == Image::Free) return (int)i;
      }
      return -1;
    };
    int i = freeOne();
    if (i < 0) {
      const auto wait = timeout == UINT64_MAX ? std::chrono::hours(1) : std::chrono::nanoseconds(timeout);
      if (!s->freed.wait_for(g, wait, [&] { return (i = freeOne()) >= 0; })) return timeout == 0 ? VK_NOT_READY : VK_TIMEOUT;
    }
    s->images[i].state = Image::Acquired;
    s->next = (uint32_t)(i + 1) % s->images.size();
    *index = (uint32_t)i;
  }
  return signal(*s->dev, sem, fence);
}

VKAPI_ATTR VkResult VKAPI_CALL AcquireNextImage2(VkDevice dev, const VkAcquireNextImageInfoKHR *info, uint32_t *index) {
  if (!swapOf(info->swapchain)) {
    auto d = devOf(dev);
    auto next = d ? (PFN_vkAcquireNextImage2KHR)d->gdpa(dev, "vkAcquireNextImage2KHR") : nullptr;
    return next ? next(dev, info, index) : VK_ERROR_EXTENSION_NOT_PRESENT;
  }
  return AcquireNextImage(dev, info->swapchain, info->timeout, info->semaphore, info->fence, index);
}

/* another GPU's real present, read back first: one submit on the present queue waits for the caller's semaphores, copies
   each watched image and signals a semaphore of the probe's, which the real present waits for instead */
VkResult presentWatched(Dev &d, VkQueue queue, const VkPresentInfoKHR *info) {
  std::vector<std::pair<std::shared_ptr<Swap>, uint32_t>> watched;
  for (uint32_t k = 0; k < info->swapchainCount; ++k)
    if (auto w = watchOf(info->pSwapchains[k])) watched.push_back({w, info->pImageIndices[k]});
  if (watched.empty()) return d.vkQueuePresentKHR(queue, info);
  uint32_t family = 0;
  {
    std::lock_guard<std::mutex> g(d.queueMx);
    auto it = d.queueFamily.find(queue);
    if (it != d.queueFamily.end()) family = it->second;
    if (!d.pools.count(family)) {
      VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
      pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
      pci.queueFamilyIndex = family;
      d.vkCreateCommandPool(d.handle, &pci, nullptr, &d.pools[family]);
    }
  }
  const uint64_t t = nowNs();
  std::vector<VkCommandBuffer> cmds;
  std::vector<VkSemaphore> signals;
  VkFence fence = VK_NULL_HANDLE;
  for (auto &[s, i] : watched) {
    Image &im = s->images[i];
    d.vkWaitForFences(d.handle, 1, &im.done, VK_TRUE, UINT64_MAX);
    d.vkResetFences(d.handle, 1, &im.done);
    {
      std::lock_guard<std::mutex> g(d.queueMx);
      if (im.family != family) {
        VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        cai.commandPool = d.pools[family];
        cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cai.commandBufferCount = 1;
        d.vkAllocateCommandBuffers(d.handle, &cai, &im.cmd);
        if (d.setLoaderData) d.setLoaderData(d.handle, im.cmd);
        im.family = family;
      }
    }
    im.presentedAt = t;
    im.frame = ++s->presents;
    d.vkResetCommandBuffer(im.cmd, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    d.vkBeginCommandBuffer(im.cmd, &bi);
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    b.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = im.image;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    d.vkCmdPipelineBarrier(im.cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    VkBufferImageCopy c{};
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = {s->extent.width, s->extent.height, 1};
    d.vkCmdCopyImageToBuffer(im.cmd, im.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, im.buffer, 1, &c);
    b.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    b.dstAccessMask = 0;
    b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    b.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    d.vkCmdPipelineBarrier(im.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    d.vkEndCommandBuffer(im.cmd);
    cmds.push_back(im.cmd);
    signals.push_back(im.copied);
    fence = im.done;   // one image per present in practice; the worker waits for each image's own
  }
  std::vector<VkPipelineStageFlags> stages(info->waitSemaphoreCount, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.waitSemaphoreCount = info->waitSemaphoreCount;
  si.pWaitSemaphores = info->pWaitSemaphores;
  si.pWaitDstStageMask = stages.data();
  si.commandBufferCount = (uint32_t)cmds.size();
  si.pCommandBuffers = cmds.data();
  si.signalSemaphoreCount = (uint32_t)signals.size();
  si.pSignalSemaphores = signals.data();
  const VkResult r = d.vkQueueSubmit(queue, 1, &si, watched.size() == 1 ? fence : VK_NULL_HANDLE);
  if (r != VK_SUCCESS) return r;
  for (auto &[s, i] : watched) {
    if (watched.size() > 1) {
      VkSubmitInfo empty{VK_STRUCTURE_TYPE_SUBMIT_INFO};
      d.vkQueueSubmit(queue, 1, &empty, s->images[i].done);
    }
    queueJob(s, i);
  }
  VkPresentInfoKHR mine = *info;
  mine.waitSemaphoreCount = (uint32_t)signals.size();
  mine.pWaitSemaphores = signals.data();
  return d.vkQueuePresentKHR(queue, &mine);
}

VKAPI_ATTR VkResult VKAPI_CALL QueuePresent(VkQueue queue, const VkPresentInfoKHR *info) {
  auto d = devOf(queue);
  if (!d) return VK_ERROR_INITIALIZATION_FAILED;
  if (!d->target) return watchOn() ? presentWatched(*d, queue, info) : d->vkQueuePresentKHR(queue, info);
  const VkSwapchainPresentFenceInfoEXT *fences = nullptr;
  for (auto *p = (const VkBaseInStructure *)info->pNext; p; p = p->pNext)
    if (p->sType == VK_STRUCTURE_TYPE_SWAPCHAIN_PRESENT_FENCE_INFO_EXT) fences = (const VkSwapchainPresentFenceInfoEXT *)p;
  const uint64_t t = nowNs();
  VkResult all = VK_SUCCESS;
  for (uint32_t k = 0; k < info->swapchainCount; ++k) {
    auto s = swapOf(info->pSwapchains[k]);
    if (!s) {
      if (info->pResults) info->pResults[k] = VK_ERROR_SURFACE_LOST_KHR;
      all = VK_ERROR_SURFACE_LOST_KHR;
      continue;
    }
    const uint32_t i = info->pImageIndices[k];
    Image &im = s->images[i];
    im.presentedAt = t;
    im.frame = ++s->presents;
    d->vkResetFences(d->handle, 1, &im.done);
    d->vkResetCommandBuffer(im.cmd, 0);
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    d->vkBeginCommandBuffer(im.cmd, &bi);
    if (!d->exportFd) {
      VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
      b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
      b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
      b.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
      b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
      b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      b.image = im.image;
      b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      d->vkCmdPipelineBarrier(im.cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
      VkBufferImageCopy c{};
      c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      c.imageExtent = {s->extent.width, s->extent.height, 1};
      d->vkCmdCopyImageToBuffer(im.cmd, im.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, im.buffer, 1, &c);
      b.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
      b.dstAccessMask = 0;
      b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
      b.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
      d->vkCmdPipelineBarrier(im.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    }
    d->vkEndCommandBuffer(im.cmd);
    std::vector<VkPipelineStageFlags> stages(info->waitSemaphoreCount, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    if (k == 0) {
      si.waitSemaphoreCount = info->waitSemaphoreCount;
      si.pWaitSemaphores = info->pWaitSemaphores;
      si.pWaitDstStageMask = stages.data();
    }
    si.commandBufferCount = 1;
    si.pCommandBuffers = &im.cmd;
    {
      std::lock_guard<std::mutex> g(s->mx);
      im.state = Image::Copying;
    }
    VkResult r;
    {
      std::lock_guard<std::mutex> g(d->ownMx);
      r = d->vkQueueSubmit(d->ownQueue, 1, &si, im.done);
      if (r == VK_SUCCESS && fences && k < fences->swapchainCount && fences->pFences[k]) {
        VkSubmitInfo empty{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        d->vkQueueSubmit(d->ownQueue, 1, &empty, fences->pFences[k]);
      }
    }
    if (info->pResults) info->pResults[k] = r;
    if (r != VK_SUCCESS) {
      all = r;
      continue;
    }
    queueJob(s, i);
  }
  return all;
}

VKAPI_ATTR VkResult VKAPI_CALL GetSwapchainStatus(VkDevice dev, VkSwapchainKHR sc) {
  auto s = swapOf(sc);
  if (s) return VK_SUCCESS;
  auto d = devOf(dev);
  auto next = d ? (PFN_vkGetSwapchainStatusKHR)d->gdpa(dev, "vkGetSwapchainStatusKHR") : nullptr;
  return next ? next(dev, sc) : VK_ERROR_EXTENSION_NOT_PRESENT;
}

VKAPI_ATTR void VKAPI_CALL SetHdrMetadata(VkDevice dev, uint32_t n, const VkSwapchainKHR *scs, const VkHdrMetadataEXT *m) {
  auto d = devOf(dev);
  if (!d) return;
  std::vector<VkSwapchainKHR> real;
  std::vector<VkHdrMetadataEXT> meta;
  for (uint32_t i = 0; i < n; ++i)
    if (!swapOf(scs[i])) real.push_back(scs[i]), meta.push_back(m[i]);
  if (!real.empty() && d->vkSetHdrMetadataEXT) d->vkSetHdrMetadataEXT(dev, (uint32_t)real.size(), real.data(), meta.data());
}

VKAPI_ATTR VkResult VKAPI_CALL ReleaseSwapchainImages(VkDevice dev, const VkReleaseSwapchainImagesInfoEXT *info) {
  auto s = swapOf(info->swapchain);
  if (!s) {
    auto d = devOf(dev);
    auto next = d ? (PFN_vkReleaseSwapchainImagesEXT)d->gdpa(dev, "vkReleaseSwapchainImagesEXT") : nullptr;
    return next ? next(dev, info) : VK_ERROR_EXTENSION_NOT_PRESENT;
  }
  {
    std::lock_guard<std::mutex> g(s->mx);
    for (uint32_t i = 0; i < info->imageIndexCount; ++i) s->images[info->pImageIndices[i]].state = Image::Free;
  }
  s->freed.notify_all();
  return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL WaitForPresent(VkDevice dev, VkSwapchainKHR sc, uint64_t id, uint64_t timeout) {
  if (swapOf(sc)) return VK_SUCCESS;
  auto d = devOf(dev);
  auto next = d ? (PFN_vkWaitForPresentKHR)d->gdpa(dev, "vkWaitForPresentKHR") : nullptr;
  return next ? next(dev, sc, id, timeout) : VK_ERROR_EXTENSION_NOT_PRESENT;
}

/* ------------------------------------------------------------------------------------------------------------------ */
/* dispatch */

PFN_vkVoidFunction deviceHook(const char *n) {
#define H(name, fn) \
  if (std::strcmp(n, name) == 0) return (PFN_vkVoidFunction)&fn
  H("vkDestroyDevice", DestroyDevice);
  H("vkGetDeviceQueue", GetDeviceQueue);
  H("vkGetDeviceQueue2", GetDeviceQueue2);
  H("vkCreateSwapchainKHR", CreateSwapchain);
  H("vkDestroySwapchainKHR", DestroySwapchain);
  H("vkGetSwapchainImagesKHR", GetSwapchainImages);
  H("vkAcquireNextImageKHR", AcquireNextImage);
  H("vkAcquireNextImage2KHR", AcquireNextImage2);
  H("vkQueuePresentKHR", QueuePresent);
  H("vkGetSwapchainStatusKHR", GetSwapchainStatus);
  H("vkSetHdrMetadataEXT", SetHdrMetadata);
  H("vkReleaseSwapchainImagesEXT", ReleaseSwapchainImages);
  H("vkWaitForPresentKHR", WaitForPresent);
#undef H
  return nullptr;
}

}  // namespace

EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL ForgeSink_GetDeviceProcAddr(VkDevice dev, const char *n);

EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL ForgeSink_GetDeviceProcAddr(VkDevice dev, const char *n) {
  if (std::strcmp(n, "vkGetDeviceProcAddr") == 0) return (PFN_vkVoidFunction)&ForgeSink_GetDeviceProcAddr;
  auto d = devOf(dev);
  if (!d) return nullptr;
  if (d->target || watchOn())
    if (PFN_vkVoidFunction h = deviceHook(n)) {
      /* only where the device has the command at all */
      if (!d->gdpa(dev, n) && std::strcmp(n, "vkDestroyDevice") != 0) return nullptr;
      return h;
    }
  if (std::strcmp(n, "vkDestroyDevice") == 0) return (PFN_vkVoidFunction)&DestroyDevice;
  return d->gdpa(dev, n);
}

EXPORT VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL ForgeSink_GetInstanceProcAddr(VkInstance inst, const char *n) {
#define H(name, fn) \
  if (std::strcmp(n, name) == 0) return (PFN_vkVoidFunction)&fn
  H("vkGetInstanceProcAddr", ForgeSink_GetInstanceProcAddr);
  H("vkGetDeviceProcAddr", ForgeSink_GetDeviceProcAddr);
  H("vkCreateInstance", CreateInstance);
  H("vkDestroyInstance", DestroyInstance);
  H("vkCreateDevice", CreateDevice);
  H("vkGetPhysicalDeviceSurfaceSupportKHR", GetSurfaceSupport);
  H("vkGetPhysicalDeviceSurfaceCapabilitiesKHR", GetSurfaceCaps);
  H("vkGetPhysicalDeviceSurfaceFormatsKHR", GetSurfaceFormats);
  H("vkGetPhysicalDeviceSurfacePresentModesKHR", GetSurfaceModes);
  H("vkGetPhysicalDeviceSurfaceCapabilities2KHR", GetSurfaceCaps2);
  H("vkGetPhysicalDeviceSurfaceFormats2KHR", GetSurfaceFormats2);
#undef H
  if (!inst) return nullptr;
  if (PFN_vkVoidFunction h = deviceHook(n)) {
    auto in = instOf(inst);
    if (in && in->gipa(inst, n)) return h;
    return nullptr;
  }
  auto in = instOf(inst);
  return in ? in->gipa(inst, n) : nullptr;
}

EXPORT VKAPI_ATTR VkResult VKAPI_CALL vkNegotiateLoaderLayerInterfaceVersion(VkNegotiateLayerInterface *v) {
  if (v->loaderLayerInterfaceVersion > 2) v->loaderLayerInterfaceVersion = 2;
  v->pfnGetInstanceProcAddr = ForgeSink_GetInstanceProcAddr;
  v->pfnGetDeviceProcAddr = ForgeSink_GetDeviceProcAddr;
  v->pfnGetPhysicalDeviceProcAddr = nullptr;
  return VK_SUCCESS;
}
