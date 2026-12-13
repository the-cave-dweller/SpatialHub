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
std::atomic<VkFence> signalled{VK_NULL_HANDLE}, slowFence{VK_NULL_HANDLE}, insidePoll{VK_NULL_HANDLE};
std::atomic<unsigned> imports{0}, failImport{0};
VkDeviceSize requestedBytes = 0;
unsigned copies = 0, releases = 0, submissions = 0, gameWaits = 0;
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
  if (++imports == failImport) return VK_ERROR_INVALID_EXTERNAL_HANDLE;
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
  const VkSwapchainKHR swap = handle<VkSwapchainKHR>(77);
  DirectSwap &w;
  explicit Layer(unsigned capacity = 1) : w(s.swaps[swap]) {
    copies = releases = submissions = gameWaits = 0;
    imports = 0; failImport = 0; fenceDone = false; importing = false; stall = true;
    signalled = VK_NULL_HANDLE; slowFence = VK_NULL_HANDLE; insidePoll = VK_NULL_HANDLE;
    s.name = "/spatialhub-direct-worker-test-" + std::to_string((long)getpid());
    s.h = &header; s.buf = handle<VkBuffer>(1); s.slotSize = shDirectSlotSize(64, 32, 4096);
    s.hostSpare = handle<VkFence>(40);
    header.generation = 1; header.state = SH_DIRECT_ON; header.hostRequest = 11; header.hostBeat = directNow();
    header.hostSlotLimit = capacity;
    d.direct = &s; d.hostUpload = true; d.inst = &inst; inst.gipa = instanceProc; inst.hostCore11 = false; inst.hostInstanceCaps = true; d.gdpa = deviceProc;
    s.waitFences = [](VkDevice, uint32_t n, const VkFence *f, VkBool32, uint64_t timeout) {
      expect(n == 1 && timeout == 0, "worker waited for a reader or a blocking fence");
      if (slowFence == *f) {
        insidePoll = *f;
        while (slowFence == *f) std::this_thread::yield();
        insidePoll = VK_NULL_HANDLE;
      }
      return fenceDone || signalled == *f ? VK_SUCCESS : VK_TIMEOUT;
    };
    s.fenceStatus = [](VkDevice, VkFence f) { return fenceDone || signalled == f ? VK_SUCCESS : VK_NOT_READY; };
    s.resetFences = [](VkDevice, uint32_t n, const VkFence *f) {
      expect(n == 1 && *f && *f != insidePoll, "reset a fence still inside a driver call");
      return VK_SUCCESS;
    };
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
    d.submit = [](VkQueue, uint32_t n, const VkSubmitInfo *si, VkFence) {
      expect(n == 1 && si->commandBufferCount == 1, "extra submission for a readback");
      expect(si->waitSemaphoreCount == 1 && si->pWaitSemaphores[0] == handle<VkSemaphore>(55), "incorrect game semaphore");
      ++submissions;
      gameWaits += si->waitSemaphoreCount;
      return VK_SUCCESS;
    };
    w.layout = 1; w.shown = true; w.ext = {64, 32}; w.mode = VK_PRESENT_MODE_MAILBOX_KHR;
    w.shFormat = SH_DIRECT_BGRA8; w.imgs.resize(3);
    for (unsigned i = 0; i < w.imgs.size(); ++i) w.imgs[i].fence = handle<VkFence>(10 + i);
    s.hostWorker = std::thread(directHostWorker, &d);
  }
  ~Layer() {
    stall = false; slowFence = VK_NULL_HANDLE; fenceDone = true;
    { std::lock_guard<std::mutex> g(s.mx); s.hostStop = true; s.hostWake.notify_one(); }
    s.hostWorker.join();
    for (unsigned i = 0; i < s.hosts.size(); ++i) {
      s.hosts[i].buffer.reset();
      shm_unlink(directupload::slotName(s.name, i).c_str());
    }
  }
  bool present(unsigned i) {
    std::unique_lock<std::mutex> lock(s.mx, std::defer_lock);
    eventually([&] { return lock.try_lock(); }, "present blocked behind host memory import");
    __atomic_store_n(&header.hostBeat, directNow(), __ATOMIC_RELEASE);
    const unsigned before = copies;
    const VkSemaphore semaphore = handle<VkSemaphore>(55);
    VkPresentInfoKHR waits{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    waits.waitSemaphoreCount = 1; waits.pWaitSemaphores = &semaphore;
    expect(directPresentOne(&d, {}, {}, w, i, &waits, {}, {}, lock) == VK_SUCCESS, "present failed");
    expect(copies == before + 1 && submissions == copies && gameWaits == copies, "present must copy and wait exactly once");
    return destination != s.buf;
  }
  auto offered(unsigned i = 0) {
    auto &inode = directupload::offeredInode(header, i);
    eventually([&] { return __atomic_load_n(&inode, __ATOMIC_ACQUIRE) != 0; }, "worker did not offer an inode");
    return directupload::open(directupload::slotName(s.name, i), __atomic_load_n(&inode, __ATOMIC_ACQUIRE),
                              __atomic_load_n(&header.hostRequest, __ATOMIC_ACQUIRE), getpid());
  }
};

void workerTest() {
  using namespace directupload;
  Layer layer;
  expect(!layer.present(0), "first frame must use staging");
  eventually([] { return importing.load(); }, "worker did not enter the delayed driver call");
  expect(!layer.present(1), "blocked registration interrupted fallback");
  // Change dimensions and token during import. The stale candidate must never be offered.
  layer.w.ext = {40, 16}; __atomic_store_n(&layer.header.hostRequest, uint64_t(12), __ATOMIC_RELEASE);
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
  __atomic_store_n(&layer.header.hostRequest, uint64_t(13), __ATOMIC_RELEASE);
  expect(!layer.present(1), "takeover reused the previous mailbox");
  auto next = layer.offered();
  expect(next && next->inode != first->inode && retired(first->head), "takeover recycled a held inode");
  fenceDone = false;
  expect(transition(next->head, Empty, Wanted) && layer.present(2), "new reader did not resume");
  expect(first->head->phase == Held && first->head->seq == 4 && releases == 2, "late reader touched replacement");
  {
    std::lock_guard<std::mutex> lock(layer.s.mx);
    layer.w.imgs[0].acquired = layer.w.imgs[1].acquired = true;
    layer.s.usable = true; layer.header.readerWants = 1; layer.header.readerBeat = directNow();
    // The first status succeeds even though a second poll would still return timeout.
    layer.s.fenceStatus = [](VkDevice, VkFence) { return VK_SUCCESS; };
  }
  uint32_t index = UINT32_MAX; VkResult result = VK_NOT_READY;
  expect(directAcquire(&layer.d, layer.swap, 0, {}, {}, &index, &result) && result == VK_SUCCESS && index == 2 &&
         next->peek(frame), "successful acquire observation lost before fence reuse");
}

void twoSlotWorker() {
  using namespace directupload;
  Layer layer(2);
  stall = false;
  expect(!layer.present(2), "first frame must use the legacy ring");
  Regions regions{layer.offered(), nullptr};
  expect(regions[0] && imports == 1 && !layer.header.hostSecondInode, "allocated a second slot for a one-slot reader");
  __atomic_store_n(&layer.header.hostSecondRequest, uint64_t(11), __ATOMIC_RELEASE);
  expect(!layer.present(2), "new request stalled the legacy ring");
  regions[1] = layer.offered(1);
  ReadSlot reads[2];
  for (unsigned i = 0; i < 2; ++i) {
    expect(regions[i] && transition(regions[i]->head, Empty, Wanted), "slot did not arm");
    reads[i].buffer.region = regions[i];
  }
  expect(layer.present(0) && layer.present(1) && !layer.present(2), "two outstanding writes must allow legacy fallback");
  ShDirectFrame frame{};
  signalled = layer.w.imgs[1].fence;
  eventually([&] { return regions[1]->peek(frame); }, "second write waited for the first fence");
  const uint64_t newer = frame.seq;
  expect(!regions[0]->peek(frame) && transition(regions[1]->head, Ready, Held), "read uncompleted first write");
  reads[1].fence = handle<VkFence>(61);
  signalled = layer.w.imgs[0].fence;
  eventually([&] { return regions[0]->peek(frame); }, "older write never completed");
  frame = {};
  expect(!newest(regions, newer, frame) && regions[0]->head->phase == Wanted, "consumed an out-of-order frame");
  expect(layer.present(0), "could not reuse the discarded older frame");
  eventually([&] { return regions[0]->peek(frame); }, "fresh first slot not published");
  expect(frame.seq > newer && transition(regions[0]->head, Ready, Held), "failed to hold two viewer reads");
  reads[0].fence = handle<VkFence>(60);
  const uint64_t heldSequence = frame.seq;
  for (int i = 0; i < 6; ++i) expect(!layer.present(2), "wrote a held slot");
  expect(regions[0]->head->seq == heldSequence && regions[1]->head->seq == newer, "held metadata was overwritten");

  // The actual viewer fence poll must return just the slot whose upload completed, in either order.
  signalled = reads[1].fence;
  for (auto &read : reads) read.poll({}, layer.s.waitFences);
  expect(reads[0].fence && !reads[1].fence && regions[0]->head->phase == Held && regions[1]->head->phase == Wanted,
         "one completion returned both reader leases");
  expect(layer.present(1), "did not use the sole available slot");
  signalled = layer.w.imgs[1].fence;
  eventually([&] { return regions[1]->peek(frame); }, "available slot failed to publish");
  expect(transition(regions[1]->head, Ready, Held), "could not hold second slot for takeover");
  reads[1].fence = handle<VkFence>(62);
  // A reader disappears with both GPU reads held. Even at the same size the new owner needs new pages.
  regions[0]->pages[0] = 0xa1; regions[1]->pages[0] = 0xa2;
  __atomic_store_n(&layer.header.hostRequest, uint64_t(12), __ATOMIC_RELEASE);
  __atomic_store_n(&layer.header.hostSecondRequest, uint64_t(12), __ATOMIC_RELEASE);
  expect(!layer.present(2), "takeover wrote old backing");
  Regions replacement{layer.offered(), layer.offered(1)};
  for (unsigned i = 0; i < 2; ++i) {
    expect(replacement[i] && replacement[i]->width == 64 && replacement[i]->head->token == 12 &&
           replacement[i]->inode != regions[0]->inode && replacement[i]->inode != regions[1]->inode, "recycled a pinned inode");
    signalled = reads[i].fence;
    reads[i].poll({}, layer.s.waitFences);
    expect(retired(regions[i]->head) && regions[i]->head->phase == Held && regions[i]->pages[0] == 0xa1 + i &&
           replacement[i]->head->phase == Empty && !replacement[i]->pages[0], "late reader modified a replacement");
  }
  // A geometry change also retires both slots when the reader nonce stays the same.
  for (const auto &region : replacement) expect(transition(region->head, Empty, Wanted), "replacement did not arm");
  fenceDone = true;
  expect(layer.present(0), "first replacement readback failed");
  eventually([&] { return replacement[0]->peek(frame); }, "replacement never became ready");
  expect(transition(replacement[0]->head, Ready, Held), "could not hold replacement");
  expect(layer.present(1), "second replacement readback failed");
  eventually([&] { return replacement[1]->peek(frame); }, "second replacement never became ready");
  expect(transition(replacement[1]->head, Ready, Held), "could not hold second replacement");
  layer.w.ext = {32, 16};
  expect(!layer.present(2), "resize wrote into old geometry");
  for (unsigned i = 0; i < replacement.size(); ++i) {
    auto resized = layer.offered(i);
    expect(resized && resized->width == 32 && resized->height == 16 && resized->head->token == 12 &&
           resized->inode != replacement[i]->inode && retired(replacement[i]->head) && replacement[i]->head->phase == Held,
           "resize reused a held page");
  }
}

void delayedPoll() {
  using namespace directupload;
  Layer layer(2);
  stall = false;
  expect(!layer.present(2), "missing legacy frame");
  auto region = layer.offered();
  expect(region && transition(region->head, Empty, Wanted), "missing host buffer");
  const VkFence original = layer.w.imgs[0].fence;
  slowFence = original;
  expect(layer.present(0), "missing host readback");
  eventually([&] { return insidePoll == original; }, "worker did not enter delayed fence query");
  expect(!layer.present(1), "a driver query held the game's present mutex");
  layer.s.usable = true; layer.header.readerWants = 1; layer.header.readerBeat = directNow();
  signalled = original;
  uint32_t index = UINT32_MAX; VkResult result = VK_NOT_READY;
  expect(directAcquire(&layer.d, layer.swap, 0, {}, {}, &index, &result) && result == VK_SUCCESS && index == 0,
         "acquire waited for the polling thread");
  ShDirectFrame frame{};
  expect(region->peek(frame) && layer.w.imgs[0].fence != original && layer.s.hostSpare == original,
         "game reclaimed an in-use fence");
  expect(!layer.present(0), "expected ordinary fallback while readback is ready");
  slowFence = VK_NULL_HANDLE;
  eventually([] { return !insidePoll.load(); }, "driver query did not exit");
}

void failedSecondImport() {
  using namespace directupload;
  Layer layer(2);
  failImport = 2; stall = false;
  __atomic_store_n(&layer.header.hostSecondRequest, uint64_t(11), __ATOMIC_RELEASE);
  expect(!layer.present(2), "setup interrupted fallback");
  auto first = layer.offered();
  eventually([] { return imports == 2; }, "did not attempt second import");
  expect(first && transition(first->head, Empty, Wanted) && layer.present(0), "one failed import disabled the healthy slot");
  expect(!layer.present(1) && !layer.present(2) && !layer.header.hostSecondInode, "failed import reused pages or blocked fallback");
}
} // namespace
int main() {
  g_log = stderr;
  try {
    workerTest();
    twoSlotWorker();
    delayedPoll();
    failedSecondImport();
    std::puts("PASS: one and two slots, one copy and semaphore wait, independent fences, out-of-order completion, import failure, resize and takeover");
    return 0;
  } catch (const std::exception &e) { std::fprintf(stderr, "FAIL: %s\n", e.what()); return 1; }
}
