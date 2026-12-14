/* d3d12_hook.cpp — the DirectX hook's D3D12 backend (hooks.h). Command lists are recorded on many threads and run later on
   a queue, so: depth views are known by the descriptor handle CreateDepthStencilView gave them; each list keeps a log of its
   depth binds, draws and clears, replayed into capa/depth_pick.h's tracker when the game's queue executes the list; the
   depth copy is recorded into the game's own list, at a clear (ListRule) or at Close when the list drew the scene and nothing
   cleared it after, with the depth's state as the list's barriers left it; and the frame is copied in a list of ours on the
   game's queue just before Present, after the effects routed to the game (fx_runtime_d3d12.cpp) recorded into the same list.
   Windows only. */
#include "formats.h"
#include "fx_runtime_d3d12.h"
#include "hooks.h"
#include "publisher.h"

#include "../../../capa/depth_pick.h"

#include <array>
#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace dxhook {
namespace d3d12 {
namespace {

using CloseFn = HRESULT(STDMETHODCALLTYPE *)(ID3D12GraphicsCommandList *);
using ResetFn = HRESULT(STDMETHODCALLTYPE *)(ID3D12GraphicsCommandList *, ID3D12CommandAllocator *, ID3D12PipelineState *);
using DrawInstancedFn = void(STDMETHODCALLTYPE *)(ID3D12GraphicsCommandList *, UINT, UINT, UINT, UINT);
using DrawIndexedInstancedFn = void(STDMETHODCALLTYPE *)(ID3D12GraphicsCommandList *, UINT, UINT, UINT, INT, UINT);
using ExecuteIndirectFn = void(STDMETHODCALLTYPE *)(ID3D12GraphicsCommandList *, ID3D12CommandSignature *, UINT, ID3D12Resource *, UINT64,
                                                   ID3D12Resource *, UINT64);
using ResourceBarrierFn = void(STDMETHODCALLTYPE *)(ID3D12GraphicsCommandList *, UINT, const D3D12_RESOURCE_BARRIER *);
using OMSetRenderTargetsFn = void(STDMETHODCALLTYPE *)(ID3D12GraphicsCommandList *, UINT, const D3D12_CPU_DESCRIPTOR_HANDLE *, BOOL,
                                                      const D3D12_CPU_DESCRIPTOR_HANDLE *);
using ClearDepthFn = void(STDMETHODCALLTYPE *)(ID3D12GraphicsCommandList *, D3D12_CPU_DESCRIPTOR_HANDLE, D3D12_CLEAR_FLAGS, FLOAT, UINT8, UINT,
                                              const D3D12_RECT *);
using ExecuteFn = void(STDMETHODCALLTYPE *)(ID3D12CommandQueue *, UINT, ID3D12CommandList *const *);
using CreateDsvFn = void(STDMETHODCALLTYPE *)(ID3D12Device *, ID3D12Resource *, const D3D12_DEPTH_STENCIL_VIEW_DESC *, D3D12_CPU_DESCRIPTOR_HANDLE);

CloseFn g_close = nullptr;
ResetFn g_reset = nullptr;
DrawInstancedFn g_drawInstanced = nullptr;
DrawIndexedInstancedFn g_drawIndexedInstanced = nullptr;
ExecuteIndirectFn g_executeIndirect = nullptr;
ResourceBarrierFn g_barrier = nullptr;
OMSetRenderTargetsFn g_omSet = nullptr;
ClearDepthFn g_clearDepth = nullptr;
ExecuteFn g_execute = nullptr;
CreateDsvFn g_createDsv = nullptr;

constexpr uint64_t kIndirectVertices = 3000;
constexpr int kFrames = 3;   /* our command lists and readbacks in flight */
static_assert(kFrames <= (int)FxRuntimeD3D12::kSlots, "the effects keep a part of their heaps for each frame slot");

template <class F>
void keep(F &slot, void *original) {
  if (original && !slot) slot = (F)original;
}

/* ---- depth views by descriptor handle ---- */
struct DsvInfo {
  ID3D12Resource *resource = nullptr;   /* not held: the game owns it */
  DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
  uint32_t width = 0, height = 0, samples = 1;
};
SRWLOCK g_dsvLock = SRWLOCK_INIT;
std::unordered_map<SIZE_T, DsvInfo> g_dsv;

bool dsvOf(D3D12_CPU_DESCRIPTOR_HANDLE h, DsvInfo &out) {
  AcquireSRWLockShared(&g_dsvLock);
  const auto it = g_dsv.find(h.ptr);
  const bool found = it != g_dsv.end();
  if (found) out = it->second;
  ReleaseSRWLockShared(&g_dsvLock);
  return found;
}

/* ---- each command list's log ---- */
struct Event {
  enum Kind : uint8_t { Bind, Draw, Clear } kind;
  bool clearsDepth = false;
  float depth = 0.0f;
  uint64_t id = 0, vertices = 0;
  DsvInfo info;
};
struct ListLog {
  std::vector<Event> events;
  uint64_t bound = 0;
  double workOnChosen = 0.0;      /* since the chosen surface's last clear in this list */
  bool copiedAfterWork = true;    /* nothing drawn into the chosen surface since its last copy in this list */
  int copyKind = 0;               /* ListRule: 1 fresh, 2 late; the strongest recorded in this list */
  std::unordered_map<ID3D12Resource *, D3D12_RESOURCE_STATES> states;   /* the chosen depth's, as this list's barriers left it */
};
SRWLOCK g_listLock = SRWLOCK_INIT;
std::unordered_map<ID3D12GraphicsCommandList *, ListLog> g_lists;
thread_local ID3D12GraphicsCommandList *t_lastList = nullptr;
thread_local ListLog *t_lastLog = nullptr;

ListLog &logOf(ID3D12GraphicsCommandList *list) {
  if (list == t_lastList && t_lastLog) return *t_lastLog;
  AcquireSRWLockExclusive(&g_listLock);
  ListLog &l = g_lists[list];   /* node-based: the reference stays valid while other lists are added */
  ReleaseSRWLockExclusive(&g_listLock);
  t_lastList = list, t_lastLog = &l;
  return l;
}

/* ---- the presenting device ---- */
struct Frame {
  Com<ID3D12CommandAllocator> allocator;
  Com<ID3D12GraphicsCommandList> list;
  uint64_t fenceValue = 0;
  /* readbacks of this frame, mapped when the fence passes */
  Com<ID3D12Resource> colorReadback, depthReadback;
  D3D12_PLACED_SUBRESOURCE_FOOTPRINT colorFoot{}, depthFoot{};
  bool colorPending = false, depthPending = false;
  Publisher::Plan colorPlan, depthPlan;
  Worker::Done colorDone, depthDone;
  const uint8_t *colorMapped = nullptr, *depthMapped = nullptr;
};

struct State {
  IDXGISwapChain *swap = nullptr;
  Com<IDXGISwapChain3> swap3;
  Com<ID3D12CommandQueue> queue;
  Com<ID3D12Device> device;
  uint64_t luid = 0;
  std::mutex trackerLock;
  depthpick::Tracker tracker;
  /* the tracker's pick, read while lists are recorded on other threads: the id on every draw, the rest at clears and Close */
  std::mutex choiceLock;
  depthpick::Choice choice;
  std::atomic<uint64_t> chosenId{0};
  std::mutex copyLock;               /* our depth copy, made again from any recording thread */
  std::atomic<bool> freshThisFrame{false}, freshLastFrame{false}, firstClear{true}, copiedThisFrame{false};
  /* our copy of the chosen depth, in COPY_DEST between copies */
  Com<ID3D12Resource> depthCopy;
  bool depthWritten = false;   /* some list has copied into it since it was made: the effects may read it (a frame late at worst) */
  DepthFormat depthFormat;
  uint32_t depthW = 0, depthH = 0;
  std::deque<std::pair<uint64_t, Com<ID3D12Resource>>> graveyard;   /* old copies still named by lists in flight */
  /* SHARED */
  std::array<Com<ID3D12Resource>, SH_DX_SLOTS> shared;
  std::array<HANDLE, SH_DX_SLOTS> sharedHandle{};
  Com<ID3D12Fence> fence;
  HANDLE fenceHandle = nullptr, fenceEvent = nullptr;
  uint64_t fenceValue = 0;
  uint32_t sharedW = 0, sharedH = 0;
  DXGI_FORMAT sharedFormat = DXGI_FORMAT_UNKNOWN;
  bool sharedFailed = false;
  std::array<Frame, kFrames> frames;
  int frame = 0;
  FxRuntimeD3D12 fx;
  uint64_t fxWaits = 0;
  double fxWaitMs = 0.0;
};

std::mutex g_lock;
State *g_state = nullptr;

inline D3D12_RESOURCE_BARRIER transition(ID3D12Resource *r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to, UINT sub = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES) {
  D3D12_RESOURCE_BARRIER b{};
  b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  b.Transition.pResource = r, b.Transition.Subresource = sub;
  b.Transition.StateBefore = from, b.Transition.StateAfter = to;
  return b;
}

/* our depth copy, made again for another size or format; the old one waits for the lists that may still name it */
bool ensureDepthCopy(State &s, const DsvInfo &info) {
  const DepthFormat f = depthFormat(info.format);
  if (f.pick == depthpick::Format::Unknown || info.samples > 1) return false;
  if (s.depthCopy && s.depthW == info.width && s.depthH == info.height && s.depthFormat.family == f.family) return true;
  if (s.depthCopy) s.graveyard.emplace_back(s.fenceValue + kFrames, s.depthCopy);
  s.depthCopy.reset();
  D3D12_HEAP_PROPERTIES hp{};
  hp.Type = D3D12_HEAP_TYPE_DEFAULT;
  D3D12_RESOURCE_DESC rd{};
  rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D, rd.Width = info.width, rd.Height = info.height, rd.DepthOrArraySize = 1;
  rd.MipLevels = 1, rd.Format = f.family, rd.SampleDesc.Count = 1, rd.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
  if (FAILED(s.device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                               __uuidof(ID3D12Resource), s.depthCopy.putVoid()))) {
    log("could not make the D3D12 depth copy (%ux%u)", info.width, info.height);
    return false;
  }
  s.depthW = info.width, s.depthH = info.height, s.depthFormat = f, s.depthWritten = false;
  log("depth: %ux%u, format %u", info.width, info.height, (unsigned)info.format);
  return true;
}

/* record, in the game's list, a copy of `r` (now in `state`) into our depth copy */
void recordDepthCopy(State &s, ID3D12GraphicsCommandList *list, ID3D12Resource *r, D3D12_RESOURCE_STATES state, const DsvInfo &info) {
  std::lock_guard<std::mutex> l(s.copyLock);
  if (!ensureDepthCopy(s, info)) return;
  OwnCalls own;
  D3D12_RESOURCE_BARRIER b[1] = {transition(r, state, D3D12_RESOURCE_STATE_COPY_SOURCE)};
  if (state != D3D12_RESOURCE_STATE_COPY_SOURCE) g_barrier(list, 1, b);
  list->CopyResource(s.depthCopy.get(), r);
  s.depthWritten = true;
  if (state != D3D12_RESOURCE_STATE_COPY_SOURCE) {
    b[0] = transition(r, D3D12_RESOURCE_STATE_COPY_SOURCE, state);
    g_barrier(list, 1, b);
  }
}

/* ---- the command list's methods ---- */
HRESULT STDMETHODCALLTYPE hookReset(ID3D12GraphicsCommandList *list, ID3D12CommandAllocator *alloc, ID3D12PipelineState *pso) {
  if (!OwnCalls::active()) {
    ListLog &l = logOf(list);
    l.events.clear(), l.states.clear();
    l.bound = 0, l.workOnChosen = 0.0, l.copiedAfterWork = true, l.copyKind = 0;
  }
  return g_reset(list, alloc, pso);
}

void STDMETHODCALLTYPE hookOMSet(ID3D12GraphicsCommandList *list, UINT n, const D3D12_CPU_DESCRIPTOR_HANDLE *rtv, BOOL single,
                                 const D3D12_CPU_DESCRIPTOR_HANDLE *dsv) {
  if (g_state && !OwnCalls::active()) {
    ListLog &l = logOf(list);
    DsvInfo info;
    Event e{Event::Bind};
    if (dsv && dsvOf(*dsv, info)) e.id = (uint64_t)(uintptr_t)info.resource, e.info = info;
    l.bound = e.id;
    l.events.push_back(e);
  }
  g_omSet(list, n, rtv, single, dsv);
}

inline void countDraw(ID3D12GraphicsCommandList *list, uint64_t vertices) {
  State *s = g_state;
  if (!s || OwnCalls::active()) return;
  ListLog &l = logOf(list);
  if (!l.bound) return;
  Event e{Event::Draw};
  e.vertices = vertices;
  l.events.push_back(e);
  if (l.bound == s->chosenId.load(std::memory_order_relaxed)) l.workOnChosen += (double)vertices + depthpick::kDrawWeight, l.copiedAfterWork = false;
}

void STDMETHODCALLTYPE hookDrawInstanced(ID3D12GraphicsCommandList *list, UINT v, UINT inst, UINT start, UINT startInst) {
  countDraw(list, (uint64_t)v * inst);
  g_drawInstanced(list, v, inst, start, startInst);
}
void STDMETHODCALLTYPE hookDrawIndexedInstanced(ID3D12GraphicsCommandList *list, UINT idx, UINT inst, UINT start, INT base, UINT startInst) {
  countDraw(list, (uint64_t)idx * inst);
  g_drawIndexedInstanced(list, idx, inst, start, base, startInst);
}
void STDMETHODCALLTYPE hookExecuteIndirect(ID3D12GraphicsCommandList *list, ID3D12CommandSignature *sig, UINT max, ID3D12Resource *args,
                                           UINT64 argsOffset, ID3D12Resource *count, UINT64 countOffset) {
  countDraw(list, kIndirectVertices);
  g_executeIndirect(list, sig, max, args, argsOffset, count, countOffset);
}

void STDMETHODCALLTYPE hookBarrier(ID3D12GraphicsCommandList *list, UINT n, const D3D12_RESOURCE_BARRIER *barriers) {
  State *s = g_state;
  const uint64_t chosen = s ? s->chosenId.load(std::memory_order_relaxed) : 0;
  if (chosen && !OwnCalls::active()) {
    ListLog &l = logOf(list);
    for (UINT i = 0; i < n; i++)
      if (barriers[i].Type == D3D12_RESOURCE_BARRIER_TYPE_TRANSITION && (uint64_t)(uintptr_t)barriers[i].Transition.pResource == chosen)
        l.states[barriers[i].Transition.pResource] = barriers[i].Transition.StateAfter;
  }
  g_barrier(list, n, barriers);
}

void STDMETHODCALLTYPE hookClearDepth(ID3D12GraphicsCommandList *list, D3D12_CPU_DESCRIPTOR_HANDLE dsv, D3D12_CLEAR_FLAGS flags, FLOAT depth,
                                      UINT8 stencil, UINT nRects, const D3D12_RECT *rects) {
  State *s = g_state;
  DsvInfo info;
  if (s && !OwnCalls::active() && dsvOf(dsv, info)) {
    ListLog &l = logOf(list);
    const uint64_t id = (uint64_t)(uintptr_t)info.resource;
    const bool clearsDepth = (flags & D3D12_CLEAR_FLAG_DEPTH) != 0;
    if (clearsDepth && id == s->chosenId.load()) {
      depthpick::Choice c;
      {
        std::lock_guard<std::mutex> cl(s->choiceLock);
        c = s->choice;
      }
      /* ClearDepthStencilView needs the depth in DEPTH_WRITE: its state here is known */
      const int kind = depthpick::ListRule::atClear(l.workOnChosen, c, s->freshThisFrame.load(), s->firstClear.exchange(false),
                                                    s->freshLastFrame.load());
      if (kind) {
        recordDepthCopy(*s, list, info.resource, D3D12_RESOURCE_STATE_DEPTH_WRITE, info);
        l.copyKind = std::max(l.copyKind, kind);
        if (kind == 1) s->freshThisFrame = true;
        s->copiedThisFrame = true;
      }
      l.workOnChosen = 0.0, l.copiedAfterWork = true;
    }
    Event e{Event::Clear};
    e.id = id, e.depth = depth, e.clearsDepth = clearsDepth, e.info = info;
    l.events.push_back(e);
  }
  g_clearDepth(list, dsv, flags, depth, stencil, nRects, rects);
}

HRESULT STDMETHODCALLTYPE hookClose(ID3D12GraphicsCommandList *list) {
  State *s = g_state;
  if (s && !OwnCalls::active()) {
    ListLog &l = logOf(list);
    /* the list drew most of the scene into the chosen depth and nothing cleared it after: copy it as the list leaves it */
    depthpick::Choice c;
    {
      std::lock_guard<std::mutex> cl(s->choiceLock);
      c = s->choice;
    }
    if (!l.copiedAfterWork && c.id && l.workOnChosen >= 0.5 * c.bestSegment && l.workOnChosen > 0.0) {
      DsvInfo info;
      bool found = false;
      for (auto it = l.events.rbegin(); it != l.events.rend() && !found; ++it)
        if (it->id == c.id && it->info.resource) info = it->info, found = true;
      if (found) {
        const auto st = l.states.find(info.resource);
        recordDepthCopy(*s, list, info.resource, st != l.states.end() ? st->second : D3D12_RESOURCE_STATE_DEPTH_WRITE, info);
        l.copyKind = std::max(l.copyKind, 1);
        s->freshThisFrame = true, s->copiedThisFrame = true;
        l.copiedAfterWork = true;
      }
    }
  }
  return g_close(list);
}

/* the game's lists run: their events go to the tracker in the queue's order */
void STDMETHODCALLTYPE hookExecute(ID3D12CommandQueue *queue, UINT n, ID3D12CommandList *const *lists) {
  State *s = g_state;
  if (s && queue == s->queue.get() && !OwnCalls::active()) {
    std::lock_guard<std::mutex> l(s->trackerLock);
    for (UINT i = 0; i < n; i++) {
      Com<ID3D12GraphicsCommandList> g = Com<ID3D12CommandList>(lists[i], true).as<ID3D12GraphicsCommandList>();
      if (!g) continue;
      AcquireSRWLockShared(&g_listLock);
      const auto it = g_lists.find(g.get());
      const ListLog *log = it == g_lists.end() ? nullptr : &it->second;
      ReleaseSRWLockShared(&g_listLock);
      if (!log) continue;
      for (const Event &e : log->events) {
        if (e.kind == Event::Bind) {
          if (e.id) s->tracker.describe({e.id, e.info.width, e.info.height, e.info.samples, depthFormat(e.info.format).pick});
          s->tracker.bind(e.id);
        } else if (e.kind == Event::Draw) {
          s->tracker.draw(e.vertices);
        } else {
          s->tracker.clear(e.id, e.depth, e.clearsDepth);
        }
      }
    }
  }
  g_execute(queue, n, lists);
}

void STDMETHODCALLTYPE hookCreateDsv(ID3D12Device *device, ID3D12Resource *res, const D3D12_DEPTH_STENCIL_VIEW_DESC *desc,
                                     D3D12_CPU_DESCRIPTOR_HANDLE handle) {
  g_createDsv(device, res, desc, handle);
  if (!res || OwnCalls::active()) return;
  const D3D12_RESOURCE_DESC rd = res->GetDesc();
  DsvInfo info;
  info.resource = res, info.width = (uint32_t)rd.Width, info.height = rd.Height, info.samples = rd.SampleDesc.Count;
  info.format = desc && desc->Format != DXGI_FORMAT_UNKNOWN ? desc->Format : rd.Format;
  AcquireSRWLockExclusive(&g_dsvLock);
  g_dsv[handle.ptr] = info;
  ReleaseSRWLockExclusive(&g_dsvLock);
}

/* ---- the frame's copies ---- */
bool makeShared(State &s, uint32_t w, uint32_t h, const ColorFormat &cf) {
  if (s.sharedFailed) return false;
  if (s.shared[0] && s.sharedW == w && s.sharedH == h && s.sharedFormat == cf.copy) return true;
  for (int i = 0; i < (int)SH_DX_SLOTS; i++) {
    if (s.shared[i]) s.graveyard.emplace_back(s.fenceValue + kFrames, s.shared[i]);
    if (s.sharedHandle[i]) CloseHandle(s.sharedHandle[i]);
    s.sharedHandle[i] = nullptr, s.shared[i].reset();
  }
  Publisher &pub = Publisher::get();
  const uint64_t gen = pub.newGeneration(w, h, (uint32_t)cf.copy, cf.vk);
  const long pid = (long)GetCurrentProcessId();
  if (s.fenceHandle) CloseHandle(s.fenceHandle), s.fenceHandle = nullptr;
  if (FAILED(s.device->CreateSharedHandle(s.fence.get(), nullptr, GENERIC_ALL, wide(shDxFenceName(pid, gen)).c_str(), &s.fenceHandle))) {
    s.sharedFailed = true;
    log("could not share the D3D12 fence");
    return false;
  }
  D3D12_HEAP_PROPERTIES hp{};
  hp.Type = D3D12_HEAP_TYPE_DEFAULT;
  D3D12_RESOURCE_DESC rd{};
  rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D, rd.Width = w, rd.Height = h, rd.DepthOrArraySize = 1, rd.MipLevels = 1;
  rd.Format = cf.copy, rd.SampleDesc.Count = 1, rd.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
  for (int i = 0; i < (int)SH_DX_SLOTS; i++) {
    if (FAILED(s.device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_SHARED, &rd, D3D12_RESOURCE_STATE_COMMON, nullptr,
                                                 __uuidof(ID3D12Resource), s.shared[i].putVoid())) ||
        FAILED(s.device->CreateSharedHandle(s.shared[i].get(), nullptr, GENERIC_ALL, wide(shDxTextureName(pid, gen, (unsigned)i)).c_str(),
                                            &s.sharedHandle[i]))) {
      s.sharedFailed = true;
      log("could not make shared D3D12 texture %d (%ux%u)", i, w, h);
      return false;
    }
  }
  s.sharedW = w, s.sharedH = h, s.sharedFormat = cf.copy;
  return true;
}

/* a readback buffer for `rd`'s subresource `sub` with its footprint */
bool readbackFor(State &s, const D3D12_RESOURCE_DESC &rd, UINT sub, Com<ID3D12Resource> &buffer, D3D12_PLACED_SUBRESOURCE_FOOTPRINT &foot) {
  UINT64 total = 0;
  s.device->GetCopyableFootprints(&rd, sub, 1, 0, &foot, nullptr, nullptr, &total);
  if (buffer && buffer->GetDesc().Width >= total) return true;
  buffer.reset();
  D3D12_HEAP_PROPERTIES hp{};
  hp.Type = D3D12_HEAP_TYPE_READBACK;
  D3D12_RESOURCE_DESC bd{};
  bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER, bd.Width = total, bd.Height = 1, bd.DepthOrArraySize = 1, bd.MipLevels = 1;
  bd.SampleDesc.Count = 1, bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  return SUCCEEDED(s.device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                     __uuidof(ID3D12Resource), buffer.putVoid()));
}

/* frames whose fence passed: their readbacks to the worker; those the worker finished: unmapped */
void drain(State &s) {
  Publisher &pub = Publisher::get();
  const uint64_t done = s.fence->GetCompletedValue();
  for (Frame &f : s.frames) {
    if (f.colorMapped && f.colorDone && f.colorDone->load(std::memory_order_acquire)) {
      f.colorReadback->Unmap(0, nullptr), f.colorMapped = nullptr, f.colorDone.reset();
    }
    if (f.depthMapped && f.depthDone && f.depthDone->load(std::memory_order_acquire)) {
      f.depthReadback->Unmap(0, nullptr), f.depthMapped = nullptr, f.depthDone.reset();
    }
    if (f.fenceValue > done) continue;
    D3D12_RANGE all{0, 0};
    void *p = nullptr;
    if (f.colorPending && SUCCEEDED(f.colorReadback->Map(0, nullptr, &p))) {
      f.colorPending = false, f.colorMapped = (const uint8_t *)p + f.colorFoot.Offset;
      const ColorFormat cf = colorFormat(f.colorFoot.Footprint.Format);
      f.colorDone = pub.hostWrite(f.colorPlan, f.colorMapped, f.colorFoot.Footprint.RowPitch, f.colorFoot.Footprint.Width,
                                  f.colorFoot.Footprint.Height, cf.direct);
    }
    if (f.depthPending && SUCCEEDED(f.depthReadback->Map(0, nullptr, &p))) {
      f.depthPending = false, f.depthMapped = (const uint8_t *)p + f.depthFoot.Offset;
      f.depthDone = pub.depthWrite(f.depthPlan.seq, f.depthMapped, f.depthFoot.Footprint.RowPitch, depthPlaneBytes(s.depthFormat));
    }
    (void)all;
  }
  while (!s.graveyard.empty() && s.graveyard.front().first <= done) s.graveyard.pop_front();
}

void releaseState(State &s) {
  if (s.fence && s.fenceEvent && s.fence->GetCompletedValue() < s.fenceValue) {
    s.fence->SetEventOnCompletion(s.fenceValue, s.fenceEvent);
    WaitForSingleObject(s.fenceEvent, 2000);
  }
  for (Frame &f : s.frames) {
    while ((f.colorDone && !f.colorDone->load()) || (f.depthDone && !f.depthDone->load())) Sleep(1);
    if (f.colorMapped) f.colorReadback->Unmap(0, nullptr);
    if (f.depthMapped) f.depthReadback->Unmap(0, nullptr);
  }
  for (HANDLE &h : s.sharedHandle)
    if (h) CloseHandle(h), h = nullptr;
  if (s.fenceHandle) CloseHandle(s.fenceHandle);
  if (s.fenceEvent) CloseHandle(s.fenceEvent);
}

/* The frame slot's last list has run, so its allocator can be reset. The effects belong in every frame, so they wait for the
   card when it has not (the copies for the viewer skip a busy slot instead); called outside the locks the game's recording
   threads take. DXGI would hold the game about as long in Present */
bool waitForFrame(State &s, const Frame &f) {
  if (f.fenceValue <= s.fence->GetCompletedValue()) return true;
  const auto start = std::chrono::steady_clock::now();
  const bool ok = SUCCEEDED(s.fence->SetEventOnCompletion(f.fenceValue, s.fenceEvent)) && WaitForSingleObject(s.fenceEvent, 1000) == WAIT_OBJECT_0;
  s.fxWaitMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  if (++s.fxWaits % 600 == 1)
    log("effects: waited for the card to run our list of %d frames ago (%llu times, %.3f ms on average)%s", kFrames,
        (unsigned long long)s.fxWaits, s.fxWaitMs / (double)s.fxWaits, ok ? "" : "; not within a second, the effects skip this frame");
  return ok;
}

}  // namespace

void probe() {
  using CreateDeviceFn = HRESULT(WINAPI *)(IUnknown *, D3D_FEATURE_LEVEL, REFIID, void **);
  HMODULE d3d12 = LoadLibraryW(L"d3d12.dll");   /* kept loaded: the swapped vtables live in it */
  auto create = d3d12 ? (CreateDeviceFn)(void *)GetProcAddress(d3d12, "D3D12CreateDevice") : nullptr;
  Com<ID3D12Device> device;
  if (!create || FAILED(create(nullptr, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), device.putVoid()))) {
    log("no D3D12 device to take the methods from: D3D12 games are not followed");
    return;
  }
  OwnCalls own;
  D3D12_COMMAND_QUEUE_DESC qd{};
  qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
  Com<ID3D12CommandQueue> queue;
  Com<ID3D12CommandAllocator> alloc;
  Com<ID3D12GraphicsCommandList> list;
  if (FAILED(device->CreateCommandQueue(&qd, __uuidof(ID3D12CommandQueue), queue.putVoid())) ||
      FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator), alloc.putVoid())) ||
      FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc.get(), nullptr, __uuidof(ID3D12GraphicsCommandList),
                                       list.putVoid()))) {
    log("could not make the D3D12 objects to take the methods from");
    return;
  }
  keep(g_createDsv, swapMethod(device.get(), vt::kCreateDepthStencilView, (void *)&hookCreateDsv));
  keep(g_execute, swapMethod(queue.get(), vt::kExecuteCommandLists, (void *)&hookExecute));
  keep(g_close, swapMethod(list.get(), vt::kClose, (void *)&hookClose));
  keep(g_reset, swapMethod(list.get(), vt::kReset, (void *)&hookReset));
  keep(g_drawInstanced, swapMethod(list.get(), vt::kDrawInstanced12, (void *)&hookDrawInstanced));
  keep(g_drawIndexedInstanced, swapMethod(list.get(), vt::kDrawIndexedInstanced12, (void *)&hookDrawIndexedInstanced));
  keep(g_executeIndirect, swapMethod(list.get(), vt::kExecuteIndirect, (void *)&hookExecuteIndirect));
  keep(g_barrier, swapMethod(list.get(), vt::kResourceBarrier, (void *)&hookBarrier));
  keep(g_omSet, swapMethod(list.get(), vt::kOMSetRenderTargets12, (void *)&hookOMSet));
  keep(g_clearDepth, swapMethod(list.get(), vt::kClearDepthStencilView12, (void *)&hookClearDepth));
  list->Close();
  log("D3D12 methods swapped");
}

bool owns(IDXGISwapChain *swap) {
  State *s = g_state;
  return s && s->swap == swap;
}

void attach(IDXGISwapChain *swap, ID3D12CommandQueue *queue) {
  std::lock_guard<std::mutex> l(g_lock);
  if (g_state && g_state->swap) {
    log("a second D3D12 swapchain while the first is alive: only the first is followed");
    return;
  }
  if (!g_execute || !g_clearDepth) {
    log("D3D12 swapchain without the D3D12 methods swapped (no probe): its depth is not followed");
  }
  auto *s = new State;
  s->swap = swap;
  s->swap3 = Com<IDXGISwapChain>(swap, true).as<IDXGISwapChain3>();
  s->queue = Com<ID3D12CommandQueue>(queue, true);
  OwnCalls own;
  if (FAILED(queue->GetDevice(__uuidof(ID3D12Device), s->device.putVoid()))) {
    delete s;
    return;
  }
  s->luid = luidOf(s->device->GetAdapterLuid());
  if (FAILED(s->device->CreateFence(0, D3D12_FENCE_FLAG_SHARED, __uuidof(ID3D12Fence), s->fence.putVoid()))) {
    s->sharedFailed = true;
    s->device->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), s->fence.putVoid());
  }
  s->fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  for (Frame &f : s->frames) {
    s->device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator), f.allocator.putVoid());
    if (f.allocator &&
        SUCCEEDED(s->device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, f.allocator.get(), nullptr,
                                               __uuidof(ID3D12GraphicsCommandList), f.list.putVoid())))
      f.list->Close();
  }
  Publisher::get().device(SH_DX_API_D3D12, s->luid);
  g_state = s;
  log("D3D12 swapchain followed (adapter %08llx)", (unsigned long long)s->luid);
}

void present(IDXGISwapChain *swap, UINT flags) {
  State *s = g_state;
  if (!s || s->swap != swap || !s->swap3 || !s->fence) return;
  OwnCalls own;
  const Settings &cfg = settings();
  Com<ID3D12Resource> back;
  if (FAILED(swap->GetBuffer(s->swap3->GetCurrentBackBufferIndex(), __uuidof(ID3D12Resource), back.putVoid()))) return;
  const D3D12_RESOURCE_DESC bd = back->GetDesc();
  /* the effects routed to the game: ready() is cheap (it takes a finished compile or starts one); until a clear has said
     which way the depth runs, ReShade.fxh's default: reversed */
  bool fx = false;
  if (cfg.effects) {
    depthpick::Choice c;
    {
      std::lock_guard<std::mutex> cl(s->choiceLock);
      c = s->choice;
    }
    fx = s->fx.ready(s->device.get(), bd, c.reversedKnown ? c.reversed : true) && waitForFrame(*s, s->frames[s->frame]);
  }
  {
    std::lock_guard<std::mutex> l(s->trackerLock);
    s->tracker.backBuffer((uint32_t)bd.Width, bd.Height);
    drain(*s);
    Frame &f = s->frames[s->frame];
    Publisher &pub = Publisher::get();
    const bool listFree = f.fenceValue <= s->fence->GetCompletedValue();
    std::lock_guard<std::mutex> copy(s->copyLock);
    Publisher::Plan plan{};
    bool depthReady = false, shared = false, host = false;
    int k = -1;
    if (!listFree || f.colorMapped || f.depthMapped || f.colorPending || f.depthPending) {
      pub.skipped();   /* our list of three frames ago is still running or being read: this present goes without */
    } else if (cfg.copies) {
      const ColorFormat cf = colorFormat(bd.Format);
      const bool hostOk = cf.hostable && bd.SampleDesc.Count == 1;
      const bool sharedOk = cf.copy != DXGI_FORMAT_UNKNOWN && !s->sharedFailed && bd.SampleDesc.Count == 1;
      plan = pub.present(sharedOk, hostOk);
      depthReady = plan.depth && s->copiedThisFrame.load() && s->depthCopy &&
                   pub.depthLayout(s->depthW, s->depthH, s->depthFormat.vk, depthPlaneBytes(s->depthFormat));
      shared = plan.color && plan.path == SH_DX_PATH_SHARED && makeShared(*s, (uint32_t)bd.Width, bd.Height, cf);
      host = plan.color && plan.path == SH_DX_PATH_HOST && pub.hostLayout((uint32_t)bd.Width, bd.Height);
      if (shared && (k = pub.claimSlot()) < 0) pub.skipped();
    }
    const bool copyColor = (shared && k >= 0) || host;
    fx = fx && listFree;   /* the slot's readbacks may still be read; its list is free */
    if (copyColor || depthReady || fx) {
      f.allocator->Reset();
      f.list->Reset(f.allocator.get(), nullptr);
      /* the effects first, on the back buffer, so the viewer's copy below has them too */
      D3D12_RESOURCE_STATES backState = D3D12_RESOURCE_STATE_PRESENT;
      if (fx) {
        FxRuntimeD3D12::Frame ff;
        ff.queue = s->queue.get(), ff.list = f.list.get(), ff.slot = (unsigned)s->frame;
        ff.fence = s->fence.get(), ff.fenceValue = s->fenceValue + 1, ff.backBuffer = back.get();
        ff.backAfter = copyColor ? D3D12_RESOURCE_STATE_COPY_SOURCE : D3D12_RESOURCE_STATE_PRESENT;
        ff.depth = s->depthWritten ? s->depthCopy.get() : nullptr;
        if (s->fx.record(ff)) backState = ff.backAfter;
      }
      if (copyColor) {
        D3D12_RESOURCE_BARRIER b[2];
        UINT nb = 0;
        if (backState != D3D12_RESOURCE_STATE_COPY_SOURCE)
          b[nb++] = transition(back.get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_SOURCE);
        if (shared) b[nb++] = transition(s->shared[k].get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_DEST);
        if (nb) f.list->ResourceBarrier(nb, b);
        if (shared) {
          f.list->CopyResource(s->shared[k].get(), back.get());
        } else if (readbackFor(*s, bd, 0, f.colorReadback, f.colorFoot)) {
          D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
          dst.pResource = f.colorReadback.get(), dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, dst.PlacedFootprint = f.colorFoot;
          src.pResource = back.get(), src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, src.SubresourceIndex = 0;
          f.list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
          f.colorPending = true, f.colorPlan = plan;
        }
        nb = 0;
        b[nb++] = transition(back.get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PRESENT);
        if (shared) b[nb++] = transition(s->shared[k].get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_COMMON);
        f.list->ResourceBarrier(nb, b);
      }
      if (depthReady) {
        D3D12_RESOURCE_DESC dd = s->depthCopy->GetDesc();
        D3D12_RESOURCE_BARRIER b = transition(s->depthCopy.get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_COPY_SOURCE);
        f.list->ResourceBarrier(1, &b);
        if (readbackFor(*s, dd, 0, f.depthReadback, f.depthFoot)) {   /* plane 0: the depth */
          D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
          dst.pResource = f.depthReadback.get(), dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, dst.PlacedFootprint = f.depthFoot;
          src.pResource = s->depthCopy.get(), src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, src.SubresourceIndex = 0;
          f.list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
          f.depthPending = true, f.depthPlan = plan;
        }
        std::swap(b.Transition.StateBefore, b.Transition.StateAfter);
        f.list->ResourceBarrier(1, &b);
      }
      f.list->Close();
      ID3D12CommandList *lists[1] = {f.list.get()};
      g_execute ? g_execute(s->queue.get(), 1, lists) : s->queue->ExecuteCommandLists(1, lists);
      s->queue->Signal(s->fence.get(), ++s->fenceValue);
      f.fenceValue = s->fenceValue;
      if (shared && k >= 0) pub.publishSlot(k, plan, s->fenceValue, (uint32_t)bd.Width, bd.Height, 0);
      s->frame = (s->frame + 1) % kFrames;
    }
    {
      std::lock_guard<std::mutex> cl(s->choiceLock);
      s->choice = s->tracker.present();
      s->chosenId = s->choice.id;
    }
  }
  s->freshLastFrame = s->freshThisFrame.exchange(false);
  s->copiedThisFrame = false;
  s->firstClear = true;
  (void)flags;
}

void resize(IDXGISwapChain *swap) {
  State *s = g_state;
  if (!s || s->swap != swap) return;
  /* nothing of ours holds the back buffers between presents; our textures follow the new size at the next present */
}

void released(IDXGISwapChain *swap) {
  std::lock_guard<std::mutex> l(g_lock);
  State *s = g_state;
  if (!s || s->swap != swap) return;
  OwnCalls own;
  g_state = nullptr;
  releaseState(*s);
  delete s;
  log("D3D12 swapchain released");
}

}  // namespace d3d12
}  // namespace dxhook
