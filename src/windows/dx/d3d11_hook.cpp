/* d3d11_hook.cpp — the DirectX hook's D3D11 backend (hooks.h): the game's depth found through its immediate context, the
   effects routed to the game, and the frame and depth copied for the viewer at each present. Windows only. */
#include "formats.h"
#include "fx_runtime_d3d11.h"
#include "hooks.h"
#include "publisher.h"

#include "../../../capa/depth_pick.h"

#include <d3d11_4.h>

#include <array>
#include <mutex>
#include <unordered_map>

namespace dxhook {
namespace d3d11 {
namespace {

using OMSetRenderTargetsFn = void(STDMETHODCALLTYPE *)(ID3D11DeviceContext *, UINT, ID3D11RenderTargetView *const *, ID3D11DepthStencilView *);
using OMSetRenderTargetsUavFn = void(STDMETHODCALLTYPE *)(ID3D11DeviceContext *, UINT, ID3D11RenderTargetView *const *, ID3D11DepthStencilView *,
                                                         UINT, UINT, ID3D11UnorderedAccessView *const *, const UINT *);
using DrawFn = void(STDMETHODCALLTYPE *)(ID3D11DeviceContext *, UINT, UINT);
using DrawIndexedFn = void(STDMETHODCALLTYPE *)(ID3D11DeviceContext *, UINT, UINT, INT);
using DrawInstancedFn = void(STDMETHODCALLTYPE *)(ID3D11DeviceContext *, UINT, UINT, UINT, UINT);
using DrawIndexedInstancedFn = void(STDMETHODCALLTYPE *)(ID3D11DeviceContext *, UINT, UINT, UINT, INT, UINT);
using DrawAutoFn = void(STDMETHODCALLTYPE *)(ID3D11DeviceContext *);
using DrawIndirectFn = void(STDMETHODCALLTYPE *)(ID3D11DeviceContext *, ID3D11Buffer *, UINT);
using ClearDepthFn = void(STDMETHODCALLTYPE *)(ID3D11DeviceContext *, ID3D11DepthStencilView *, UINT, FLOAT, UINT8);
using OMSetDepthStateFn = void(STDMETHODCALLTYPE *)(ID3D11DeviceContext *, ID3D11DepthStencilState *, UINT);

OMSetRenderTargetsFn g_omSet = nullptr;
OMSetRenderTargetsUavFn g_omSetUav = nullptr;
DrawFn g_draw = nullptr;
DrawIndexedFn g_drawIndexed = nullptr;
DrawInstancedFn g_drawInstanced = nullptr;
DrawIndexedInstancedFn g_drawIndexedInstanced = nullptr;
DrawAutoFn g_drawAuto = nullptr;
DrawIndirectFn g_drawIndexedIndirect = nullptr, g_drawInstancedIndirect = nullptr;
ClearDepthFn g_clearDepth = nullptr;
OMSetDepthStateFn g_omSetDepthState = nullptr;

constexpr uint64_t kIndirectVertices = 3000;   /* an indirect draw's size is on the card: counted as a middling draw */
constexpr int kRing = 3;                       /* readback textures in flight: mapped two presents after their copy */

template <class F>
void keep(F &slot, void *original) {
  if (original && !slot) slot = (F)original;
}

/* a readback texture: copied at one present, mapped at a later one, handed to the worker, unmapped when it is done */
struct Readback {
  Com<ID3D11Texture2D> tex;
  uint32_t w = 0, h = 0;
  DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
  bool pending = false, mapped = false;
  Publisher::Plan plan;
  Worker::Done done;
};

struct State {
  IDXGISwapChain *swap = nullptr;   /* not held: its Release tells us when it goes (dxgi_hook.cpp) */
  ID3D11DeviceContext *context = nullptr;
  Com<ID3D11Device> device;
  Com<ID3D11DeviceContext> immediate;
  Com<ID3D11Device5> device5;
  Com<ID3D11DeviceContext4> context4;
  uint64_t luid = 0;
  depthpick::Tracker tracker;
  /* the depth surfaces bound this frame, held until the present (the chosen one is copied from here) */
  std::unordered_map<uint64_t, Com<ID3D11Resource>> bound;
  /* our copy of the chosen depth: the effects' DEPTH texture and the readback's source */
  Com<ID3D11Texture2D> depthCopy;
  Com<ID3D11ShaderResourceView> depthView;
  DepthFormat depthFormat;
  uint32_t depthW = 0, depthH = 0;
  bool depthFresh = false;   /* copied this frame */
  std::array<Readback, kRing> depthRing, colorRing;
  int depthNext = 0, colorNext = 0;
  /* SHARED: three textures and a fence, by name */
  std::array<Com<ID3D11Texture2D>, SH_DX_SLOTS> shared;
  std::array<HANDLE, SH_DX_SLOTS> sharedHandle{};
  Com<ID3D11Fence> fence;
  HANDLE fenceHandle = nullptr;
  uint64_t fenceValue = 0;
  uint32_t sharedW = 0, sharedH = 0;
  DXGI_FORMAT sharedFormat = DXGI_FORMAT_UNKNOWN;
  bool sharedFailed = false;
  FxRuntimeD3D11 fx;
  /* what the tracker was fed, for the log (report()) */
  uint64_t presents = 0, depthBinds = 0, draws = 0, depthClears = 0, nextReport = 120;
  bool loggedSkip = false;
  /* the draws never reach the hook while the depth bindings do: each binding counts as a draw (bindDepth) */
  bool bindingsAsDraws = false;
  /* the depth test of the last OMSetDepthStencilState: 1 GREATER(_EQUAL), -1 LESS(_EQUAL), 0 another or none */
  int depthTest = 0;
};

std::mutex g_lock;
State *g_state = nullptr;   /* the presenting device's; one at a time */

/* the game's immediate context, and not one of our own calls */
inline State *tracked(ID3D11DeviceContext *ctx) {
  State *s = g_state;
  return s && ctx == s->context && !OwnCalls::active() ? s : nullptr;
}

/* a depth view's surface: described to the tracker and held for the frame */
void bindDepth(State &s, ID3D11DepthStencilView *dsv) {
  if (!dsv) {
    s.tracker.bind(0);
    return;
  }
  s.depthBinds++;
  Com<ID3D11Resource> res;
  dsv->GetResource(res.put());
  D3D11_DEPTH_STENCIL_VIEW_DESC vd{};
  dsv->GetDesc(&vd);
  Com<ID3D11Texture2D> tex = res.as<ID3D11Texture2D>();
  if (!tex) {
    s.tracker.bind(0);
    return;
  }
  D3D11_TEXTURE2D_DESC td{};
  tex->GetDesc(&td);
  const uint64_t id = (uint64_t)(uintptr_t)res.get();
  depthpick::Surface surf;
  surf.id = id, surf.width = td.Width, surf.height = td.Height, surf.samples = td.SampleDesc.Count;
  surf.format = depthFormat(vd.Format != DXGI_FORMAT_UNKNOWN ? vd.Format : td.Format).pick;
  s.tracker.describe(surf);
  s.tracker.bind(id);
  if (s.depthTest) s.tracker.depthTest(s.depthTest > 0);
  if (s.bindingsAsDraws) s.tracker.draw(0);
  if (!s.bound.count(id)) s.bound.emplace(id, res);
}

/* the chosen depth into our copy (made again when its size or format changes) */
void copyDepth(State &s, ID3D11Resource *res) {
  Com<ID3D11Texture2D> tex = Com<ID3D11Resource>(res, true).as<ID3D11Texture2D>();
  if (!tex) return;
  D3D11_TEXTURE2D_DESC td{};
  tex->GetDesc(&td);
  const DepthFormat f = depthFormat(td.Format);
  if (f.pick == depthpick::Format::Unknown || td.SampleDesc.Count > 1) {
    if (!s.loggedSkip) log("depth: the chosen surface cannot be copied (%ux%u, format %u, %u samples)", td.Width, td.Height, (unsigned)td.Format,
                           td.SampleDesc.Count);
    s.loggedSkip = true;
    return;
  }
  OwnCalls own;
  if (!s.depthCopy || s.depthW != td.Width || s.depthH != td.Height || s.depthFormat.family != f.family) {
    s.depthCopy.reset(), s.depthView.reset();
    D3D11_TEXTURE2D_DESC cd{};
    cd.Width = td.Width, cd.Height = td.Height, cd.MipLevels = 1, cd.ArraySize = 1, cd.Format = f.family;
    cd.SampleDesc.Count = 1, cd.Usage = D3D11_USAGE_DEFAULT, cd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(s.device->CreateTexture2D(&cd, nullptr, s.depthCopy.put()))) {
      log("could not make the depth copy (%ux%u, format %u)", td.Width, td.Height, (unsigned)f.family);
      return;
    }
    D3D11_SHADER_RESOURCE_VIEW_DESC sv{};
    sv.Format = f.read, sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D, sv.Texture2D.MipLevels = 1;
    s.device->CreateShaderResourceView(s.depthCopy.get(), &sv, s.depthView.put());
    s.depthW = td.Width, s.depthH = td.Height, s.depthFormat = f;
    for (Readback &r : s.depthRing) r = Readback{};
    log("depth: %ux%u, format %u", td.Width, td.Height, (unsigned)td.Format);
  }
  s.immediate->CopyResource(s.depthCopy.get(), res);
  s.depthFresh = true;
}

/* ---- the context's methods ---- */
void STDMETHODCALLTYPE hookOMSet(ID3D11DeviceContext *ctx, UINT n, ID3D11RenderTargetView *const *rtv, ID3D11DepthStencilView *dsv) {
  if (State *s = tracked(ctx)) bindDepth(*s, dsv);
  g_omSet(ctx, n, rtv, dsv);
}
void STDMETHODCALLTYPE hookOMSetUav(ID3D11DeviceContext *ctx, UINT n, ID3D11RenderTargetView *const *rtv, ID3D11DepthStencilView *dsv,
                                    UINT uavStart, UINT nUav, ID3D11UnorderedAccessView *const *uav, const UINT *counts) {
  /* D3D11_KEEP_RENDER_TARGETS_AND_DEPTH_STENCIL leaves the binding as it is */
  if (State *s = tracked(ctx); s && n != D3D11_KEEP_RENDER_TARGETS_AND_DEPTH_STENCIL) bindDepth(*s, dsv);
  g_omSetUav(ctx, n, rtv, dsv, uavStart, nUav, uav, counts);
}
/* the depth test says which way the game's depth runs, when its clears do not reach the hook (depth_pick.h) */
void STDMETHODCALLTYPE hookOMSetDepthState(ID3D11DeviceContext *ctx, ID3D11DepthStencilState *state, UINT ref) {
  if (State *s = tracked(ctx)) {
    int test = 0;
    if (state) {
      D3D11_DEPTH_STENCIL_DESC d{};
      state->GetDesc(&d);
      if (d.DepthEnable) {
        if (d.DepthFunc == D3D11_COMPARISON_GREATER || d.DepthFunc == D3D11_COMPARISON_GREATER_EQUAL) test = 1;
        else if (d.DepthFunc == D3D11_COMPARISON_LESS || d.DepthFunc == D3D11_COMPARISON_LESS_EQUAL) test = -1;
      }
    }
    s->depthTest = test;
    if (test) s->tracker.depthTest(test > 0);
  }
  g_omSetDepthState(ctx, state, ref);
}
void STDMETHODCALLTYPE hookDraw(ID3D11DeviceContext *ctx, UINT vertices, UINT start) {
  if (State *s = tracked(ctx)) s->draws++, s->tracker.draw(vertices);
  g_draw(ctx, vertices, start);
}
void STDMETHODCALLTYPE hookDrawIndexed(ID3D11DeviceContext *ctx, UINT indices, UINT start, INT base) {
  if (State *s = tracked(ctx)) s->draws++, s->tracker.draw(indices);
  g_drawIndexed(ctx, indices, start, base);
}
void STDMETHODCALLTYPE hookDrawInstanced(ID3D11DeviceContext *ctx, UINT vertices, UINT instances, UINT start, UINT startInstance) {
  if (State *s = tracked(ctx)) s->draws++, s->tracker.draw((uint64_t)vertices * instances);
  g_drawInstanced(ctx, vertices, instances, start, startInstance);
}
void STDMETHODCALLTYPE hookDrawIndexedInstanced(ID3D11DeviceContext *ctx, UINT indices, UINT instances, UINT start, INT base, UINT startInstance) {
  if (State *s = tracked(ctx)) s->draws++, s->tracker.draw((uint64_t)indices * instances);
  g_drawIndexedInstanced(ctx, indices, instances, start, base, startInstance);
}
void STDMETHODCALLTYPE hookDrawAuto(ID3D11DeviceContext *ctx) {
  if (State *s = tracked(ctx)) s->draws++, s->tracker.draw(kIndirectVertices);
  g_drawAuto(ctx);
}
void STDMETHODCALLTYPE hookDrawIndexedIndirect(ID3D11DeviceContext *ctx, ID3D11Buffer *args, UINT offset) {
  if (State *s = tracked(ctx)) s->draws++, s->tracker.draw(kIndirectVertices);
  g_drawIndexedIndirect(ctx, args, offset);
}
void STDMETHODCALLTYPE hookDrawInstancedIndirect(ID3D11DeviceContext *ctx, ID3D11Buffer *args, UINT offset) {
  if (State *s = tracked(ctx)) s->draws++, s->tracker.draw(kIndirectVertices);
  g_drawInstancedIndirect(ctx, args, offset);
}
void STDMETHODCALLTYPE hookClearDepth(ID3D11DeviceContext *ctx, ID3D11DepthStencilView *dsv, UINT flags, FLOAT depth, UINT8 stencil) {
  if (State *s = tracked(ctx); s && dsv) {
    Com<ID3D11Resource> res;
    dsv->GetResource(res.put());
    const uint64_t id = (uint64_t)(uintptr_t)res.get();
    s->depthClears++;
    /* the heaviest part of the frame ends here: the scene's depth is copied before the clear wipes it */
    if (s->tracker.clear(id, depth, (flags & D3D11_CLEAR_DEPTH) != 0)) copyDepth(*s, res.get());
  }
  g_clearDepth(ctx, dsv, flags, depth, stencil);
}

/* ---- copies for the viewer ---- */
bool makeShared(State &s, uint32_t w, uint32_t h, const ColorFormat &cf) {
  if (s.sharedFailed) return false;
  if (s.shared[0] && s.sharedW == w && s.sharedH == h && s.sharedFormat == cf.copy) return true;
  for (int i = 0; i < (int)SH_DX_SLOTS; i++) {
    if (s.sharedHandle[i]) CloseHandle(s.sharedHandle[i]);
    s.sharedHandle[i] = nullptr, s.shared[i].reset();
  }
  if (!s.device5 || !s.context4) {
    s.sharedFailed = true;
    log("no ID3D11Device5 (Windows 10 1703 or later): no shared fence, the frames go through host memory");
    return false;
  }
  Publisher &pub = Publisher::get();
  const uint64_t gen = pub.newGeneration(w, h, (uint32_t)cf.copy, cf.vk);
  const long pid = (long)GetCurrentProcessId();
  if (!s.fence) {
    if (FAILED(s.device5->CreateFence(0, D3D11_FENCE_FLAG_SHARED, __uuidof(ID3D11Fence), s.fence.putVoid()))) {
      s.sharedFailed = true;
      log("could not make a shared fence");
      return false;
    }
  }
  /* each generation names its fence anew, so a viewer importing the new textures imports the fence with them */
  if (s.fenceHandle) CloseHandle(s.fenceHandle), s.fenceHandle = nullptr;
  if (FAILED(s.fence->CreateSharedHandle(nullptr, GENERIC_ALL, wide(shDxFenceName(pid, gen)).c_str(), &s.fenceHandle))) {
    s.sharedFailed = true;
    log("could not share the fence");
    return false;
  }
  for (int i = 0; i < (int)SH_DX_SLOTS; i++) {
    D3D11_TEXTURE2D_DESC td{};
    td.Width = w, td.Height = h, td.MipLevels = 1, td.ArraySize = 1, td.Format = cf.copy, td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT, td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    td.MiscFlags = D3D11_RESOURCE_MISC_SHARED | D3D11_RESOURCE_MISC_SHARED_NTHANDLE;
    Com<IDXGIResource1> dxgi;
    if (FAILED(s.device->CreateTexture2D(&td, nullptr, s.shared[i].put())) || !(dxgi = s.shared[i].as<IDXGIResource1>()) ||
        FAILED(dxgi->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE,
                                        wide(shDxTextureName(pid, gen, (unsigned)i)).c_str(), &s.sharedHandle[i]))) {
      s.sharedFailed = true;
      log("could not make shared texture %d (%ux%u)", i, w, h);
      return false;
    }
  }
  s.sharedW = w, s.sharedH = h, s.sharedFormat = cf.copy;
  return true;
}

/* a readback texture for this frame (made again when the size or format changes) */
Readback *nextReadback(State &s, std::array<Readback, kRing> &ring, int &next, uint32_t w, uint32_t h, DXGI_FORMAT format) {
  Readback &r = ring[next];
  if (r.pending || r.mapped) return nullptr;   /* still on its way to the viewer: this present goes without */
  if (!r.tex || r.w != w || r.h != h || r.format != format) {
    r = Readback{};
    D3D11_TEXTURE2D_DESC td{};
    td.Width = w, td.Height = h, td.MipLevels = 1, td.ArraySize = 1, td.Format = format, td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_STAGING, td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(s.device->CreateTexture2D(&td, nullptr, r.tex.put()))) return nullptr;
    r.w = w, r.h = h, r.format = format;
  }
  next = (next + 1) % kRing;
  return &r;
}

/* the readbacks whose copies the card has finished: to the worker; the ones the worker finished: unmapped */
void drain(State &s, std::array<Readback, kRing> &ring, bool depth) {
  Publisher &pub = Publisher::get();
  for (Readback &r : ring) {
    if (r.mapped && r.done && r.done->load(std::memory_order_acquire)) {
      s.immediate->Unmap(r.tex.get(), 0);
      r.mapped = false, r.done.reset();
    }
    if (!r.pending) continue;
    D3D11_MAPPED_SUBRESOURCE m{};
    if (s.immediate->Map(r.tex.get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m) != S_OK) continue;   /* not yet */
    r.pending = false, r.mapped = true;
    if (depth) {
      r.done = pub.depthWrite(r.plan.seq, (const uint8_t *)m.pData, m.RowPitch, s.depthFormat.bytes);
    } else {
      const ColorFormat cf = colorFormat(r.format);
      r.done = pub.hostWrite(r.plan, (const uint8_t *)m.pData, m.RowPitch, r.w, r.h, cf.direct);
    }
  }
}

void releaseState(State &s) {
  for (Readback *ring : {s.depthRing.data(), s.colorRing.data()})
    for (int i = 0; i < kRing; i++)
      if (ring[i].mapped) {
        while (ring[i].done && !ring[i].done->load()) Sleep(1);
        s.immediate->Unmap(ring[i].tex.get(), 0);
      }
  for (HANDLE &h : s.sharedHandle)
    if (h) CloseHandle(h), h = nullptr;
  if (s.fenceHandle) CloseHandle(s.fenceHandle), s.fenceHandle = nullptr;
  s.fx.release();
}

}  // namespace

bool owns(IDXGISwapChain *swap) {
  State *s = g_state;
  return s && s->swap == swap;
}

void attach(IDXGISwapChain *swap, ID3D11Device *device) {
  std::lock_guard<std::mutex> l(g_lock);
  if (g_state && g_state->swap) {
    log("a second D3D11 swapchain while the first is alive: only the first is followed");
    return;
  }
  auto *s = new State;
  s->swap = swap;
  s->device = Com<ID3D11Device>(device, true);
  device->GetImmediateContext(s->immediate.put());
  s->context = s->immediate.get();
  s->device5 = s->device.as<ID3D11Device5>();
  s->context4 = s->immediate.as<ID3D11DeviceContext4>();
  if (Com<IDXGIDevice> dxgiDev = s->device.as<IDXGIDevice>()) {
    Com<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC ad{};
    if (SUCCEEDED(dxgiDev->GetAdapter(adapter.put())) && SUCCEEDED(adapter->GetDesc(&ad))) s->luid = luidOf(ad.AdapterLuid);
  }
  /* the immediate context's methods: every immediate context of d3d11.dll shares them */
  ID3D11DeviceContext *c = s->context;
  keep(g_omSet, swapMethod(c, vt::kOMSetRenderTargets, (void *)&hookOMSet));
  keep(g_omSetUav, swapMethod(c, vt::kOMSetRenderTargetsAndUAVs, (void *)&hookOMSetUav));
  keep(g_draw, swapMethod(c, vt::kDraw, (void *)&hookDraw));
  keep(g_drawIndexed, swapMethod(c, vt::kDrawIndexed, (void *)&hookDrawIndexed));
  keep(g_drawInstanced, swapMethod(c, vt::kDrawInstanced, (void *)&hookDrawInstanced));
  keep(g_drawIndexedInstanced, swapMethod(c, vt::kDrawIndexedInstanced, (void *)&hookDrawIndexedInstanced));
  keep(g_drawAuto, swapMethod(c, vt::kDrawAuto, (void *)&hookDrawAuto));
  keep(g_drawIndexedIndirect, swapMethod(c, vt::kDrawIndexedInstancedIndirect, (void *)&hookDrawIndexedIndirect));
  keep(g_drawInstancedIndirect, swapMethod(c, vt::kDrawInstancedIndirect, (void *)&hookDrawInstancedIndirect));
  keep(g_clearDepth, swapMethod(c, vt::kClearDepthStencilView11, (void *)&hookClearDepth));
  keep(g_omSetDepthState, swapMethod(c, vt::kOMSetDepthStencilState, (void *)&hookOMSetDepthState));
  Publisher::get().device(SH_DX_API_D3D11, s->luid);
  g_state = s;
  const bool swapped = g_omSet && g_omSetUav && g_draw && g_drawIndexed && g_drawInstanced && g_drawIndexedInstanced && g_drawAuto &&
                       g_drawIndexedIndirect && g_drawInstancedIndirect && g_clearDepth && g_omSetDepthState;
  log("D3D11 swapchain followed (adapter %08llx)%s", (unsigned long long)s->luid,
      swapped ? "" : ": some of the context's methods could not be swapped, the depth will not be found");
}

void present(IDXGISwapChain *swap, UINT flags) {
  State *s = g_state;
  if (!s || s->swap != swap) return;
  OwnCalls own;
  const Settings &cfg = settings();
  Com<ID3D11Texture2D> back;
  if (FAILED(swap->GetBuffer(0, __uuidof(ID3D11Texture2D), back.putVoid()))) return;
  D3D11_TEXTURE2D_DESC bd{};
  back->GetDesc(&bd);
  s->tracker.backBuffer(bd.Width, bd.Height);
  /* the depth, if no clear took it: the chosen surface as the frame left it */
  const depthpick::Choice &chosen = s->tracker.choice();
  if (!s->depthFresh && chosen.id && chosen.drawn) {
    const auto it = s->bound.find(chosen.id);
    if (it != s->bound.end()) copyDepth(*s, it->second.get());
  }
  /* the effects routed to the game, on its back buffer, before anything is copied: the viewer sees them too */
  /* until a clear or a depth test has said which way the depth runs, ReShade.fxh's default: reversed */
  if (cfg.effects)
    s->fx.run(s->device.get(), s->immediate.get(), back.get(), s->depthFresh ? s->depthView.get() : nullptr,
              chosen.reversedKnown ? chosen.reversed : true);

  Publisher &pub = Publisher::get();
  drain(*s, s->colorRing, false);
  drain(*s, s->depthRing, true);
  const ColorFormat cf = colorFormat(bd.Format);
  const bool hostOk = cf.hostable && bd.SampleDesc.Count == 1;
  const bool sharedOk = cf.copy != DXGI_FORMAT_UNKNOWN && !s->sharedFailed && s->device5 && s->context4;
  const Publisher::Plan plan = cfg.copies ? pub.present(sharedOk, hostOk) : Publisher::Plan{};
  if (plan.color && plan.path == SH_DX_PATH_SHARED && makeShared(*s, bd.Width, bd.Height, cf)) {
    const int k = pub.claimSlot();
    if (k < 0) {
      pub.skipped();
    } else {
      if (bd.SampleDesc.Count > 1) s->immediate->ResolveSubresource(s->shared[k].get(), 0, back.get(), 0, cf.copy);
      else s->immediate->CopyResource(s->shared[k].get(), back.get());
      s->context4->Signal(s->fence.get(), ++s->fenceValue);
      s->immediate->Flush();   /* the viewer waits for the fence on its card: the copy must be submitted now */
      pub.publishSlot(k, plan, s->fenceValue, bd.Width, bd.Height, cf.srgb ? SH_DX_SLOT_SRGB : 0u);
    }
  } else if (plan.color && plan.path == SH_DX_PATH_HOST && pub.hostLayout(bd.Width, bd.Height)) {
    if (Readback *r = nextReadback(*s, s->colorRing, s->colorNext, bd.Width, bd.Height, cf.copy)) {
      s->immediate->CopyResource(r->tex.get(), back.get());
      r->plan = plan, r->pending = true;
    }
  }
  if (plan.depth && s->depthFresh && s->depthCopy &&
      pub.depthLayout(s->depthW, s->depthH, s->depthFormat.vk, s->depthFormat.slotBytes)) {
    if (Readback *r = nextReadback(*s, s->depthRing, s->depthNext, s->depthW, s->depthH, s->depthFormat.family)) {
      s->immediate->CopyResource(r->tex.get(), s->depthCopy.get());
      r->plan = plan, r->pending = true;
    }
  }
  /* what the tracker saw, now and then: the first thing to read when a game's depth is not found */
  if (++s->presents == s->nextReport) {
    const depthpick::Choice &c = s->tracker.choice();
    log("depth tracker after %llu presents: %llu depth bindings, %llu draws, %llu depth clears, %zu surfaces; pick %ux%u format %d score %.0f%s%s "
        "(back buffer %ux%u, format %u)",
        (unsigned long long)s->presents, (unsigned long long)s->depthBinds, (unsigned long long)s->draws, (unsigned long long)s->depthClears,
        s->tracker.surfaces(), c.width, c.height, (int)c.format, c.score, c.id ? "" : " (none)", c.reversed ? ", reversed Z" : "", bd.Width,
        bd.Height, (unsigned)bd.Format);
    /* which of the context's methods still lead here: d3d11.dll may write its own back into its vtable */
    void **table = *(void ***)s->context;
    const struct {
      const char *name;
      int index;
      void *hook;
    } slots[] = {{"OMSetRenderTargets", vt::kOMSetRenderTargets, (void *)&hookOMSet},
                 {"OMSetRenderTargetsAndUnorderedAccessViews", vt::kOMSetRenderTargetsAndUAVs, (void *)&hookOMSetUav},
                 {"Draw", vt::kDraw, (void *)&hookDraw},
                 {"DrawIndexed", vt::kDrawIndexed, (void *)&hookDrawIndexed},
                 {"DrawInstanced", vt::kDrawInstanced, (void *)&hookDrawInstanced},
                 {"DrawIndexedInstanced", vt::kDrawIndexedInstanced, (void *)&hookDrawIndexedInstanced},
                 {"ClearDepthStencilView", vt::kClearDepthStencilView11, (void *)&hookClearDepth},
                 {"OMSetDepthStencilState", vt::kOMSetDepthStencilState, (void *)&hookOMSetDepthState}};
    std::string lost;
    for (const auto &sl : slots)
      if (table[sl.index] != sl.hook) lost += std::string(lost.empty() ? "" : ", ") + sl.name;
    if (!lost.empty()) log("the context's vtable %p no longer leads to the hook for: %s", (void *)table, lost.c_str());
    s->nextReport = s->nextReport < 3600 ? s->nextReport * 5 : s->nextReport + 36000;
  }
  /* bindings seen but never a draw: the draws go around the hook, so each binding of a depth surface counts as one draw (its
     size still tells the scene from the shadow maps) */
  if (!s->bindingsAsDraws && s->presents == 120 && s->depthBinds > 0 && s->draws == 0) {
    s->bindingsAsDraws = true;
    log("depth: the game's draws do not reach the hook; its depth bindings are counted instead");
  }
  /* the pick for the next frame */
  s->tracker.present();
  s->bound.clear();
  s->depthFresh = false;
  (void)flags;
}

void resize(IDXGISwapChain *swap) {
  State *s = g_state;
  if (!s || s->swap != swap) return;
  OwnCalls own;
  s->fx.release();   /* its textures are the back buffer's size; nothing of ours holds the back buffers themselves */
}

void released(IDXGISwapChain *swap) {
  std::lock_guard<std::mutex> l(g_lock);
  State *s = g_state;
  if (!s || s->swap != swap) return;
  OwnCalls own;
  g_state = nullptr;
  releaseState(*s);
  delete s;
  log("D3D11 swapchain released");
}

}  // namespace d3d11
}  // namespace dxhook
