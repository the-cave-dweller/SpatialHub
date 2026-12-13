// CPU-only test of the actual layer worker and present hook. No Vulkan loader or driver is linked.
// Run with tools/test_direct_frames.sh --host-upload.
#include "../capa/spatialhub_layer.cpp"
#include <stdexcept>

namespace {
void expect(bool yes, const char *what) { if (!yes) throw std::runtime_error(what); }
template<class F> void eventually(F f, const char *failure) {
  const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(3);
  while (!f()) {
    if (std::chrono::steady_clock::now() >= end) throw std::runtime_error(failure);
    std::this_thread::yield();
  }
}
template<class T> T handle(uintptr_t n) { return (T)n; }

std::atomic<bool> importing{false}, stall{true}, fenceDone{false};
VkDeviceSize requestedBytes = 0;
unsigned copies = 0, releases = 0;
VkBuffer destination = VK_NULL_HANDLE;
void external(VkPhysicalDevice, const VkPhysicalDeviceExternalBufferInfo *, VkExternalBufferProperties *out) {
  out->externalMemoryProperties.externalMemoryFeatures = VK_EXTERNAL_MEMORY_FEATURE_IMPORTABLE_BIT;
  out->externalMemoryProperties.compatibleHandleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;
}
void memoryProps(VkPhysicalDevice, VkPhysicalDeviceMemoryProperties *out) {
  out->memoryTypeCount = 1;
  out->memoryTypes[0].propertyFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
}
VkResult hostProps(VkDevice, VkExternalMemoryHandleTypeFlagBits, const void *, VkMemoryHostPointerPropertiesEXT *out) {
  importing = true;
  while (stall) std::this_thread::yield();
  out->memoryTypeBits = 1;
  return VK_SUCCESS;
}
VkResult makeBuf(VkDevice, const VkBufferCreateInfo *ci, const VkAllocationCallbacks *, VkBuffer *b) {
  requestedBytes = ci->size; *b = handle<VkBuffer>(2); return VK_SUCCESS;
}
void bufferReq(VkDevice, const VkBufferMemoryRequirementsInfo2 *, VkMemoryRequirements2 *out) {
  out->memoryRequirements = {requestedBytes, 64, 1};
}
VkResult allocMem(VkDevice, const VkMemoryAllocateInfo *, const VkAllocationCallbacks *, VkDeviceMemory *m) {
  *m = handle<VkDeviceMemory>(3); return VK_SUCCESS;
}
VkResult bindMem(VkDevice, VkBuffer, VkDeviceMemory, VkDeviceSize) { return VK_SUCCESS; }
void dropBuf(VkDevice, VkBuffer, const VkAllocationCallbacks *) {}
void dropMem(VkDevice, VkDeviceMemory, const VkAllocationCallbacks *) {}
PFN_vkVoidFunction instanceProc(VkInstance, const char *name) {
  if (!strcmp(name, "vkGetPhysicalDeviceExternalBufferPropertiesKHR")) return (PFN_vkVoidFunction)external;
  if (!strcmp(name, "vkGetPhysicalDeviceExternalBufferProperties")) return (PFN_vkVoidFunction)+[](VkPhysicalDevice,
      const VkPhysicalDeviceExternalBufferInfo *, VkExternalBufferProperties *out) { out->externalMemoryProperties = {}; };
  if (!strcmp(name, "vkGetPhysicalDeviceMemoryProperties")) return (PFN_vkVoidFunction)memoryProps;
  return nullptr;
}
PFN_vkVoidFunction deviceProc(VkDevice, const char *name) {
  if (!strcmp(name, "vkGetMemoryHostPointerPropertiesEXT")) return (PFN_vkVoidFunction)hostProps;
  if (!strcmp(name, "vkGetBufferMemoryRequirements2KHR") || !strcmp(name, "vkGetBufferMemoryRequirements2")) return (PFN_vkVoidFunction)bufferReq;
  if (!strcmp(name, "vkCreateBuffer")) return (PFN_vkVoidFunction)makeBuf;
  if (!strcmp(name, "vkAllocateMemory")) return (PFN_vkVoidFunction)allocMem;
  if (!strcmp(name, "vkBindBufferMemory")) return (PFN_vkVoidFunction)bindMem;
  if (!strcmp(name, "vkDestroyBuffer")) return (PFN_vkVoidFunction)dropBuf;
  if (!strcmp(name, "vkFreeMemory")) return (PFN_vkVoidFunction)dropMem;
  return nullptr;
}

struct Layer {
  Instancia inst;
  Dispositivo d;
  ShDirectHeader header{};
  DirectState s;
  DirectSwap w;
  Layer() {
    s.name = "/spatialhub-direct-worker-test-" + std::to_string((long)getpid());
    s.h = &header; s.buf = handle<VkBuffer>(1); s.slotSize = shDirectSlotSize(64, 32, 4096);
    header.generation = 1; header.state = SH_DIRECT_ON; header.hostRequest = 11; header.hostBeat = directNow();
    d.direct = &s; d.hostUpload = true; d.inst = &inst; inst.gipa = instanceProc; inst.hostCore11 = false; inst.hostInstanceCaps = true; d.gdpa = deviceProc;
    s.waitFences = [](VkDevice, uint32_t, const VkFence *, VkBool32, uint64_t) { return fenceDone ? VK_SUCCESS : VK_TIMEOUT; };
    s.resetFences = [](VkDevice, uint32_t, const VkFence *) { return VK_SUCCESS; };
    s.resetCb = [](VkCommandBuffer, VkCommandBufferResetFlags) { return VK_SUCCESS; };
    d.beginCb = [](VkCommandBuffer, const VkCommandBufferBeginInfo *) { return VK_SUCCESS; };
    d.endCb = [](VkCommandBuffer) { return VK_SUCCESS; };
    d.barrier = [](VkCommandBuffer, VkPipelineStageFlags, VkPipelineStageFlags, VkDependencyFlags, uint32_t,
                   const VkMemoryBarrier *, uint32_t n, const VkBufferMemoryBarrier *b, uint32_t, const VkImageMemoryBarrier *) {
      if (n && b->dstQueueFamilyIndex == VK_QUEUE_FAMILY_FOREIGN_EXT) ++releases;
    };
    d.copyImgBuf = [](VkCommandBuffer, VkImage, VkImageLayout, VkBuffer b, uint32_t, const VkBufferImageCopy *) {
      destination = b; ++copies;
    };
    d.updateBuf = [](VkCommandBuffer, VkBuffer, VkDeviceSize, VkDeviceSize, const void *) {};
    d.submit = [](VkQueue, uint32_t, const VkSubmitInfo *, VkFence) { return VK_SUCCESS; };
    w.layout = 1; w.shown = true; w.ext = {64, 32}; w.mode = VK_PRESENT_MODE_MAILBOX_KHR;
    w.shFormat = SH_DIRECT_BGRA8; w.imgs.resize(3);
    for (unsigned i = 0; i < w.imgs.size(); ++i) w.imgs[i].fence = handle<VkFence>(10 + i);
    s.hostWorker = std::thread(directHostWorker, &d);
  }
  ~Layer() {
    stall = false; fenceDone = true;
    { std::lock_guard<std::mutex> g(s.mx); s.hostStop = true; s.hostWake.notify_one(); }
    s.hostWorker.join();
    s.host.reset(); shm_unlink((s.name + ".upload").c_str());
  }
  bool present(unsigned i) {
    std::unique_lock<std::mutex> lock(s.mx, std::defer_lock);
    eventually([&] { return lock.try_lock(); }, "present blocked behind host memory import");
    header.hostBeat = directNow();
    const unsigned before = copies;
    expect(directPresentOne(&d, {}, {}, w, i, nullptr, {}, {}, lock) == VK_SUCCESS, "present failed");
    expect(copies == before + 1, "present copied more or less than once");
    return destination != s.buf;
  }
  auto offered() {
    eventually([&] { return __atomic_load_n(&header.hostInode, __ATOMIC_ACQUIRE) != 0; }, "worker did not offer an inode");
    return directupload::open(s.name + ".upload", __atomic_load_n(&header.hostInode, __ATOMIC_ACQUIRE), header.hostRequest, getpid());
  }
};

void workerTest() {
  using namespace directupload;
  Layer layer;
  expect(!layer.present(0), "first frame must use staging");
  eventually([] { return importing.load(); }, "worker did not enter the delayed driver call");
  expect(!layer.present(1), "blocked registration interrupted fallback");
  // Change dimensions and token during import. The stale candidate must never be offered.
  layer.w.ext = {40, 16}; layer.header.hostRequest = 12;
  expect(!layer.present(2), "resize interrupted fallback");
  stall = false;
  auto first = layer.offered();
  expect(first && first->width == 40 && first->height == 16 && first->head->token == 12, "stale candidate published");
  Buffer rejected; std::string why;
  expect(!rejected.import(first, 4096, {}, {}, {}, instanceProc, deviceProc, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, why) &&
         why.find("features=0 compatible=0") != std::string::npos, "unsupported handle accepted");
  expect(transition(first->head, Empty, Wanted), "viewer could not arm");
  expect(layer.present(0) && releases == 1, "host readback/release missing");
  ShDirectFrame frame{};
  expect(!first->peek(frame) && !layer.present(1), "unfinished readback consumed");
  fenceDone = true;
  eventually([&] { return first->peek(frame); }, "idle game did not publish its last readback");
  expect(frame.seq == 4 && transition(first->head, Ready, Held), "wrong sequence or lease");
  for (int i = 0; i < 9; ++i) expect(!layer.present(1), "held bytes overwritten");
  expect(first->head->seq == frame.seq && releases == 1, "lease changed during fallback");
  // The reader disappears with its GPU still reading. New backing may be used at once.
  layer.header.hostRequest = 13;
  expect(!layer.present(1), "takeover reused the previous mailbox");
  auto next = layer.offered();
  expect(next && next->inode != first->inode && retired(first->head), "takeover recycled a held inode");
  fenceDone = false;
  expect(transition(next->head, Empty, Wanted) && layer.present(2), "new reader did not resume");
  expect(first->head->phase == Held && first->head->seq == 4 && releases == 2, "late reader touched replacement");
  const auto sw = handle<VkSwapchainKHR>(77);
  {
    std::lock_guard<std::mutex> lock(layer.s.mx);
    layer.w.imgs[0].acquired = layer.w.imgs[1].acquired = true;
    layer.s.swaps.emplace(sw, std::move(layer.w));
    layer.s.usable = true; layer.header.readerWants = 1; layer.header.readerBeat = directNow();
    // The first status succeeds even though a second poll would still return timeout.
    layer.s.fenceStatus = [](VkDevice, VkFence) { return VK_SUCCESS; };
  }
  uint32_t index = UINT32_MAX; VkResult result = VK_NOT_READY;
  expect(directAcquire(&layer.d, sw, 0, {}, {}, &index, &result) && result == VK_SUCCESS && index == 2 &&
         next->peek(frame), "successful acquire observation lost before fence reuse");
}
} // namespace
int main() {
  g_log = stderr;
  try { workerTest(); std::puts("PASS: asynchronous import, resize, writer fence, single readback, contention and takeover"); return 0; }
  catch (const std::exception &e) { std::fprintf(stderr, "FAIL: %s\n", e.what()); return 1; }
}
