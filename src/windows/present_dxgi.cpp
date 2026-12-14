/* present_dxgi.cpp — the viewer's DXGI flip-model presenter (present_dxgi.h). Windows only.
   The D3D11 device and shared-texture handling follow the WGC source (capture.cpp), the other way round: there D3D11 writes
   and Vulkan reads, here Vulkan writes and D3D11 reads. The swapchain recipe (FLIP_DISCARD, the frame-latency waitable object,
   tearing only where offered) is the one Magpie's presenter uses; the scheduling class is the old Windows port's gpuprio.h. */
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include "present_dxgi.h"

#include <windows.h>

#include <d3d11_4.h>
#include <dxgi1_6.h>
#include <mmsystem.h>

#include <vulkan/vulkan_win32.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif
#ifndef DISPLAYCONFIG_PATH_MODE_IDX_INVALID
#define DISPLAYCONFIG_PATH_MODE_IDX_INVALID 0xffffffffu
#endif

namespace presentdxgi {

using presentpacing::Mode;

/* present_pacing.h spells the window styles by value: they have to be the SDK's */
static_assert(presentpacing::winstyle::kPopup == (uint32_t)WS_POPUP && presentpacing::winstyle::kCaption == (uint32_t)WS_CAPTION &&
                  presentpacing::winstyle::kThickFrame == (uint32_t)WS_THICKFRAME && presentpacing::winstyle::kSysMenu == (uint32_t)WS_SYSMENU &&
                  presentpacing::winstyle::kMinimizeBox == (uint32_t)WS_MINIMIZEBOX && presentpacing::winstyle::kMaximizeBox == (uint32_t)WS_MAXIMIZEBOX,
              "window styles");
static_assert(presentpacing::winstyle::kExTopmost == (uint32_t)WS_EX_TOPMOST && presentpacing::winstyle::kExTransparent == (uint32_t)WS_EX_TRANSPARENT &&
                  presentpacing::winstyle::kExToolWindow == (uint32_t)WS_EX_TOOLWINDOW && presentpacing::winstyle::kExAppWindow == (uint32_t)WS_EX_APPWINDOW &&
                  presentpacing::winstyle::kExLayered == (uint32_t)WS_EX_LAYERED && presentpacing::winstyle::kExNoActivate == (uint32_t)WS_EX_NOACTIVATE &&
                  presentpacing::winstyle::kExWindowEdge == (uint32_t)WS_EX_WINDOWEDGE && presentpacing::winstyle::kExClientEdge == (uint32_t)WS_EX_CLIENTEDGE &&
                  presentpacing::winstyle::kExStaticEdge == (uint32_t)WS_EX_STATICEDGE && presentpacing::winstyle::kExDlgModalFrame == (uint32_t)WS_EX_DLGMODALFRAME,
              "extended window styles");

namespace {

template <class T>
class Com {
public:
  Com() = default;
  Com(const Com &) = delete;
  Com &operator=(const Com &) = delete;
  ~Com() { clear(); }
  T *get() const { return value; }
  T *operator->() const { return value; }
  explicit operator bool() const { return value != nullptr; }
  T **put() {
    clear();
    return &value;
  }
  void **putVoid() { return reinterpret_cast<void **>(put()); }
  void clear() {
    if (value) value->Release();
    value = nullptr;
  }
  void swap(Com &other) { std::swap(value, other.value); }

private:
  T *value = nullptr;
};

template <class T>
HRESULT as(IUnknown *from, Com<T> &to) {
  return from ? from->QueryInterface(__uuidof(T), to.putVoid()) : E_POINTER;
}

int64_t qpcFrequency() {
  static const int64_t f = [] {
    LARGE_INTEGER q;
    QueryPerformanceFrequency(&q);
    return (int64_t)q.QuadPart;
  }();
  return f;
}

int64_t qpcNow() {
  LARGE_INTEGER c;
  QueryPerformanceCounter(&c);
  return (int64_t)c.QuadPart;
}

double qpcSeconds(int64_t ticks) { return (double)ticks / (double)qpcFrequency(); }

/* the presenter's last step, for a crash report (lastStep) */
std::atomic<const char *> g_step{"not started"};
void step(const char *what) { g_step.store(what, std::memory_order_relaxed); }

void say(const char *fmt, ...) {
  char line[768];
  std::memcpy(line, "[dxgi] ", 7);
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(line + 7, sizeof line - 7, fmt, ap);
  va_end(ap);
  std::printf("%s\n", line);
  std::fflush(stdout);
}

bool fail(std::string *err, const char *what, HRESULT hr = S_OK) {
  if (err) {
    char text[320];
    if (hr != S_OK)
      std::snprintf(text, sizeof text, "%s (0x%08lx)", what, (unsigned long)hr);
    else
      std::snprintf(text, sizeof text, "%s", what);
    *err = text;
  }
  return false;
}

std::string utf8(const wchar_t *w) {
  char out[256] = {};
  WideCharToMultiByte(CP_UTF8, 0, w, -1, out, sizeof out - 1, nullptr, nullptr);
  return out;
}

uint64_t packLuid(const LUID &l) { return (uint64_t)l.LowPart | ((uint64_t)(uint32_t)l.HighPart << 32); }

/* the Vulkan functions this file calls, through the caller's vkGetInstanceProcAddr (as capture.cpp) */
struct VkFns {
  PFN_vkGetPhysicalDeviceProperties2 properties2 = nullptr;
  PFN_vkGetPhysicalDeviceMemoryProperties memoryProperties = nullptr;
  PFN_vkCreateImage createImage = nullptr;
  PFN_vkDestroyImage destroyImage = nullptr;
  PFN_vkGetImageMemoryRequirements imageRequirements = nullptr;
  PFN_vkAllocateMemory allocate = nullptr;
  PFN_vkFreeMemory freeMemory = nullptr;
  PFN_vkBindImageMemory bindImage = nullptr;
  PFN_vkCreateImageView createView = nullptr;
  PFN_vkDestroyImageView destroyView = nullptr;
  PFN_vkCreateSemaphore createSemaphore = nullptr;
  PFN_vkDestroySemaphore destroySemaphore = nullptr;
  PFN_vkImportSemaphoreWin32HandleKHR importSemaphore = nullptr;
  PFN_vkGetMemoryWin32HandlePropertiesKHR handleProperties = nullptr;

  bool load(const VulkanSide &vk) {
    if (!vk.instance || !vk.physical || !vk.device || !vk.getInstanceProcAddr) return false;
    const PFN_vkGetInstanceProcAddr gipa = vk.getInstanceProcAddr;
    const auto gdpa = reinterpret_cast<PFN_vkGetDeviceProcAddr>(gipa(vk.instance, "vkGetDeviceProcAddr"));
    if (!gdpa) return false;
#define PRESENT_INSTANCE(field, name) field = reinterpret_cast<decltype(field)>(gipa(vk.instance, name))
#define PRESENT_DEVICE(field, name) field = reinterpret_cast<decltype(field)>(gdpa(vk.device, name))
    PRESENT_INSTANCE(properties2, "vkGetPhysicalDeviceProperties2");
    PRESENT_INSTANCE(memoryProperties, "vkGetPhysicalDeviceMemoryProperties");
    PRESENT_DEVICE(createImage, "vkCreateImage");
    PRESENT_DEVICE(destroyImage, "vkDestroyImage");
    PRESENT_DEVICE(imageRequirements, "vkGetImageMemoryRequirements");
    PRESENT_DEVICE(allocate, "vkAllocateMemory");
    PRESENT_DEVICE(freeMemory, "vkFreeMemory");
    PRESENT_DEVICE(bindImage, "vkBindImageMemory");
    PRESENT_DEVICE(createView, "vkCreateImageView");
    PRESENT_DEVICE(destroyView, "vkDestroyImageView");
    PRESENT_DEVICE(createSemaphore, "vkCreateSemaphore");
    PRESENT_DEVICE(destroySemaphore, "vkDestroySemaphore");
    PRESENT_DEVICE(importSemaphore, "vkImportSemaphoreWin32HandleKHR");
    PRESENT_DEVICE(handleProperties, "vkGetMemoryWin32HandlePropertiesKHR");
#undef PRESENT_INSTANCE
#undef PRESENT_DEVICE
    return properties2 && memoryProperties && createImage && destroyImage && imageRequirements && allocate && freeMemory && bindImage &&
           createView && destroyView && createSemaphore && destroySemaphore && importSemaphore;
  }
};

/* ---- the monitor's exact rate ---- */

bool displayRate(const wchar_t *gdiName, uint32_t *numerator, uint32_t *denominator) {
  for (int attempt = 0; attempt < 3; attempt++) {
    UINT32 np = 0, nm = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm) != ERROR_SUCCESS) return false;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(np);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(nm);
    const LONG r = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, paths.data(), &nm, modes.data(), nullptr);
    if (r == ERROR_INSUFFICIENT_BUFFER) continue;   /* the displays changed between the two calls */
    if (r != ERROR_SUCCESS) return false;
    for (UINT32 i = 0; i < np; i++) {
      const DISPLAYCONFIG_PATH_INFO &p = paths[i];
      DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
      source.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
      source.header.size = sizeof source;
      source.header.adapterId = p.sourceInfo.adapterId;
      source.header.id = p.sourceInfo.id;
      if (DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS || _wcsicmp(source.viewGdiDeviceName, gdiName) != 0) continue;
      /* the signal's own rate (the target mode's vSyncFreq), else the path's */
      const UINT32 mi = p.targetInfo.modeInfoIdx;
      if (mi != DISPLAYCONFIG_PATH_MODE_IDX_INVALID && mi < nm && modes[mi].infoType == DISPLAYCONFIG_MODE_INFO_TYPE_TARGET) {
        const DISPLAYCONFIG_RATIONAL &v = modes[mi].targetMode.targetVideoSignalInfo.vSyncFreq;
        if (v.Numerator && v.Denominator) {
          *numerator = v.Numerator, *denominator = v.Denominator;
          return true;
        }
      }
      if (p.targetInfo.refreshRate.Numerator && p.targetInfo.refreshRate.Denominator) {
        *numerator = p.targetInfo.refreshRate.Numerator, *denominator = p.targetInfo.refreshRate.Denominator;
        return true;
      }
    }
    return false;
  }
  return false;
}

/* the window's monitor's GDI name ("\\.\DISPLAY1") */
std::wstring monitorName(HWND window) {
  MONITORINFOEXW mi{};
  mi.cbSize = sizeof mi;
  const HMONITOR m = window ? MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) : nullptr;
  if (!m || !GetMonitorInfoW(m, &mi)) return std::wstring();
  return mi.szDevice;
}

/* ---- the timer ---- */

struct SleepTimer {
  HANDLE timer = nullptr;
  bool high = false;
  presentpacing::SleepPlan plan;
  SleepTimer() {
    timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    high = timer != nullptr;
    if (!timer) timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);   /* before Windows 10 1803 */
  }
  ~SleepTimer() {
    if (timer) CloseHandle(timer);
  }
};

SleepTimer &sleepTimer() {
  thread_local SleepTimer t;
  return t;
}

}  // namespace

/* ------------------------------------------------------------------------------------------------------------------------ */

struct Presenter::Impl {
  Options opt;
  HWND window = nullptr;

  /* Vulkan's side */
  bool haveVulkan = false;
  VulkanSide vk;
  VkFns fn;
  VkSemaphore renderSemaphore = VK_NULL_HANDLE;
  std::array<VkImage, presentpacing::Ring::kMost> images{};
  std::array<VkDeviceMemory, presentpacing::Ring::kMost> memory{};
  std::array<VkImageView, presentpacing::Ring::kMost> views{};

  /* D3D11's */
  Com<IDXGIFactory2> factory;
  Com<ID3D11Device> device;
  Com<ID3D11Device5> device5;
  Com<ID3D11DeviceContext> context;
  Com<ID3D11DeviceContext4> context4;
  Com<ID3D11Fence> renderFence, copyFence;
  HANDLE copyEvent = nullptr;
  Com<IDXGISwapChain1> swapchain;
  HANDLE waitable = nullptr;
  UINT swapchainFlags = 0;
  const char *swapEffect = "";
  Com<ID3D11Texture2D> backBuffer;   /* buffer 0: for D3D11 always the current back buffer of a flip-model swapchain */
  std::array<Com<ID3D11Texture2D>, presentpacing::Ring::kMost> ringTex;
  std::array<Com<ID3D11RenderTargetView>, presentpacing::Ring::kMost> ringTargets;   /* without Vulkan: clearSlot */
  uint32_t ringCount = 0, width = 0, height = 0;
  presentpacing::Ring ring;
  presentpacing::Ledger ledger;
  presentpacing::RefreshClock clock;
  std::string adapterName;
  bool tearingSupport = false, swapchainTearing = false;
  bool lostNow = false, styled = false, layeredNow = false, clickNow = false, timerPeriod = false, saidStall = false;
  double modeHz = 0.0;
  uint32_t saidWidth = 0, saidHeight = 0;

  /* the statistics */
  int64_t lastPoll = 0;
  int failures = 0, disjointRun = 0;
  bool statWorked = false, statBroken = false;

  /* the copy's time on the card */
  struct Timing {
    Com<ID3D11Query> disjoint, begin, end;
    bool pending = false;
  };
  std::array<Timing, 4> timing;
  uint32_t timingNext = 0;
  bool timingOff = false;

  /* the last report's window */
  struct Window {
    int64_t since = 0;
    long presents = 0, mailbox = 0, tearing = 0, occluded = 0, turnTimeouts = 0, stalls = 0, disjoints = 0;
    double turnMax = 0.0, copySum = 0.0, copyMax = 0.0;
    long copyN = 0;
    uint64_t shown = 0, refreshes = 0;
  } w;

  /* ---- the device ---- */

  bool makeDevice(std::string *err) {
    uint64_t luid = 0;
    bool byLuid = false;
    if (haveVulkan) {
      VkPhysicalDeviceIDProperties id{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
      VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
      p2.pNext = &id;
      fn.properties2(vk.physical, &p2);
      if (id.deviceLUIDValid) {
        LUID l;
        std::memcpy(&l, id.deviceLUID, sizeof l);
        luid = packLuid(l), byLuid = true;
      }
    }
    step("the DXGI factory");
    Com<IDXGIFactory1> dxgi;
    HRESULT hr = CreateDXGIFactory1(__uuidof(IDXGIFactory1), dxgi.putVoid());
    if (FAILED(hr)) return fail(err, "no DXGI factory", hr);
    /* the Vulkan device's card; without Vulkan, the card of the window's monitor */
    const HMONITOR monitor = window ? MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) : nullptr;
    step("the adapters");
    Com<IDXGIAdapter1> chosen;
    for (UINT a = 0; !chosen; ++a) {
      Com<IDXGIAdapter1> adapter;
      if (dxgi->EnumAdapters1(a, adapter.put()) != S_OK) break;
      DXGI_ADAPTER_DESC1 desc{};
      adapter->GetDesc1(&desc);
      if (byLuid) {
        if (packLuid(desc.AdapterLuid) == luid) chosen.swap(adapter);
        continue;
      }
      for (UINT i = 0; monitor; ++i) {
        Com<IDXGIOutput> output;
        if (adapter->EnumOutputs(i, output.put()) != S_OK) break;
        DXGI_OUTPUT_DESC od{};
        if (SUCCEEDED(output->GetDesc(&od)) && od.Monitor == monitor) {
          chosen.swap(adapter);
          break;
        }
      }
    }
    if (byLuid && !chosen) return fail(err, "no DXGI adapter has the Vulkan device's LUID");
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_DRIVER_TYPE type = chosen ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE;
    step("D3D11CreateDevice");
    hr = D3D11CreateDevice(chosen.get(), type, nullptr, flags, levels, 2, D3D11_SDK_VERSION, device.put(), nullptr, context.put());
    if (FAILED(hr)) hr = D3D11CreateDevice(chosen.get(), type, nullptr, flags, levels + 1, 1, D3D11_SDK_VERSION, device.put(), nullptr, context.put());
    if (FAILED(hr) && !chosen && opt.warp) {
      type = D3D_DRIVER_TYPE_WARP;
      hr = D3D11CreateDevice(nullptr, type, nullptr, flags, levels + 1, 1, D3D11_SDK_VERSION, device.put(), nullptr, context.put());
    }
    if (FAILED(hr)) return fail(err, "could not make the D3D11 device", hr);
    step("the device's interfaces");
    if (FAILED(as(device.get(), device5)) || FAILED(as(context.get(), context4)))
      return fail(err, "the D3D11 device has no shared fences (needs Windows 10 1703)", E_NOINTERFACE);
    Com<IDXGIDevice> dxgiDevice;
    Com<IDXGIAdapter> actual;
    DXGI_ADAPTER_DESC ad{};
    if (FAILED(hr = as(device.get(), dxgiDevice)) || FAILED(hr = dxgiDevice->GetAdapter(actual.put())))
      return fail(err, "the D3D11 device has no DXGI adapter", hr);
    actual->GetDesc(&ad);
    adapterName = utf8(ad.Description);
    if (FAILED(hr = actual->GetParent(__uuidof(IDXGIFactory2), factory.putVoid()))) return fail(err, "no DXGI 1.2 factory", hr);
    /* the presenter's copy and present ahead of other work of this process on the card (the class covers the process) */
    step("SetGPUThreadPriority");
    const HRESULT prio = dxgiDevice->SetGPUThreadPriority(7);
    step("tearing support");
    Com<IDXGIFactory5> f5;
    BOOL tearing = FALSE;
    tearingSupport = SUCCEEDED(as(factory.get(), f5)) &&
                     SUCCEEDED(f5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tearing, sizeof tearing)) && tearing;
    say("D3D11 device on %s%s%s; GPU thread priority 7 %s; tearing %s", adapterName.c_str(),
        byLuid ? " (the Vulkan device's card)" : "", type == D3D_DRIVER_TYPE_WARP ? " (WARP, no card)" : "",
        SUCCEEDED(prio) ? "given" : "refused", tearingSupport ? "offered" : "not offered");
    return true;
  }

  bool makeFences(std::string *err) {
    step("the fences");
    HRESULT hr = device5->CreateFence(0, D3D11_FENCE_FLAG_SHARED, __uuidof(ID3D11Fence), renderFence.putVoid());
    if (FAILED(hr)) return fail(err, "could not make the shared fence", hr);
    hr = device5->CreateFence(0, D3D11_FENCE_FLAG_NONE, __uuidof(ID3D11Fence), copyFence.putVoid());
    if (FAILED(hr)) return fail(err, "could not make the copy fence", hr);
    if (!copyEvent) copyEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!copyEvent) return fail(err, "could not make the copy fence's event", HRESULT_FROM_WIN32(GetLastError()));
    ring.restart();
    if (!haveVulkan) return true;
    step("the fence's import");
    HANDLE shared = nullptr;
    if (FAILED(hr = renderFence->CreateSharedHandle(nullptr, GENERIC_ALL, nullptr, &shared))) return fail(err, "could not share the fence", hr);
    VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
    type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE, type.initialValue = 0;
    VkSemaphoreCreateInfo sc{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    sc.pNext = &type;
    VkResult r = fn.createSemaphore(vk.device, &sc, nullptr, &renderSemaphore);
    if (r == VK_SUCCESS) {
      /* a D3D11 fence's NT handle is imported as the D3D12 fence type (they are one kind) */
      VkImportSemaphoreWin32HandleInfoKHR is{VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_WIN32_HANDLE_INFO_KHR};
      is.semaphore = renderSemaphore, is.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_D3D12_FENCE_BIT, is.handle = shared;
      r = fn.importSemaphore(vk.device, &is);
    }
    CloseHandle(shared);   /* the import keeps its own reference (an NT handle is not taken over) */
    if (r != VK_SUCCESS) {
      if (renderSemaphore) fn.destroySemaphore(vk.device, renderSemaphore, nullptr);
      renderSemaphore = VK_NULL_HANDLE;
      char text[96];
      std::snprintf(text, sizeof text, "Vulkan could not import the shared fence (VkResult %d)", (int)r);
      return fail(err, text);
    }
    return true;
  }

  /* ---- the window ---- */

  void applyStyle(bool layered, bool clickThrough) {
    const presentpacing::WindowStyle now{(uint32_t)GetWindowLongPtrW(window, GWL_STYLE), (uint32_t)GetWindowLongPtrW(window, GWL_EXSTYLE)};
    const presentpacing::WindowStyle s = presentpacing::overlayStyle(now, layered, clickThrough);
    SetWindowLongPtrW(window, GWL_STYLE, (LONG_PTR)s.style);
    SetWindowLongPtrW(window, GWL_EXSTYLE, (LONG_PTR)s.exStyle);
    layeredNow = (s.exStyle & WS_EX_LAYERED) != 0, clickNow = clickThrough;
    if (layeredNow) SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA);   /* opaque: only "not covering" is wanted */
    SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
  }

  void styleWindow() {
    if (!window) return;
    step("the window's style");
    /* out of captures (WGC, Desktop Duplication): the viewer's own picture must not come back in */
    if (!SetWindowDisplayAffinity(window, WDA_EXCLUDEFROMCAPTURE)) SetWindowDisplayAffinity(window, WDA_MONITOR);
    if (!opt.overlay || styled) return;
    styled = true;
    applyStyle(opt.layered, opt.clickThrough);
    MONITORINFO mi{};
    mi.cbSize = sizeof mi;
    if (GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &mi))
      SetWindowPos(window, HWND_TOPMOST, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                   mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    say("the window covers %s: borderless, topmost, %s%s, kept out of captures", utf8(monitorName(window).c_str()).c_str(),
        layeredNow ? "layered (what is under it keeps painting)" : "opaque, not layered", clickNow ? ", click-through" : "");
  }

  /* ---- the swapchain and the ring ---- */

  void releaseSwapchain() {
    backBuffer.clear();
    if (waitable) CloseHandle(waitable);
    waitable = nullptr;
    swapchain.clear();
    if (context) context->ClearState(), context->Flush();
  }

  bool makeSwapchain(uint32_t w, uint32_t h, std::string *err) {
    step("the swapchain");
    backBuffer.clear();
    HRESULT hr = S_OK;
    if (swapchain) {
      hr = swapchain->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, swapchainFlags);
      if (FAILED(hr) && device->GetDeviceRemovedReason() != S_OK) {
        lostNow = true;
        return fail(err, "IDXGISwapChain::ResizeBuffers (the device was removed)", hr);
      }
      if (FAILED(hr)) {   /* refused for another reason: a new swapchain at the new size */
        say("ResizeBuffers failed (0x%08lx): the swapchain is made again", (unsigned long)hr);
        releaseSwapchain();
      }
    }
    if (!swapchain && window) {
      DXGI_SWAP_CHAIN_DESC1 sd{};
      sd.Width = w, sd.Height = h, sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM, sd.SampleDesc.Count = 1;
      sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
      sd.BufferCount = std::max(2u, std::min(3u, opt.buffers));
      sd.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
      swapchainTearing = opt.tearing && tearingSupport;
      sd.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT | (swapchainTearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0);
      struct Try {
        DXGI_SWAP_EFFECT effect;
        DXGI_SCALING scaling;
        const char *name;
      };
      /* 1:1 with the panel's pixels first; FLIP_DISCARD is Windows 10's */
      static const Try tries[] = {{DXGI_SWAP_EFFECT_FLIP_DISCARD, DXGI_SCALING_NONE, "flip discard"},
                                  {DXGI_SWAP_EFFECT_FLIP_DISCARD, DXGI_SCALING_STRETCH, "flip discard, stretched"},
                                  {DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, DXGI_SCALING_NONE, "flip sequential"},
                                  {DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL, DXGI_SCALING_STRETCH, "flip sequential, stretched"}};
      for (int pass = 0; pass < 2 && !swapchain; pass++) {
        for (const Try &t : tries) {
          sd.SwapEffect = t.effect, sd.Scaling = t.scaling;
          hr = factory->CreateSwapChainForHwnd(device.get(), window, &sd, nullptr, nullptr, swapchain.put());
          if (SUCCEEDED(hr)) {
            swapEffect = t.name;
            break;
          }
        }
        /* the open question of the design: a layered window may be refused a flip swapchain. Then it is made opaque */
        if (!swapchain && pass == 0 && layeredNow) {
          say("the swapchain was refused on the layered window (0x%08lx): the window is made opaque and tried again", (unsigned long)hr);
          applyStyle(false, false);
        } else {
          break;
        }
      }
      if (!swapchain) return fail(err, "IDXGIFactory2::CreateSwapChainForHwnd", hr);
      swapchainFlags = sd.Flags;
      step("the waitable object");
      Com<IDXGISwapChain2> sc2;
      if (SUCCEEDED(as(swapchain.get(), sc2))) {
        sc2->SetMaximumFrameLatency(1);
        waitable = sc2->GetFrameLatencyWaitableObject();
      }
      factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
      say("swapchain: %s, %u buffers, B8G8R8A8, %s, maximum latency 1 frame%s", swapEffect, sd.BufferCount,
          waitable ? "frame-latency waitable object" : "no waitable object (DXGI 1.3 missing)", swapchainTearing ? ", tearing allowed (flat only)" : "");
    }
    step("the back buffer");
    if (swapchain) {
      if (FAILED(hr = swapchain->GetBuffer(0, __uuidof(ID3D11Texture2D), backBuffer.putVoid()))) return fail(err, "the swapchain's back buffer", hr);
    } else {
      /* no window (the check without a desktop): an ordinary texture stands in for the back buffer, and nothing is shown */
      D3D11_TEXTURE2D_DESC td{};
      td.Width = w, td.Height = h, td.MipLevels = 1, td.ArraySize = 1, td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
      td.SampleDesc.Count = 1, td.Usage = D3D11_USAGE_DEFAULT, td.BindFlags = D3D11_BIND_RENDER_TARGET;
      if (FAILED(hr = device->CreateTexture2D(&td, nullptr, backBuffer.put()))) return fail(err, "the stand-in back buffer", hr);
    }
    ledger.restart();
    clock.reset();
    /* the statistics' verdict was about the swapchain that went (or was resized): this one is asked afresh */
    statWorked = statBroken = false;
    failures = disjointRun = 0;
    return true;
  }

  uint32_t memoryType(uint32_t bits) const {
    VkPhysicalDeviceMemoryProperties mp{};
    fn.memoryProperties(vk.physical, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
      if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) return i;
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
      if (bits & (1u << i)) return i;
    return UINT32_MAX;
  }

  bool importImage(uint32_t i, HANDLE handle, std::string *err) {
    const VkExternalMemoryHandleTypeFlagBits type = VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT;
    VkExternalMemoryImageCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};
    ext.handleTypes = type;
    VkImageCreateInfo ic{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ic.pNext = &ext;
    ic.imageType = VK_IMAGE_TYPE_2D, ic.format = VK_FORMAT_B8G8R8A8_UNORM, ic.extent = {width, height, 1};
    ic.mipLevels = 1, ic.arrayLayers = 1, ic.samples = VK_SAMPLE_COUNT_1_BIT, ic.tiling = VK_IMAGE_TILING_OPTIMAL;
    /* what VkWeave does with a swapchain image: drawn into, copied into (the effects view), copied from */
    ic.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    ic.sharingMode = VK_SHARING_MODE_EXCLUSIVE, ic.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkResult r = fn.createImage(vk.device, &ic, nullptr, &images[i]);
    if (r == VK_SUCCESS) {
      VkMemoryRequirements req{};
      fn.imageRequirements(vk.device, images[i], &req);
      uint32_t bits = req.memoryTypeBits;
      if (fn.handleProperties) {
        VkMemoryWin32HandlePropertiesKHR hp{VK_STRUCTURE_TYPE_MEMORY_WIN32_HANDLE_PROPERTIES_KHR};
        if (fn.handleProperties(vk.device, type, handle, &hp) == VK_SUCCESS && (bits & hp.memoryTypeBits)) bits &= hp.memoryTypeBits;
      }
      VkImportMemoryWin32HandleInfoKHR imp{VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR};
      imp.handleType = type, imp.handle = handle;
      VkMemoryDedicatedAllocateInfo ded{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
      ded.pNext = &imp, ded.image = images[i];
      VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
      ai.pNext = &ded, ai.allocationSize = req.size, ai.memoryTypeIndex = memoryType(bits);
      r = ai.memoryTypeIndex == UINT32_MAX ? VK_ERROR_FEATURE_NOT_PRESENT : fn.allocate(vk.device, &ai, nullptr, &memory[i]);
      if (r == VK_SUCCESS) r = fn.bindImage(vk.device, images[i], memory[i], 0);
    }
    if (r == VK_SUCCESS) {
      VkImageViewCreateInfo vc{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
      vc.image = images[i], vc.viewType = VK_IMAGE_VIEW_TYPE_2D, vc.format = VK_FORMAT_B8G8R8A8_UNORM;
      vc.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      r = fn.createView(vk.device, &vc, nullptr, &views[i]);
    }
    if (r != VK_SUCCESS) {
      char text[96];
      std::snprintf(text, sizeof text, "Vulkan could not import shared texture %u (VkResult %d)", i, (int)r);
      return fail(err, text);
    }
    return true;
  }

  bool makeTextures(uint32_t w, uint32_t h, std::string *err) {
    step("the ring's textures");
    width = w, height = h;
    ringCount = std::max(2u, std::min(presentpacing::Ring::kMost, opt.ring));
    for (uint32_t i = 0; i < ringCount; i++) {
      D3D11_TEXTURE2D_DESC td{};
      td.Width = w, td.Height = h, td.MipLevels = 1, td.ArraySize = 1, td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
      td.SampleDesc.Count = 1, td.Usage = D3D11_USAGE_DEFAULT;
      td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
      td.MiscFlags = D3D11_RESOURCE_MISC_SHARED | D3D11_RESOURCE_MISC_SHARED_NTHANDLE;
      HRESULT hr = device->CreateTexture2D(&td, nullptr, ringTex[i].put());
      if (FAILED(hr)) return fail(err, "could not make the shared textures", hr);
      if (!haveVulkan) {
        if (FAILED(hr = device->CreateRenderTargetView(ringTex[i].get(), nullptr, ringTargets[i].put()))) return fail(err, "a ring texture's target", hr);
        continue;
      }
      Com<IDXGIResource1> res;
      HANDLE handle = nullptr;
      if (FAILED(hr = as(ringTex[i].get(), res)) ||
          FAILED(hr = res->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, nullptr, &handle)))
        return fail(err, "could not share the ring's textures", hr);
      const bool imported = importImage(i, handle, err);
      CloseHandle(handle);
      if (!imported) return false;
    }
    return true;
  }

  /* until D3D11's copy fence reaches `value`, `ms` at most. A fence of a removed device reads as reached */
  bool waitCopies(uint64_t value, DWORD ms) {
    if (!value || !copyFence) return true;
    const int64_t f = qpcFrequency(), end = qpcNow() + (int64_t)ms * f / 1000;
    while (copyFence->GetCompletedValue() < value) {
      const int64_t left = end - qpcNow();
      if (left <= 0) return false;
      if (FAILED(copyFence->SetEventOnCompletion(value, copyEvent))) return false;
      WaitForSingleObject(copyEvent, (DWORD)std::max<int64_t>(1, left * 1000 / f));
    }
    return true;
  }

  bool removed() const { return device && device->GetDeviceRemovedReason() != S_OK; }

  /* `wait`: false when the device was removed (its copies will never finish, and its fence means nothing) */
  void dropRing(bool wait = true) {
    step("dropping the ring");
    if (wait && !waitCopies(ring.lastCopy(), 500)) say("D3D11 had not finished copying the ring after 500 ms: the textures go anyway");
    /* waited for (or given up on) once: a second dropRing (closeDevice after a resize's) does not wait on the same values */
    ring.reset(ring.count());
    for (uint32_t i = 0; i < presentpacing::Ring::kMost; i++) {
      if (haveVulkan) {
        if (views[i]) fn.destroyView(vk.device, views[i], nullptr);
        if (images[i]) fn.destroyImage(vk.device, images[i], nullptr);
        if (memory[i]) fn.freeMemory(vk.device, memory[i], nullptr);
      }
      views[i] = VK_NULL_HANDLE, images[i] = VK_NULL_HANDLE, memory[i] = VK_NULL_HANDLE;
      ringTargets[i].clear();
      ringTex[i].clear();
    }
    backBuffer.clear();
    if (context) context->ClearState(), context->Flush();
    ringCount = width = height = 0;
  }

  void dropVulkanSemaphore() {
    if (haveVulkan && renderSemaphore) fn.destroySemaphore(vk.device, renderSemaphore, nullptr);
    renderSemaphore = VK_NULL_HANDLE;
  }

  /* all of D3D11 (a lost device, or the end); Vulkan's images and semaphore with it */
  void closeDevice() {
    step("closing the device");
    dropRing(!removed());
    dropVulkanSemaphore();
    releaseSwapchain();
    for (Timing &t : timing) t.disjoint.clear(), t.begin.clear(), t.end.clear(), t.pending = false;
    timingOff = false;
    renderFence.clear(), copyFence.clear();
    context4.clear(), device5.clear();
    context.clear(), device.clear(), factory.clear();
    statWorked = statBroken = false, failures = disjointRun = 0;
  }

  /* ---- the statistics ---- */

  int64_t periodQpc() const {
    const double hz = modeHz > 1.0 ? modeHz : clock.hz();
    return hz > 1.0 ? (int64_t)std::llround((double)qpcFrequency() / hz) : 0;
  }

  void poll(bool force) {
    if (!swapchain) return;
    const int64_t now = qpcNow();
    if (!force && now - lastPoll < qpcFrequency() / 4000) return;   /* a quarter of a millisecond */
    lastPoll = now;
    step("GetFrameStatistics");
    DXGI_FRAME_STATISTICS st{};
    const HRESULT hr = swapchain->GetFrameStatistics(&st);
    if (SUCCEEDED(hr)) {
      failures = disjointRun = 0;
      const presentpacing::Stats s{st.PresentCount, st.PresentRefreshCount, st.SyncRefreshCount, (int64_t)st.SyncQPCTime.QuadPart};
      if (ledger.observe(s, periodQpc())) {
        clock.sample(st.SyncRefreshCount, (int64_t)st.SyncQPCTime.QuadPart, qpcFrequency());
        if (!statWorked) statWorked = true, say("frame statistics answer: just in time and Mailbox's lock learn the refresh from them");
      }
      return;
    }
    const bool disjoint = hr == DXGI_ERROR_FRAME_STATISTICS_DISJOINT;
    if (disjoint) ledger.disjoint(now), clock.reset(), w.disjoints++;
    /* never an answer, or only "disjoint" for long: as on Linux without present_wait, the pace goes back to plain FIFO */
    if (!statBroken && (disjoint ? ++disjointRun >= 256 : ++failures >= 16)) {
      statBroken = true;
      say("frame statistics give nothing here (0x%08lx): just in time and Mailbox's lock cannot learn the refresh and go back to plain FIFO",
          (unsigned long)hr);
    }
  }

  /* ---- the copy's time on the card ---- */

  int beginTiming() {
    if (timingOff) return -1;
    Timing &t = timing[timingNext];
    if (t.pending) return -1;   /* its answer has not come back: this copy goes untimed */
    if (!t.disjoint) {
      const D3D11_QUERY_DESC q{D3D11_QUERY_TIMESTAMP_DISJOINT, 0}, s{D3D11_QUERY_TIMESTAMP, 0};
      if (FAILED(device->CreateQuery(&q, t.disjoint.put())) || FAILED(device->CreateQuery(&s, t.begin.put())) ||
          FAILED(device->CreateQuery(&s, t.end.put()))) {
        timingOff = true;
        return -1;
      }
    }
    context->Begin(t.disjoint.get());
    context->End(t.begin.get());
    return (int)timingNext;
  }
  void endTiming(int i) {
    if (i < 0) return;
    Timing &t = timing[(uint32_t)i];
    context->End(t.end.get());
    context->End(t.disjoint.get());
    t.pending = true;
    timingNext = (timingNext + 1) % (uint32_t)timing.size();
  }
  void collectTimings() {
    for (Timing &t : timing) {
      if (!t.pending) continue;
      D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj{};
      UINT64 b = 0, e = 0;
      if (context->GetData(t.disjoint.get(), &dj, sizeof dj, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
          context->GetData(t.begin.get(), &b, sizeof b, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK ||
          context->GetData(t.end.get(), &e, sizeof e, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK)
        continue;
      t.pending = false;
      if (dj.Disjoint || !dj.Frequency || e < b) continue;
      const double ms = (double)(e - b) * 1000.0 / (double)dj.Frequency;
      w.copySum += ms, w.copyMax = std::max(w.copyMax, ms), w.copyN++;
    }
  }

  /* ---- the report ---- */

  std::string reportLine() {
    const double seconds = w.since ? qpcSeconds(qpcNow() - w.since) : 0.0;
    char text[640];
    std::snprintf(text, sizeof text,
                  "%.0f s: %ld presents (%ld Mailbox, %ld tearing), %llu shown over %llu refreshes · the turn waited %.2f ms at most (%ld timed out) · "
                  "the copy on the card %.3f ms (most %.3f) · statistics %s · refresh %.3f Hz (measured %.3f) · timer late p50 %.3f ms, p99 %.3f ms · "
                  "occluded %ld · stalls %ld · disjoint %ld",
                  seconds, w.presents, w.mailbox, w.tearing, (unsigned long long)(ledger.shownPresents - w.shown),
                  (unsigned long long)(ledger.refreshes - w.refreshes), w.turnMax, w.turnTimeouts, w.copyN ? w.copySum / (double)w.copyN : 0.0, w.copyMax,
                  statBroken ? "give nothing" : statWorked ? "answer" : "not yet", modeHz, clock.hz(), sleepLateness(50) * 1000.0,
                  sleepLateness(99) * 1000.0, w.occluded, w.stalls, w.disjoints);
    return text;
  }
  void restartWindow() {
    w = Window{};
    w.since = qpcNow();
    w.shown = ledger.shownPresents, w.refreshes = ledger.refreshes;
  }
  void maybeReport() {
    if (!w.since) return restartWindow();
    if (qpcNow() - w.since < 10 * qpcFrequency()) return;
    say("%s", reportLine().c_str());
    restartWindow();
  }
};

/* ------------------------------------------------------------------------------------------------------------------------ */

Presenter::Presenter(const Options &options) : d(std::make_unique<Impl>()) {
  d->opt = options;
  d->window = static_cast<HWND>(options.window);
}

/* Vulkan's objects are let go by closeVulkan (VkWeave::destroy) while the device lives; here the Vulkan device may already be
   gone, so they are only forgotten */
Presenter::~Presenter() {
  d->haveVulkan = false;
  d->renderSemaphore = VK_NULL_HANDLE;
  d->images = {}, d->memory = {}, d->views = {};
  close();
}

bool Presenter::open(const VulkanSide *vk, std::string *err) {
  Impl &s = *d;
  if (s.device && !s.lostNow && (!vk || s.haveVulkan)) return true;
  if (s.device) {
    /* lost, or open without Vulkan until now (its fence has to be imported): made again */
    if (s.lostNow) say("the D3D11 device is made again (it was lost)");
    s.closeDevice();
  }
  if (vk) {
    s.vk = *vk;
    s.haveVulkan = s.fn.load(s.vk);
    if (!s.haveVulkan) return fail(err, "the Vulkan device lacks the Win32 interop functions (VK_KHR_external_memory_win32, VK_KHR_external_semaphore_win32)");
  }
  if (!s.makeDevice(err) || !s.makeFences(err)) {
    s.closeDevice();
    return false;
  }
  s.styleWindow();
  step("the timer's period");
  /* the other sleeps of the process (not only the presenter's timer) at a millisecond instead of 15.6 */
  if (!s.timerPeriod) s.timerPeriod = timeBeginPeriod(1) == TIMERR_NOERROR;
  s.lostNow = false;
  return true;
}

bool Presenter::opened() const { return d->device && !d->lostNow; }

bool Presenter::makeRing(uint32_t w, uint32_t h, std::string *err) {
  Impl &s = *d;
  if (!s.device || s.lostNow) return fail(err, "the D3D11 device is not open");
  RECT rc{};
  if (s.window && GetClientRect(s.window, &rc) && rc.right > rc.left && rc.bottom > rc.top) w = (uint32_t)(rc.right - rc.left), h = (uint32_t)(rc.bottom - rc.top);
  if (!w || !h) return fail(err, "the window has no size");
  s.dropRing();
  if (!s.makeSwapchain(w, h, err) || !s.makeTextures(w, h, err)) {
    s.dropRing();
    return false;
  }
  s.ring.reset(s.ringCount);
  s.modeHz = 0.0;
  if (s.window) {
    const std::wstring name = monitorName(s.window);
    uint32_t num = 0, den = 0;
    if (!name.empty() && displayRate(name.c_str(), &num, &den)) s.modeHz = presentpacing::exactHz(num, den, 0.0);
  }
  if (w != s.saidWidth || h != s.saidHeight) {
    s.saidWidth = w, s.saidHeight = h;
    say("a ring of %u shared textures %ux%u%s; the monitor refreshes at %.3f Hz", s.ringCount, w, h,
        s.haveVulkan ? ", drawn by Vulkan" : " (D3D11 alone)", s.modeHz);
  }
  return true;
}

void Presenter::dropRing() { d->dropRing(); }

void Presenter::closeVulkan() {
  Impl &s = *d;
  s.dropRing();
  s.dropVulkanSemaphore();
  s.haveVulkan = false;
  s.vk = VulkanSide{};
}

void Presenter::close() {
  Impl &s = *d;
  closeVulkan();
  s.closeDevice();
  /* a window left to Vulkan's swapchain (the fallback) is not layered nor click-through any more */
  if (s.window && s.styled && (s.layeredNow || s.clickNow) && IsWindow(s.window)) s.applyStyle(false, false);
  if (s.copyEvent) CloseHandle(s.copyEvent);
  s.copyEvent = nullptr;
  if (s.timerPeriod) timeEndPeriod(1);
  s.timerPeriod = false;
}

uint32_t Presenter::count() const { return d->ringCount; }
VkImage Presenter::image(uint32_t i) const { return i < d->ringCount ? d->images[i] : VK_NULL_HANDLE; }
VkImageView Presenter::view(uint32_t i) const { return i < d->ringCount ? d->views[i] : VK_NULL_HANDLE; }
VkExtent2D Presenter::extent() const { return {d->width, d->height}; }
VkSemaphore Presenter::renderSemaphore() const { return d->renderSemaphore; }

bool Presenter::sizeChanged() const {
  const Impl &s = *d;
  RECT rc{};
  if (!s.window || !s.ringCount || !GetClientRect(s.window, &rc)) return false;
  const LONG cw = rc.right - rc.left, ch = rc.bottom - rc.top;
  return cw > 0 && ch > 0 && ((uint32_t)cw != s.width || (uint32_t)ch != s.height);
}

bool Presenter::lost() const { return d->lostNow; }

bool Presenter::waitTurn(uint32_t timeoutMs, Mode mode) {
  Impl &s = *d;
  if (!s.waitable) return true;
  const bool block = presentpacing::callFor(mode, false, s.swapchainTearing).blockOnTurn;
  const int64_t t0 = qpcNow();
  step("the waitable object's wait");
  const DWORD r = WaitForSingleObjectEx(s.waitable, block ? timeoutMs : 0, TRUE);
  if (block) s.w.turnMax = std::max(s.w.turnMax, qpcSeconds(qpcNow() - t0) * 1000.0);
  if (r == WAIT_OBJECT_0) return true;
  if (block) s.w.turnTimeouts++;
  return !block;
}

uint64_t Presenter::beginFrame(uint32_t slot) {
  Impl &s = *d;
  if (!s.copyFence || s.lostNow || slot >= s.ringCount) return 0;
  step("the copy fence's wait");
  const presentpacing::Ring::Turn t = s.ring.turn(slot);
  if (s.waitCopies(t.reuse, 100)) return t.signal;
  /* The copy waited for is a few frames old and Vulkan's part of it is long done: it is late only because the card starved
     D3D11's context (the normal scheduling class under a game, GPU-PV) or DWM still holds the back buffer (a sleeping
     display). Only a removed device is lost; otherwise the copy will finish, and the wait goes on, 2 s at most */
  s.w.stalls++;
  const int64_t t0 = qpcNow();
  int waitedMs = 100;
  bool copied = false;
  while (!s.removed() && waitedMs < 2000 && !(copied = s.waitCopies(t.reuse, 100))) waitedMs += 100;
  if (copied) {
    if (!s.saidStall) {
      s.saidStall = true;
      say("D3D11 took %.0f ms to copy ring texture %u (fence value %llu); the device is fine, so the presenter waited for it "
          "(stalls are counted in the report line from now on)",
          100.0 + qpcSeconds(qpcNow() - t0) * 1000.0, slot, (unsigned long long)t.reuse);
    }
    return t.signal;
  }
  const bool gone = s.removed();
  say("D3D11 did not finish copying ring texture %u (fence value %llu) %s: the presenter is made again", slot,
      (unsigned long long)t.reuse, gone ? "and the device was removed" : "in 2 s");
  s.lostNow = true;
  return 0;
}

bool Presenter::present(uint32_t slot, uint64_t value, uint64_t id, Mode mode, bool weaving) {
  Impl &s = *d;
  if (s.lostNow || !s.context4 || slot >= s.ringCount || !s.backBuffer) return false;
  if (s.opt.tearing && mode == Mode::Fifo) mode = Mode::Tearing;   /* callFor keeps FIFO while weaving */
  const presentpacing::PresentCall call = presentpacing::callFor(mode, weaving, s.swapchainTearing);
  step("the copy");
  s.context4->Wait(s.renderFence.get(), value);
  const int timed = s.beginTiming();
  s.context->CopyResource(s.backBuffer.get(), s.ringTex[slot].get());
  s.endTiming(timed);
  s.context4->Signal(s.copyFence.get(), value);
  s.ring.signalled(slot, value, true);
  step("Present");
  HRESULT hr = S_OK;
  if (s.swapchain) {
    hr = s.swapchain->Present(call.syncInterval, call.allowTearing ? DXGI_PRESENT_ALLOW_TEARING : 0);
    UINT count = 0;
    if (SUCCEEDED(s.swapchain->GetLastPresentCount(&count))) s.ledger.presented(id, count);
  } else {
    s.context->Flush();
  }
  s.w.presents++;
  if (call.syncInterval == 0) (call.allowTearing ? s.w.tearing : s.w.mailbox)++;
  if (hr == DXGI_STATUS_OCCLUDED) {
    s.w.occluded++;
  } else if (FAILED(hr)) {
    const HRESULT removed = s.device->GetDeviceRemovedReason();
    say("Present failed (0x%08lx%s): the presenter is made again", (unsigned long)hr, removed != S_OK ? ", the device was removed" : "");
    s.lostNow = true;
    return false;
  }
  step("the copy's timing");
  s.collectTimings();
  s.maybeReport();
  step("presented");
  return true;
}

void Presenter::signalFromD3D11(uint64_t value) {
  if (d->context4 && d->renderFence) d->context4->Signal(d->renderFence.get(), value);
}

void Presenter::clearSlot(uint32_t slot, const float rgba[4]) {
  if (slot < d->ringCount && d->ringTargets[slot]) d->context->ClearRenderTargetView(d->ringTargets[slot].get(), rgba);
}

int Presenter::waitShown(uint64_t id, double timeoutSeconds, double *agoSeconds) {
  Impl &s = *d;
  if (agoSeconds) *agoSeconds = 0.0;
  if (!s.swapchain || id == 0 || id > s.ledger.newestId()) return 0;
  const int64_t f = qpcFrequency(), end = qpcNow() + (int64_t)(std::max(0.0, timeoutSeconds) * (double)f);
  for (;;) {
    s.poll(true);
    if (s.statBroken) return -1;
    if (s.ledger.done(id)) {
      const int64_t at = s.ledger.shownAt(id), now = qpcNow();
      if (agoSeconds && at > 0 && now >= at) *agoSeconds = (double)(now - at) / (double)f;
      return 1;
    }
    const int64_t now = qpcNow();
    if (now >= end) return -1;
    /* a poll's interval needs no precise wake: on the timer alone, never spun (preciseSleep spins all of a wait this short) */
    coarseSleep(std::min(0.0005, (double)(end - now) / (double)f));
  }
}

bool Presenter::done(uint64_t id) {
  d->poll(false);
  return d->ledger.done(id);
}

bool Presenter::statisticsWork() const { return d->statWorked && !d->statBroken; }
double Presenter::refreshHz() const { return d->modeHz; }
double Presenter::measuredHz() const { return d->clock.hz(); }
bool Presenter::tearingAvailable() const { return d->tearingSupport; }

void Presenter::setClickThrough(bool on) {
  Impl &s = *d;
  s.opt.clickThrough = on;
  if (s.window && s.opt.overlay && s.styled && on != s.clickNow) s.applyStyle(s.opt.layered || on, on);
}

void Presenter::forgetDevice() { d->lostNow = true; }

std::string Presenter::report() { return d->reportLine(); }

/* ------------------------------------------------------------------------------------------------------------------------ */

std::unique_ptr<Presenter> fromEnvironment(void *window, bool coversMonitor) {
  if (const char *p = std::getenv("SPATIALHUB_PRESENTER"); p && (!_stricmp(p, "vulkan") || !_stricmp(p, "wsi"))) {
    say("SPATIALHUB_PRESENTER=%s: presenting through Vulkan's swapchain", p);
    return nullptr;
  }
  Options o;
  o.window = window;
  o.overlay = coversMonitor;
  const char *layered = std::getenv("SPATIALHUB_DXGI_LAYERED");
  o.layered = !(layered && layered[0] == '0');
  const char *click = std::getenv("SPATIALHUB_DXGI_CLICK_THROUGH");
  o.clickThrough = click && click[0] == '1';
  const char *tearing = std::getenv("SPATIALHUB_DXGI_TEARING");
  o.tearing = tearing && tearing[0] == '1';
  return std::make_unique<Presenter>(o);
}

double exactRefreshHz(const char *gdiName, double rounded) {
  if (!gdiName || !*gdiName) return rounded;
  static std::mutex m;
  static std::string cachedName;
  static uint32_t num = 0, den = 0;
  static int64_t cachedAt = 0;
  std::lock_guard<std::mutex> g(m);
  const int64_t now = qpcNow();
  if (cachedName != gdiName || now - cachedAt > 3 * qpcFrequency()) {
    wchar_t wide[64] = {};
    MultiByteToWideChar(CP_UTF8, 0, gdiName, -1, wide, 63);
    num = den = 0;
    displayRate(wide, &num, &den);
    cachedName = gdiName, cachedAt = now;
  }
  return presentpacing::exactHz(num, den, rounded);
}

void preciseSleep(double seconds) {
  if (!(seconds > 0.0)) return;
  const int64_t f = qpcFrequency(), start = qpcNow(), end = start + (int64_t)(seconds * (double)f);
  SleepTimer &t = sleepTimer();
  const double part = t.plan.timerPart(seconds);
  if (part > 0.0 && t.timer) {
    LARGE_INTEGER due;
    due.QuadPart = -(LONGLONG)(part * 1e7);   /* relative, in 100 ns */
    if (due.QuadPart < 0 && SetWaitableTimerEx(t.timer, &due, 0, nullptr, nullptr, nullptr, 0)) {
      WaitForSingleObject(t.timer, INFINITE);
      t.plan.woke(part, qpcSeconds(qpcNow() - start));
    }
  }
  while (qpcNow() < end) YieldProcessor();
}

void coarseSleep(double seconds) {
  if (!(seconds > 0.0)) return;
  SleepTimer &t = sleepTimer();
  LARGE_INTEGER due;
  due.QuadPart = -(LONGLONG)(seconds * 1e7);   /* relative, in 100 ns */
  if (t.timer && due.QuadPart < 0 && SetWaitableTimerEx(t.timer, &due, 0, nullptr, nullptr, nullptr, 0)) {
    const int64_t start = qpcNow();
    WaitForSingleObject(t.timer, INFINITE);
    t.plan.woke(seconds, qpcSeconds(qpcNow() - start));   /* what the timer did teaches preciseSleep's spin too */
    return;
  }
  Sleep((DWORD)std::max(1.0, std::ceil(seconds * 1000.0)));
}

double sleepLateness(int percent) { return sleepTimer().plan.lateAt(percent); }

const char *lastStep() { return g_step.load(std::memory_order_relaxed); }

void raiseGpuPriority() {
  static std::once_flag once;
  std::call_once(once, [] {
    const char *e = std::getenv("SPATIALHUB_GPU_PRIORITY");
    const std::string asked = e ? e : "";
    /* D3DKMT_SCHEDULINGPRIORITYCLASS: 2 normal, 4 high, 5 real time */
    const int want = asked == "normal" ? 2 : asked == "high" ? 4 : 5;
    using Set = LONG(WINAPI *)(HANDLE, int);
    using Get = LONG(WINAPI *)(HANDLE, int *);
    const HMODULE gdi = LoadLibraryW(L"gdi32.dll");
    const Set set = gdi ? reinterpret_cast<Set>(reinterpret_cast<void *>(GetProcAddress(gdi, "D3DKMTSetProcessSchedulingPriorityClass"))) : nullptr;
    const Get get = gdi ? reinterpret_cast<Get>(reinterpret_cast<void *>(GetProcAddress(gdi, "D3DKMTGetProcessSchedulingPriorityClass"))) : nullptr;
    LONG r = set && want != 2 ? set(GetCurrentProcess(), want) : 0;
    if (r && want > 4) r = set(GetCurrentProcess(), 4);
    int now = -1;
    if (get) get(GetCurrentProcess(), &now);
    /* with the class given, the driver grants Vulkan's high and real-time queues too (vkdev.cpp asks through ODYSSEYVK_PRIORIDAD) */
    if (now >= 4 && !std::getenv("ODYSSEYVK_PRIORIDAD")) _putenv_s("ODYSSEYVK_PRIORIDAD", now >= 5 ? "realtime" : "high");
    static const char *const names[] = {"idle", "below normal", "normal", "above normal", "high", "real time"};
    std::printf("[gpu] the card's scheduling class for this process: %s%s\n", now >= 0 && now <= 5 ? names[now] : "unknown",
                r ? " (the higher one was not given)" : "");
    std::fflush(stdout);
  });
}

}  // namespace presentdxgi
