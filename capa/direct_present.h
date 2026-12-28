/* direct_present.h — (3.2.34) the layer's side of direct_share.h: the game's frames straight to the viewer, for a game drawn
   on one card and shown through another. Included by spatialhub_layer.cpp inside its namespace, after Dispositivo.

   Armed by `spatialhub game` with SPATIALHUB_DIRECT_FRAMES=1 (only where the game's card is not the monitor's): without it
   nothing here is hooked and the device is made exactly as before.

   HOW. The game's swapchain is still made for its window, whatever the window is (X11 through Xwayland, or Wayland), and its
   handle is the one the game keeps: every call that names the swapchain and is not hooked here goes on working (HDR metadata,
   Reflex's sleep, the status). What changes while the viewer asks for the frames:
     - vkGetSwapchainImagesKHR gives the game images of the layer's own, of the same format, size and use;
     - vkAcquireNextImageKHR hands out one whose copy has ended, and signals the game's semaphore and fence itself;
     - vkQueuePresentKHR copies the image into the shared region (the four writes of direct_share.h) and presents nothing.
   The copy and the signalling go through a queue of the layer's own, asked for when the device is made: the game's queues
   are never touched from here, so nothing has to be synchronised with the game's threads, and the copy does not wait behind
   the next frame's drawing. The images are shared between queue families for that.

   The window gets the first frame of each swapchain, presented for real: a Wayland window is not mapped (and takes no
   keyboard or mouse) until it has a buffer, and an X11 one would stay with whatever was there. After that nothing crosses
   cards through the window.

   The state changes only when the game makes its swapchain: the layer asks for that with VK_ERROR_OUT_OF_DATE_KHR at an
   acquire, where nothing has been taken yet. To direct when the viewer starts asking; back to the window as soon as it stops
   or is not heard from for two seconds.

   The frames travel as 8 bits per channel. A swapchain of 10 (what Unreal makes even without HDR) is taken down to 8 on the
   game's card first (vkCmdBlitImage, which needs a queue that draws: a second queue of the layer's, used only for those).

   NOT here: HDR swapchains (HDR10, scRGB: they stay with the window), and games inside gamescope or with a frame generator
   of their own in the game (the launcher does not arm those). */
#pragma once
#include "direct_share.h"

bool directArmed() {
  static const bool k = [] {
    const char *e = std::getenv("SPATIALHUB_DIRECT_FRAMES");
    return e && e[0] == '1' && !e[1];
  }();
  return k;
}

/* The device the game opens is the desktop's own card (SPATIALHUB_DIRECT_DESKTOP_PCI, from the launcher): there the window's
   path hands the frame over as it is and this one would only add a copy */
bool directOnDesktopCard(const std::string &pci, const char *desktop) {
  if (!desktop || !*desktop || pci != desktop) return false;
  anota("[direct] this device is the desktop's own card (%s): the frames stay with the window, which costs nothing there", desktop);
  return true;
}

uint64_t directNow() {
  timespec ts{};
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

/* ---- the kind of window: the surface's, noted when the game makes it ---- */
typedef VkResult(VKAPI_PTR *DirectCreateSurface)(VkInstance, const void *, const VkAllocationCallbacks *, VkSurfaceKHR *);
std::mutex g_directSurfMx;
std::unordered_map<uint64_t, uint32_t> g_directSurf;

VkResult directCreateSurface(const char *name, uint32_t kind, VkInstance inst, const void *ci, const VkAllocationCallbacks *a,
                             VkSurfaceKHR *out) {
  PFN_vkGetInstanceProcAddr gipa = nullptr;
  {
    std::lock_guard<std::mutex> g(g_mx);
    auto it = g_inst.find(llave(inst));
    if (it != g_inst.end()) gipa = it->second.gipa;
  }
  DirectCreateSurface next = gipa ? (DirectCreateSurface)gipa(inst, name) : nullptr;
  if (!next) return VK_ERROR_INITIALIZATION_FAILED;
  const VkResult r = next(inst, ci, a, out);
  if (r == VK_SUCCESS && out) {
    std::lock_guard<std::mutex> g(g_directSurfMx);
    g_directSurf[(uint64_t)*out] = kind;
  }
  return r;
}
VKAPI_ATTR VkResult VKAPI_CALL DirectCreateXcbSurface(VkInstance i, const void *ci, const VkAllocationCallbacks *a, VkSurfaceKHR *s) {
  return directCreateSurface("vkCreateXcbSurfaceKHR", SH_DIRECT_SURFACE_X11, i, ci, a, s);
}
VKAPI_ATTR VkResult VKAPI_CALL DirectCreateXlibSurface(VkInstance i, const void *ci, const VkAllocationCallbacks *a, VkSurfaceKHR *s) {
  return directCreateSurface("vkCreateXlibSurfaceKHR", SH_DIRECT_SURFACE_X11, i, ci, a, s);
}
VKAPI_ATTR VkResult VKAPI_CALL DirectCreateWaylandSurface(VkInstance i, const void *ci, const VkAllocationCallbacks *a, VkSurfaceKHR *s) {
  return directCreateSurface("vkCreateWaylandSurfaceKHR", SH_DIRECT_SURFACE_WAYLAND, i, ci, a, s);
}
PFN_vkVoidFunction directInstanceHook(const char *n) {
  if (!directArmed() || inerte()) return nullptr;
  if (!std::strcmp(n, "vkCreateXcbSurfaceKHR")) return (PFN_vkVoidFunction)&DirectCreateXcbSurface;
  if (!std::strcmp(n, "vkCreateXlibSurfaceKHR")) return (PFN_vkVoidFunction)&DirectCreateXlibSurface;
  if (!std::strcmp(n, "vkCreateWaylandSurfaceKHR")) return (PFN_vkVoidFunction)&DirectCreateWaylandSurface;
  return nullptr;
}
uint32_t directSurfaceKind(VkSurfaceKHR s) {
  std::lock_guard<std::mutex> g(g_directSurfMx);
  auto it = g_directSurf.find((uint64_t)s);
  return it == g_directSurf.end() ? SH_DIRECT_SURFACE_OTHER : it->second;
}
const char *directSurfaceName(uint32_t kind) {
  return kind == SH_DIRECT_SURFACE_X11 ? "an X11 window (Xwayland)" : kind == SH_DIRECT_SURFACE_WAYLAND ? "a Wayland window" : "a window of another kind";
}

/* ---- the queue of the layer's own, asked for when the device is made ---- */
struct DirectQueueAsk {
  std::vector<VkDeviceQueueCreateInfo> infos;
  std::vector<float> priorities[2];   /* of the families that got one more queue */
  std::vector<uint32_t> families;     /* every family the device will have queues of */
  uint32_t family = UINT32_MAX, index = 0;         /* the queue that copies */
  uint32_t drawFamily = UINT32_MAX, drawIndex = 0; /* the one that can also take a frame down to 8 bits; may be the same */
  bool asked = false;
};

/* One more queue in the device the game asks for, to copy the frames: of a family that only copies if there is one free (the
   copy then runs beside the drawing), else one that computes, else one that draws. And one that draws, for the frames that
   have to be taken down to 8 bits first (the same one if the first already draws). Changes c2's queues; `ask` keeps what they
   point to */
void directRequestQueue(Instancia *inst, VkPhysicalDevice fisico, VkDeviceCreateInfo &c2, DirectQueueAsk &ask) {
  auto famProps = (PFN_vkGetPhysicalDeviceQueueFamilyProperties)inst->gipa(inst->inst, "vkGetPhysicalDeviceQueueFamilyProperties");
  if (!famProps || !c2.pQueueCreateInfos) return;
  uint32_t n = 0;
  famProps(fisico, &n, nullptr);
  if (!n) return;
  std::vector<VkQueueFamilyProperties> fams(n);
  famProps(fisico, &n, fams.data());
  ask.infos.assign(c2.pQueueCreateInfos, c2.pQueueCreateInfos + c2.queueCreateInfoCount);
  auto requested = [&](uint32_t f) {
    uint32_t c = 0;
    for (const VkDeviceQueueCreateInfo &qi : ask.infos)
      if (qi.queueFamilyIndex == f) c += qi.queueCount;
    return c;
  };
  const VkQueueFlags kNotThese = 0x20u | 0x40u | 0x100u;   /* video decode, video encode, optical flow: not for copying images */
  auto pick = [&](bool mustDraw) {
    int best = -1, bestScore = 0;
    for (uint32_t f = 0; f < n; f++) {
      const VkQueueFlags fl = fams[f].queueFlags;
      if (fl & kNotThese) continue;
      if (mustDraw ? !(fl & VK_QUEUE_GRAPHICS_BIT) : !(fl & (VK_QUEUE_TRANSFER_BIT | VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT))) continue;
      if (fams[f].queueCount <= requested(f)) continue;
      const int score = (fl & VK_QUEUE_GRAPHICS_BIT) ? 1 : (fl & VK_QUEUE_COMPUTE_BIT) ? 2 : 3;
      if (score > bestScore) best = (int)f, bestScore = score;
    }
    return best;
  };
  int added = 0;
  /* one more queue of family f; its number, or UINT32_MAX if it cannot be */
  auto add = [&](uint32_t f) -> uint32_t {
    std::vector<float> &prio = ask.priorities[added];
    for (VkDeviceQueueCreateInfo &qi : ask.infos)
      if (qi.queueFamilyIndex == f && qi.flags == 0) {
        prio.assign(qi.pQueuePriorities, qi.pQueuePriorities + qi.queueCount);
        prio.push_back(qi.queueCount ? qi.pQueuePriorities[0] : 0.5f);
        qi.pQueuePriorities = prio.data();
        added++;
        return qi.queueCount++;
      }
    if (requested(f) != 0) return UINT32_MAX;   /* only there with flags of its own (protected): left alone */
    prio.assign(1, 0.5f);
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qi.queueFamilyIndex = f;
    qi.queueCount = 1;
    qi.pQueuePriorities = prio.data();
    ask.infos.push_back(qi);
    added++;
    return 0;
  };
  const int copy = pick(false);
  if (copy < 0) return;
  ask.index = add((uint32_t)copy);
  if (ask.index == UINT32_MAX) return;
  ask.family = (uint32_t)copy;
  if (fams[copy].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
    ask.drawFamily = ask.family, ask.drawIndex = ask.index;
  } else {
    const int draw = pick(true);
    const uint32_t di = draw >= 0 ? add((uint32_t)draw) : UINT32_MAX;
    if (di != UINT32_MAX) ask.drawFamily = (uint32_t)draw, ask.drawIndex = di;
  }
  /* the families the layer's images are shared between: those that draw, compute or copy (a video family has no use for them) */
  for (const VkDeviceQueueCreateInfo &qi : ask.infos)
    if (qi.queueFamilyIndex < n && !(fams[qi.queueFamilyIndex].queueFlags & kNotThese) &&
        std::find(ask.families.begin(), ask.families.end(), qi.queueFamilyIndex) == ask.families.end())
      ask.families.push_back(qi.queueFamilyIndex);
  c2.queueCreateInfoCount = (uint32_t)ask.infos.size();
  c2.pQueueCreateInfos = ask.infos.data();
  ask.asked = true;
}

/* ---- the state ---- */
struct DirectImage {
  VkImage img = VK_NULL_HANDLE;
  VkDeviceMemory mem = VK_NULL_HANDLE;
  VkCommandBuffer cb = VK_NULL_HANDLE;
  VkFence fence = VK_NULL_HANDLE;
  bool acquired = false;   /* with the game: handed out and not presented yet */
  bool pending = false;    /* presented: its copy was submitted and its fence not seen signalled yet */
};
struct DirectSwap {
  VkFormat fmt = VK_FORMAT_UNDEFINED;
  VkExtent2D ext{};
  VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
  uint32_t shFormat = 0;
  bool convert = false;            /* not 8 bits: taken down to 8 on the game's card before the copy */
  VkImage conv = VK_NULL_HANDLE;   /* where to, one for the swapchain (its copies go one after another through one queue) */
  VkDeviceMemory convMem = VK_NULL_HANDLE;
  uint32_t surface = SH_DIRECT_SURFACE_OTHER;
  std::vector<DirectImage> imgs;
  std::vector<VkImage> realImgs;   /* the window's own, for its first frame */
  bool shown = false;              /* the window has its first frame */
  int showTries = 0;
  bool retired = false;            /* the game made another swapchain from this one */
  uint64_t layout = 0;             /* the region's generation its copies are written in */
  uint64_t nextNs = 0;             /* with vsync: when the next present is due */
};
struct DirectState {
  bool usable = false;
  uint32_t family = UINT32_MAX, index = 0, drawFamily = UINT32_MAX, drawIndex = 0;
  std::vector<uint32_t> families;
  VkQueue queue = VK_NULL_HANDLE;      /* copies */
  VkQueue drawQueue = VK_NULL_HANDLE;  /* copies after taking the frame down to 8 bits; null = no such queue */
  std::mutex queueMx;              /* the layer's queues: one submit at a time */
  VkCommandPool pool = VK_NULL_HANDLE, drawPool = VK_NULL_HANDLE;
  VkSemaphore semAcquired = VK_NULL_HANDLE, semShown = VK_NULL_HANDLE, semMixed = VK_NULL_HANDLE;
  PFN_vkCreateFence createFence = nullptr;
  PFN_vkDestroyFence destroyFence = nullptr;
  PFN_vkWaitForFences waitFences = nullptr;
  PFN_vkGetFenceStatus fenceStatus = nullptr;
  PFN_vkResetFences resetFences = nullptr;
  PFN_vkCmdCopyImage copyImage = nullptr;
  PFN_vkResetCommandBuffer resetCb = nullptr;
  PFN_vkFreeCommandBuffers freeCbs = nullptr;
  /* the shared region */
  std::string name;
  int fd = -1;
  uint8_t *base = nullptr;
  uint64_t mapped = 0;
  ShDirectHeader *h = nullptr;
  VkBuffer buf = VK_NULL_HANDLE;
  VkDeviceMemory bufMem = VK_NULL_HANDLE;
  uint64_t slotSize = 0;
  uint64_t fileBytes = 0;          /* (3.2.38) the file only grows: the viewer may be copying from what it mapped */
  struct HostSlot {
    std::unique_ptr<directupload::Buffer> buffer;
    VkFence fence = VK_NULL_HANDLE; // Borrowed from the image until its readback completes.
    uint64_t attempt = 0;
  };
  std::array<HostSlot, directupload::MaxSlots> hosts;
  struct HostRequest { uint64_t token = 0; uint32_t width = 0, height = 0, format = 0, slots = 1; } hostRequest;
  uint64_t hostEpoch = 0;
  // At most one driver poll runs outside mx. An image reclaimed during that call takes the spare.
  VkFence hostPolling = VK_NULL_HANDLE, hostSpare = VK_NULL_HANDLE;
  std::thread hostWorker;
  std::condition_variable hostWake;
  bool hostStop = false;
  uint64_t seq = 0;
  std::mutex mx;                   /* the swapchains and their images' state */
  std::unordered_map<VkSwapchainKHR, DirectSwap> swaps;   /* by the window's swapchain, the handle the game has */
  uint64_t askedNs = 0;            /* the last time the game was asked for a new swapchain */
  bool refused = false;            /* the game's last swapchain could not go direct: not asked for another until it changes */
  bool said = false;
};

/* (3.2.38) The region is named by the process, so one device of the process has it at a time: the first that makes it, until it
   is destroyed. A second device opened meanwhile (a D3D11 one beside the game's D3D12, a probe) keeps its window: before, it
   unlinked the name from under the first and the viewer lost the game */
std::mutex g_directOwnerMx;
DirectState *g_directOwner = nullptr;

std::string directName() {
  const char *e = std::getenv("SPATIALHUB_DIRECT_SHM");
  if (e && *e) return e;
  return "/spatialhub-direct-" + std::to_string((long)getpid());
}

VkResult directSubmit(Dispositivo *d, VkQueue q, const VkSubmitInfo *si, VkFence f) {
  DirectState *s = d->direct;
  std::lock_guard<std::mutex> g(s->queueMx);
  return d->submit(q, si ? 1 : 0, si, f);
}

// All producer-side mailbox state and borrowed fence handles are protected by DirectState::mx.
void directHostRetire(DirectState *s, unsigned i) {
  if (s->hosts[i].buffer) directupload::retire(s->hosts[i].buffer->region->head);
  if (s->h) __atomic_store_n(&directupload::offeredInode(*s->h, i), uint64_t(0), __ATOMIC_RELEASE);
  s->hostWake.notify_one();
}

void directHostRequest(DirectState *s, DirectState::HostRequest request = {}) {
  const auto &old = s->hostRequest;
  if (old.token == request.token && old.width == request.width && old.height == request.height && old.format == request.format) {
    if (old.slots != request.slots) {
      if (request.slots == 1) directHostRetire(s, 1);
      s->hosts[1].attempt = 0;
      s->hostRequest.slots = request.slots;
      s->hostWake.notify_one();
    }
    return;
  }
  s->hostRequest = request;
  ++s->hostEpoch;
  for (unsigned i = 0; i < s->hosts.size(); ++i) directHostRetire(s, i);
}

uint64_t directHostReader(const DirectState *s, uint64_t now) {
  if (!s->h) return 0;
  const uint64_t request = __atomic_load_n(&s->h->hostRequest, __ATOMIC_ACQUIRE);
  const uint64_t beat = __atomic_load_n(&s->h->hostBeat, __ATOMIC_ACQUIRE);
  return beat && (beat > now ? beat - now : now - beat) < SH_DIRECT_STALE_NS ? request : 0;
}

void directHostFinished(DirectState::HostSlot &slot, VkResult r) {
  if (r == VK_TIMEOUT) return;
  auto *head = slot.buffer->region->head;
  if (r != VK_SUCCESS) directupload::retire(head);
  if (r != VK_SUCCESS && r != VK_ERROR_DEVICE_LOST) return;
  slot.fence = VK_NULL_HANDLE;
  if (!directupload::retired(head)) directupload::transition(head, directupload::Writing, directupload::Ready);
}

// Called with mx when acquire/drain/destruction has observed this specific image's fence.
void directHostImageFinished(DirectState *s, DirectImage &image, VkResult result) {
  for (auto &slot : s->hosts) {
    if (!slot.fence || slot.fence != image.fence) continue;
    if (image.fence == s->hostPolling) std::swap(image.fence, s->hostSpare);
    directHostFinished(slot, result);
    s->hostWake.notify_one();
    break;
  }
}

void directHostWorker(Dispositivo *d) {
  DirectState *s = d->direct;
  std::unique_lock<std::mutex> lock(s->mx);
  while (!s->hostStop) {
    for (auto &slot : s->hosts) {
      const VkFence fence = slot.fence;
      if (!fence) continue;
      s->hostPolling = fence;
      lock.unlock();
      const VkResult result = s->waitFences(d->dev, 1, &fence, VK_TRUE, 0);
      lock.lock();
      s->hostPolling = VK_NULL_HANDLE;
      if (slot.fence == fence) directHostFinished(slot, result);
    }
    if (s->hostStop) break;
    bool changed = false, pending = false;
    for (unsigned i = 0; i < s->hosts.size(); ++i) {
      auto &slot = s->hosts[i];
      if (slot.fence) { pending = true; continue; }
      if (slot.buffer && directupload::retired(slot.buffer->region->head)) {
        if (s->h) __atomic_store_n(&directupload::offeredInode(*s->h, i), uint64_t(0), __ATOMIC_RELEASE);
        auto old = std::move(slot.buffer);
        lock.unlock();
        shm_unlink(directupload::slotName(s->name, i).c_str());
        old.reset(); // Free and unpin outside the game's mutex.
        lock.lock();
        changed = true;
        break;
      }
      if (slot.buffer || i >= s->hostRequest.slots || !s->hostRequest.token || s->hostEpoch == slot.attempt) continue;
      const auto request = s->hostRequest;
      const uint64_t epoch = slot.attempt = s->hostEpoch;
      lock.unlock();
      // Only this worker creates/unlinks the name. Every allocation has a new inode.
      const auto name = directupload::slotName(s->name, i);
      shm_unlink(name.c_str());
      std::string why;
      auto region = directupload::create(name, request.token, request.width, request.height, request.format, &why);
      std::unique_ptr<directupload::Buffer> buffer(new (std::nothrow) directupload::Buffer);
      if (!buffer) why = "out of memory";
      const bool ok = region && buffer && buffer->import(region, d->alineacionHost, d->inst->inst, d->fisico,
                              d->dev, d->inst->gipa, d->gdpa, VK_BUFFER_USAGE_TRANSFER_DST_BIT, why, !d->inst->hostCore11);
      if (!ok) anota("[direct] host mailbox unavailable at %ux%u: %s", request.width, request.height, why.c_str());
      lock.lock();
      if (ok && !s->hostStop && epoch == s->hostEpoch && i < s->hostRequest.slots && directHostReader(s, directNow()) == request.token &&
          __atomic_load_n(&s->h->state, __ATOMIC_ACQUIRE) == SH_DIRECT_ON) {
        slot.buffer = std::move(buffer);
        __atomic_store_n(&directupload::offeredInode(*s->h, i), region->inode, __ATOMIC_RELEASE);
      } else {
        lock.unlock();
        if (ok) anota("[direct] retired host mailbox candidate before publication");
        if (region) shm_unlink(name.c_str());
        buffer.reset();
        region.reset();
        lock.lock();
      }
      changed = true;
      break;
    }
    if (changed) continue;
    if (pending) s->hostWake.wait_for(lock, std::chrono::microseconds(100));
    else s->hostWake.wait(lock);
  }
}

DirectState::HostSlot *directHostBegin(Dispositivo *d, const DirectSwap &w, uint64_t now) {
  DirectState *s = d->direct;
  if (!d->hostUpload) return nullptr;
  const uint64_t request = directHostReader(s, now);
  if (!request) { directHostRequest(s); return nullptr; }
  const unsigned count = s->h->hostSlotLimit == 2 && __atomic_load_n(&s->h->hostSecondRequest, __ATOMIC_ACQUIRE) == request ? 2 : 1;
  directHostRequest(s, {request, w.ext.width, w.ext.height, w.shFormat, count});
  for (unsigned i = 0; i < count; ++i) {
    auto &slot = s->hosts[i];
    if (!slot.buffer || slot.fence) continue;
    auto *head = slot.buffer->region->head;
    if (directupload::retired(head)) { s->hostWake.notify_one(); continue; }
    if (directupload::transition(head, directupload::Wanted, directupload::Writing)) return &slot;
  }
  return nullptr;
}

/* with s->mx: waits (up to a second) for every copy still on its way, of every swapchain */
bool directDrain(Dispositivo *d) {
  DirectState *s = d->direct;
  std::vector<VkFence> pend;
  for (auto &kv : s->swaps)
    for (DirectImage &im : kv.second.imgs)
      if (im.pending) pend.push_back(im.fence);
  if (pend.empty()) return true;
  if (s->waitFences(d->dev, (uint32_t)pend.size(), pend.data(), VK_TRUE, 1000000000ull) != VK_SUCCESS) return false;
  for (auto &kv : s->swaps)
    for (DirectImage &im : kv.second.imgs) if (im.pending) {
      directHostImageFinished(s, im, VK_SUCCESS);
      im.pending = false;
    }
  return true;
}

void directDropBuffer(Dispositivo *d) {
  DirectState *s = d->direct;
  if (s->buf) d->destroyBuffer(d->dev, s->buf, nullptr);
  if (s->bufMem) d->free(d->dev, s->bufMem, nullptr);
  s->buf = VK_NULL_HANDLE, s->bufMem = VK_NULL_HANDLE;
}

/* maps `bytes` of the region (at least the header) */
bool directMap(DirectState *s, uint64_t bytes) {
  if (s->base) munmap(s->base, s->mapped);
  s->base = nullptr, s->h = nullptr, s->mapped = 0;
  void *m = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, s->fd, 0);
  if (m == MAP_FAILED) return false;
  s->base = (uint8_t *)m, s->mapped = bytes, s->h = (ShDirectHeader *)m;
  return true;
}

/* with s->mx: the region laid out for frames of w x h, and imported so the card writes in it. False = it cannot be */
bool directLayout(Dispositivo *d, uint32_t w, uint32_t h) {
  DirectState *s = d->direct;
  const uint64_t need = shDirectSlotSize(w, h, d->alineacionHost);
  if (s->buf && s->slotSize == need) {
    if (s->h->width == w && s->h->height == h) return true;
    // Portrait and landscape can have the same byte size. Invalidate the old frame even when reusing the allocation.
    if (!directDrain(d)) return false;
    __atomic_store_n(&s->h->lastSeq, 0, __ATOMIC_RELEASE);
    __atomic_add_fetch(&s->h->generation, uint64_t(1), __ATOMIC_RELEASE);
    return true;
  }
  if (!directDrain(d)) return false;   /* nothing may still be writing the old slots */
  directDropBuffer(d);
  const uint64_t total = shDirectTotal(need, d->alineacionHost);
  __atomic_store_n(&s->h->lastSeq, 0, __ATOMIC_RELEASE);
  s->h->slotSize = 0;
  s->slotSize = 0;
  /* (3.2.38) the file is never made smaller: pages past a shrunk file's end go from every mapping, and the viewer may be in the
     middle of copying a frame out of the layout it mapped (a smaller swapchain, 3840x2160 to 2560x1440, would have killed it) */
  const bool grown = total <= s->fileBytes || ftruncate(s->fd, (off_t)total) == 0;
  if (grown && total > s->fileBytes) s->fileBytes = total;
  if (!grown || !directMap(s, total)) {
    anota("[direct] the shared region could not be made for %ux%u (%llu MiB): %s", w, h, (unsigned long long)(total >> 20), std::strerror(errno));
    if (!directMap(s, SH_DIRECT_HEADER)) s->usable = false;
    return false;
  }
  const char *why = nullptr;
  VkMemoryHostPointerPropertiesEXT hp{VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT};
  if (d->hostPtrProps(d->dev, VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, s->base, &hp) != VK_SUCCESS) {
    why = "vkGetMemoryHostPointerPropertiesEXT failed";
  } else {
    VkExternalMemoryBufferCreateInfo eb{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO};
    eb.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.pNext = &eb;
    bi.size = total;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (d->createBuffer(d->dev, &bi, nullptr, &s->buf) != VK_SUCCESS) {
      s->buf = VK_NULL_HANDLE;
      why = "vkCreateBuffer on the shared memory failed";
    } else {
      VkMemoryRequirements mr{};
      d->bufReqs(d->dev, s->buf, &mr);
      uint32_t type = UINT32_MAX;
      const uint32_t bits = mr.memoryTypeBits & hp.memoryTypeBits;
      for (uint32_t i = 0; i < 32; i++)
        if (bits & (1u << i)) {
          type = i;
          break;
        }
      VkImportMemoryHostPointerInfoEXT imp{VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT};
      imp.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;
      imp.pHostPointer = s->base;
      VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
      ai.pNext = &imp;
      ai.allocationSize = total;
      ai.memoryTypeIndex = type;
      if (type == UINT32_MAX || d->alloc(d->dev, &ai, nullptr, &s->bufMem) != VK_SUCCESS || d->bind(d->dev, s->buf, s->bufMem, 0) != VK_SUCCESS)
        why = "the driver does not import the shared memory";
    }
  }
  if (why) {
    directDropBuffer(d);
    anota("[direct] the card cannot write into the shared region (%s): the frames stay with the window", why);
    if (!directMap(s, SH_DIRECT_HEADER)) s->usable = false;   /* the header alone again; the file keeps its size */
    return false;
  }
  s->slotSize = need;
  s->h->generation++;
  s->h->total = total;
  s->h->slotSize = need;
  return true;
}

/* when the device is made, with the queue it was given. Leaves d->direct null when the path cannot be on this device */
void directCreate(Dispositivo *d, const DirectQueueAsk &ask) {
  {   /* MAKO's generator is another Vulkan program with the game's environment: it presents nothing */
    char exe[512];
    const ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n > 0 && std::strstr(std::string(exe, (size_t)n).c_str(), "mako-fg-host")) return;
  }
  std::lock_guard<std::mutex> owner(g_directOwnerMx);
  if (g_directOwner) {
    anota("[direct] another device of this process has the region: this one keeps its window");
    return;
  }
  DirectState *s = new DirectState;
  s->family = ask.family, s->index = ask.index, s->families = ask.families;
  s->drawFamily = ask.drawFamily, s->drawIndex = ask.drawIndex;
#define DIRECT_LOAD(field, name) s->field = (decltype(s->field))d->gdpa(d->dev, name)
  DIRECT_LOAD(createFence, "vkCreateFence");
  DIRECT_LOAD(destroyFence, "vkDestroyFence");
  DIRECT_LOAD(waitFences, "vkWaitForFences");
  DIRECT_LOAD(fenceStatus, "vkGetFenceStatus");
  DIRECT_LOAD(resetFences, "vkResetFences");
  DIRECT_LOAD(copyImage, "vkCmdCopyImage");
  DIRECT_LOAD(resetCb, "vkResetCommandBuffer");
  DIRECT_LOAD(freeCbs, "vkFreeCommandBuffers");
#undef DIRECT_LOAD
  /* (3.2.38) whatever fails from here on, nothing of this is left behind: a state without its region made the first
     vkCreateSwapchainKHR read a null header */
  auto giveUp = [&](const char *why) {
    anota("[direct] not available on this device (%s): the frames stay with the window", why);
    if (s->semAcquired) d->destroySem(d->dev, s->semAcquired, nullptr);
    if (s->semShown) d->destroySem(d->dev, s->semShown, nullptr);
    if (s->semMixed) d->destroySem(d->dev, s->semMixed, nullptr);
    if (s->drawPool && s->drawPool != s->pool) d->destroyPool(d->dev, s->drawPool, nullptr);
    if (s->pool) d->destroyPool(d->dev, s->pool, nullptr);
    if (s->base) munmap(s->base, s->mapped);
    if (s->fd >= 0) close(s->fd), shm_unlink(s->name.c_str());
    delete s;
  };
  if (!d->hostPtrProps) return giveUp("the device has no VK_EXT_external_memory_host");
  if (!d->acquireImage || !d->destroySwapchain || !s->createFence || !s->destroyFence || !s->waitFences || !s->fenceStatus || !s->resetFences ||
      !s->copyImage || !s->resetCb)
    return giveUp("the device lacks a function the path needs");
  d->getQueue(d->dev, s->family, s->index, &s->queue);
  if (!s->queue) return giveUp("the device gave no queue");
  if (d->setLoaderData) d->setLoaderData(d->dev, s->queue);
  if (s->drawFamily == s->family && s->drawIndex == s->index) {
    s->drawQueue = s->queue;
  } else if (s->drawFamily != UINT32_MAX) {
    d->getQueue(d->dev, s->drawFamily, s->drawIndex, &s->drawQueue);
    if (s->drawQueue && d->setLoaderData) d->setLoaderData(d->dev, s->drawQueue);
  }
  VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pc.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  pc.queueFamilyIndex = s->family;
  VkSemaphoreCreateInfo sc{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  if (d->createPool(d->dev, &pc, nullptr, &s->pool) != VK_SUCCESS) return s->pool = VK_NULL_HANDLE, giveUp("its command pool could not be made");
  if (s->drawQueue == s->queue) s->drawPool = s->pool;
  else if (s->drawQueue) {
    pc.queueFamilyIndex = s->drawFamily;
    if (d->createPool(d->dev, &pc, nullptr, &s->drawPool) != VK_SUCCESS) s->drawPool = VK_NULL_HANDLE, s->drawQueue = VK_NULL_HANDLE;
  }
  if (d->createSem(d->dev, &sc, nullptr, &s->semAcquired) != VK_SUCCESS || d->createSem(d->dev, &sc, nullptr, &s->semShown) != VK_SUCCESS ||
      d->createSem(d->dev, &sc, nullptr, &s->semMixed) != VK_SUCCESS)
    return giveUp("its semaphores could not be made");
  /* the regions of games that were killed: those of a process that no longer exists */
  if (DIR *dir = opendir("/dev/shm")) {
    while (dirent *e = readdir(dir)) {
      long other = 0;
      if (std::sscanf(e->d_name, "spatialhub-direct-%ld", &other) == 1 && other > 0 && other != (long)getpid() && kill((pid_t)other, 0) != 0 && errno == ESRCH)
        shm_unlink((std::string("/") + e->d_name).c_str());
    }
    closedir(dir);
  }
  s->name = directName();
  shm_unlink(s->name.c_str());   /* that of an earlier process with this pid */
  s->fd = shm_open(s->name.c_str(), O_CREAT | O_RDWR, 0600);
  if (s->fd < 0 || ftruncate(s->fd, SH_DIRECT_HEADER) != 0 || !directMap(s, SH_DIRECT_HEADER)) return giveUp("the shared region could not be made");
  s->fileBytes = SH_DIRECT_HEADER;
  std::memset(s->h, 0, SH_DIRECT_HEADER);
  s->h->version = SH_DIRECT_VERSION, s->h->pid = (int32_t)getpid(), s->h->slots = SH_DIRECT_SLOTS;
  s->h->state = SH_DIRECT_PASS, s->h->reason = SH_DIRECT_WHY_NO_READER;
  d->direct = s;
  if (d->hostUpload) {
    VkFenceCreateInfo fc{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    if (s->createFence(d->dev, &fc, nullptr, &s->hostSpare) == VK_SUCCESS) {
      try { s->hostWorker = std::thread(directHostWorker, d); }
      catch (const std::system_error &) { d->hostUpload = false; }
    } else {
      s->hostSpare = VK_NULL_HANDLE;
      d->hostUpload = false;
    }
  }
  s->h->hostVersion = d->hostUpload ? directupload::Version : 0;
  s->h->hostSlotLimit = d->hostUpload ? directupload::configuredSlots() : 0;
  __atomic_store_n(&s->h->magic, SH_DIRECT_MAGIC, __ATOMIC_RELEASE);
  s->usable = true;
  g_directOwner = s;
  if (!s->drawQueue) anota("[direct] ready: a queue of the layer's own (family %u, number %u) and none that draws (frames of 10 bits stay with the window), the region %s", s->family, s->index, s->name.c_str());
  else anota("[direct] ready: queues of the layer's own (family %u number %u to copy, family %u number %u for frames of 10 bits), the region %s; the frames go straight to the viewer while it asks for them",
             s->family, s->index, s->drawFamily, s->drawIndex, s->name.c_str());
}

void directFreeImages(Dispositivo *d, DirectSwap &w) {
  DirectState *s = d->direct;
  std::vector<VkFence> pend;
  for (DirectImage &im : w.imgs)
    if (im.pending) pend.push_back(im.fence);
  if (!pend.empty()) {
    const bool borrowed = std::any_of(s->hosts.begin(), s->hosts.end(), [&](const DirectState::HostSlot &slot) {
      return slot.fence && std::find(pend.begin(), pend.end(), slot.fence) != pend.end();
    });
    VkResult result = s->waitFences(d->dev, (uint32_t)pend.size(), pend.data(), VK_TRUE, borrowed ? UINT64_MAX : 1000000000ull);
    if (borrowed) {
      // An out-of-memory error does not signal a fence. Keep its handle until completion or device loss.
      while (result != VK_SUCCESS && result != VK_ERROR_DEVICE_LOST)
        result = s->waitFences(d->dev, (uint32_t)pend.size(), pend.data(), VK_TRUE, UINT64_MAX);
      for (auto &im : w.imgs) if (im.pending) directHostImageFinished(s, im, result);
    }
  }
  for (DirectImage &im : w.imgs) {
    if (im.fence) s->destroyFence(d->dev, im.fence, nullptr);
    if (im.cb && s->freeCbs) s->freeCbs(d->dev, w.convert ? s->drawPool : s->pool, 1, &im.cb);
    if (im.img) d->destroyImage(d->dev, im.img, nullptr);
    if (im.mem) d->free(d->dev, im.mem, nullptr);
  }
  w.imgs.clear();
  if (w.conv) d->destroyImage(d->dev, w.conv, nullptr);
  if (w.convMem) d->free(d->dev, w.convMem, nullptr);
  w.conv = VK_NULL_HANDLE, w.convMem = VK_NULL_HANDLE;
}

/* when the device is destroyed */
void directDestroy(Dispositivo *d) {
  DirectState *s = d->direct;
  if (!s) return;
  {
    std::lock_guard<std::mutex> g(s->mx);
    s->hostStop = true;
    s->hostWake.notify_one();
    for (unsigned i = 0; i < s->hosts.size(); ++i) directHostRetire(s, i);
    for (auto &kv : s->swaps) directFreeImages(d, kv.second);
    s->swaps.clear();
    directDropBuffer(d);
  }
  if (s->hostWorker.joinable()) s->hostWorker.join();
  for (unsigned i = 0; i < s->hosts.size(); ++i) if (s->hosts[i].buffer) {
    shm_unlink(directupload::slotName(s->name, i).c_str());
    s->hosts[i].buffer.reset();
  }
  if (s->hostSpare) s->destroyFence(d->dev, s->hostSpare, nullptr);
  if (s->semAcquired) d->destroySem(d->dev, s->semAcquired, nullptr);
  if (s->semShown) d->destroySem(d->dev, s->semShown, nullptr);
  if (s->semMixed) d->destroySem(d->dev, s->semMixed, nullptr);
  if (s->drawPool && s->drawPool != s->pool) d->destroyPool(d->dev, s->drawPool, nullptr);
  if (s->pool) d->destroyPool(d->dev, s->pool, nullptr);
  if (s->base) munmap(s->base, s->mapped);
  {
    std::lock_guard<std::mutex> owner(g_directOwnerMx);
    if (s->fd >= 0) close(s->fd);
    if (g_directOwner == s) shm_unlink(s->name.c_str()), g_directOwner = nullptr;   /* the name is this device's, nobody else's */
  }
  d->direct = nullptr;
  delete s;
}

/* 10 bits per channel in four bytes: taken down to 8 before the copy */
bool directNeedsConvert(VkFormat f) { return f == VK_FORMAT_A2B10G10R10_UNORM_PACK32 || f == VK_FORMAT_A2R10G10B10_UNORM_PACK32; }

/* how the frames of a swapchain of that format travel; 0 = they cannot */
uint32_t directShFormat(VkFormat f) {
  if (directNeedsConvert(f)) return SH_DIRECT_BGRA8;
  switch (f) {
    case VK_FORMAT_B8G8R8A8_UNORM:
    case VK_FORMAT_B8G8R8A8_SRGB: return SH_DIRECT_BGRA8;
    case VK_FORMAT_R8G8B8A8_UNORM:
    case VK_FORMAT_R8G8B8A8_SRGB:
    case VK_FORMAT_A8B8G8R8_UNORM_PACK32:
    case VK_FORMAT_A8B8G8R8_SRGB_PACK32: return SH_DIRECT_RGBA8;
    default: return 0;
  }
}

/* at vkCreateSwapchainKHR, before it goes down: whether this swapchain's frames go through here, or why not */
bool directWanted(Dispositivo *d, const VkSwapchainCreateInfoKHR *ci, uint32_t *why) {
  DirectState *s = d->direct;
  *why = SH_DIRECT_WHY_NONE;
  if (!s->usable) return *why = SH_DIRECT_WHY_DEVICE, false;
  if (!directShFormat(ci->imageFormat) || ci->imageColorSpace != VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) return *why = SH_DIRECT_WHY_FORMAT, false;
  if (directNeedsConvert(ci->imageFormat) && (!s->drawQueue || !d->blit)) return *why = SH_DIRECT_WHY_FORMAT, false;
  const VkSwapchainCreateFlagsKHR kNot = VK_SWAPCHAIN_CREATE_SPLIT_INSTANCE_BIND_REGIONS_BIT_KHR | VK_SWAPCHAIN_CREATE_PROTECTED_BIT_KHR;
  if (ci->imageArrayLayers != 1 || (ci->flags & kNot) || ci->presentMode == VK_PRESENT_MODE_SHARED_DEMAND_REFRESH_KHR ||
      ci->presentMode == VK_PRESENT_MODE_SHARED_CONTINUOUS_REFRESH_KHR || !ci->imageExtent.width || !ci->imageExtent.height)
    return *why = SH_DIRECT_WHY_SHAPE, false;
  std::lock_guard<std::mutex> g(s->mx);   /* the header moves when the region is laid out again */
  if (!shDirectReaderOn(s->h, directNow())) return *why = SH_DIRECT_WHY_NO_READER, false;
  /* (3.2.38) the region carries one swapchain's frames: a second window of the game keeps its own swapchain (before, it took the
     layout from the first, whose frames then stopped for ever). The one this swapchain replaces does not count */
  for (const auto &kv : s->swaps)
    if (!kv.second.retired && kv.first != ci->oldSwapchain) return *why = SH_DIRECT_WHY_BUSY, false;
  return true;
}

/* what the window's swapchain needs for its first frame: images the layer's queue may write */
void directPrepare(Dispositivo *d, VkSwapchainCreateInfoKHR &c) {
  DirectState *s = d->direct;
  c.imageUsage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
  if (s->families.size() >= 2) {
    c.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
    c.queueFamilyIndexCount = (uint32_t)s->families.size();
    c.pQueueFamilyIndices = s->families.data();
  }
}

/* after vkCreateSwapchainKHR went well. `direct`: it was made for the path (directPrepare); `ci` is what the game asked for */
/* True = the layer takes this swapchain: its presents are answered here and never go down (but the window's first frame) */
bool directCreated(Dispositivo *d, VkSwapchainKHR real, const VkSwapchainCreateInfoKHR *ci, VkPresentModeKHR mode, bool direct, uint32_t why) {
  DirectState *s = d->direct;
  const uint32_t surface = directSurfaceKind(ci->surface);
  std::lock_guard<std::mutex> g(s->mx);
  if (ci->oldSwapchain) {
    auto old = s->swaps.find(ci->oldSwapchain);
    if (old != s->swaps.end() && !old->second.retired) {
      directHostRequest(s);
      old->second.retired = true;
    }
  }
  if (auto stale = s->swaps.find(real); stale != s->swaps.end()) {   /* a handle the driver gives again */
    directFreeImages(d, stale->second);
    s->swaps.erase(stale);
  }
  DirectSwap w;
  if (direct) {
    directHostRequest(s);
    w.fmt = ci->imageFormat, w.ext = ci->imageExtent, w.mode = mode, w.shFormat = directShFormat(ci->imageFormat), w.surface = surface;
    w.convert = directNeedsConvert(ci->imageFormat);
    if (!directLayout(d, ci->imageExtent.width, ci->imageExtent.height)) direct = false, why = SH_DIRECT_WHY_DEVICE;
  }
  if (direct) {
    uint32_t rn = 0;
    if (d->getSwapImages(d->dev, real, &rn, nullptr) == VK_SUCCESS && rn) {
      w.realImgs.resize(rn);
      if (d->getSwapImages(d->dev, real, &rn, w.realImgs.data()) < 0) w.realImgs.clear();
      else w.realImgs.resize(rn);
    }
    const VkImageFormatListCreateInfo *lista = nullptr;
    for (const VkBaseInStructure *p = (const VkBaseInStructure *)ci->pNext; p; p = p->pNext)
      if (p->sType == VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO) lista = (const VkImageFormatListCreateInfo *)p;
    VkImageFormatListCreateInfo fl{VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO};
    VkImageCreateInfo ic{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    if (ci->flags & VK_SWAPCHAIN_CREATE_MUTABLE_FORMAT_BIT_KHR) {
      ic.flags |= VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT | VK_IMAGE_CREATE_EXTENDED_USAGE_BIT;
      if (lista) fl.viewFormatCount = lista->viewFormatCount, fl.pViewFormats = lista->pViewFormats, ic.pNext = &fl;
    }
    ic.imageType = VK_IMAGE_TYPE_2D;
    ic.format = ci->imageFormat;
    ic.extent = {ci->imageExtent.width, ci->imageExtent.height, 1};
    ic.mipLevels = 1, ic.arrayLayers = 1;
    ic.samples = VK_SAMPLE_COUNT_1_BIT;
    ic.tiling = VK_IMAGE_TILING_OPTIMAL;
    ic.usage = ci->imageUsage | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if (s->families.size() >= 2) {
      ic.sharingMode = VK_SHARING_MODE_CONCURRENT;
      ic.queueFamilyIndexCount = (uint32_t)s->families.size();
      ic.pQueueFamilyIndices = s->families.data();
    }
    ic.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    const uint32_t n = std::min<uint32_t>(std::max<uint32_t>(ci->minImageCount, 3u), 8u);
    bool ok = true;
    for (uint32_t i = 0; i < n && ok; i++) {
      DirectImage im;
      ok = d->createImage(d->dev, &ic, nullptr, &im.img) == VK_SUCCESS;
      if (ok) {
        VkMemoryRequirements mr{};
        d->imgReqs(d->dev, im.img, &mr);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = mr.size;
        ai.memoryTypeIndex = tipoMemoria(d, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        ok = ai.memoryTypeIndex != UINT32_MAX && d->alloc(d->dev, &ai, nullptr, &im.mem) == VK_SUCCESS && d->bindImg(d->dev, im.img, im.mem, 0) == VK_SUCCESS;
      }
      if (ok) {
        VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ca.commandPool = w.convert ? s->drawPool : s->pool, ca.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, ca.commandBufferCount = 1;
        ok = d->allocCb(d->dev, &ca, &im.cb) == VK_SUCCESS;
        if (ok && d->setLoaderData) d->setLoaderData(d->dev, im.cb);
      }
      if (ok) {
        VkFenceCreateInfo fc{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        ok = s->createFence(d->dev, &fc, nullptr, &im.fence) == VK_SUCCESS;
      }
      w.imgs.push_back(im);
    }
    if (ok && w.convert) {   /* where a frame of 10 bits is taken down to 8: only the queue that draws uses it */
      VkImageCreateInfo cc{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
      cc.imageType = VK_IMAGE_TYPE_2D;
      cc.format = VK_FORMAT_B8G8R8A8_UNORM;
      cc.extent = ic.extent;
      cc.mipLevels = 1, cc.arrayLayers = 1;
      cc.samples = VK_SAMPLE_COUNT_1_BIT;
      cc.tiling = VK_IMAGE_TILING_OPTIMAL;
      cc.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
      cc.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
      ok = d->createImage(d->dev, &cc, nullptr, &w.conv) == VK_SUCCESS;
      if (ok) {
        VkMemoryRequirements mr{};
        d->imgReqs(d->dev, w.conv, &mr);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = mr.size;
        ai.memoryTypeIndex = tipoMemoria(d, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        ok = ai.memoryTypeIndex != UINT32_MAX && d->alloc(d->dev, &ai, nullptr, &w.convMem) == VK_SUCCESS && d->bindImg(d->dev, w.conv, w.convMem, 0) == VK_SUCCESS;
      }
    }
    if (!ok) {
      anota("[direct] the layer's images for %ux%u could not be made: the frames stay with the window", ci->imageExtent.width, ci->imageExtent.height);
      directFreeImages(d, w);
      direct = false, why = SH_DIRECT_WHY_DEVICE;
    }
  }
  s->refused = !direct && why != SH_DIRECT_WHY_NO_READER;
  s->h->surface = surface, s->h->presentMode = (uint32_t)mode + 1;
  s->h->width = ci->imageExtent.width, s->h->height = ci->imageExtent.height;
  s->h->reason = direct ? SH_DIRECT_WHY_NONE : why;
  __atomic_store_n(&s->h->state, direct ? SH_DIRECT_ON : SH_DIRECT_PASS, __ATOMIC_RELEASE);
  if (direct) {
    w.layout = s->h->generation;
    anota("[direct] on: %ux%u to %s, %zu images of the layer's own%s; its frames go straight to the viewer (%llu MiB shared)", w.ext.width, w.ext.height,
          directSurfaceName(surface), w.imgs.size(), w.convert ? ", 10 bits taken down to 8 on the game's card" : "", (unsigned long long)(s->h->total >> 20));
    s->swaps.emplace(real, std::move(w));
  } else if (why != SH_DIRECT_WHY_NO_READER || !s->said) {
    static const char *const kWhy[] = {"", "no viewer asks for them yet", "its format or colour space (HDR) is not one the frames travel in", "the device cannot",
                                       "layers, protected or shared presentation", "another swapchain of the game has the path"};
    anota("[direct] off for this swapchain (%ux%u to %s, format %d, colour space %d): %s", ci->imageExtent.width, ci->imageExtent.height,
          directSurfaceName(surface), (int)ci->imageFormat, (int)ci->imageColorSpace, why < 6 ? kWhy[why] : "?");
    s->said = true;
  }
  return direct;
}

/* vkGetSwapchainImagesKHR: the layer's own, if this swapchain is one of its */
bool directImages(Dispositivo *d, VkSwapchainKHR sw, uint32_t *n, VkImage *imgs, VkResult *r) {
  DirectState *s = d->direct;
  std::lock_guard<std::mutex> g(s->mx);
  auto it = s->swaps.find(sw);
  if (it == s->swaps.end()) return false;
  const uint32_t have = (uint32_t)it->second.imgs.size();
  if (!imgs) {
    *n = have;
    *r = VK_SUCCESS;
    return true;
  }
  const uint32_t give = std::min(*n, have);
  for (uint32_t i = 0; i < give; i++) imgs[i] = it->second.imgs[i].img;
  *n = give;
  *r = give < have ? VK_INCOMPLETE : VK_SUCCESS;
  return true;
}

/* vkAcquireNextImageKHR. True = answered here (*r). The window's own swapchain goes down as always, unless the viewer has
   started asking for the frames: then the game is told to make its swapchain again (nothing is acquired) */
bool directAcquire(Dispositivo *d, VkSwapchainKHR sw, uint64_t timeout, VkSemaphore sem, VkFence fence, uint32_t *idx, VkResult *r) {
  DirectState *s = d->direct;
  const uint64_t t0 = directNow();
  std::unique_lock<std::mutex> lk(s->mx);
  const bool on = s->usable && shDirectReaderOn(s->h, t0);
  auto it = s->swaps.find(sw);
  if (it == s->swaps.end()) {
    if (!on || s->refused || t0 - s->askedNs < 3000000000ull) return false;
    for (const auto &kv : s->swaps)
      if (!kv.second.retired) return false;   /* (3.2.38) another swapchain has the path: this one stays with its window */
    s->askedNs = t0;
    s->h->switches++;
    anota("[direct] the viewer asks for the frames: the game is asked for a new swapchain");
    *r = VK_ERROR_OUT_OF_DATE_KHR;
    return true;
  }
  DirectSwap &w = it->second;
  if (!on || w.retired) {
    if (!w.retired && t0 - s->askedNs > 1000000000ull) {
      s->askedNs = t0;
      s->h->switches++;
      anota("[direct] the viewer no longer asks for the frames: the game is asked for a new swapchain, to its window");
    }
    *r = VK_ERROR_OUT_OF_DATE_KHR;
    return true;
  }
  bool waited = false;
  for (;;) {
    std::vector<VkFence> pend;
    for (uint32_t i = 0; i < w.imgs.size(); i++) {
      DirectImage &im = w.imgs[i];
      if (im.acquired) continue;
      if (im.pending) {
        if (s->fenceStatus(d->dev, im.fence) != VK_SUCCESS) {
          pend.push_back(im.fence);
          continue;
        }
        // This successful status already observes the readback. Publish before the image can be reused.
        directHostImageFinished(s, im, VK_SUCCESS);
        im.pending = false;
      }
      im.acquired = true;
      *idx = i;
      lk.unlock();
      VkResult rs = VK_SUCCESS;
      if (sem || fence) {
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.signalSemaphoreCount = sem ? 1 : 0;
        si.pSignalSemaphores = &sem;
        rs = directSubmit(d, s->queue, sem ? &si : nullptr, fence);
      }
      if (rs != VK_SUCCESS) {
        lk.lock();
        im.acquired = false;
      }
      *r = rs;
      return true;
    }
    const uint64_t spent = directNow() - t0;
    if (pend.empty() || timeout == 0 || (timeout != UINT64_MAX && spent >= timeout)) {   /* every image is with the game, or no more time */
      *r = timeout == 0 ? VK_NOT_READY : VK_TIMEOUT;
      return true;
    }
    const uint64_t left = timeout == UINT64_MAX ? 1000000000ull : std::min<uint64_t>(timeout - spent, 1000000000ull);
    if (!waited) waited = true, s->h->waits++;
    lk.unlock();
    const VkResult rw = s->waitFences(d->dev, (uint32_t)pend.size(), pend.data(), VK_FALSE, left);
    lk.lock();
    if (rw != VK_SUCCESS && rw != VK_TIMEOUT) {
      *r = rw;
      return true;
    }
  }
}

/* vkReleaseSwapchainImagesEXT: images the game gives back without presenting */
bool directRelease(Dispositivo *d, const VkReleaseSwapchainImagesInfoEXT *info, VkResult *r) {
  DirectState *s = d->direct;
  std::lock_guard<std::mutex> g(s->mx);
  auto it = s->swaps.find(info->swapchain);
  if (it == s->swaps.end()) return false;
  for (uint32_t i = 0; i < info->imageIndexCount; i++)
    if (info->pImageIndices[i] < it->second.imgs.size()) it->second.imgs[info->pImageIndices[i]].acquired = false;
  *r = VK_SUCCESS;
  return true;
}

/* vkWaitForPresentKHR: here a frame is «presented» when its copy has ended */
bool directWaitPresent(Dispositivo *d, VkSwapchainKHR sw, uint64_t timeout, VkResult *r) {
  DirectState *s = d->direct;
  std::vector<VkFence> pend;
  {
    std::lock_guard<std::mutex> g(s->mx);
    auto it = s->swaps.find(sw);
    if (it == s->swaps.end()) return false;
    for (DirectImage &im : it->second.imgs)
      if (im.pending) pend.push_back(im.fence);
  }
  *r = VK_SUCCESS;
  if (!pend.empty()) {
    const VkResult rw = s->waitFences(d->dev, (uint32_t)pend.size(), pend.data(), VK_TRUE, std::min<uint64_t>(timeout, 1000000000ull));
    if (rw == VK_TIMEOUT && timeout < 1000000000ull) *r = VK_TIMEOUT;
    else if (rw != VK_SUCCESS && rw != VK_TIMEOUT) *r = rw;
  }
  return true;
}

/* vkDestroySwapchainKHR, before it goes down */
void directForget(Dispositivo *d, VkSwapchainKHR sw) {
  DirectState *s = d->direct;
  std::lock_guard<std::mutex> g(s->mx);
  auto it = s->swaps.find(sw);
  if (it == s->swaps.end()) return;
  directFreeImages(d, it->second);
  s->swaps.erase(it);
  bool any = false;
  for (auto &kv : s->swaps)
    if (!kv.second.retired) any = true;
  if (!any) directHostRequest(s);
  if (!any && __atomic_load_n(&s->h->state, __ATOMIC_RELAXED) == SH_DIRECT_ON) {
    s->h->reason = SH_DIRECT_WHY_NO_READER;
    __atomic_store_n(&s->h->state, SH_DIRECT_PASS, __ATOMIC_RELEASE);
  }
}

void directImageBarrier(Dispositivo *d, VkCommandBuffer cb, VkImage img, VkImageLayout from, VkImageLayout to, VkAccessFlags srcAccess,
                        VkAccessFlags dstAccess) {
  VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  b.srcAccessMask = srcAccess, b.dstAccessMask = dstAccess;
  b.oldLayout = from, b.newLayout = to;
  b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.image = img;
  b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  d->barrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
}
void directBufferBarrier(Dispositivo *d, VkCommandBuffer cb, VkBuffer buf, uint64_t off, uint64_t size) {
  VkBufferMemoryBarrier b{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
  b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  b.buffer = buf, b.offset = off, b.size = size;
  d->barrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 1, &b, 0, nullptr);
}

/* One of the layer's swapchains in a present, with s->mx (lk). `waits`: the present's semaphores, for the first of them only.
   `alsoSignal`: a semaphore the window's own swapchains of the same present wait for. `wentDown` (3.5.6): set when the window's
   first frame was presented down the chain. Returns what the game is told */
VkResult directPresentOne(Dispositivo *d, VkQueue q, VkSwapchainKHR real, DirectSwap &w, uint32_t idx, const VkPresentInfoKHR *waits,
                          VkFence presentFence, VkSemaphore alsoSignal, std::unique_lock<std::mutex> &lk, bool *wentDown = nullptr) {
  DirectState *s = d->direct;
  if (idx >= w.imgs.size()) return VK_ERROR_OUT_OF_DATE_KHR;
  DirectImage &im = w.imgs[idx];
  const uint64_t now = directNow();
  const bool live = !w.retired && s->buf && w.layout == s->h->generation;
  /* the window's first frame: one of its own images, acquired now */
  bool show = live && !w.shown && w.showTries < 3 && !w.realImgs.empty();
  uint32_t ri = 0;
  if (show) {
    w.showTries++;
    const VkResult ra = d->acquireImage(d->dev, real, 50000000ull, s->semAcquired, VK_NULL_HANDLE, &ri);
    if (ra != VK_SUCCESS && ra != VK_SUBOPTIMAL_KHR) show = false;
    else if (ri >= w.realImgs.size()) show = false, w.showTries = 3;
  }
  VkResult r = VK_SUCCESS;
  r = s->resetCb(im.cb, 0);
  if (r != VK_SUCCESS) return r;
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  r = d->beginCb(im.cb, &bi);
  if (r != VK_SUCCESS) return r;
  auto *host = live ? directHostBegin(d, w, now) : nullptr;
  if (live) {
    const uint64_t seq = ++s->seq;
    const uint64_t off = shDirectSlotOffset(s->slotSize, shDirectSlotOf(seq));
    ShDirectSlot head{};
    head.seqBefore = seq, head.presentNs = now;
    head.width = w.ext.width, head.height = w.ext.height, head.stride = w.ext.width * 4u, head.format = w.shFormat;
    head.generation = w.layout;
    const uint32_t family = w.convert ? s->drawFamily : s->family;
    if (host) {
      auto *header = host->buffer->region->head;
      if (header->seq) host->buffer->ownership(d->barrier, im.cb, family, true, VK_ACCESS_TRANSFER_WRITE_BIT);
      header->seq = seq; header->presentNs = now;
    } else {
      d->updateBuf(im.cb, s->buf, off, sizeof head, &head);
      directBufferBarrier(d, im.cb, s->buf, off, s->slotSize);
    }
    directImageBarrier(d, im.cb, im.img, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 0, VK_ACCESS_TRANSFER_READ_BIT);
    VkImage from = im.img;
    if (w.convert) {
      directImageBarrier(d, im.cb, w.conv, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
      VkImageBlit bl{};
      bl.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      bl.dstSubresource = bl.srcSubresource;
      bl.srcOffsets[1] = {(int32_t)w.ext.width, (int32_t)w.ext.height, 1};
      bl.dstOffsets[1] = bl.srcOffsets[1];
      d->blit(im.cb, im.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, w.conv, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_NEAREST);
      directImageBarrier(d, im.cb, w.conv, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
                         VK_ACCESS_TRANSFER_READ_BIT);
      from = w.conv;
    }
    VkBufferImageCopy reg{};
    reg.bufferOffset = host ? 0 : off + SH_DIRECT_DATA;
    reg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    reg.imageExtent = {w.ext.width, w.ext.height, 1};
    d->copyImgBuf(im.cb, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, host ? host->buffer->handle : s->buf, 1, &reg);
    if (host) host->buffer->ownership(d->barrier, im.cb, family, false, VK_ACCESS_TRANSFER_WRITE_BIT);
    else {
      directBufferBarrier(d, im.cb, s->buf, off, s->slotSize);
      d->updateBuf(im.cb, s->buf, off + s->slotSize - 8u, 8, &seq);
      directBufferBarrier(d, im.cb, s->buf, 0, SH_DIRECT_HEADER + SH_DIRECT_SLOTS * s->slotSize);
      d->updateBuf(im.cb, s->buf, offsetof(ShDirectHeader, lastSeq), 8, &seq);
    }
    if (show) {
      directImageBarrier(d, im.cb, w.realImgs[ri], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT);
      VkImageCopy ic{};
      ic.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
      ic.dstSubresource = ic.srcSubresource;
      ic.extent = {w.ext.width, w.ext.height, 1};
      s->copyImage(im.cb, im.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, w.realImgs[ri], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &ic);
      directImageBarrier(d, im.cb, w.realImgs[ri], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_TRANSFER_WRITE_BIT, 0);
    }
    directImageBarrier(d, im.cb, im.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_TRANSFER_READ_BIT, 0);
  }
  r = d->endCb(im.cb);
  if (r != VK_SUCCESS) { if (host) { directupload::retire(host->buffer->region->head); s->hostWake.notify_one(); } return r; }
  std::vector<VkSemaphore> waitSems;
  if (waits) waitSems.assign(waits->pWaitSemaphores, waits->pWaitSemaphores + waits->waitSemaphoreCount);
  if (show) waitSems.push_back(s->semAcquired);
  const std::vector<VkPipelineStageFlags> stages(waitSems.size(), VK_PIPELINE_STAGE_TRANSFER_BIT);
  std::vector<VkSemaphore> signals;
  if (show) signals.push_back(s->semShown);
  if (alsoSignal) signals.push_back(alsoSignal);
  VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  si.waitSemaphoreCount = (uint32_t)waitSems.size();
  si.pWaitSemaphores = waitSems.data();
  si.pWaitDstStageMask = stages.data();
  si.commandBufferCount = 1;
  si.pCommandBuffers = &im.cb;
  si.signalSemaphoreCount = (uint32_t)signals.size();
  si.pSignalSemaphores = signals.data();
  const VkQueue mine = w.convert ? s->drawQueue : s->queue;
  r = s->resetFences(d->dev, 1, &im.fence);
  if (r == VK_SUCCESS) r = directSubmit(d, mine, &si, im.fence);
  im.acquired = false;
  im.pending = r == VK_SUCCESS;
  if (host) {
    if (r == VK_SUCCESS) host->fence = im.fence;
    else directupload::retire(host->buffer->region->head);
    s->hostWake.notify_one();
  }
  if (r != VK_SUCCESS) return r;
  if (presentFence) directSubmit(d, mine, nullptr, presentFence);   /* signalled when what the queue has so far ends: this frame's copy */
  if (show) {
    VkPresentInfoKHR pr{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pr.waitSemaphoreCount = 1;
    pr.pWaitSemaphores = &s->semShown;
    pr.swapchainCount = 1;
    pr.pSwapchains = &real;
    pr.pImageIndices = &ri;
    if (wentDown) *wentDown = true;
    const VkResult rp = d->present(q, &pr);
    w.shown = rp == VK_SUCCESS || rp == VK_SUBOPTIMAL_KHR;
    if (w.shown) anota("[direct] the window has its first frame (%s); from here on its frames go to the viewer only", directSurfaceName(w.surface));
    else if (rp == VK_ERROR_OUT_OF_DATE_KHR || rp == VK_ERROR_SURFACE_LOST_KHR || rp == VK_ERROR_DEVICE_LOST) r = rp;   /* the window changed: the game makes it again */
  }
  s->h->presents++;
  /* with vsync the game expects to be held to the screen's refresh: there is no screen behind these images, so it is
     held here */
  if (live && (w.mode == VK_PRESENT_MODE_FIFO_KHR || w.mode == VK_PRESENT_MODE_FIFO_RELAXED_KHR)) {
    const uint32_t mhz = s->h->readerRefreshMhz;
    const uint64_t period = mhz >= 20000 && mhz <= 1000000 ? 1000000000000ull / mhz : 16666667ull;
    const uint64_t t = directNow();
    if (w.nextNs == 0 || t > w.nextNs + period) w.nextNs = t;   /* late: start again from now */
    const uint64_t due = w.nextNs;
    w.nextNs = due + period;
    if (due > t) {
      lk.unlock();
      timespec ts{};
      ts.tv_sec = (time_t)(due / 1000000000ull), ts.tv_nsec = (long)(due % 1000000000ull);
      clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, nullptr);
      lk.lock();
    }
  }
  return r;
}

/* vkQueuePresentKHR. True = it had swapchains of the layer's own and was answered here (*out). `down` (3.5.6): the layer's
   swapchains whose window got its first frame in this present, presented down the chain */
bool directPresent(Dispositivo *d, VkQueue q, const VkPresentInfoKHR *pi, VkResult *out, std::vector<VkSwapchainKHR> *down = nullptr) {
  DirectState *s = d->direct;
  if (!pi) return false;
  std::unique_lock<std::mutex> lk(s->mx);
  if (!s->h) return false;
  __atomic_store_n(&s->h->layerBeat, directNow(), __ATOMIC_RELAXED);
  if (s->swaps.empty()) return false;
  uint32_t ours = 0;
  for (uint32_t k = 0; k < pi->swapchainCount; k++)
    if (s->swaps.count(pi->pSwapchains[k])) ours++;
  if (!ours) return false;
  const VkSwapchainPresentFenceInfoEXT *fences = nullptr;
  const VkSwapchainPresentModeInfoEXT *modes = nullptr;
  for (const VkBaseInStructure *p = (const VkBaseInStructure *)pi->pNext; p; p = p->pNext) {
    if (p->sType == VK_STRUCTURE_TYPE_SWAPCHAIN_PRESENT_FENCE_INFO_EXT) fences = (const VkSwapchainPresentFenceInfoEXT *)p;
    if (p->sType == VK_STRUCTURE_TYPE_SWAPCHAIN_PRESENT_MODE_INFO_EXT) modes = (const VkSwapchainPresentModeInfoEXT *)p;
  }
  const bool mixed = ours < pi->swapchainCount;
  VkResult total = VK_SUCCESS;
  bool first = true;
  std::vector<VkSwapchainKHR> passSw;
  std::vector<uint32_t> passIdx, passAt;
  for (uint32_t k = 0; k < pi->swapchainCount; k++) {
    auto it = s->swaps.find(pi->pSwapchains[k]);
    if (it == s->swaps.end()) {
      passSw.push_back(pi->pSwapchains[k]), passIdx.push_back(pi->pImageIndices[k]), passAt.push_back(k);
      continue;
    }
    if (modes && k < modes->swapchainCount && modes->pPresentModes) it->second.mode = modes->pPresentModes[k];
    const VkFence pf = fences && k < fences->swapchainCount && fences->pFences ? fences->pFences[k] : VK_NULL_HANDLE;
    bool wentDown = false;
    const VkResult r = directPresentOne(d, q, pi->pSwapchains[k], it->second, pi->pImageIndices[k], first ? pi : nullptr, pf,
                                        first && mixed ? s->semMixed : VK_NULL_HANDLE, lk, &wentDown);
    if (wentDown && down) down->push_back(pi->pSwapchains[k]);
    first = false;
    if (pi->pResults) pi->pResults[k] = r;
    if (r < 0 && total >= 0) total = r;
    else if (r > 0 && total == VK_SUCCESS) total = r;
  }
  lk.unlock();
  if (mixed) {   /* the window's own swapchains in the same present: after the layer's, which took the present's semaphores */
    std::vector<VkResult> results(passSw.size(), VK_SUCCESS);
    VkPresentInfoKHR pr{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    pr.waitSemaphoreCount = 1;
    pr.pWaitSemaphores = &s->semMixed;
    pr.swapchainCount = (uint32_t)passSw.size();
    pr.pSwapchains = passSw.data();
    pr.pImageIndices = passIdx.data();
    pr.pResults = results.data();
    const VkResult r = d->present(q, &pr);
    for (size_t i = 0; i < passAt.size(); i++)
      if (pi->pResults) pi->pResults[passAt[i]] = results[i];
    if (r < 0 && total >= 0) total = r;
    else if (r > 0 && total == VK_SUCCESS) total = r;
  }
  *out = total;
  return true;
}
