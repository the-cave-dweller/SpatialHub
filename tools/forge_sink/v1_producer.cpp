/* v1_producer.cpp — bench stand-in for Neural Forge's finished-frame sink (protocol v1), to test the viewer's listener
   without a game. Not built or installed with SpatialHub; for the live tests on the bench KWin (docs/FORGE-DIRECT-5080.md).

   It connects to the viewer's socket the way Neural Forge does, waits for HELLO (same deviceUUID and driverUUID, or it sends
   ERROR 2), exports a pool of three images and two timeline semaphores as opaque fds, and after READY offers one frame per
   tick: each image is cleared to a colour that walks with the sequence, released to VK_QUEUE_FAMILY_EXTERNAL in GENERAL, and
   `ready` is signalled with the sequence. An image is reused only once the viewer's `released` counter has reached its
   release value (polled, never waited on the GPU). The FRAME's source_present is 1000 + sequence.

   usage: v1_producer SOCKET VENDOR:DEVICE [--frames N] [--fps F] [--size WxH] [--rgba] [--resize-at K WxH]
                      [--stall-at K] [--kill-at K] [--end-at K] [--window] [--present-map]
     --resize-at    RETIRE the generation after frame K and CONFIG a new one of WxH (before RETIRED arrives)
     --stall-at     from frame K on, FRAMEs are sent but `ready` is never signalled (the viewer's 5 s error)
     --kill-at      exit without END after frame K (EOF on the viewer's side)
     --end-at       send END after frame K and exit
     --window       open an X11 window of this process (through Xwayland), so the viewer can show it as the game: the
                    viewer only takes a connection from the pid of the game it shows
     --present-map  write /dev/shm/spatialhub-present-<pid> (capa/present_map.h) as our layer would, one entry per FRAME
                    at the time it is filled, so the viewer's 10 s line has "ms after the game's present"

   build (bench only):
     c++ -std=c++17 -O2 -Isrc tools/forge_sink/v1_producer.cpp src/forge_sink_wire.cpp src/forge_sink_socket.cpp \
       src/json_mini.cpp -lvulkan -lX11 -o /tmp/v1_producer

   Written from Neural Forge's published finished-frame protocol v1 (docs/FINISHED_FRAME_CONSUMER_DESIGN.md); no Neural Forge
   code is used. */
#include <vulkan/vulkan.h>

#include <fcntl.h>
#include <poll.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#include "../../capa/present_map.h"
#include "../../src/forge_sink_socket.h"
#include "../../src/forge_sink_wire.h"

// after our headers: Xlib defines None, Bool, Status and Success as macros
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

using namespace forgesink;

namespace {

double now() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec + ts.tv_nsec / 1e9;
}

#define CHECK(x)                                                                    \
  do {                                                                              \
    const VkResult r_ = (x);                                                        \
    if (r_ != VK_SUCCESS) {                                                         \
      std::printf("producer: %s failed: %d (line %d)\n", #x, (int)r_, __LINE__);    \
      std::exit(1);                                                                 \
    }                                                                               \
  } while (0)

struct Gpu {
  VkInstance inst = VK_NULL_HANDLE;
  VkPhysicalDevice phys = VK_NULL_HANDLE;
  VkDevice dev = VK_NULL_HANDLE;
  VkQueue queue = VK_NULL_HANDLE;
  uint32_t family = 0;
  VkCommandPool pool = VK_NULL_HANDLE;
  VkPhysicalDeviceMemoryProperties mem{};
  std::string deviceUuid, driverUuid;
  PFN_vkGetMemoryFdKHR getMemoryFd = nullptr;
  PFN_vkGetSemaphoreFdKHR getSemaphoreFd = nullptr;
};

struct Slot {
  VkImage image = VK_NULL_HANDLE;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  VkDeviceSize size = 0;
  uint32_t type = 0;
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkFence fence = VK_NULL_HANDLE;
  bool submitted = false;
  uint64_t releaseValue = 0;  // 0: never offered
};

struct Generation {
  Ids ids;
  uint32_t w = 0, h = 0;
  VkFormat format = VK_FORMAT_B8G8R8A8_UNORM;
  Slot slots[3];
  VkSemaphore ready = VK_NULL_HANDLE, released = VK_NULL_HANDLE;
  uint64_t sequence = 0;
  bool readySeen = false, retired = false, acknowledged = false;
};

void initGpu(Gpu &g, uint32_t vendor, uint32_t device) {
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.apiVersion = VK_API_VERSION_1_3;
  VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ici.pApplicationInfo = &app;
  CHECK(vkCreateInstance(&ici, nullptr, &g.inst));
  uint32_t n = 0;
  vkEnumeratePhysicalDevices(g.inst, &n, nullptr);
  std::vector<VkPhysicalDevice> all(n);
  vkEnumeratePhysicalDevices(g.inst, &n, all.data());
  for (VkPhysicalDevice p : all) {
    VkPhysicalDeviceProperties pp{};
    vkGetPhysicalDeviceProperties(p, &pp);
    if (pp.vendorID == vendor && pp.deviceID == device) g.phys = p;
  }
  if (!g.phys) {
    std::printf("producer: GPU %04x:%04x not found\n", vendor, device);
    std::exit(1);
  }
  VkPhysicalDeviceIDProperties id{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
  VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
  p2.pNext = &id;
  vkGetPhysicalDeviceProperties2(g.phys, &p2);
  g.deviceUuid = uuidHex(id.deviceUUID), g.driverUuid = uuidHex(id.driverUUID);
  uint32_t fc = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(g.phys, &fc, nullptr);
  std::vector<VkQueueFamilyProperties> fam(fc);
  vkGetPhysicalDeviceQueueFamilyProperties(g.phys, &fc, fam.data());
  for (uint32_t f = 0; f < fc; f++)
    if (fam[f].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
      g.family = f;
      break;
    }
  const float prio = 1.0f;
  VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  qci.queueFamilyIndex = g.family, qci.queueCount = 1, qci.pQueuePriorities = &prio;
  const char *exts[] = {VK_KHR_EXTERNAL_MEMORY_FD_EXTENSION_NAME, VK_KHR_EXTERNAL_SEMAPHORE_FD_EXTENSION_NAME};
  VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
  f12.timelineSemaphore = VK_TRUE;
  VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  dci.pNext = &f12;
  dci.queueCreateInfoCount = 1, dci.pQueueCreateInfos = &qci;
  dci.enabledExtensionCount = 2, dci.ppEnabledExtensionNames = exts;
  CHECK(vkCreateDevice(g.phys, &dci, nullptr, &g.dev));
  vkGetDeviceQueue(g.dev, g.family, 0, &g.queue);
  vkGetPhysicalDeviceMemoryProperties(g.phys, &g.mem);
  VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, pci.queueFamilyIndex = g.family;
  CHECK(vkCreateCommandPool(g.dev, &pci, nullptr, &g.pool));
  g.getMemoryFd = (PFN_vkGetMemoryFdKHR)vkGetDeviceProcAddr(g.dev, "vkGetMemoryFdKHR");
  g.getSemaphoreFd = (PFN_vkGetSemaphoreFdKHR)vkGetDeviceProcAddr(g.dev, "vkGetSemaphoreFdKHR");
}

void makeGeneration(Gpu &g, Generation &gen) {
  for (Slot &s : gen.slots) {
    VkExternalMemoryImageCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};
    ext.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.pNext = &ext;
    ci.imageType = VK_IMAGE_TYPE_2D, ci.format = gen.format, ci.extent = {gen.w, gen.h, 1};
    ci.mipLevels = 1, ci.arrayLayers = 1, ci.samples = VK_SAMPLE_COUNT_1_BIT, ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = kUsageProduction, ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE, ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    CHECK(vkCreateImage(g.dev, &ci, nullptr, &s.image));
    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(g.dev, s.image, &req);
    s.type = UINT32_MAX;
    for (uint32_t t = 0; t < g.mem.memoryTypeCount && s.type == UINT32_MAX; t++)
      if ((req.memoryTypeBits & (1u << t)) && (g.mem.memoryTypes[t].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) s.type = t;
    VkExportMemoryAllocateInfo exp{VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO};
    exp.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
    VkMemoryDedicatedAllocateInfo ded{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
    ded.pNext = &exp, ded.image = s.image;
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.pNext = &ded, ai.allocationSize = req.size, ai.memoryTypeIndex = s.type;
    CHECK(vkAllocateMemory(g.dev, &ai, nullptr, &s.memory));
    CHECK(vkBindImageMemory(g.dev, s.image, s.memory, 0));
    s.size = req.size;
    VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cai.commandPool = g.pool, cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, cai.commandBufferCount = 1;
    CHECK(vkAllocateCommandBuffers(g.dev, &cai, &s.cmd));
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    CHECK(vkCreateFence(g.dev, &fi, nullptr, &s.fence));
  }
  for (VkSemaphore *sem : {&gen.ready, &gen.released}) {
    VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
    type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE, type.initialValue = 0;
    VkExportSemaphoreCreateInfo exp{VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO};
    exp.pNext = &type, exp.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT;
    VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    sci.pNext = &exp;
    CHECK(vkCreateSemaphore(g.dev, &sci, nullptr, sem));
  }
}

void destroyGeneration(Gpu &g, Generation &gen) {
  for (Slot &s : gen.slots) {
    if (s.submitted) vkWaitForFences(g.dev, 1, &s.fence, VK_TRUE, UINT64_MAX);
    vkDestroyFence(g.dev, s.fence, nullptr);
    vkFreeCommandBuffers(g.dev, g.pool, 1, &s.cmd);
    vkDestroyImage(g.dev, s.image, nullptr);
    vkFreeMemory(g.dev, s.memory, nullptr);
  }
  vkDestroySemaphore(g.dev, gen.ready, nullptr);
  vkDestroySemaphore(g.dev, gen.released, nullptr);
  gen = Generation{};
}

int exportMemory(Gpu &g, VkDeviceMemory m) {
  VkMemoryGetFdInfoKHR info{VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR};
  info.memory = m, info.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
  int fd = -1;
  CHECK(g.getMemoryFd(g.dev, &info, &fd));
  return fd;
}

int exportSemaphore(Gpu &g, VkSemaphore s) {
  VkSemaphoreGetFdInfoKHR info{VK_STRUCTURE_TYPE_SEMAPHORE_GET_FD_INFO_KHR};
  info.semaphore = s, info.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT;
  int fd = -1;
  CHECK(g.getSemaphoreFd(g.dev, &info, &fd));
  return fd;
}

void sendOrDie(int sock, const std::string &bytes, const std::vector<int> &fds = {}) {
  std::string why;
  for (int tries = 0; tries < 5000; tries++) {
    const Send s = sendPacketFds(sock, bytes, fds.data(), fds.size(), why);
    if (s == Send::Sent) {
      for (int f : fds) ::close(f);
      return;
    }
    if (s != Send::Again) break;
    usleep(1000);
  }
  std::printf("producer: send failed (%s)\n", why.c_str());
  std::exit(1);
}

void setup(Gpu &g, int sock, Generation &gen) {
  Packet c;
  c.type = Type::Config, c.ids = gen.ids;
  c.config = {g.deviceUuid, g.driverUuid, gen.w, gen.h, kUsageProduction, (int32_t)gen.format, kColorSpaceSrgbNonlinear};
  sendOrDie(sock, encode(c));
  for (uint32_t i = 0; i < 3; i++) {
    Packet p;
    p.type = Type::Image, p.ids = gen.ids, p.image = {i, gen.slots[i].size, gen.slots[i].type};
    sendOrDie(sock, encode(p), {exportMemory(g, gen.slots[i].memory)});
  }
  Packet s;
  s.type = Type::Sync, s.ids = gen.ids;
  sendOrDie(sock, encode(s), {exportSemaphore(g, gen.ready), exportSemaphore(g, gen.released)});
  std::printf("producer: generation %llu offered, %ux%u format %d\n", (unsigned long long)gen.ids.generation, gen.w, gen.h, (int)gen.format);
}

// A slot whose last offer the viewer released (counter polled) and whose own submit is done; -1 when none.
int acquire(Gpu &g, Generation &gen) {
  uint64_t released = 0;
  CHECK(vkGetSemaphoreCounterValue(g.dev, gen.released, &released));
  for (int i = 0; i < 3; i++) {
    Slot &s = gen.slots[i];
    if (s.releaseValue > released) continue;
    if (s.submitted && vkGetFenceStatus(g.dev, s.fence) != VK_SUCCESS) continue;
    return i;
  }
  return -1;
}

void fill(Gpu &g, Generation &gen, int i, uint64_t seq, bool signal) {
  Slot &s = gen.slots[i];
  if (s.submitted) {
    CHECK(vkWaitForFences(g.dev, 1, &s.fence, VK_TRUE, UINT64_MAX));
    CHECK(vkResetFences(g.dev, 1, &s.fence));
  }
  CHECK(vkResetCommandBuffer(s.cmd, 0));
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  CHECK(vkBeginCommandBuffer(s.cmd, &bi));
  const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  // the old contents are not needed: from UNDEFINED without an ownership transfer
  VkImageMemoryBarrier toDst{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  toDst.image = s.image, toDst.subresourceRange = range;
  toDst.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, toDst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  toDst.srcQueueFamilyIndex = toDst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  toDst.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  vkCmdPipelineBarrier(s.cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &toDst);
  VkClearColorValue colour{};
  colour.float32[0] = (float)(seq % 60) / 59.0f, colour.float32[1] = (float)((seq / 60) % 4) / 3.0f, colour.float32[2] = 0.5f;
  colour.float32[3] = 1.0f;
  vkCmdClearColorImage(s.cmd, s.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &colour, 1, &range);
  VkImageMemoryBarrier release{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  release.image = s.image, release.subresourceRange = range;
  release.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, release.newLayout = VK_IMAGE_LAYOUT_GENERAL;
  release.srcQueueFamilyIndex = g.family, release.dstQueueFamilyIndex = VK_QUEUE_FAMILY_EXTERNAL;
  release.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  vkCmdPipelineBarrier(s.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &release);
  CHECK(vkEndCommandBuffer(s.cmd));
  VkTimelineSemaphoreSubmitInfo tl{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
  tl.signalSemaphoreValueCount = 1, tl.pSignalSemaphoreValues = &seq;
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.commandBufferCount = 1, si.pCommandBuffers = &s.cmd;
  if (signal) si.pNext = &tl, si.signalSemaphoreCount = 1, si.pSignalSemaphores = &gen.ready;
  CHECK(vkQueueSubmit(g.queue, 1, &si, s.fence));
  s.submitted = true;
  s.releaseValue = seq;
}

bool parseSize(const char *t, uint32_t &w, uint32_t &h) { return std::sscanf(t, "%ux%u", &w, &h) == 2 && w && h; }

// --window: a plain X11 window owned by this process, named and with _NET_WM_PID, never drawn into (the viewer shows the
// FRAMEs, not the window). Its events are never read: the bench runs for a minute or two.
void openWindow(uint32_t w, uint32_t h) {
  Display *d = XOpenDisplay(nullptr);
  if (!d) {
    std::printf("producer: no X display for --window\n");
    return;
  }
  const Window win = XCreateSimpleWindow(d, DefaultRootWindow(d), 0, 0, w, h, 0, 0, 0x203040);
  const long pid = (long)getpid();
  XChangeProperty(d, win, XInternAtom(d, "_NET_WM_PID", False), XA_CARDINAL, 32, PropModeReplace, (const unsigned char *)&pid, 1);
  XClassHint cls{(char *)"forge-sink-bench", (char *)"forge-sink-bench"};
  XSetClassHint(d, win, &cls);
  XStoreName(d, win, "forge sink bench producer");
  XMapWindow(d, win);
  XFlush(d);
  std::printf("producer: window 0x%lx mapped for pid %ld\n", (unsigned long)win, pid);
}

// --present-map: what our layer publishes for each present of the game, here one entry per FRAME
struct PresentMap {
  volatile ShPresentMapHead *head = nullptr;
  char name[64] = {};
  void open() {
    shPresentMapName((long)getpid(), name, sizeof name);
    const int fd = shm_open(name, O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0 || ftruncate(fd, SH_PRESENT_MAP_BYTES) != 0) {
      std::printf("producer: no present map (%s)\n", std::strerror(errno));
      if (fd >= 0) ::close(fd), shm_unlink(name);
      return;
    }
    void *m = mmap(nullptr, SH_PRESENT_MAP_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    ::close(fd);
    if (m == MAP_FAILED) {
      shm_unlink(name);
      return;
    }
    head = (volatile ShPresentMapHead *)m;
    head->version = SH_PRESENT_MAP_VERSION, head->pid = (int32_t)getpid(), head->entries = SH_PRESENT_MAP_ENTRIES;
    __atomic_store_n(&head->magic, SH_PRESENT_MAP_MAGIC, __ATOMIC_RELEASE);
  }
  void note(uint64_t present, uint32_t w, uint32_t h) {
    if (!head) return;
    ShPresentEntry e{};
    e.present = present, e.devicePresents = present, e.presentNs = (uint64_t)(now() * 1e9), e.epoch = 1;
    e.width = (uint16_t)w, e.height = (uint16_t)h;
    shPresentWrite(head, &e);
  }
  ~PresentMap() {
    if (head) munmap((void *)head, SH_PRESENT_MAP_BYTES), shm_unlink(name);
  }
};

}  // namespace

int main(int argc, char **argv) {
  if (argc < 3) {
    std::printf("usage: v1_producer SOCKET VENDOR:DEVICE [--frames N] [--fps F] [--size WxH] [--rgba] [--resize-at K WxH] "
                "[--stall-at K] [--kill-at K] [--end-at K] [--window] [--present-map]\n");
    return 2;
  }
  setvbuf(stdout, nullptr, _IOLBF, 0);
  uint32_t vendor = 0, device = 0, w = 1280, h = 720, rw = 0, rh = 0;
  std::sscanf(argv[2], "%x:%x", &vendor, &device);
  uint64_t frames = 600, resizeAt = 0, stallAt = 0, killAt = 0, endAt = 0;
  double fps = 60.0;
  VkFormat format = VK_FORMAT_B8G8R8A8_UNORM;
  bool window = false, presentMap = false;
  for (int k = 3; k < argc; k++) {
    const std::string a = argv[k];
    if (a == "--frames" && k + 1 < argc) frames = std::strtoull(argv[++k], nullptr, 10);
    else if (a == "--fps" && k + 1 < argc) fps = std::atof(argv[++k]);
    else if (a == "--size" && k + 1 < argc) parseSize(argv[++k], w, h);
    else if (a == "--rgba") format = VK_FORMAT_R8G8B8A8_UNORM;
    else if (a == "--resize-at" && k + 2 < argc) resizeAt = std::strtoull(argv[++k], nullptr, 10), parseSize(argv[++k], rw, rh);
    else if (a == "--stall-at" && k + 1 < argc) stallAt = std::strtoull(argv[++k], nullptr, 10);
    else if (a == "--kill-at" && k + 1 < argc) killAt = std::strtoull(argv[++k], nullptr, 10);
    else if (a == "--end-at" && k + 1 < argc) endAt = std::strtoull(argv[++k], nullptr, 10);
    else if (a == "--window") window = true;
    else if (a == "--present-map") presentMap = true;
  }
  if (window) openWindow(w, h);
  PresentMap map;
  if (presentMap) map.open();
  Gpu g;
  initGpu(g, vendor, device);

  const int sock = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
  sockaddr_un addr{};
  addr.sun_family = AF_UNIX;
  std::snprintf(addr.sun_path, sizeof addr.sun_path, "%s", argv[1]);
  while (::connect(sock, (sockaddr *)&addr, sizeof addr) != 0) {
    std::printf("producer: no viewer at %s yet (%s)\n", argv[1], std::strerror(errno));
    usleep(250000);
  }
  std::printf("producer: connected\n");

  Generation live, old;
  live.ids = {1, 2}, live.w = w, live.h = h, live.format = format;
  bool greeted = false;
  uint64_t offered = 0;
  const double period = 1.0 / (fps > 1.0 ? fps : 1.0);
  double next = now();
  while (offered < frames) {
    pollfd p{sock, POLLIN, 0};
    while (::poll(&p, 1, 0) > 0 && (p.revents & (POLLIN | POLLHUP))) {
      Received r;
      std::string why;
      const Recv got = receive(sock, r, why);
      if (got == Recv::Again) break;
      if (got != Recv::Packet) {
        std::printf("producer: the viewer closed the connection (%s)\n", why.c_str());
        return 0;
      }
      Packet in;
      if (!parse(r.bytes.data(), r.bytes.size(), r.fds.size(), in, why)) {
        std::printf("producer: bad packet from the viewer: %s\n", why.c_str());
        return 1;
      }
      if (in.type == Type::Hello) {
        if (in.helloDevice != g.deviceUuid || in.helloDriver != g.driverUuid) {
          sendOrDie(sock, encodeError({}, ErrorCode::Mismatch, "the viewer is on another GPU"));
          return 1;
        }
        makeGeneration(g, live);
        setup(g, sock, live);
        greeted = true;
      } else if (in.type == Type::Ready) {
        if (in.ids == live.ids) live.readySeen = true;
        std::printf("producer: READY for generation %llu\n", (unsigned long long)in.ids.generation);
      } else if (in.type == Type::Retired) {
        std::printf("producer: RETIRED generation %llu after %llu\n", (unsigned long long)in.ids.generation,
                    (unsigned long long)in.lastSequence);
        if (old.ready && in.ids == old.ids) destroyGeneration(g, old);
      } else if (in.type == Type::End || in.type == Type::Error) {
        std::printf("producer: the viewer said %s %u: %s\n", typeName(in.type), in.code, in.reason.c_str());
        return 0;
      }
    }
    if (!greeted || !live.readySeen) {
      usleep(2000);
      continue;
    }
    if (now() < next) {
      usleep(500);
      continue;
    }
    next += period;
    const int slot = acquire(g, live);
    if (slot < 0) continue;  // the viewer still holds every image: this tick's frame is dropped
    const uint64_t seq = ++live.sequence;
    map.note(1000 + seq, live.w, live.h);
    fill(g, live, slot, seq, !(stallAt && offered + 1 >= stallAt));
    Packet f;
    f.type = Type::Frame, f.ids = live.ids;
    f.frame = {(uint32_t)slot, 1000 + seq, seq, seq, seq};
    sendOrDie(sock, encode(f));
    offered++;
    if (killAt && offered == killAt) {
      std::printf("producer: exiting without END after frame %llu\n", (unsigned long long)offered);
      std::_Exit(0);
    }
    if (endAt && offered == endAt) {
      sendOrDie(sock, encodeEnd(live.ids, "the bench producer ended"));
      std::printf("producer: END after frame %llu\n", (unsigned long long)offered);
      break;
    }
    if (resizeAt && offered == resizeAt && rw && rh && !old.ready) {
      Packet ret;
      ret.type = Type::Retire, ret.ids = live.ids, ret.lastSequence = live.sequence;
      sendOrDie(sock, encode(ret));
      old = live;
      live = Generation{};
      live.ids = {old.ids.session, old.ids.generation + 1}, live.w = rw, live.h = rh, live.format = format;
      makeGeneration(g, live);
      setup(g, sock, live);
    }
  }
  std::printf("producer: %llu frames offered\n", (unsigned long long)offered);
  vkDeviceWaitIdle(g.dev);
  return 0;
}
