// (3.5.6) CPU-only check that the layer's present map counts only the presents that go down to Neural Forge
// (capa/present_map.h): a swapchain the bridge takes is not counted, the window's own swapchains are (also in a present that
// mixes both), and so is the window's first frame that the bridge presents down. The real layer code with fake driver
// functions; one /dev/shm region of this process, removed at the end. No Vulkan loader or driver, no GPU.
//   c++ -std=c++17 -O1 -ffunction-sections -fdata-sections tools/test_present_count.cpp -Wl,--gc-sections -ldl -pthread -o /tmp/test_present_count && /tmp/test_present_count
#include "../capa/spatialhub_layer.cpp"

#include <stdexcept>

namespace {
int checks = 0;
void expect(bool ok, const std::string &what) {
  checks++;
  if (!ok) throw std::runtime_error(what);
}
template <class T> T handle(uintptr_t n) { return (T)n; }
unsigned presentsDown = 0;
VkSwapchainKHR presentedDown = VK_NULL_HANDLE;

uint64_t countOf(Dispositivo &d, VkSwapchainKHR sw) {
  std::lock_guard<std::mutex> g(g_mx);
  return d.swaps[sw].line.presents;
}
uint64_t written() { return g_presentMap.head ? __atomic_load_n(&g_presentMap.head->written, __ATOMIC_ACQUIRE) : 0; }
}  // namespace

int main() {
  setenv("SPATIALHUB_PRESENT_MAP", "1", 1);
  char name[64];
  shPresentMapName((long)getpid(), name, sizeof name);
  try {
    Dispositivo d;
    const VkSwapchainKHR window = handle<VkSwapchainKHR>(11), bridged = handle<VkSwapchainKHR>(12);
    {
      std::lock_guard<std::mutex> g(g_mx);
      for (VkSwapchainKHR sw : {window, bridged}) {
        Dispositivo::Swap &w = d.swaps[sw];
        w.ext = {1920, 1080};
        w.line = shLineageForNew(nullptr, &g_lineEpochs);
      }
      d.swaps[bridged].bridged = true;
    }

    // a present of each, and one that mixes both: only the window's own swapchain goes down, so only it counts
    const VkSwapchainKHR both[2] = {window, bridged};
    const uint32_t indices[2] = {0, 0};
    VkPresentInfoKHR pi{};
    pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, pi.pImageIndices = indices;
    for (int k = 0; k < 3; k++) {
      std::lock_guard<std::mutex> g(g_mx);
      pi.swapchainCount = 1, pi.pSwapchains = &both[k == 1 ? 1 : 0];
      publishPresents(&d, &pi);
    }
    {
      std::lock_guard<std::mutex> g(g_mx);
      pi.swapchainCount = 2, pi.pSwapchains = both;
      publishPresents(&d, &pi);
    }
    expect(countOf(d, window) == 3, "the window's swapchain counts its three presents");
    expect(countOf(d, bridged) == 0, "the bridge's swapchain counts none: its presents never go down");
    expect(written() == 3, "three entries in the map");
    ShPresentEntry e{};
    expect(shPresentNewest(g_presentMap.head, 1920, 1080, monotonoNs(), 1000000000ull, &e) && e.present == 3, "the newest is present 3");

    // the bridge's present down (the window's first frame) counts
    {
      std::lock_guard<std::mutex> g(g_mx);
      publishWentDown(&d, {bridged});
    }
    expect(countOf(d, bridged) == 1 && written() == 4, "the first frame the bridge presents down counts once");

    // directPresent tells which of its swapchains went down: the first frame of the window only
    ShDirectHeader header{};
    DirectState s;
    s.h = &header, s.buf = handle<VkBuffer>(1), s.slotSize = shDirectSlotSize(64, 32, 4096);
    header.generation = 1;
    DirectSwap &w = s.swaps[bridged];
    w.layout = 1, w.ext = {64, 32}, w.mode = VK_PRESENT_MODE_MAILBOX_KHR, w.shFormat = SH_DIRECT_BGRA8;
    w.realImgs = {handle<VkImage>(90)};
    w.imgs.resize(3);
    for (unsigned i = 0; i < w.imgs.size(); i++) w.imgs[i].fence = handle<VkFence>(20 + i);
    d.direct = &s, d.hostUpload = false;
    d.acquireImage = [](VkDevice, VkSwapchainKHR, uint64_t, VkSemaphore, VkFence, uint32_t *idx) {
      *idx = 0;
      return VK_SUCCESS;
    };
    s.resetCb = [](VkCommandBuffer, VkCommandBufferResetFlags) { return VK_SUCCESS; };
    s.resetFences = [](VkDevice, uint32_t, const VkFence *) { return VK_SUCCESS; };
    s.copyImage = [](VkCommandBuffer, VkImage, VkImageLayout, VkImage, VkImageLayout, uint32_t, const VkImageCopy *) {};
    d.beginCb = [](VkCommandBuffer, const VkCommandBufferBeginInfo *) { return VK_SUCCESS; };
    d.endCb = [](VkCommandBuffer) { return VK_SUCCESS; };
    d.barrier = [](VkCommandBuffer, VkPipelineStageFlags, VkPipelineStageFlags, VkDependencyFlags, uint32_t, const VkMemoryBarrier *, uint32_t,
                   const VkBufferMemoryBarrier *, uint32_t, const VkImageMemoryBarrier *) {};
    d.copyImgBuf = [](VkCommandBuffer, VkImage, VkImageLayout, VkBuffer, uint32_t, const VkBufferImageCopy *) {};
    d.updateBuf = [](VkCommandBuffer, VkBuffer, VkDeviceSize, VkDeviceSize, const void *) {};
    d.submit = [](VkQueue, uint32_t, const VkSubmitInfo *, VkFence) { return VK_SUCCESS; };
    d.present = [](VkQueue, const VkPresentInfoKHR *p) {
      presentsDown++;
      presentedDown = p->swapchainCount == 1 ? p->pSwapchains[0] : VK_NULL_HANDLE;
      return VK_SUCCESS;
    };
    VkPresentInfoKHR mine{};
    mine.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, mine.swapchainCount = 1, mine.pSwapchains = &bridged, mine.pImageIndices = indices;
    std::vector<VkSwapchainKHR> down;
    VkResult rd = VK_ERROR_UNKNOWN;
    expect(directPresent(&d, VK_NULL_HANDLE, &mine, &rd, &down) && rd == VK_SUCCESS, "the bridge answers its present");
    expect(presentsDown == 1 && presentedDown == bridged && w.shown, "the window got its first frame, presented down");
    expect(down == std::vector<VkSwapchainKHR>({bridged}), "and directPresent says so");
    down.clear();
    expect(directPresent(&d, VK_NULL_HANDLE, &mine, &rd, &down) && rd == VK_SUCCESS, "the next present");
    expect(presentsDown == 1 && down.empty(), "nothing more goes down");
    expect(directPresent(&d, VK_NULL_HANDLE, &mine, &rd) && presentsDown == 1, "without the list it works as before");
    d.direct = nullptr;

    presentMapClose(&d);
    struct stat st {};
    expect(stat((std::string("/dev/shm") + name).c_str(), &st) != 0, "the region is removed when the device closes");
    std::printf("PASS present count (%d checks)\n", checks);
    return 0;
  } catch (const std::exception &ex) {
    shm_unlink(name);
    std::fprintf(stderr, "FAIL: %s\n", ex.what());
    return 1;
  }
}
