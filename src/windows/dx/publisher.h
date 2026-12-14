#pragma once
/* publisher.h — the DirectX hook's side of the channels to the viewer, whatever the API (d3d11_hook.cpp, d3d12_hook.cpp):
   the hook's region (capa/dx_share.h) with its reader handshake and the path for each present, the host-memory frame slots
   (capa/direct_share.h's layout, a section per generation) and the depth region (capa/protocolo.h's layout, numbered
   sections of the session), and a worker thread that does the big copies into them off the game's thread.

   One per process: a game presents from one device at a time (a second swapchain, a launcher's or a video's, is ignored
   while the first is alive). Windows only. */
#include "common.h"

#include "../../../capa/msvc_atomics.h"   /* first: the protocol headers use the GCC atomic builtins */
#include "../../../capa/direct_share.h"
#include "../../../capa/dx_share.h"
#include "../../../capa/host_slots.h"
#include "../../../capa/shared_region.h"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

namespace dxhook {

/* jobs off the game's thread; each has a flag the game's thread looks at before it lets go of what the job reads */
class Worker {
public:
  using Done = std::shared_ptr<std::atomic<bool>>;
  ~Worker();
  Done post(std::function<void()> job);
  void stop();

private:
  void run();
  std::mutex lock_;
  std::condition_variable wake_;
  std::deque<std::pair<std::function<void()>, Done>> jobs_;
  std::thread thread_;
  bool stopping_ = false;
};

class Publisher {
public:
  static Publisher &get();

  /* the game's presenting device: its API and adapter. Opens the hook's region the first time */
  void device(uint32_t api, uint64_t adapterLuid);

  /* What one present does. `sharedOk`/`hostOk`: what the device can do. Beats the region and counts the present */
  struct Plan {
    uint32_t path = SH_DX_PATH_NONE;
    bool color = false;            /* copy the frame for the viewer this present */
    bool depth = false;            /* copy the depth (the viewer's depth reader asks and its cap lets it) */
    uint64_t seq = 0;              /* the frame's number for the channels */
    uint64_t presentNs = 0;
    uint64_t presentIndex = 0;
  };
  Plan present(bool sharedOk, bool hostOk);

  /* ---- SHARED: the shared textures of a generation ---- */
  uint64_t newGeneration(uint32_t w, uint32_t h, uint32_t dxgiFormat, uint32_t vkFormat);
  uint64_t generation() const { return header() ? header()->generation : 0; }
  int claimSlot();   /* -1: none this present */
  void publishSlot(int k, const Plan &p, uint64_t fenceValue, uint32_t w, uint32_t h, uint32_t flags);
  void skipped();

  /* ---- HOST: capa/direct_share.h's slots for w x h frames ---- */
  bool hostLayout(uint32_t w, uint32_t h);
  /* the frame at `pixels` (rows `pitch` apart) into its slot, on the worker; `pixels` must stay readable until the flag */
  Worker::Done hostWrite(const Plan &p, const uint8_t *pixels, uint32_t pitch, uint32_t w, uint32_t h, uint32_t format);

  /* ---- the depth: capa/protocolo.h's region for a w x h depth ---- */
  bool depthLayout(uint32_t w, uint32_t h, uint32_t vkFormat, uint32_t slotBytes);
  Worker::Done depthWrite(uint64_t seq, const uint8_t *points, uint32_t pitch, uint32_t pointBytes);

  ShDxHeader *header() const { return (ShDxHeader *)region_.data(); }
  void close();

private:
  Publisher() = default;
  bool openDepthRegion(uint64_t bytes);

  std::mutex lock_;
  shregion::Region region_;   /* capa/dx_share.h */
  uint64_t luid_ = 0;
  uint64_t seq_ = 0, lastColorNs_ = 0, lastDepthNs_ = 0;
  uint32_t lastPath_ = SH_DX_PATH_NONE, lastReason_ = SH_DX_WHY_NONE;
  /* HOST */
  shregion::Region directHeader_, directSlots_;
  uint32_t hostW_ = 0, hostH_ = 0;
  /* the depth */
  shregion::Region depth_;
  uint32_t depthW_ = 0, depthH_ = 0, depthVk_ = 0, depthBytes_ = 0;
  unsigned depthNumber_ = 0;
  Worker worker_;
};

}  // namespace dxhook
