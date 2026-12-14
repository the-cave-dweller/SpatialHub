/* publisher.cpp — the DirectX hook's channels to the viewer (publisher.h). Windows only. */
#include "publisher.h"

#include <cstring>

namespace dxhook {

/* ---- the worker ---- */
Worker::~Worker() { stop(); }

Worker::Done Worker::post(std::function<void()> job) {
  auto done = std::make_shared<std::atomic<bool>>(false);
  {
    std::lock_guard<std::mutex> l(lock_);
    if (stopping_) {
      done->store(true);
      return done;
    }
    if (!thread_.joinable()) thread_ = std::thread([this] { run(); });
    jobs_.emplace_back(std::move(job), done);
  }
  wake_.notify_one();
  return done;
}

void Worker::run() {
  for (;;) {
    std::pair<std::function<void()>, Done> job;
    {
      std::unique_lock<std::mutex> l(lock_);
      wake_.wait(l, [&] { return stopping_ || !jobs_.empty(); });
      if (jobs_.empty()) return;
      job = std::move(jobs_.front());
      jobs_.pop_front();
    }
    job.first();
    job.second->store(true, std::memory_order_release);
  }
}

void Worker::stop() {
  {
    std::lock_guard<std::mutex> l(lock_);
    stopping_ = true;
  }
  wake_.notify_all();
  if (thread_.joinable()) thread_.join();
}

/* ---- the publisher ---- */
Publisher &Publisher::get() {
  static Publisher *p = new Publisher;   /* never destroyed: the game may present while the process ends */
  return *p;
}

void Publisher::device(uint32_t api, uint64_t adapterLuid) {
  std::lock_guard<std::mutex> l(lock_);
  if (region_.mapped() && luid_ == adapterLuid && header()->api == api) return;
  luid_ = adapterLuid;
  if (!region_.mapped() && !region_.create(shDxRegionName((long)GetCurrentProcessId()), SH_DX_HEADER)) {
    log("could not create the frames region %s", shDxRegionName((long)GetCurrentProcessId()).c_str());
    return;
  }
  shDxInit(header(), (int32_t)GetCurrentProcessId(), api, adapterLuid);
  log("frames region ready: %s, adapter %08llx", api == SH_DX_API_D3D12 ? "D3D12" : api == SH_DX_API_D3D9 ? "D3D9" : "D3D11",
      (unsigned long long)adapterLuid);
}

Publisher::Plan Publisher::present(bool sharedOk, bool hostOk) {
  Plan p;
  ShDxHeader *h = header();
  if (!h) return p;
  const uint64_t now = shregion::monotonicNs();
  __atomic_store_n(&h->presents, h->presents + 1, __ATOMIC_RELAXED);
  __atomic_store_n(&h->layerBeat, now, __ATOMIC_RELEASE);
  if (depth_.mapped()) hostslots::depthPresented(depth_.data());
  p.presentNs = now, p.presentIndex = h->presents;
  uint32_t why = SH_DX_WHY_NONE;
  p.path = shDxChoosePath(h, luid_, now, sharedOk, hostOk, &why);
  if (p.path != lastPath_ || why != lastReason_) {
    log("frames path: %s%s%s", shDxPathText(p.path), why ? " (" : "", why ? (std::string(shDxReasonText(why)) + ")").c_str() : "");
    lastPath_ = p.path, lastReason_ = why;
  }
  h->path = p.path, h->reason = why;
  if (p.path != SH_DX_PATH_NONE && shDxCapAllows(h, now, lastColorNs_)) {
    p.color = true;
    p.seq = ++seq_;
    lastColorNs_ = now;
  }
  if (depth_.mapped() && hostslots::depthWanted((const OdvkProfCabecera *)depth_.data(), now, lastDepthNs_)) {
    p.depth = true;
    if (!p.seq) p.seq = ++seq_;
    lastDepthNs_ = now;
  } else if (!depth_.mapped()) {
    p.depth = true;   /* no region yet: the backend makes one with the first depth it has */
    if (!p.seq) p.seq = ++seq_;
  }
  return p;
}

uint64_t Publisher::newGeneration(uint32_t w, uint32_t h, uint32_t dxgiFormat, uint32_t vkFormat) {
  if (!header()) return 0;
  shDxNewGeneration(header(), w, h, dxgiFormat, vkFormat);
  log("shared textures, generation %llu: %ux%u, DXGI format %u", (unsigned long long)header()->generation, w, h, dxgiFormat);
  return header()->generation;
}

int Publisher::claimSlot() {
  ShDxHeader *h = header();
  if (!h) return -1;
  for (int tries = 0; tries < 2; tries++) {
    const int k = shDxWriterSlot(h);
    if (k >= 0 && shDxWriterClaim(h, k)) return k;
  }
  return -1;
}

void Publisher::publishSlot(int k, const Plan &p, uint64_t fenceValue, uint32_t w, uint32_t h, uint32_t flags) {
  if (header() && k >= 0) shDxWriterPublish(header(), k, p.seq, fenceValue, p.presentNs, p.presentIndex, w, h, flags);
}

void Publisher::skipped() {
  if (ShDxHeader *h = header()) __atomic_store_n(&h->skipped, h->skipped + 1, __ATOMIC_RELAXED);
}

bool Publisher::hostLayout(uint32_t w, uint32_t h) {
  if (!w || !h || w > SH_DIRECT_MAX_SIDE || h > SH_DIRECT_MAX_SIDE) return false;
  if (directSlots_.mapped() && w == hostW_ && h == hostH_) return true;
  const std::string base = "/spatialhub-direct-" + std::to_string((unsigned long)GetCurrentProcessId());
  if (!directHeader_.mapped() && !directHeader_.create(base, SH_DIRECT_HEADER)) return false;
  auto *dh = (ShDirectHeader *)directHeader_.data();
  const uint64_t slotSize = hostslots::directSlotSize(w, h);
  /* the next generation's section first, so the header never names one that is not there */
  const uint64_t next = dh->generation + 1;
  shregion::Region slots;
  if (!slots.create(shDxHostSlotsName(base, next), hostslots::directSlotsBytes(slotSize))) {
    log("could not create the host frame slots for %ux%u", w, h);
    return false;
  }
  directSlots_.close();
  directSlots_ = std::move(slots);
  hostslots::directLayout(dh, (int32_t)GetCurrentProcessId(), w, h, slotSize);
  dh->state = SH_DIRECT_ON, dh->reason = SH_DIRECT_WHY_NONE, dh->surface = SH_DIRECT_SURFACE_OTHER;
  hostW_ = w, hostH_ = h;
  log("host frame slots: %ux%u, generation %llu", w, h, (unsigned long long)dh->generation);
  return true;
}

Worker::Done Publisher::hostWrite(const Plan &p, const uint8_t *pixels, uint32_t pitch, uint32_t w, uint32_t h, uint32_t format) {
  auto *dh = (ShDirectHeader *)directHeader_.data();
  uint8_t *slots = directSlots_.data();
  const uint64_t bytes = directSlots_.size(), seq = p.seq, presentNs = p.presentNs;
  return worker_.post([=] {
    if (!dh || !slots) return;
    hostslots::directWrite(dh, slots, bytes, seq, presentNs, w, h, format, pixels, pitch);
    dh->layerBeat = shregion::monotonicNs();
  });
}

bool Publisher::openDepthRegion(uint64_t bytes) {
  /* the next free number of the session's depth region (capa/shared_region.h, «Growing»); the one before is left with
     its magic at 0 so readers look again */
  if (depth_.mapped()) {
    auto *c = (OdvkProfCabecera *)depth_.data();
    __atomic_store_n(&c->magia, 0u, __ATOMIC_RELEASE);
    c->pid = 0;
    depth_.close();
  }
  const std::string base = "/odysseyvk-profundidad-" + shregion::userTag();
  for (unsigned n = 1; n <= shregion::kVersions; n++) {
    if (depth_.create(shregion::versioned(base, n), bytes, true)) {
      depthNumber_ = n;
      return true;
    }
  }
  log("no free depth region number (all %u taken)", shregion::kVersions);
  return false;
}

bool Publisher::depthLayout(uint32_t w, uint32_t h, uint32_t vkFormat, uint32_t slotBytes) {
  if (depth_.mapped() && w == depthW_ && h == depthH_ && vkFormat == depthVk_ && slotBytes == depthBytes_) return true;
  const uint64_t need = hostslots::depthTotal(w, h, slotBytes);
  if ((!depth_.mapped() || depth_.size() < need) && !openDepthRegion(need)) return false;
  if (!hostslots::depthLayout(depth_.data(), depth_.size(), (int32_t)GetCurrentProcessId(), w, h, vkFormat, slotBytes)) return false;
  depthW_ = w, depthH_ = h, depthVk_ = vkFormat, depthBytes_ = slotBytes;
  log("depth region %u: %ux%u, VkFormat %u", depthNumber_, w, h, vkFormat);
  return true;
}

Worker::Done Publisher::depthWrite(uint64_t seq, const uint8_t *points, uint32_t pitch, uint32_t pointBytes) {
  uint8_t *base = depth_.data();
  const uint64_t size = depth_.size();
  return worker_.post([=] {
    if (base) hostslots::depthWrite(base, size, seq, points, pitch, pointBytes);
  });
}

void Publisher::close() {
  worker_.stop();
  if (ShDxHeader *h = header()) {
    h->path = SH_DX_PATH_NONE;
    __atomic_store_n(&h->magic, 0u, __ATOMIC_RELEASE);
  }
  if (depth_.mapped()) __atomic_store_n(&((OdvkProfCabecera *)depth_.data())->magia, 0u, __ATOMIC_RELEASE);
  region_.close(), directHeader_.close(), directSlots_.close(), depth_.close();
}

}  // namespace dxhook
