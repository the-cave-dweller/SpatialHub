/* d3d9_hook.cpp — the DirectX hook's D3D9 backend (hooks.h), for D3D9 and D3D9Ex games, 32-bit and 64-bit.

   The entry. IDirect3D9::CreateDevice and IDirect3D9Ex::CreateDeviceEx are swapped in the vtables of Direct3DCreate9's and
   Direct3DCreate9Ex's objects (every object of a class shares its vtable, so objects of our own are enough; the proxy
   d3d9.dll hands over the game's own). A new device gets its methods swapped, once per vtable, with the originals kept per
   vtable (an Ex device may not share a plain one's).

   The depth. D3D9 cannot copy or read a depth-stencil surface, but a texture in the INTZ format can be both the depth
   buffer and a shader's input. So, as ReShade does, the game's depth-stencil surfaces become INTZ textures where the card
   takes them and they are not multisampled: CreateDepthStencilSurface(Ex) hands out an INTZ texture's top level, and the
   automatic depth-stencil of the presentation parameters is left out of the device and replaced by one of ours (bound,
   with D3DRS_ZENABLE on as the game expects of an automatic one), again after each Reset. A multisampled depth stays as
   it is and is not readable (logged). SetDepthStencilSurface, the four draws (while D3DRS_ZENABLE is on), Clear and
   D3DRS_ZFUNC feed capa/depth_pick.h's tracker, as the D3D11 backend's context methods do. The chosen surface is copied by
   a draw into an R32F render target of ours (the effects' DEPTH texture and the viewer's depth): before the clear that
   ends the frame's heaviest segment, or at the present.

   The present (Present, PresentEx and the implicit swapchain's Present). The game's state is saved (d3d9_kit.h), the
   effects routed to the game run (fx_runtime_d3d9.cpp), the state goes back; then the frame and the depth go to the viewer
   through host memory. D3D9 has no shared fence, so there is no SHARED path; and nothing here waits for the card: the
   back buffer (and the depth copy) is copied by the card into a render target of a ring (StretchRect, which resolves a
   multisampled one); when an event query says that copy is done, GetRenderTargetData moves it into a SYSTEMMEM surface;
   when a second event says that is done too, the surface is locked with D3DLOCK_DONOTWAIT and handed to the publisher's
   worker, and unlocked once the worker has copied it.

   The device's references. Our objects hold references on the game's device, so the game's last Release would never
   reach zero: each of our entries counts what it adds and drops (RefWatch), and a Release that leaves only ours means
   the game let go; then we let go too and the device goes. A Reset needs all of D3DPOOL_DEFAULT released: ours go
   before it and come back after.

   Written from scratch for SpatialHub. Windows only. */
#include "d3d9_kit.h"
#include "fx_runtime_d3d9.h"
#include "hooks.h"
#include "publisher.h"

#include "../../../capa/depth_pick.h"

#include <array>
#include <atomic>
#include <chrono>
#include <initializer_list>
#include <mutex>
#include <unordered_map>

namespace dxhook {
namespace d3d9 {
namespace {

using namespace d3d9kit;

const GUID kIidD3D9Ex = {0x02177241, 0x69fc, 0x400c, {0x8f, 0xf1, 0x93, 0xa4, 0x4d, 0xf6, 0x86, 0x1d}};
const GUID kIidDevice9Ex = {0xb18b10ce, 0x2649, 0x405a, {0x87, 0x0f, 0x95, 0xf7, 0x77, 0xd4, 0x31, 0x3a}};

constexpr int kRing = 4;   /* readbacks in flight: copied, read back, mapped, being written by the worker */
constexpr DWORD kPresentDoNotFlip = 0x00000004;   /* D3DPRESENT_DONOTFLIP (D3D9Ex): no frame is shown */

/* ---- the originals, per vtable ---- */
constexpr int kMethods = 134;   /* IDirect3DDevice9Ex's last is 133 */

class Tables {
public:
  struct Table {
    void **vtable = nullptr;
    void *fn[kMethods] = {};
  };
  const Table &of(const void *object) const {
    void **vt = *(void ***)object;
    const int n = count_.load(std::memory_order_acquire);
    for (int i = 0; i < n; i++)
      if (t_[i].vtable == vt) return t_[i];
    return t_[0];
  }
  /* `object`'s vtable methods swapped for the hooks, each once: the original goes into the table before its slot is
     swapped, so a call that reaches a hook at once finds it. False if some slot could not be swapped */
  bool adopt(void *object, std::initializer_list<std::pair<int, void *>> hooks) {
    std::lock_guard<std::mutex> l(lock_);
    void **vt = *(void ***)object;
    int n = count_.load(std::memory_order_relaxed);
    Table *t = nullptr;
    for (int i = 0; i < n; i++)
      if (t_[i].vtable == vt) t = &t_[i];
    if (!t) {
      if (n == kTables) {
        log("D3D9: more than %d vtables of one interface: this one is left alone", kTables);
        return false;
      }
      t = &t_[n];
      t->vtable = vt;
      count_.store(n + 1, std::memory_order_release);
    }
    bool all = true;
    for (const auto &[index, hook] : hooks) {
      if (t->fn[index]) {
        /* swapped before; put back if something wrote the slot over since (the original stays the one kept) */
        if (vt[index] != hook && vt[index] != t->fn[index]) log("D3D9: a vtable slot (%d) was changed by %s: left as it is", index, moduleOf(vt[index]).c_str());
        else if (vt[index] != hook && !swapMethod(object, index, hook)) all = false;
        continue;
      }
      if (vt[index] == hook) {      /* ours already, from somewhere we do not know: calling it would loop */
        all = false;
        continue;
      }
      t->fn[index] = vt[index];
      if (!swapMethod(object, index, hook)) all = false, t->fn[index] = nullptr;
    }
    return all;
  }

private:
  static constexpr int kTables = 4;
  Table t_[kTables];
  std::atomic<int> count_{0};
  std::mutex lock_;
};
Tables g_d3d, g_dev, g_swap;

template <class F>
inline F orig(const Tables &t, const void *object, int index) {
  return (F)t.of(object).fn[index];
}

using CreateDeviceFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3D9 *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *, IDirect3DDevice9 **);
using CreateDeviceExFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3D9Ex *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *, D3DDISPLAYMODEEX *,
                                                     IDirect3DDevice9Ex **);
using ReleaseFn = ULONG(STDMETHODCALLTYPE *)(IUnknown *);
using ResetFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3DDevice9 *, D3DPRESENT_PARAMETERS *);
using ResetExFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3DDevice9Ex *, D3DPRESENT_PARAMETERS *, D3DDISPLAYMODEEX *);
using PresentFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3DDevice9 *, const RECT *, const RECT *, HWND, const RGNDATA *);
using PresentExFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3DDevice9Ex *, const RECT *, const RECT *, HWND, const RGNDATA *, DWORD);
using SwapPresentFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3DSwapChain9 *, const RECT *, const RECT *, HWND, const RGNDATA *, DWORD);
using CreateDepthFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3DDevice9 *, UINT, UINT, D3DFORMAT, D3DMULTISAMPLE_TYPE, DWORD, BOOL, IDirect3DSurface9 **,
                                                  HANDLE *);
using CreateDepthExFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3DDevice9Ex *, UINT, UINT, D3DFORMAT, D3DMULTISAMPLE_TYPE, DWORD, BOOL,
                                                    IDirect3DSurface9 **, HANDLE *, DWORD);
using SetDepthFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3DDevice9 *, IDirect3DSurface9 *);
using SceneFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3DDevice9 *);
using ClearFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3DDevice9 *, DWORD, const D3DRECT *, DWORD, D3DCOLOR, float, DWORD);
using SetRenderStateFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3DDevice9 *, D3DRENDERSTATETYPE, DWORD);
using DrawFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, UINT, UINT);
using DrawIndexedFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
using DrawUpFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, UINT, const void *, UINT);
using DrawIndexedUpFn = HRESULT(STDMETHODCALLTYPE *)(IDirect3DDevice9 *, D3DPRIMITIVETYPE, UINT, UINT, UINT, const void *, D3DFORMAT, const void *,
                                                    UINT);
using Create9Fn = IDirect3D9 *(WINAPI *)(UINT);
using Create9ExFn = HRESULT(WINAPI *)(UINT, IDirect3D9Ex **);

/* the system's d3d9.dll (not a proxy named like it in the game's folder): for the adapter's LUID */
HMODULE systemD3D9() {
  static HMODULE m = [] {
    wchar_t dir[MAX_PATH];
    const UINT n = GetSystemDirectoryW(dir, MAX_PATH);
    return n && n < MAX_PATH ? LoadLibraryW((std::wstring(dir, n) + L"\\d3d9.dll").c_str()) : nullptr;
  }();
  return m;
}

uint64_t adapterLuid(UINT adapter) {
  HMODULE m = systemD3D9();
  auto create = m ? (Create9ExFn)(void *)GetProcAddress(m, "Direct3DCreate9Ex") : nullptr;
  Com<IDirect3D9Ex> d3d;
  LUID l{};
  if (!create || FAILED(create(D3D_SDK_VERSION, d3d.put())) || FAILED(d3d->GetAdapterLUID(adapter, &l))) return 0;
  return luidOf(l);
}

uint64_t vertsOf(D3DPRIMITIVETYPE t, UINT prims) {
  switch (t) {
    case D3DPT_POINTLIST: return prims;
    case D3DPT_LINELIST: return (uint64_t)prims * 2;
    case D3DPT_LINESTRIP: return (uint64_t)prims + 1;
    case D3DPT_TRIANGLESTRIP:
    case D3DPT_TRIANGLEFAN: return (uint64_t)prims + 2;
    default: return (uint64_t)prims * 3;
  }
}

depthpick::Format pickFormat(D3DFORMAT f) {
  switch (f) {
    case D3DFMT_D16:
    case D3DFMT_D16_LOCKABLE:
    case D3DFMT_D15S1: return depthpick::Format::D16;
    case D3DFMT_D32:
    case D3DFMT_D32F_LOCKABLE:
    case D3DFMT_D32_LOCKABLE: return depthpick::Format::D32;
    default:
      if (f == kDf16) return depthpick::Format::D16;
      return depthpick::Format::D24S8;   /* D24S8, D24X8, D24FS8, INTZ, DF24 */
  }
}

/* a readback: copied by the card into `gpu`, read into `sys`, mapped, written out by the worker */
struct Readback {
  enum Stage { Free, Copied, Requested, Mapped };
  Com<IDirect3DSurface9> gpu, sys;
  Com<IDirect3DQuery9> copied, read;
  uint32_t w = 0, h = 0;
  D3DFORMAT format = D3DFMT_UNKNOWN;
  Stage stage = Free;
  Publisher::Plan plan;
  Worker::Done done;
};

/* what the device was made with, and what we changed of it */
struct Creation {
  D3DPRESENT_PARAMETERS pp{};   /* what goes to the runtime */
  DWORD flags = 0;
  bool gameAuto = false;        /* the game asked for an automatic depth-stencil */
  bool replaceAuto = false;     /* and it is ours, an INTZ texture */
  bool changed = false;
};

struct State {
  IDirect3DDevice9 *device = nullptr;          /* not held: its Release tells us when the game is done */
  IDirect3DSwapChain9 *implicitSwap = nullptr; /* not held */
  bool isEx = false;
  UINT adapter = 0;
  D3DDEVTYPE type = D3DDEVTYPE_HAL;
  uint64_t luid = 0;
  DWORD maxTargets = 1;
  bool intzOk = false, r32fOk = false;
  int64_t ownRefs = 0;                         /* references our objects hold on the device */
  depthpick::Tracker tracker;
  /* the depth surfaces bound this frame, held until the present (the game's: released outside RefWatch) */
  std::unordered_map<uint64_t, Com<IDirect3DSurface9>> bound;
  uint64_t boundId = 0;
  IDirect3DSurface9 *boundSurface = nullptr;
  bool zEnable = false;
  DWORD zFunc = D3DCMP_LESSEQUAL;
  int inScene = 0;
  /* the automatic depth-stencil, when it is ours */
  bool replaceAuto = false;
  Com<IDirect3DTexture9> autoDepth;
  Com<IDirect3DSurface9> autoSurface;
  uint64_t replaced = 0;
  bool loggedMultisampled = false, loggedUnreadable = false;
  /* ours */
  Com<IDirect3DStateBlock9> stateBlock;
  VertexIds ids;
  Com<IDirect3DVertexShader9> copyVs;
  Com<IDirect3DPixelShader9> copyDepthPs;
  bool copyShadersFailed = false;
  Com<IDirect3DTexture9> depthCopy;
  Com<IDirect3DSurface9> depthCopySurface;
  uint32_t depthW = 0, depthH = 0;
  bool depthFresh = false;
  std::array<Readback, kRing> colorRing, depthRing;
  int colorNext = 0, depthNext = 0;
  FxRuntimeD3D9 fx;
  /* what the tracker was fed, for the log */
  uint64_t presents = 0, depthBinds = 0, draws = 0, depthClears = 0, nextReport = 120;
  /* what the copies for the viewer cost the game's thread, logged every 600 presents that copy (as the effects' cost) */
  struct CopyCost {
    double present = 0.0, read = 0.0, lock = 0.0, copy = 0.0;
    uint32_t presents = 0, reads = 0, locks = 0, waits = 0;
  } cost;
  /* what the hook costs the game's thread a frame: its present work, the state saved and put back, the depth copies at a
     clear; logged every 600 presents */
  struct HookCost {
    double present = 0.0, state = 0.0, clearCopies = 0.0;
    uint32_t presents = 0, clearCopyCount = 0;
  } hookCost;
};

double msSince(std::chrono::steady_clock::time_point t) {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
}

std::mutex g_lock;
State *g_state = nullptr;   /* the device that presents; one at a time */

/* the game's device, and not one of our own calls */
inline State *tracked(const void *device) {
  State *s = g_state;
  return s && device == (const void *)s->device && !OwnCalls::active() ? s : nullptr;
}

/* the device's reference count; its Release reaches our hook, which lets it through while OwnCalls is active */
ULONG refsOf(IDirect3DDevice9 *d) {
  d->AddRef();
  return d->Release();
}
/* what an entry of ours added to or took from the device's references */
struct RefWatch {
  explicit RefWatch(State &st) : s(st), before(refsOf(st.device)) {}
  ~RefWatch() { s.ownRefs += (int64_t)refsOf(s.device) - (int64_t)before; }
  RefWatch(const RefWatch &) = delete;
  RefWatch &operator=(const RefWatch &) = delete;
  State &s;
  ULONG before;
};

D3DFORMAT adapterFormat(IDirect3D9 *d3d, UINT adapter, const D3DPRESENT_PARAMETERS &pp) {
  if (!pp.Windowed && pp.BackBufferFormat != D3DFMT_UNKNOWN) return pp.BackBufferFormat == D3DFMT_A8R8G8B8 ? D3DFMT_X8R8G8B8 : pp.BackBufferFormat;
  D3DDISPLAYMODE mode{};
  return SUCCEEDED(d3d->GetAdapterDisplayMode(adapter, &mode)) && mode.Format != D3DFMT_UNKNOWN ? mode.Format : D3DFMT_X8R8G8B8;
}

bool intzSupported(IDirect3D9 *d3d, UINT adapter, D3DDEVTYPE type, D3DFORMAT adapterFmt) {
  return d3d->CheckDeviceFormat(adapter, type, adapterFmt, D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_TEXTURE, kIntz) == D3D_OK;
}

/* the parameters a device is made (or reset) with: no pure device (our state block and Get calls need a normal one), and
   the automatic depth-stencil ours as an INTZ texture where the card takes one */
Creation prepare(IDirect3D9 *d3d, UINT adapter, D3DDEVTYPE type, DWORD flags, const D3DPRESENT_PARAMETERS &game) {
  Creation c;
  c.pp = game;
  c.flags = flags & ~(DWORD)D3DCREATE_PUREDEVICE;
  c.changed = c.flags != flags;
  c.gameAuto = game.EnableAutoDepthStencil != FALSE;
  if (c.gameAuto && game.MultiSampleType == D3DMULTISAMPLE_NONE && intzSupported(d3d, adapter, type, adapterFormat(d3d, adapter, game))) {
    c.pp.EnableAutoDepthStencil = FALSE;
    c.pp.Flags &= ~(DWORD)D3DPRESENTFLAG_DISCARD_DEPTHSTENCIL;
    c.replaceAuto = c.changed = true;
  } else if (c.gameAuto && game.MultiSampleType != D3DMULTISAMPLE_NONE) {
    log("D3D9: the automatic depth-stencil is multisampled (%d samples): left as it is, its depth cannot be read", (int)game.MultiSampleType);
  }
  return c;
}

/* what the runtime filled in of the parameters goes back to the game's copy (the rest stays as the game wrote it) */
void copyBack(const Creation &c, D3DPRESENT_PARAMETERS &game) {
  game.BackBufferWidth = c.pp.BackBufferWidth, game.BackBufferHeight = c.pp.BackBufferHeight;
  game.BackBufferFormat = c.pp.BackBufferFormat, game.BackBufferCount = c.pp.BackBufferCount;
}

/* a depth surface bound: described to the tracker and held for the frame */
void bindDepth(State &s, IDirect3DSurface9 *surface) {
  s.boundSurface = surface;
  if (!surface) {
    s.boundId = 0;
    s.tracker.bind(0);
    return;
  }
  s.depthBinds++;
  const uint64_t id = (uint64_t)(uintptr_t)surface;
  s.boundId = id;
  if (!s.bound.count(id)) {
    D3DSURFACE_DESC d{};
    surface->GetDesc(&d);
    depthpick::Surface surf;
    surf.id = id, surf.width = d.Width, surf.height = d.Height;
    surf.samples = d.MultiSampleType == D3DMULTISAMPLE_NONE ? 1u : std::max<uint32_t>(2u, (uint32_t)d.MultiSampleType);
    surf.format = pickFormat(d.Format);
    s.tracker.describe(surf);
    s.bound.emplace(id, Com<IDirect3DSurface9>(surface, true));
  }
  s.tracker.bind(id);
  if (s.zEnable && (s.zFunc == D3DCMP_GREATER || s.zFunc == D3DCMP_GREATEREQUAL)) s.tracker.depthTest(true);
  else if (s.zEnable && (s.zFunc == D3DCMP_LESS || s.zFunc == D3DCMP_LESSEQUAL)) s.tracker.depthTest(false);
}

/* ---- our objects ---- */
bool ensureStateBlock(State &s) {
  return s.stateBlock || SUCCEEDED(s.device->CreateStateBlock(D3DSBT_ALL, s.stateBlock.put()));
}

bool ensureCopyShaders(State &s) {
  if (s.copyVs && s.copyDepthPs) return true;
  if (s.copyShadersFailed) return false;
  std::string err;
  Com<ID3DBlob> vs = compileHlsl(kFullscreenVs, "main", "vs_3_0", "spatialhub-copy-vs", err);
  Com<ID3DBlob> ps = vs ? compileHlsl(kCopyDepthPs, "main", "ps_3_0", "spatialhub-copy-depth", err) : Com<ID3DBlob>();
  if (!vs || !ps || FAILED(s.device->CreateVertexShader((const DWORD *)vs->GetBufferPointer(), s.copyVs.put())) ||
      FAILED(s.device->CreatePixelShader((const DWORD *)ps->GetBufferPointer(), s.copyDepthPs.put()))) {
    s.copyShadersFailed = true;
    log("D3D9: the depth copy's shaders could not be made (%s): no depth", err.c_str());
    return false;
  }
  return true;
}

/* the R32F target the chosen depth is drawn into (made again when its size changes) */
bool ensureDepthCopy(State &s, uint32_t w, uint32_t h) {
  if (s.depthCopy && s.depthW == w && s.depthH == h) return true;
  s.depthCopy.reset(), s.depthCopySurface.reset();
  if (!s.r32fOk) return false;
  if (FAILED(s.device->CreateTexture(w, h, 1, D3DUSAGE_RENDERTARGET, D3DFMT_R32F, D3DPOOL_DEFAULT, s.depthCopy.put(), nullptr)) ||
      FAILED(s.depthCopy->GetSurfaceLevel(0, s.depthCopySurface.put()))) {
    s.depthCopy.reset(), s.depthCopySurface.reset();
    log("D3D9: could not make the depth copy (%ux%u)", w, h);
    return false;
  }
  s.depthW = w, s.depthH = h;
  log("depth: %ux%u", w, h);
  return true;
}

/* The chosen depth surface into our R32F copy, by a draw. The caller has saved the game's state, opened a scene and set
   the base states (d3d9_kit.h) */
void drawDepthCopy(State &s, IDirect3DSurface9 *surface) {
  D3DSURFACE_DESC d{};
  surface->GetDesc(&d);
  Com<IDirect3DTexture9> tex;
  if (d.MultiSampleType != D3DMULTISAMPLE_NONE || !readableDepth(d.Format) ||
      FAILED(surface->GetContainer(kIidTexture9, tex.putVoid()))) {
    if (!s.loggedUnreadable)
      log("depth: the chosen surface cannot be read (%ux%u, format %08x, %d samples): it is not one the hook made INTZ", d.Width, d.Height,
          (unsigned)d.Format, (int)d.MultiSampleType);
    s.loggedUnreadable = true;
    return;
  }
  if (!ensureCopyShaders(s) || !ensureDepthCopy(s, d.Width, d.Height) || !s.ids.ensure(s.device, 3)) return;
  IDirect3DDevice9 *dev = s.device;
  dev->SetRenderTarget(0, s.depthCopySurface.get());
  for (DWORD i = 1; i < s.maxTargets; i++) dev->SetRenderTarget(i, nullptr);
  dev->SetDepthStencilSurface(nullptr);   /* the surface is read: it cannot stay bound as the depth */
  const D3DVIEWPORT9 vp{0, 0, d.Width, d.Height, 0.0f, 1.0f};
  dev->SetViewport(&vp);
  s.ids.bind(dev);
  dev->SetVertexShader(s.copyVs.get());
  dev->SetPixelShader(s.copyDepthPs.get());
  texelSize(dev, d.Width, d.Height);
  dev->SetTexture(0, tex.get());
  pointSampler(dev, 0);
  dev->DrawPrimitive(D3DPT_TRIANGLELIST, 0, 1);
  dev->SetTexture(0, nullptr);
  s.depthFresh = true;
}

/* the depth now, in the middle of the frame (at a clear): with the game's state saved and put back */
void copyDepthNow(State &s, IDirect3DSurface9 *surface) {
  const auto t = std::chrono::steady_clock::now();
  struct Timed {
    State &s;
    std::chrono::steady_clock::time_point t;
    ~Timed() { s.hookCost.clearCopies += msSince(t), s.hookCost.clearCopyCount++; }
  } timed{s, t};
  OwnCalls own;
  RefWatch w(s);
  if (!ensureStateBlock(s)) return;
  SavedState saved;
  saved.save(s.device, s.stateBlock.get(), s.maxTargets);
  const bool began = s.inScene == 0 && SUCCEEDED(s.device->BeginScene());
  baseStates(s.device);
  drawDepthCopy(s, surface);
  if (began) s.device->EndScene();
  saved.restore(s.device, s.stateBlock.get());
}

/* ---- the readbacks ---- */
/* a free readback of this size and format, its objects made (again) if needed; null when none is free */
Readback *freeReadback(State &s, std::array<Readback, kRing> &ring, int &next, uint32_t w, uint32_t h, D3DFORMAT format) {
  for (int tries = 0; tries < kRing; tries++) {
    Readback &r = ring[next];
    next = (next + 1) % kRing;
    if (r.stage != Readback::Free) continue;
    if (!r.gpu || r.w != w || r.h != h || r.format != format) {
      r = Readback{};
      if (FAILED(s.device->CreateRenderTarget(w, h, format, D3DMULTISAMPLE_NONE, 0, FALSE, r.gpu.put(), nullptr)) ||
          FAILED(s.device->CreateOffscreenPlainSurface(w, h, format, D3DPOOL_SYSTEMMEM, r.sys.put(), nullptr)) ||
          FAILED(s.device->CreateQuery(D3DQUERYTYPE_EVENT, r.copied.put())) || FAILED(s.device->CreateQuery(D3DQUERYTYPE_EVENT, r.read.put()))) {
        r = Readback{};
        return nullptr;
      }
      r.w = w, r.h = h, r.format = format;
    }
    return &r;
  }
  return nullptr;
}

/* each readback one step on, never waiting: unmapped when the worker is done; mapped when its read is done; read when its
   copy is done */
void drain(State &s, std::array<Readback, kRing> &ring, bool depth) {
  Publisher &pub = Publisher::get();
  for (Readback &r : ring) {
    if (r.stage == Readback::Mapped && r.done && r.done->load(std::memory_order_acquire)) {
      r.sys->UnlockRect();
      r.stage = Readback::Free, r.done.reset();
    }
    if (r.stage == Readback::Requested && r.read->GetData(nullptr, 0, 0) == S_OK) {
      D3DLOCKED_RECT lr{};
      const auto t = std::chrono::steady_clock::now();
      const HRESULT locked = r.sys->LockRect(&lr, nullptr, D3DLOCK_READONLY | D3DLOCK_DONOTWAIT);
      s.cost.lock += msSince(t), s.cost.locks++;
      if (locked == D3DERR_WASSTILLDRAWING) s.cost.waits++;
      if (locked == D3D_OK) {
        r.stage = Readback::Mapped;
        if (depth) r.done = pub.depthWrite(r.plan.seq, (const uint8_t *)lr.pBits, (uint32_t)lr.Pitch, 4);
        else r.done = pub.hostWrite(r.plan, (const uint8_t *)lr.pBits, (uint32_t)lr.Pitch, r.w, r.h, SH_DIRECT_BGRA8);
      }
    }
    if (r.stage == Readback::Copied && r.copied->GetData(nullptr, 0, 0) == S_OK) {
      const auto t = std::chrono::steady_clock::now();
      const HRESULT got = s.device->GetRenderTargetData(r.gpu.get(), r.sys.get());
      s.cost.read += msSince(t), s.cost.reads++;
      if (SUCCEEDED(got)) {
        r.read->Issue(D3DISSUE_END);
        r.stage = Readback::Requested;
      } else {
        r.stage = Readback::Free;
      }
    }
  }
}

/* `src` into a free readback of the ring by the card, for the viewer */
void startReadback(State &s, std::array<Readback, kRing> &ring, int &next, IDirect3DSurface9 *src, uint32_t w, uint32_t h, D3DFORMAT format,
                   const Publisher::Plan &plan) {
  Readback *r = freeReadback(s, ring, next, w, h, format);
  if (!r) return;   /* all in flight: this present goes without */
  const auto t = std::chrono::steady_clock::now();
  const HRESULT copied = s.device->StretchRect(src, nullptr, r->gpu.get(), nullptr, D3DTEXF_NONE);
  s.cost.copy += msSince(t);
  if (FAILED(copied)) {
    static bool logged = false;
    if (!logged) log("D3D9: the card would not copy a %ux%u surface of format %u for the viewer (StretchRect)", w, h, (unsigned)format);
    logged = true;
    return;
  }
  r->copied->Issue(D3DISSUE_END);
  r->plan = plan, r->stage = Readback::Copied;
}

void releaseRing(std::array<Readback, kRing> &ring) {
  for (Readback &r : ring) {
    if (r.stage == Readback::Mapped) {
      while (r.done && !r.done->load(std::memory_order_acquire)) Sleep(1);
      r.sys->UnlockRect();
    }
    r = Readback{};
  }
}

/* everything of ours in D3DPOOL_DEFAULT (and the queries and the state block), before a Reset or when the device goes */
void releaseDefault(State &s) {
  s.fx.release();
  releaseRing(s.colorRing);
  releaseRing(s.depthRing);
  s.depthCopy.reset(), s.depthCopySurface.reset(), s.depthW = s.depthH = 0, s.depthFresh = false;
  s.stateBlock.reset();
  s.ids.releaseDefault();
  if (s.autoSurface) {
    Com<IDirect3DSurface9> current;
    s.device->GetDepthStencilSurface(current.put());
    if (current.get() == s.autoSurface.get()) s.device->SetDepthStencilSurface(nullptr);
  }
  s.autoSurface.reset(), s.autoDepth.reset();
}

/* the automatic depth-stencil as ours, an INTZ texture of the back buffer's size, bound with depth tests on as the game
   expects of an automatic one (inside a RefWatch: the texture is ours) */
void afterCreation(State &s, const Creation &c) {
  s.replaceAuto = c.replaceAuto;
  if (c.replaceAuto) {
    const UINT w = std::max<UINT>(1, c.pp.BackBufferWidth), h = std::max<UINT>(1, c.pp.BackBufferHeight);
    if (SUCCEEDED(s.device->CreateTexture(w, h, 1, D3DUSAGE_DEPTHSTENCIL, kIntz, D3DPOOL_DEFAULT, s.autoDepth.put(), nullptr)) &&
        SUCCEEDED(s.autoDepth->GetSurfaceLevel(0, s.autoSurface.put()))) {
      s.device->SetDepthStencilSurface(s.autoSurface.get());
      s.device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
      log("depth: the automatic depth-stencil (%ux%u) is an INTZ texture of ours", w, h);
    } else {
      s.autoDepth.reset(), s.autoSurface.reset();
      log("depth: could not make the INTZ automatic depth-stencil (%ux%u): the game has none", w, h);
    }
  }
  s.zEnable = c.gameAuto;
  s.zFunc = D3DCMP_LESSEQUAL;
  s.tracker = depthpick::Tracker{};
}

/* the depth bound now, to the tracker as the game's binding (outside a RefWatch: `bound` holds it as the game's) */
void bindCurrentDepth(State &s) {
  Com<IDirect3DSurface9> ds;
  if (SUCCEEDED(s.device->GetDepthStencilSurface(ds.put())) && ds) bindDepth(s, ds.get());
}

void detach(State *s, bool deviceAlive);

/* ---- the device's methods ---- */
ULONG STDMETHODCALLTYPE hookRelease(IUnknown *object) {
  const auto fn = orig<ReleaseFn>(g_dev, object, 2);
  State *s = g_state;
  if (OwnCalls::active() || !s || (void *)object != (void *)s->device) return fn(object);
  const ULONG left = fn(object);
  if (left == 0) {
    /* gone with our objects still on it: they cannot be released any more (not expected: they hold references) */
    log("D3D9: the device went while our objects were on it");
    detach(s, false);
  } else if ((int64_t)left == s->ownRefs) {
    /* only ours are left: the game let go of the device */
    detach(s, true);
    return 0;
  }
  return left;
}

void beforePresent(State &s, IDirect3DSwapChain9 *swap);

HRESULT STDMETHODCALLTYPE hookPresent(IDirect3DDevice9 *d, const RECT *src, const RECT *dst, HWND wnd, const RGNDATA *dirty) {
  const auto fn = orig<PresentFn>(g_dev, d, vt::kPresent9);
  if (State *s = tracked(d)) beforePresent(*s, nullptr);
  OwnCalls own;   /* the runtime's own calls inside its present are not the game's */
  return fn(d, src, dst, wnd, dirty);
}
HRESULT STDMETHODCALLTYPE hookPresentEx(IDirect3DDevice9Ex *d, const RECT *src, const RECT *dst, HWND wnd, const RGNDATA *dirty, DWORD flags) {
  const auto fn = orig<PresentExFn>(g_dev, d, vt::kPresentEx9);
  if (State *s = tracked(d); s && !(flags & kPresentDoNotFlip)) beforePresent(*s, nullptr);
  OwnCalls own;
  return fn(d, src, dst, wnd, dirty, flags);
}
HRESULT STDMETHODCALLTYPE hookSwapPresent(IDirect3DSwapChain9 *swap, const RECT *src, const RECT *dst, HWND wnd, const RGNDATA *dirty, DWORD flags) {
  const auto fn = orig<SwapPresentFn>(g_swap, swap, vt::kSwapPresent9);
  State *s = g_state;
  if (s && !OwnCalls::active() && swap == s->implicitSwap && !(flags & kPresentDoNotFlip)) beforePresent(*s, swap);
  OwnCalls own;
  return fn(swap, src, dst, wnd, dirty, flags);
}

HRESULT resetCommon(IDirect3DDevice9 *d, D3DPRESENT_PARAMETERS *pp, D3DDISPLAYMODEEX *mode, bool ex) {
  State *s = tracked(d);
  auto call = [&](D3DPRESENT_PARAMETERS *p) {
    OwnCalls own;
    return ex ? orig<ResetExFn>(g_dev, d, vt::kResetEx9)((IDirect3DDevice9Ex *)d, p, mode) : orig<ResetFn>(g_dev, d, vt::kReset9)(d, p);
  };
  if (!s || !pp) return call(pp);
  s->bound.clear(), s->boundSurface = nullptr, s->boundId = 0;   /* the game's surfaces: they must all go before a Reset */
  Creation c;
  {
    OwnCalls own;
    RefWatch w(*s);
    releaseDefault(*s);
    Com<IDirect3D9> d3d;
    D3DDEVICE_CREATION_PARAMETERS cp{};
    d->GetDirect3D(d3d.put());
    d->GetCreationParameters(&cp);
    c = d3d ? prepare(d3d.get(), cp.AdapterOrdinal, cp.DeviceType, cp.BehaviorFlags, *pp) : Creation{*pp, cp.BehaviorFlags};
    c.flags = cp.BehaviorFlags;
  }
  HRESULT hr = call(&c.pp);
  if (FAILED(hr) && c.replaceAuto) {
    log("D3D9: Reset with our depth-stencil failed (%08lx): again as the game asked", (unsigned long)hr);
    c = Creation{*pp, c.flags, pp->EnableAutoDepthStencil != FALSE};
    hr = call(pp);
  } else {
    copyBack(c, *pp);
  }
  if (SUCCEEDED(hr)) {
    OwnCalls own;
    {
      RefWatch w(*s);
      afterCreation(*s, c);
    }
    bindCurrentDepth(*s);
    log("D3D9 device reset: %ux%u", c.pp.BackBufferWidth, c.pp.BackBufferHeight);
  }
  return hr;
}
HRESULT STDMETHODCALLTYPE hookReset(IDirect3DDevice9 *d, D3DPRESENT_PARAMETERS *pp) { return resetCommon(d, pp, nullptr, false); }
HRESULT STDMETHODCALLTYPE hookResetEx(IDirect3DDevice9Ex *d, D3DPRESENT_PARAMETERS *pp, D3DDISPLAYMODEEX *mode) { return resetCommon(d, pp, mode, true); }

/* a depth-stencil surface the game makes: an INTZ texture's top level where it can be one */
bool makeIntz(State &s, UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE ms, HANDLE *shared, IDirect3DSurface9 **out) {
  if (ms != D3DMULTISAMPLE_NONE) {
    if (replaceableDepth(f) && !s.loggedMultisampled)
      log("depth: a multisampled depth surface (%ux%u, %d samples) is left as it is: its depth cannot be read", w, h, (int)ms);
    s.loggedMultisampled = true;
    return false;
  }
  if (!s.intzOk || shared || !replaceableDepth(f)) return false;
  OwnCalls own;
  Com<IDirect3DTexture9> tex;
  if (FAILED(s.device->CreateTexture(w, h, 1, D3DUSAGE_DEPTHSTENCIL, kIntz, D3DPOOL_DEFAULT, tex.put(), nullptr)) ||
      FAILED(tex->GetSurfaceLevel(0, out)))
    return false;
  if (++s.replaced <= 8) log("depth: the game's depth surface %ux%u (format %u) is an INTZ texture", w, h, (unsigned)f);
  return true;
}
HRESULT STDMETHODCALLTYPE hookCreateDepth(IDirect3DDevice9 *d, UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE ms, DWORD q, BOOL discard,
                                          IDirect3DSurface9 **out, HANDLE *shared) {
  if (State *s = tracked(d); s && out && makeIntz(*s, w, h, f, ms, shared, out)) return D3D_OK;
  return orig<CreateDepthFn>(g_dev, d, vt::kCreateDepthStencilSurface9)(d, w, h, f, ms, q, discard, out, shared);
}
HRESULT STDMETHODCALLTYPE hookCreateDepthEx(IDirect3DDevice9Ex *d, UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE ms, DWORD q, BOOL discard,
                                            IDirect3DSurface9 **out, HANDLE *shared, DWORD usage) {
  if (State *s = tracked(d); s && out && !usage && makeIntz(*s, w, h, f, ms, shared, out)) return D3D_OK;
  return orig<CreateDepthExFn>(g_dev, d, vt::kCreateDepthStencilSurfaceEx9)(d, w, h, f, ms, q, discard, out, shared, usage);
}

HRESULT STDMETHODCALLTYPE hookSetDepth(IDirect3DDevice9 *d, IDirect3DSurface9 *surface) {
  if (State *s = tracked(d)) bindDepth(*s, surface);
  return orig<SetDepthFn>(g_dev, d, vt::kSetDepthStencilSurface9)(d, surface);
}
HRESULT STDMETHODCALLTYPE hookBeginScene(IDirect3DDevice9 *d) {
  const HRESULT hr = orig<SceneFn>(g_dev, d, vt::kBeginScene9)(d);
  if (State *s = tracked(d); s && SUCCEEDED(hr)) s->inScene++;
  return hr;
}
HRESULT STDMETHODCALLTYPE hookEndScene(IDirect3DDevice9 *d) {
  const HRESULT hr = orig<SceneFn>(g_dev, d, vt::kEndScene9)(d);
  if (State *s = tracked(d); s && SUCCEEDED(hr) && s->inScene > 0) s->inScene--;
  return hr;
}
HRESULT STDMETHODCALLTYPE hookClear(IDirect3DDevice9 *d, DWORD count, const D3DRECT *rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil) {
  if (State *s = tracked(d); s && (flags & D3DCLEAR_ZBUFFER) && s->boundId) {
    s->depthClears++;
    /* the heaviest part of the frame ends here: the scene's depth is copied before the clear wipes it */
    const Settings &cfg = settings();
    if (s->tracker.clear(s->boundId, z, true) && s->boundSurface && (cfg.copies || s->fx.wantsDepth())) copyDepthNow(*s, s->boundSurface);
  }
  return orig<ClearFn>(g_dev, d, vt::kClear9)(d, count, rects, flags, color, z, stencil);
}
HRESULT STDMETHODCALLTYPE hookSetRenderState(IDirect3DDevice9 *d, D3DRENDERSTATETYPE state, DWORD value) {
  if (state == D3DRS_ZENABLE || state == D3DRS_ZFUNC) {
    if (State *s = tracked(d)) {
      if (state == D3DRS_ZENABLE) s->zEnable = value != D3DZB_FALSE;
      else s->zFunc = value;
      /* the depth test says which way the game's depth runs (depth_pick.h) */
      if (s->zEnable && s->boundId) {
        if (s->zFunc == D3DCMP_GREATER || s->zFunc == D3DCMP_GREATEREQUAL) s->tracker.depthTest(true);
        else if (s->zFunc == D3DCMP_LESS || s->zFunc == D3DCMP_LESSEQUAL) s->tracker.depthTest(false);
      }
    }
  }
  return orig<SetRenderStateFn>(g_dev, d, vt::kSetRenderState9)(d, state, value);
}
HRESULT STDMETHODCALLTYPE hookDraw(IDirect3DDevice9 *d, D3DPRIMITIVETYPE t, UINT start, UINT prims) {
  if (State *s = tracked(d); s && s->zEnable) s->draws++, s->tracker.draw(vertsOf(t, prims));
  return orig<DrawFn>(g_dev, d, vt::kDrawPrimitive9)(d, t, start, prims);
}
HRESULT STDMETHODCALLTYPE hookDrawIndexed(IDirect3DDevice9 *d, D3DPRIMITIVETYPE t, INT base, UINT minIndex, UINT vertices, UINT start, UINT prims) {
  if (State *s = tracked(d); s && s->zEnable) s->draws++, s->tracker.draw(vertsOf(t, prims));
  return orig<DrawIndexedFn>(g_dev, d, vt::kDrawIndexedPrimitive9)(d, t, base, minIndex, vertices, start, prims);
}
HRESULT STDMETHODCALLTYPE hookDrawUp(IDirect3DDevice9 *d, D3DPRIMITIVETYPE t, UINT prims, const void *data, UINT stride) {
  if (State *s = tracked(d); s && s->zEnable) s->draws++, s->tracker.draw(vertsOf(t, prims));
  return orig<DrawUpFn>(g_dev, d, vt::kDrawPrimitiveUP9)(d, t, prims, data, stride);
}
HRESULT STDMETHODCALLTYPE hookDrawIndexedUp(IDirect3DDevice9 *d, D3DPRIMITIVETYPE t, UINT minIndex, UINT vertices, UINT prims, const void *indices,
                                            D3DFORMAT indexFormat, const void *data, UINT stride) {
  if (State *s = tracked(d); s && s->zEnable) s->draws++, s->tracker.draw(vertsOf(t, prims));
  return orig<DrawIndexedUpFn>(g_dev, d, vt::kDrawIndexedPrimitiveUP9)(d, t, minIndex, vertices, prims, indices, indexFormat, data, stride);
}

/* ---- the present ---- */
void report(State &s, const D3DSURFACE_DESC &bd) {
  const depthpick::Choice &c = s.tracker.choice();
  log("depth tracker after %llu presents: %llu depth bindings, %llu draws, %llu depth clears, %zu surfaces, %llu made INTZ; pick %ux%u format %d "
      "score %.0f%s%s (back buffer %ux%u, format %u)",
      (unsigned long long)s.presents, (unsigned long long)s.depthBinds, (unsigned long long)s.draws, (unsigned long long)s.depthClears,
      s.tracker.surfaces(), (unsigned long long)s.replaced + (s.autoDepth ? 1ull : 0ull), c.width, c.height, (int)c.format, c.score,
      c.id ? "" : " (none)", !c.reversedKnown ? ", Z direction not known yet" : c.reversed ? ", reversed Z" : ", normal Z", bd.Width, bd.Height,
      (unsigned)bd.Format);
  s.nextReport = s.nextReport < 3600 ? s.nextReport * 5 : s.nextReport + 36000;
}

void present(State &s, IDirect3DSwapChain9 *swap) {
  const Settings &cfg = settings();
  const auto presentStart = std::chrono::steady_clock::now();
  struct Timed {
    State &s;
    std::chrono::steady_clock::time_point t;
    ~Timed() {
      State::HookCost &c = s.hookCost;
      c.present += msSince(t), c.presents++;
      if (c.presents >= 600) {
        log("hook: %.3f ms a present on the processor (saving and restoring the game's state %.3f ms); %.2f depth copies at clears a frame, %.3f ms each",
            c.present / c.presents, c.state / c.presents, (double)c.clearCopyCount / c.presents, c.clearCopyCount ? c.clearCopies / c.clearCopyCount : 0.0);
        c = State::HookCost{};
      }
    }
  } timed{s, presentStart};
  OwnCalls own;
  RefWatch w(s);
  Com<IDirect3DSurface9> back;
  if (swap ? FAILED(swap->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, back.put()))
           : FAILED(s.device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, back.put())))
    return;
  {
    D3DSURFACE_DESC bd{};
    back->GetDesc(&bd);
    s.tracker.backBuffer(bd.Width, bd.Height);
    /* the depth, if no clear took it: the chosen surface as the frame left it */
    const depthpick::Choice &chosen = s.tracker.choice();
    IDirect3DSurface9 *chosenSurface = nullptr;
    if (!s.depthFresh && chosen.id && chosen.drawn && (cfg.copies || s.fx.wantsDepth())) {
      const auto it = s.bound.find(chosen.id);
      if (it != s.bound.end()) chosenSurface = it->second.get();
    }
    /* until a clear or a depth test has said which way the depth runs, ReShade.fxh's default: reversed */
    const bool fxReady = cfg.effects && s.fx.ready(s.device, bd, chosen.reversedKnown ? chosen.reversed : true);
    if ((chosenSurface || fxReady) && ensureStateBlock(s)) {
      SavedState saved;
      auto t = std::chrono::steady_clock::now();
      saved.save(s.device, s.stateBlock.get(), s.maxTargets);
      s.hookCost.state += msSince(t);
      const bool began = s.inScene == 0 && SUCCEEDED(s.device->BeginScene());
      baseStates(s.device);
      if (chosenSurface) drawDepthCopy(s, chosenSurface);
      /* the effects routed to the game, on its back buffer, before anything is copied: the viewer sees them too */
      if (fxReady) s.fx.draw(s.device, back.get(), s.depthFresh ? s.depthCopy.get() : nullptr, s.ids);
      if (began) s.device->EndScene();
      t = std::chrono::steady_clock::now();
      saved.restore(s.device, s.stateBlock.get());
      s.hookCost.state += msSince(t);
    }
    /* the frame and the depth for the viewer */
    const auto copyStart = std::chrono::steady_clock::now();
    Publisher &pub = Publisher::get();
    drain(s, s.colorRing, false);
    drain(s, s.depthRing, true);
    const BackFormat bf = backFormat(bd.Format);
    const Publisher::Plan plan = cfg.copies ? pub.present(false, bf.hostable) : Publisher::Plan{};
    if (plan.color && plan.path == SH_DX_PATH_HOST && pub.hostLayout(bd.Width, bd.Height))
      startReadback(s, s.colorRing, s.colorNext, back.get(), bd.Width, bd.Height, bd.Format, plan);
    if (plan.depth && s.depthFresh && s.depthCopySurface && pub.depthLayout(s.depthW, s.depthH, hostslots::kVkD32, 4))
      startReadback(s, s.depthRing, s.depthNext, s.depthCopySurface.get(), s.depthW, s.depthH, D3DFMT_R32F, plan);
    if (plan.color || plan.depth || s.cost.reads) {
      State::CopyCost &c = s.cost;
      c.present += msSince(copyStart), c.presents++;
      if (c.presents >= 600) {
        log("copies for the viewer: %.3f ms a present on the processor (GetRenderTargetData %.3f ms each, %u; LockRect %.3f ms each, %u, %u still "
            "drawing; StretchRect %.3f ms a present)",
            c.present / c.presents, c.reads ? c.read / c.reads : 0.0, c.reads, c.locks ? c.lock / c.locks : 0.0, c.locks, c.waits, c.copy / c.presents);
        c = State::CopyCost{};
      }
    }
    if (++s.presents == s.nextReport) report(s, bd);
  }
}

void beforePresent(State &s, IDirect3DSwapChain9 *swap) {
  present(s, swap);
  /* the pick for the next frame; the game's surfaces held for it go (outside RefWatch: they are the game's) */
  s.tracker.present();
  s.bound.clear();
  s.boundSurface = nullptr, s.boundId = 0;
  s.depthFresh = false;
}

/* ---- a device the game made ---- */
void attach(IDirect3DDevice9 *dev, bool isEx, UINT adapter, D3DDEVTYPE type, IDirect3D9 *d3d, const Creation &c) {
  std::lock_guard<std::mutex> l(g_lock);
  /* an Ex device also from a plain CreateDevice of IDirect3D9Ex (asked before its Release is ours) */
  if (!isEx) {
    Com<IUnknown> ex;
    isEx = SUCCEEDED(dev->QueryInterface(kIidDevice9Ex, ex.putVoid())) && ex;
  }
  /* the device's methods (and an Ex device's own), once per vtable */
  const bool swapped =
      g_dev.adopt(dev, {{2, (void *)&hookRelease},
                        {vt::kReset9, (void *)&hookReset},
                        {vt::kPresent9, (void *)&hookPresent},
                        {vt::kCreateDepthStencilSurface9, (void *)&hookCreateDepth},
                        {vt::kSetDepthStencilSurface9, (void *)&hookSetDepth},
                        {vt::kBeginScene9, (void *)&hookBeginScene},
                        {vt::kEndScene9, (void *)&hookEndScene},
                        {vt::kClear9, (void *)&hookClear},
                        {vt::kSetRenderState9, (void *)&hookSetRenderState},
                        {vt::kDrawPrimitive9, (void *)&hookDraw},
                        {vt::kDrawIndexedPrimitive9, (void *)&hookDrawIndexed},
                        {vt::kDrawPrimitiveUP9, (void *)&hookDrawUp},
                        {vt::kDrawIndexedPrimitiveUP9, (void *)&hookDrawIndexedUp}}) &&
      (!isEx || g_dev.adopt(dev, {{vt::kPresentEx9, (void *)&hookPresentEx},
                                  {vt::kCreateDepthStencilSurfaceEx9, (void *)&hookCreateDepthEx},
                                  {vt::kResetEx9, (void *)&hookResetEx}}));
  Com<IDirect3DSwapChain9> swap;
  if (SUCCEEDED(dev->GetSwapChain(0, swap.put())) && swap) g_swap.adopt(swap.get(), {{vt::kSwapPresent9, (void *)&hookSwapPresent}});
  if (g_state && g_state->device) {
    log("a second D3D9 device while the first is alive: only the first is followed");
    return;
  }
  auto *s = new State;
  s->device = dev, s->implicitSwap = swap.get(), s->isEx = isEx, s->adapter = adapter, s->type = type;
  s->luid = adapterLuid(adapter);
  D3DCAPS9 caps{};
  if (SUCCEEDED(dev->GetDeviceCaps(&caps))) s->maxTargets = std::max<DWORD>(1, caps.NumSimultaneousRTs);
  const D3DFORMAT af = adapterFormat(d3d, adapter, c.pp);
  s->intzOk = intzSupported(d3d, adapter, type, af);
  s->r32fOk = d3d->CheckDeviceFormat(adapter, type, af, D3DUSAGE_RENDERTARGET, D3DRTYPE_TEXTURE, D3DFMT_R32F) == D3D_OK;
  {
    OwnCalls own;
    {
      RefWatch w(*s);
      afterCreation(*s, c);
    }
    bindCurrentDepth(*s);
  }
  Publisher::get().device(SH_DX_API_D3D9, s->luid);
  g_state = s;
  log("D3D9%s device followed (adapter %08llx, %ux%u, %s, back buffer format %u, INTZ %s, R32F target %s)%s", isEx ? "Ex" : "",
      (unsigned long long)s->luid, c.pp.BackBufferWidth, c.pp.BackBufferHeight, c.pp.Windowed ? "windowed" : "fullscreen",
      (unsigned)c.pp.BackBufferFormat, s->intzOk ? "yes" : "no: no depth", s->r32fOk ? "yes" : "no: no depth",
      swapped ? "" : ": some of the device's methods could not be swapped");
}

void detach(State *s, bool deviceAlive) {
  std::lock_guard<std::mutex> l(g_lock);
  if (g_state != s) return;
  g_state = nullptr;
  if (!deviceAlive) return;   /* its objects died with it: State is left as it is */
  OwnCalls own;
  s->bound.clear();
  releaseDefault(*s);
  s->copyVs.reset(), s->copyDepthPs.reset(), s->ids = VertexIds{};
  delete s;   /* the last of our references: the device goes */
  log("D3D9 device released");
}

/* ---- the factory ---- */
HRESULT STDMETHODCALLTYPE hookCreateDevice(IDirect3D9 *d3d, UINT adapter, D3DDEVTYPE type, HWND wnd, DWORD flags, D3DPRESENT_PARAMETERS *pp,
                                           IDirect3DDevice9 **out) {
  const auto fn = orig<CreateDeviceFn>(g_d3d, d3d, vt::kCreateDevice9);
  if (OwnCalls::active() || !pp || !out) return fn(d3d, adapter, type, wnd, flags, pp, out);
  log("D3D9: CreateDevice (adapter %u, behavior %08lx, %ux%u, %s, automatic depth %s format %u, %d samples)", adapter, (unsigned long)flags,
      pp->BackBufferWidth, pp->BackBufferHeight, pp->Windowed ? "windowed" : "fullscreen", pp->EnableAutoDepthStencil ? "on" : "off",
      (unsigned)pp->AutoDepthStencilFormat, (int)pp->MultiSampleType);
  Creation c = prepare(d3d, adapter, type, flags, *pp);
  HRESULT hr;
  {
    OwnCalls own;
    hr = fn(d3d, adapter, type, wnd, c.flags, &c.pp, out);
    if (FAILED(hr) && c.changed) {
      log("D3D9: CreateDevice with our changes failed (%08lx): again as the game asked", (unsigned long)hr);
      c = Creation{*pp, flags, pp->EnableAutoDepthStencil != FALSE};
      hr = fn(d3d, adapter, type, wnd, flags, pp, out);
    } else {
      copyBack(c, *pp);
    }
  }
  if (SUCCEEDED(hr) && *out) {
    if (c.flags != flags) log("D3D9: the device is made without D3DCREATE_PUREDEVICE (the hook saves and restores its state)");
    attach(*out, false, adapter, type, d3d, c);
  }
  return hr;
}
HRESULT STDMETHODCALLTYPE hookCreateDeviceEx(IDirect3D9Ex *d3d, UINT adapter, D3DDEVTYPE type, HWND wnd, DWORD flags, D3DPRESENT_PARAMETERS *pp,
                                             D3DDISPLAYMODEEX *mode, IDirect3DDevice9Ex **out) {
  const auto fn = orig<CreateDeviceExFn>(g_d3d, d3d, vt::kCreateDeviceEx9);
  if (OwnCalls::active() || !pp || !out) return fn(d3d, adapter, type, wnd, flags, pp, mode, out);
  log("D3D9: CreateDeviceEx (adapter %u, behavior %08lx, %ux%u, %s, automatic depth %s format %u, %d samples)", adapter, (unsigned long)flags,
      pp->BackBufferWidth, pp->BackBufferHeight, pp->Windowed ? "windowed" : "fullscreen", pp->EnableAutoDepthStencil ? "on" : "off",
      (unsigned)pp->AutoDepthStencilFormat, (int)pp->MultiSampleType);
  Creation c = prepare(d3d, adapter, type, flags, *pp);
  HRESULT hr;
  {
    OwnCalls own;
    hr = fn(d3d, adapter, type, wnd, c.flags, &c.pp, mode, out);
    if (FAILED(hr) && c.changed) {
      log("D3D9: CreateDeviceEx with our changes failed (%08lx): again as the game asked", (unsigned long)hr);
      c = Creation{*pp, flags, pp->EnableAutoDepthStencil != FALSE};
      hr = fn(d3d, adapter, type, wnd, flags, pp, mode, out);
    } else {
      copyBack(c, *pp);
    }
  }
  if (SUCCEEDED(hr) && *out) attach(*out, true, adapter, type, d3d, c);
  return hr;
}

/* `isEx`: it came from Direct3DCreate9Ex (only an IDirect3D9Ex vtable has CreateDeviceEx's slot) */
bool hookFactory(IUnknown *object, bool isEx) {
  void **vtable = *(void ***)object;
  const bool ok = g_d3d.adopt(object, {{vt::kCreateDevice9, (void *)&hookCreateDevice}}) &&
                  (!isEx || g_d3d.adopt(object, {{vt::kCreateDeviceEx9, (void *)&hookCreateDeviceEx}}));
  static int logged = 0;
  if (logged++ < 4)
    log("D3D9: %s object, vtable %p (%s), CreateDevice %s", isEx ? "IDirect3D9Ex" : "IDirect3D9", (void *)vtable, moduleOf(vtable).c_str(),
        ok ? "swapped" : "could not be swapped");
  return ok;
}

/* the creation functions themselves, in the game's import table: the object the game gets is hooked whatever it is */
using Create9Fn2 = IDirect3D9 *(WINAPI *)(UINT);
Create9Fn2 g_gameCreate9 = nullptr;
Create9ExFn g_gameCreate9Ex = nullptr;
IDirect3D9 *WINAPI hookDirect3DCreate9(UINT sdk) {
  IDirect3D9 *d = g_gameCreate9 ? g_gameCreate9(sdk) : nullptr;
  if (d) hookFactory(d, false);
  return d;
}
HRESULT WINAPI hookDirect3DCreate9Ex(UINT sdk, IDirect3D9Ex **out) {
  const HRESULT hr = g_gameCreate9Ex ? g_gameCreate9Ex(sdk, out) : D3DERR_NOTAVAILABLE;
  if (SUCCEEDED(hr) && out && *out) hookFactory(*out, true);
  return hr;
}

}  // namespace

bool wanted() {
  return GetModuleHandleW(L"d3d9.dll") != nullptr || imports(nullptr, "d3d9.dll") || sizeof(void *) == 4;
}

bool install(IUnknown *given) {
  if (!claimProcess()) return false;
  if (given) {
    Com<IUnknown> ex;
    const bool ok = hookFactory(given, SUCCEEDED(given->QueryInterface(kIidD3D9Ex, ex.putVoid())) && ex);
    static std::atomic<bool> logged{false};
    if (!logged.exchange(true))
      log(ok ? "installed through d3d9.dll (%s-bit, effects in the game: %s, copies to the viewer: %s)"
             : "d3d9.dll: could not swap CreateDevice (%s-bit, effects %s, copies %s)",
          sizeof(void *) == 8 ? "64" : "32", settings().effects ? "yes" : "no", settings().copies ? "yes" : "no");
    return ok;
  }
  /* the d3d9.dll the game itself loads (a proxy or a wrapper in its folder hands out the system's objects or its own) */
  HMODULE m = LoadLibraryW(L"d3d9.dll");
  auto create9 = m ? (Create9Fn)(void *)GetProcAddress(m, "Direct3DCreate9") : nullptr;
  auto create9Ex = m ? (Create9ExFn)(void *)GetProcAddress(m, "Direct3DCreate9Ex") : nullptr;
  bool ok = false;
  {
    OwnCalls own;
    if (create9)
      if (IDirect3D9 *d = create9(D3D_SDK_VERSION)) {
        ok = hookFactory(d, false);
        d->Release();
      }
    IDirect3D9Ex *dx = nullptr;
    if (create9Ex && SUCCEEDED(create9Ex(D3D_SDK_VERSION, &dx)) && dx) {
      ok = hookFactory(dx, true) || ok;
      dx->Release();
    }
  }
  /* and the game's own calls to the creation functions, in case its objects are not of the classes ours are */
  g_gameCreate9 = (Create9Fn2)hookImport(nullptr, "d3d9.dll", "Direct3DCreate9", (void *)&hookDirect3DCreate9);
  g_gameCreate9Ex = (Create9ExFn)hookImport(nullptr, "d3d9.dll", "Direct3DCreate9Ex", (void *)&hookDirect3DCreate9Ex);
  log("D3D9 methods swapped%s%s", g_gameCreate9 ? ", the game's Direct3DCreate9 import" : "", g_gameCreate9Ex ? ", its Direct3DCreate9Ex import" : "");
  if (!ok && !g_gameCreate9 && !g_gameCreate9Ex) log("D3D9: could not swap CreateDevice (no d3d9.dll, or its objects could not be made)");
  return ok || g_gameCreate9 || g_gameCreate9Ex;
}

}  // namespace d3d9
}  // namespace dxhook
