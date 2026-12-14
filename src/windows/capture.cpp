/* capture.cpp — Windows Graphics Capture as a frame source (capture.h). Windows only.

   The WGC loop (the free-threaded frame pool on our own D3D11 device, the agile handlers that only wake the capture thread,
   draining to the newest frame, recreating the pool on a resize and skipping a surface still of the old size) comes from
   Codex's native viewer (codex/windows-native-candidate, src/windows/native_viewer.cpp). Here the frame is copied on the
   card into textures shared with the Vulkan viewer instead of being presented through D3D11. */
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include "capture.h"

#include <d3d11_4.h>
#include <dxgi1_6.h>
#include <roapi.h>
#include <shellapi.h>
#include <winstring.h>
#include <windows.graphics.capture.h>
#include <windows.graphics.directx.direct3d11.h>

#include <vulkan/vulkan_win32.h>

#include <array>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

namespace wgc {
namespace {

namespace capture = ABI::Windows::Graphics::Capture;
namespace graphics = ABI::Windows::Graphics;
namespace direct = ABI::Windows::Graphics::DirectX;
namespace foundation = ABI::Windows::Foundation;
using Size = graphics::SizeInt32;

/* The two desktop interop interfaces, declared here with their published IIDs: the SDK keeps them in desktop-only headers
   (windows.graphics.capture.interop.h, windows.graphics.directx.direct3d11.interop.h) that not every header set has */
struct __declspec(uuid("3628E81B-3CAC-4C60-B7F4-23CE0E0C3356")) CaptureItemInterop : IUnknown {
  virtual HRESULT STDMETHODCALLTYPE CreateForWindow(HWND window, REFIID riid, void **result) = 0;
  virtual HRESULT STDMETHODCALLTYPE CreateForMonitor(HMONITOR monitor, REFIID riid, void **result) = 0;
};
struct __declspec(uuid("A9B3D012-3DF2-4EE3-B8D1-8695F457D3C1")) DxgiInterfaceAccess : IUnknown {
  virtual HRESULT STDMETHODCALLTYPE GetInterface(REFIID iid, void **object) = 0;
};
/* GraphicsCaptureSession's MinUpdateInterval (IGraphicsCaptureSession5, Windows 11 24H2), declared here so that it builds
   with any SDK; whether the system has it is asked at run time */
struct __declspec(uuid("67C0EA62-1F85-5061-925A-239BE0AC09CB")) CaptureSessionMinInterval : IInspectable {
  virtual HRESULT STDMETHODCALLTYPE get_MinUpdateInterval(ABI::Windows::Foundation::TimeSpan *value) = 0;
  virtual HRESULT STDMETHODCALLTYPE put_MinUpdateInterval(ABI::Windows::Foundation::TimeSpan value) = 0;
};

/* From Codex's native viewer */
template <class T>
class Com {
public:
  Com() = default;
  Com(const Com &) = delete;
  Com &operator=(const Com &) = delete;
  ~Com() { clear(); }
  T *get() const { return value; }
  T *operator->() const { return value; }
  T **put() {
    clear();
    return &value;
  }
  void clear() {
    if (value) value->Release();
    value = nullptr;
  }
  void swap(Com &other) {
    T *old = value;
    value = other.value;
    other.value = old;
  }
  void attach(T *object) {
    clear();
    value = object;
  }

private:
  T *value = nullptr;
};

template <class T>
HRESULT as(IUnknown *from, Com<T> &to) {
  return from->QueryInterface(__uuidof(T), reinterpret_cast<void **>(to.put()));
}

template <class T>
HRESULT factory(const wchar_t *className, Com<T> &result) {
  HSTRING name = nullptr;
  HRESULT hr = WindowsCreateString(className, static_cast<UINT32>(wcslen(className)), &name);
  if (SUCCEEDED(hr)) {
    hr = RoGetActivationFactory(name, __uuidof(T), reinterpret_cast<void **>(result.put()));
    WindowsDeleteString(name);
  }
  return hr;
}

void closeObject(IUnknown *value) {
  Com<foundation::IClosable> closable;
  if (value && SUCCEEDED(as(value, closable))) closable->Close();
}

struct CapturedFrame {
  Com<capture::IDirect3D11CaptureFrame> value;
  void close() {
    closeObject(value.get());
    value.clear();
  }
  ~CapturedFrame() { close(); }
};

/* WGC keeps these agile delegates; a late call only sets its own event (Codex's native viewer) */
template <class RuntimeClass, class Interface>
class WakeEvent final : public foundation::ITypedEventHandler<RuntimeClass *, IInspectable *> {
  using Handler = foundation::ITypedEventHandler<RuntimeClass *, IInspectable *>;

public:
  static HRESULT create(bool manualReset, Com<WakeEvent> &result) {
    HANDLE event = CreateEventW(nullptr, manualReset, FALSE, nullptr);
    if (!event) return HRESULT_FROM_WIN32(GetLastError());
    WakeEvent *object = new WakeEvent(event);
    if (!object) {
      CloseHandle(event);
      return E_OUTOFMEMORY;
    }
    result.attach(object);
    return S_OK;
  }
  HANDLE handle() const { return event; }
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override {
    if (!out) return E_POINTER;
    *out = nullptr;
    if (id != __uuidof(IUnknown) && id != __uuidof(Handler) && id != __uuidof(IAgileObject)) return E_NOINTERFACE;
    *out = static_cast<Handler *>(this);
    AddRef();
    return S_OK;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs); }
  ULONG STDMETHODCALLTYPE Release() override {
    ULONG count = InterlockedDecrement(&refs);
    if (!count) delete this;
    return count;
  }
  HRESULT STDMETHODCALLTYPE Invoke(Interface *, IInspectable *) override {
    return SetEvent(event) ? S_OK : HRESULT_FROM_WIN32(GetLastError());
  }

private:
  explicit WakeEvent(HANDLE value) : event(value) {}
  ~WakeEvent() { CloseHandle(event); }
  static void *operator new(size_t bytes) noexcept { return HeapAlloc(GetProcessHeap(), 0, bytes); }
  static void operator delete(void *memory) noexcept { HeapFree(GetProcessHeap(), 0, memory); }
  LONG refs = 1;
  HANDLE event;
};

using FrameEvent = WakeEvent<capture::Direct3D11CaptureFramePool, capture::IDirect3D11CaptureFramePool>;
using CloseEvent = WakeEvent<capture::GraphicsCaptureItem, capture::IGraphicsCaptureItem>;

uint64_t qpcFrequency() {
  static const uint64_t f = [] {
    LARGE_INTEGER q;
    QueryPerformanceFrequency(&q);
    return (uint64_t)q.QuadPart;
  }();
  return f;
}

/* QueryPerformanceCounter ticks in ns, the shared clock's formula (capa/shared_region.h, monotonicNs) */
uint64_t qpcNs(int64_t ticks) {
  if (ticks <= 0) return 0;
  const uint64_t t = (uint64_t)ticks, f = qpcFrequency();
  return t / f * 1000000000ull + t % f * 1000000000ull / f;
}

uint64_t nowNs() {
  LARGE_INTEGER c;
  QueryPerformanceCounter(&c);
  return qpcNs(c.QuadPart);
}

VkFormat vulkanFormat(DXGI_FORMAT f) {
  switch (f) {
    case DXGI_FORMAT_B8G8R8A8_UNORM: return VK_FORMAT_B8G8R8A8_UNORM;
    case DXGI_FORMAT_R8G8B8A8_UNORM: return VK_FORMAT_R8G8B8A8_UNORM;
    case DXGI_FORMAT_R16G16B16A16_FLOAT: return VK_FORMAT_R16G16B16A16_SFLOAT;
    case DXGI_FORMAT_R10G10B10A2_UNORM: return VK_FORMAT_A2B10G10R10_UNORM_PACK32;
    default: return VK_FORMAT_UNDEFINED;
  }
}

const char *formatText(DXGI_FORMAT f) {
  switch (f) {
    case DXGI_FORMAT_B8G8R8A8_UNORM: return "B8G8R8A8";
    case DXGI_FORMAT_R8G8B8A8_UNORM: return "R8G8B8A8";
    case DXGI_FORMAT_R16G16B16A16_FLOAT: return "R16G16B16A16 float (scRGB)";
    case DXGI_FORMAT_R10G10B10A2_UNORM: return "R10G10B10A2";
    default: return "unknown";
  }
}

/* the monitor's output has advanced color (HDR10) on */
bool monitorHdr(HMONITOR monitor) {
  Com<IDXGIFactory1> dxgi;
  if (!monitor || FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(dxgi.put())))) return false;
  for (UINT a = 0;; ++a) {
    Com<IDXGIAdapter1> adapter;
    if (dxgi->EnumAdapters1(a, adapter.put()) != S_OK) return false;
    for (UINT i = 0;; ++i) {
      Com<IDXGIOutput> output;
      if (adapter->EnumOutputs(i, output.put()) != S_OK) break;
      Com<IDXGIOutput6> output6;
      DXGI_OUTPUT_DESC1 d{};
      if (SUCCEEDED(as(output.get(), output6)) && SUCCEEDED(output6->GetDesc1(&d)) && d.Monitor == monitor)
        return d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
    }
  }
}

/* the Vulkan functions this file calls, through the caller's vkGetInstanceProcAddr */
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
  PFN_vkGetSemaphoreCounterValue counterValue = nullptr;

  bool load(const VulkanDevice &vk) {
    if (!vk.instance || !vk.physical || !vk.device) return false;
    PFN_vkGetInstanceProcAddr gipa = vk.getInstanceProcAddr;
    if (!gipa)
      if (HMODULE m = GetModuleHandleW(L"vulkan-1.dll"))
        gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(reinterpret_cast<void *>(GetProcAddress(m, "vkGetInstanceProcAddr")));
    if (!gipa) return false;
    auto gdpa = reinterpret_cast<PFN_vkGetDeviceProcAddr>(gipa(vk.instance, "vkGetDeviceProcAddr"));
    if (!gdpa) return false;
#define WGC_INSTANCE(field, name) field = reinterpret_cast<decltype(field)>(gipa(vk.instance, name))
#define WGC_DEVICE(field, name) field = reinterpret_cast<decltype(field)>(gdpa(vk.device, name))
    WGC_INSTANCE(properties2, "vkGetPhysicalDeviceProperties2");
    WGC_INSTANCE(memoryProperties, "vkGetPhysicalDeviceMemoryProperties");
    WGC_DEVICE(createImage, "vkCreateImage");
    WGC_DEVICE(destroyImage, "vkDestroyImage");
    WGC_DEVICE(imageRequirements, "vkGetImageMemoryRequirements");
    WGC_DEVICE(allocate, "vkAllocateMemory");
    WGC_DEVICE(freeMemory, "vkFreeMemory");
    WGC_DEVICE(bindImage, "vkBindImageMemory");
    WGC_DEVICE(createView, "vkCreateImageView");
    WGC_DEVICE(destroyView, "vkDestroyImageView");
    WGC_DEVICE(createSemaphore, "vkCreateSemaphore");
    WGC_DEVICE(destroySemaphore, "vkDestroySemaphore");
    WGC_DEVICE(importSemaphore, "vkImportSemaphoreWin32HandleKHR");
    WGC_DEVICE(handleProperties, "vkGetMemoryWin32HandlePropertiesKHR");
    WGC_DEVICE(counterValue, "vkGetSemaphoreCounterValue");
    if (!counterValue) WGC_DEVICE(counterValue, "vkGetSemaphoreCounterValueKHR");
#undef WGC_INSTANCE
#undef WGC_DEVICE
    return properties2 && memoryProperties && createImage && destroyImage && imageRequirements && allocate && freeMemory &&
           bindImage && createView && destroyView && createSemaphore && destroySemaphore && importSemaphore && counterValue;
  }
};

enum class Ended { Stop, Switch, Closed, Failed };

constexpr uint32_t kPoolBuffers = 2;
constexpr DWORD kCheckMs = 250;   /* how often the capture thread looks at the window and at exclusive fullscreen */
constexpr size_t kCopyTimes = 256;

}  // namespace

const char *backendText(Backend b) {
  switch (b) {
    case Backend::Wgc: return "windows graphics capture";
    case Backend::Duplication: return "desktop duplication";
    default: return "auto";
  }
}

struct WgcFrameSource::Impl {
  Options opt;
  VulkanDevice vk;
  VkFns fn;
  bool haveVulkan = false;
  uint64_t luid = 0;
  bool luidValid = false;

  /* shared between the capture thread and the viewer, under m */
  mutable std::mutex m;
  SlotRing ring;
  struct Generation {
    uint64_t id = 0;
    uint32_t width = 0, height = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
    std::array<HANDLE, kSlots> handles{};
  } gen;
  HANDLE fenceHandle = nullptr;
  Stats st;
  std::array<double, kCopyTimes> copyMs{};
  size_t copyCount = 0;
  std::string err;
  bool closed = false;

  /* the viewer's imports, under m */
  uint64_t importedGen = 0, failedGen = 0;
  std::array<VkImage, kSlots> images{};
  std::array<VkDeviceMemory, kSlots> memory{};
  std::array<VkImageView, kSlots> views{};
  VkSemaphore fence = VK_NULL_HANDLE;
  bool fenceFailed = false;

  HANDLE stopEvent = nullptr, readyEvent = nullptr, publishEvent = nullptr;
  std::atomic<bool> wants{true}, running{false};
  bool startOk = false;
  std::thread worker;

  /* the capture thread's own */
  Com<ID3D11Device> device;
  Com<ID3D11DeviceContext> context;
  Com<ID3D11DeviceContext4> context4;
  Com<ID3D11Fence> d3dFence;
  uint64_t fenceValue = 0;
  std::array<Com<ID3D11Texture2D>, kSlots> slotTex;
  Com<direct::Direct3D11::IDirect3DDevice> winrtDevice;
  struct Timing {
    Com<ID3D11Query> disjoint, begin, end;
    bool pending = false;
  };
  std::array<Timing, 4> timing;
  uint32_t timingNext = 0;
  bool loggedDuplicationAway = false, loggedSlotFailure = false, loggedUndersized = false;

  void log(const char *fmt, ...) {
    char line[512];
    std::memcpy(line, "[wgc] ", 6);
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(line + 6, sizeof line - 6, fmt, ap);
    va_end(ap);
    if (opt.log)
      opt.log(line);
    else
      std::fprintf(stderr, "%s\n", line);
  }
  void fail(const char *what, HRESULT hr) {
    char text[256];
    std::snprintf(text, sizeof text, "%s (0x%08lx)", what, (unsigned long)hr);
    log("%s", text);
    std::lock_guard<std::mutex> g(m);
    err = text;
  }
  bool stopping() const { return WaitForSingleObject(stopEvent, 0) == WAIT_OBJECT_0; }
  HMONITOR targetMonitor() const { return opt.monitor ? opt.monitor : MonitorFromWindow(opt.window, MONITOR_DEFAULTTONEAREST); }

  /* ---- the viewer's side -------------------------------------------------------------------------------------------- */

  void dropImports() {
    for (uint32_t i = 0; i < kSlots; i++) {
      if (views[i]) fn.destroyView(vk.device, views[i], nullptr);
      if (images[i]) fn.destroyImage(vk.device, images[i], nullptr);
      if (memory[i]) fn.freeMemory(vk.device, memory[i], nullptr);
      views[i] = VK_NULL_HANDLE, images[i] = VK_NULL_HANDLE, memory[i] = VK_NULL_HANDLE;
    }
    importedGen = 0;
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

  /* the current generation's textures (and the fence, once) into Vulkan; under m */
  bool importGeneration() {
    dropImports();
    if (!fence && !fenceFailed) {
      VkSemaphoreTypeCreateInfo type{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
      type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE, type.initialValue = 0;
      VkSemaphoreCreateInfo sc{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
      sc.pNext = &type;
      VkImportSemaphoreWin32HandleInfoKHR is{VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_WIN32_HANDLE_INFO_KHR};
      VkResult r = fn.createSemaphore(vk.device, &sc, nullptr, &fence);
      if (r == VK_SUCCESS) {
        /* a D3D11 fence's NT handle is imported as the D3D12 fence type (they are one kind) */
        is.semaphore = fence, is.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_D3D12_FENCE_BIT, is.handle = fenceHandle;
        r = fn.importSemaphore(vk.device, &is);
      }
      if (r != VK_SUCCESS) {
        log("could not import the shared fence into Vulkan (VkResult %d): no frames for the viewer", (int)r);
        if (fence) fn.destroySemaphore(vk.device, fence, nullptr);
        fence = VK_NULL_HANDLE, fenceFailed = true;
        err = "the shared fence could not be imported into Vulkan";
      }
    }
    if (!fence) return false;
    const VkFormat format = vulkanFormat(gen.format);
    const VkExternalMemoryHandleTypeFlagBits type = VK_EXTERNAL_MEMORY_HANDLE_TYPE_D3D11_TEXTURE_BIT;
    for (uint32_t i = 0; i < kSlots; i++) {
      VkExternalMemoryImageCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO};
      ext.handleTypes = type;
      VkImageCreateInfo ic{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
      ic.pNext = &ext;
      ic.imageType = VK_IMAGE_TYPE_2D, ic.format = format, ic.extent = {gen.width, gen.height, 1};
      ic.mipLevels = 1, ic.arrayLayers = 1, ic.samples = VK_SAMPLE_COUNT_1_BIT, ic.tiling = VK_IMAGE_TILING_OPTIMAL;
      ic.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
      ic.sharingMode = VK_SHARING_MODE_EXCLUSIVE, ic.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
      VkResult r = fn.createImage(vk.device, &ic, nullptr, &images[i]);
      if (r != VK_SUCCESS) {
        log("could not make Vulkan image %u for the shared texture (VkResult %d, VkFormat %d)", i, (int)r, (int)format);
        return false;
      }
      VkMemoryRequirements req{};
      fn.imageRequirements(vk.device, images[i], &req);
      uint32_t bits = req.memoryTypeBits;
      if (fn.handleProperties) {
        VkMemoryWin32HandlePropertiesKHR hp{VK_STRUCTURE_TYPE_MEMORY_WIN32_HANDLE_PROPERTIES_KHR};
        if (fn.handleProperties(vk.device, type, gen.handles[i], &hp) == VK_SUCCESS && (bits & hp.memoryTypeBits))
          bits &= hp.memoryTypeBits;
      }
      VkImportMemoryWin32HandleInfoKHR imp{VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR};
      imp.handleType = type, imp.handle = gen.handles[i];
      VkMemoryDedicatedAllocateInfo ded{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
      ded.pNext = &imp, ded.image = images[i];
      VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
      ai.pNext = &ded, ai.allocationSize = req.size, ai.memoryTypeIndex = memoryType(bits);
      r = fn.allocate(vk.device, &ai, nullptr, &memory[i]);
      if (r == VK_SUCCESS) r = fn.bindImage(vk.device, images[i], memory[i], 0);
      if (r != VK_SUCCESS) {
        log("could not import shared texture %u, generation %llu (VkResult %d)", i, (unsigned long long)gen.id, (int)r);
        return false;
      }
      VkImageViewCreateInfo vc{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
      vc.image = images[i], vc.viewType = VK_IMAGE_VIEW_TYPE_2D, vc.format = format;
      vc.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      if (fn.createView(vk.device, &vc, nullptr, &views[i]) != VK_SUCCESS) return false;
    }
    importedGen = gen.id;
    log("imported the shared textures into Vulkan, generation %llu: %ux%u, VkFormat %d", (unsigned long long)gen.id, gen.width,
        gen.height, (int)format);
    return true;
  }

  /* ---- the capture thread --------------------------------------------------------------------------------------------- */

  bool initDevice() {
    if (haveVulkan) {
      VkPhysicalDeviceIDProperties id{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ID_PROPERTIES};
      VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
      p2.pNext = &id;
      fn.properties2(vk.physical, &p2);
      if (id.deviceLUIDValid) {
        LUID l;
        std::memcpy(&l, id.deviceLUID, sizeof l);
        luid = (uint64_t)l.LowPart | ((uint64_t)(uint32_t)l.HighPart << 32);
        luidValid = true;
      }
    }
    /* the viewer's card; without Vulkan, the card of the captured monitor */
    Com<IDXGIFactory1> dxgi;
    HRESULT hr = CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(dxgi.put()));
    if (FAILED(hr)) return fail("no DXGI factory", hr), false;
    Com<IDXGIAdapter1> chosen;
    const HMONITOR monitor = targetMonitor();
    for (UINT a = 0; !chosen.get(); ++a) {
      Com<IDXGIAdapter1> adapter;
      if (dxgi->EnumAdapters1(a, adapter.put()) != S_OK) break;
      DXGI_ADAPTER_DESC1 d{};
      adapter->GetDesc1(&d);
      const uint64_t l = (uint64_t)d.AdapterLuid.LowPart | ((uint64_t)(uint32_t)d.AdapterLuid.HighPart << 32);
      if (luidValid) {
        if (l == luid) chosen.swap(adapter);
        continue;
      }
      for (UINT i = 0;; ++i) {
        Com<IDXGIOutput> output;
        if (adapter->EnumOutputs(i, output.put()) != S_OK) break;
        DXGI_OUTPUT_DESC od{};
        if (SUCCEEDED(output->GetDesc(&od)) && od.Monitor == monitor) {
          chosen.swap(adapter);
          break;
        }
      }
    }
    if (luidValid && !chosen.get()) return fail("no DXGI adapter has the Vulkan device's LUID", E_FAIL), false;
    hr = D3D11CreateDevice(chosen.get(), chosen.get() ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, nullptr,
                           D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, device.put(), nullptr, context.put());
    if (FAILED(hr)) return fail("could not make the D3D11 device", hr), false;
    /* WGC's free-threaded pool and this thread both reach the device */
    Com<ID3D11Multithread> mt;
    if (SUCCEEDED(as(context.get(), mt))) mt->SetMultithreadProtected(TRUE);
    Com<ID3D11Device5> device5;
    if (FAILED(as(device.get(), device5)) || FAILED(as(context.get(), context4)))
      return fail("the D3D11 device has no shared fences (needs Windows 10 1703)", E_NOINTERFACE), false;
    hr = device5->CreateFence(0, D3D11_FENCE_FLAG_SHARED, __uuidof(ID3D11Fence), reinterpret_cast<void **>(d3dFence.put()));
    if (SUCCEEDED(hr)) {
      HANDLE h = nullptr;
      hr = d3dFence->CreateSharedHandle(nullptr, GENERIC_ALL, nullptr, &h);
      std::lock_guard<std::mutex> g(m);
      fenceHandle = h;
    }
    if (FAILED(hr)) return fail("could not make the shared fence", hr), false;
    /* the WinRT face of the device (Wine's import library lacks this export, so it is looked up: Codex's note) */
    using WrapDevice = HRESULT(WINAPI *)(IDXGIDevice *, IInspectable **);
    auto wrap = reinterpret_cast<WrapDevice>(
        reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"d3d11.dll"), "CreateDirect3D11DeviceFromDXGIDevice")));
    Com<IDXGIDevice> dxgiDevice;
    Com<IInspectable> wrapped;
    if (!wrap) return fail("d3d11.dll has no CreateDirect3D11DeviceFromDXGIDevice", HRESULT_FROM_WIN32(GetLastError())), false;
    if (FAILED(hr = as(device.get(), dxgiDevice)) || FAILED(hr = wrap(dxgiDevice.get(), wrapped.put())) ||
        FAILED(hr = as(wrapped.get(), winrtDevice)))
      return fail("could not wrap the D3D11 device for WinRT", hr), false;
    Com<IDXGIAdapter> actual;
    DXGI_ADAPTER_DESC ad{};
    if (SUCCEEDED(dxgiDevice->GetAdapter(actual.put()))) actual->GetDesc(&ad);
    char name[128] = {};
    WideCharToMultiByte(CP_UTF8, 0, ad.Description, -1, name, sizeof name - 1, nullptr, nullptr);
    log("D3D11 device on %s%s", name, luidValid ? " (the viewer's card)" : "");
    return true;
  }

  /* shared textures of this size and format; false: not now (the viewer still holds an old one) or failed */
  bool ensureSlots(uint32_t w, uint32_t h, DXGI_FORMAT format) {
    if (gen.id && gen.width == w && gen.height == h && gen.format == format) return true;
    if (vulkanFormat(format) == VK_FORMAT_UNDEFINED) {
      if (!loggedSlotFailure) log("captured format %d has no Vulkan counterpart here: frames skipped", (int)format);
      loggedSlotFailure = true;
      return false;
    }
    {
      std::lock_guard<std::mutex> g(m);
      if (ring.anyHeld()) return false;
      ring.clear();   /* from here the viewer gets nothing from the old textures */
    }
    std::array<Com<ID3D11Texture2D>, kSlots> tex;
    std::array<HANDLE, kSlots> handles{};
    HRESULT hr = S_OK;
    for (uint32_t i = 0; i < kSlots && SUCCEEDED(hr); i++) {
      D3D11_TEXTURE2D_DESC d{};
      d.Width = w, d.Height = h, d.MipLevels = 1, d.ArraySize = 1, d.Format = format;
      d.SampleDesc.Count = 1, d.Usage = D3D11_USAGE_DEFAULT;
      d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
      d.MiscFlags = D3D11_RESOURCE_MISC_SHARED | D3D11_RESOURCE_MISC_SHARED_NTHANDLE;
      Com<IDXGIResource1> res;
      if (SUCCEEDED(hr = device->CreateTexture2D(&d, nullptr, tex[i].put())) && SUCCEEDED(hr = as(tex[i].get(), res)))
        hr = res->CreateSharedHandle(nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, nullptr, &handles[i]);
    }
    if (FAILED(hr)) {
      for (HANDLE x : handles)
        if (x) CloseHandle(x);
      if (!loggedSlotFailure) fail("could not make the shared textures", hr);
      loggedSlotFailure = true;
      return false;
    }
    uint64_t id;
    {
      std::lock_guard<std::mutex> g(m);
      for (HANDLE x : gen.handles)
        if (x) CloseHandle(x);
      gen.id++, gen.width = w, gen.height = h, gen.format = format, gen.handles = handles;
      id = gen.id;
      st.generations++, st.width = w, st.height = h, st.format = vulkanFormat(format);
      st.hdr = format == DXGI_FORMAT_R16G16B16A16_FLOAT;
    }
    for (uint32_t i = 0; i < kSlots; i++) slotTex[i].swap(tex[i]);
    loggedSlotFailure = false;
    log("shared textures, generation %llu: %ux%u, %s", (unsigned long long)id, w, h, formatText(format));
    return true;
  }

  int beginTiming() {
    if (!opt.timeCopies) return -1;
    Timing &t = timing[timingNext];
    if (t.pending) return -1;   /* its answer has not come back yet: this copy goes untimed */
    if (!t.disjoint.get()) {
      D3D11_QUERY_DESC q{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
      D3D11_QUERY_DESC s{D3D11_QUERY_TIMESTAMP, 0};
      if (FAILED(device->CreateQuery(&q, t.disjoint.put())) || FAILED(device->CreateQuery(&s, t.begin.put())) ||
          FAILED(device->CreateQuery(&s, t.end.put()))) {
        opt.timeCopies = false;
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
      std::lock_guard<std::mutex> g(m);
      copyMs[copyCount % kCopyTimes] = ms;
      copyCount++;
    }
  }

  /* one captured frame into a free shared slot, the fence signalled after the copy */
  void copyFrame(ID3D11Texture2D *src, uint32_t w, uint32_t h, DXGI_FORMAT format, uint64_t stampNs, uint64_t arrivalNs) {
    if (!wants.load()) {
      std::lock_guard<std::mutex> g(m);
      st.skippedIdle++;
      return;
    }
    if (!ensureSlots(w, h, format)) {
      std::lock_guard<std::mutex> g(m);
      st.skippedHeld++;
      return;
    }
    int slot;
    {
      std::lock_guard<std::mutex> g(m);
      slot = ring.pickFree();
      if (slot < 0) {
        st.skippedHeld++;
        return;
      }
    }
    const int t = beginTiming();
    const D3D11_BOX box{0, 0, 0, w, h, 1};
    context->CopySubresourceRegion(slotTex[(uint32_t)slot].get(), 0, 0, 0, 0, src, 0, &box);
    endTiming(t);
    context4->Signal(d3dFence.get(), ++fenceValue);
    context->Flush();
    SlotInfo info;
    info.fenceValue = fenceValue, info.stampNs = stampNs, info.arrivalNs = arrivalNs;
    info.width = w, info.height = h;
    {
      std::lock_guard<std::mutex> g(m);
      info.generation = gen.id;
      ring.publish((uint32_t)slot, info);
      st.copied++;
    }
    SetEvent(publishEvent);
    collectTimings();
  }

  void countArrival() {
    std::lock_guard<std::mutex> g(m);
    st.arrived++;
  }

  Backend chooseBackend() const {
    if (opt.backend != Backend::Auto) return opt.backend;
    if (!supported()) return Backend::Duplication;
    if (opt.window && exclusiveFullscreen(opt.window)) return Backend::Duplication;
    return Backend::Wgc;
  }

  void configure(capture::IGraphicsCaptureSession *session) {
    bool cursorOff = false, borderOff = false, minSet = false;
    HRESULT hr;
    Com<capture::IGraphicsCaptureSession2> s2;
    if (SUCCEEDED(as(session, s2))) {
      if (SUCCEEDED(hr = s2->put_IsCursorCaptureEnabled(opt.cursor ? 1 : 0)))
        cursorOff = !opt.cursor;
      else
        log("the cursor setting was refused (0x%08lx)", (unsigned long)hr);
    } else {
      log("no cursor setting on this Windows (needs 10 2004): the cursor is captured");
    }
    Com<capture::IGraphicsCaptureSession3> s3;
    if (SUCCEEDED(as(session, s3))) {
      if (SUCCEEDED(hr = s3->put_IsBorderRequired(opt.border ? 1 : 0)))
        borderOff = !opt.border;
      else
        log("the border setting was refused (0x%08lx): Windows draws its capture border", (unsigned long)hr);
    } else {
      log("no border setting on this Windows (needs 11): Windows draws its capture border");
    }
    if (opt.minUpdateIntervalUs) {
      Com<CaptureSessionMinInterval> s5;
      if (SUCCEEDED(as(session, s5))) {
        foundation::TimeSpan ts{};
        ts.Duration = (INT64)opt.minUpdateIntervalUs * 10;
        if (SUCCEEDED(hr = s5->put_MinUpdateInterval(ts)))
          minSet = true;
        else
          log("MinUpdateInterval was refused (0x%08lx): at most 60 frames a second", (unsigned long)hr);
      } else {
        log("no MinUpdateInterval on this Windows (needs 11 24H2): at most 60 frames a second");
      }
    }
    std::lock_guard<std::mutex> g(m);
    st.cursorOff = cursorOff, st.borderOff = borderOff, st.minIntervalSet = minSet;
  }

  Ended runWgc() {
    Com<CaptureItemInterop> interop;
    Com<capture::IGraphicsCaptureItem> item;
    HRESULT hr = factory(L"Windows.Graphics.Capture.GraphicsCaptureItem", interop);
    if (SUCCEEDED(hr))
      hr = opt.window ? interop->CreateForWindow(opt.window, __uuidof(capture::IGraphicsCaptureItem), reinterpret_cast<void **>(item.put()))
                      : interop->CreateForMonitor(opt.monitor, __uuidof(capture::IGraphicsCaptureItem), reinterpret_cast<void **>(item.put()));
    if (FAILED(hr)) return fail(opt.window ? "could not capture the window" : "could not capture the monitor", hr), Ended::Failed;
    Size poolSize{};
    if (FAILED(hr = item->get_Size(&poolSize)) || poolSize.Width <= 0 || poolSize.Height <= 0)
      return fail("the capture has no size", FAILED(hr) ? hr : E_INVALIDARG), Ended::Failed;
    const bool fp16 = opt.hdr == Hdr::On || (opt.hdr == Hdr::Auto && monitorHdr(targetMonitor()));
    const auto pixelFormat = fp16 ? direct::DirectXPixelFormat_R16G16B16A16Float : direct::DirectXPixelFormat_B8G8R8A8UIntNormalized;
    Com<capture::IDirect3D11CaptureFramePoolStatics2> pools;
    Com<capture::IDirect3D11CaptureFramePool> pool;
    Com<capture::IGraphicsCaptureSession> session;
    Com<FrameEvent> arrived;
    Com<CloseEvent> closedEvent;
    EventRegistrationToken frameToken{}, closeToken{};
    bool subscribedFrame = false, subscribedClose = false;
    auto cleanup = [&] {
      if (subscribedFrame) pool->remove_FrameArrived(frameToken);
      if (subscribedClose) item->remove_Closed(closeToken);
      closeObject(session.get());
      closeObject(pool.get());
    };
    if (FAILED(hr = factory(L"Windows.Graphics.Capture.Direct3D11CaptureFramePool", pools)) ||
        FAILED(hr = pools->CreateFreeThreaded(winrtDevice.get(), pixelFormat, (INT32)kPoolBuffers, poolSize, pool.put())) ||
        FAILED(hr = pool->CreateCaptureSession(item.get(), session.put())) || FAILED(hr = FrameEvent::create(false, arrived)) ||
        FAILED(hr = CloseEvent::create(true, closedEvent)))
      return cleanup(), fail("could not start the capture", hr), Ended::Failed;
    if (SUCCEEDED(hr = item->add_Closed(closedEvent.get(), &closeToken))) subscribedClose = true;
    if (SUCCEEDED(hr)) hr = pool->add_FrameArrived(arrived.get(), &frameToken);
    if (SUCCEEDED(hr)) subscribedFrame = true;
    if (FAILED(hr)) return cleanup(), fail("could not watch the capture", hr), Ended::Failed;
    configure(session.get());
    if (FAILED(hr = session->StartCapture())) return cleanup(), fail("could not start the capture", hr), Ended::Failed;
    {
      std::lock_guard<std::mutex> g(m);
      st.running = Backend::Wgc;
    }
    log("capturing %s %p with windows graphics capture: %dx%d, %s", opt.window ? "window" : "monitor",
        opt.window ? (void *)opt.window : (void *)opt.monitor, (int)poolSize.Width, (int)poolSize.Height,
        fp16 ? "FP16 scRGB (HDR monitor)" : "BGRA8");

    Ended ended = Ended::Stop;
    ULONGLONG nextCheck = GetTickCount64() + kCheckMs;
    for (;;) {
      HANDLE handles[] = {stopEvent, closedEvent->handle(), arrived->handle()};
      const DWORD w = WaitForMultipleObjects(3, handles, FALSE, kCheckMs);
      if (w == WAIT_OBJECT_0) break;
      if (w == WAIT_OBJECT_0 + 1 || (opt.window && !IsWindow(opt.window))) {
        log("the captured %s closed", opt.window ? "window" : "monitor");
        ended = Ended::Closed;
        break;
      }
      if (GetTickCount64() >= nextCheck) {
        nextCheck = GetTickCount64() + kCheckMs;
        if (opt.backend == Backend::Auto && opt.window && exclusiveFullscreen(opt.window)) {
          log("the window went exclusive fullscreen: switching to desktop duplication");
          ended = Ended::Switch;
          break;
        }
      }
      if (w != WAIT_OBJECT_0 + 2) continue;
      /* the newest frame; the older ones are closed unseen */
      CapturedFrame newest;
      bool readFailed = false;
      for (uint32_t i = 0; i < kPoolBuffers + 1; ++i) {
        CapturedFrame next;
        if (FAILED(hr = pool->TryGetNextFrame(next.value.put()))) {
          readFailed = true;
          break;
        }
        if (!next.value.get()) break;
        countArrival();
        newest.value.swap(next.value);
      }
      if (readFailed) {
        if (hr == RO_E_CLOSED || (opt.window && !IsWindow(opt.window))) {
          log("the captured %s closed", opt.window ? "window" : "monitor");
          ended = Ended::Closed;
        } else {
          fail("could not read a captured frame", hr);
          ended = Ended::Failed;
        }
        break;
      }
      if (!newest.value.get()) continue;
      const uint64_t arrival = nowNs();
      Size size{};
      foundation::TimeSpan when{};
      if (FAILED(newest.value->get_ContentSize(&size)) || size.Width <= 0 || size.Height <= 0) continue;
      newest.value->get_SystemRelativeTime(&when);
      if (size.Width != poolSize.Width || size.Height != poolSize.Height) {
        /* a resize: this frame may still be cropped to the old pool; wait for one of the new size (Codex) */
        newest.close();
        if (FAILED(hr = pool->Recreate(winrtDevice.get(), pixelFormat, (INT32)kPoolBuffers, size))) {
          fail("could not resize the capture", hr);
          ended = Ended::Failed;
          break;
        }
        poolSize = size;
        loggedUndersized = false;
        continue;
      }
      Com<direct::Direct3D11::IDirect3DSurface> surface;
      Com<DxgiInterfaceAccess> access;
      Com<ID3D11Texture2D> texture;
      if (FAILED(newest.value->get_Surface(surface.put())) || FAILED(as(surface.get(), access)) ||
          FAILED(access->GetInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void **>(texture.put()))))
        continue;
      D3D11_TEXTURE2D_DESC desc{};
      texture->GetDesc(&desc);
      if (desc.Width < (UINT)size.Width || desc.Height < (UINT)size.Height) {
        /* WGC can announce the new size while it still hands a texture of the old one (Codex) */
        if (!loggedUndersized) log("skipping a capture surface smaller than its content (%ux%u for %dx%d)", desc.Width, desc.Height,
                                   (int)size.Width, (int)size.Height);
        loggedUndersized = true;
        continue;
      }
      copyFrame(texture.get(), (uint32_t)size.Width, (uint32_t)size.Height, desc.Format, framesrc::wgcTimeNs(when.Duration), arrival);
    }
    cleanup();
    return ended;
  }

  Ended runDuplication() {
    const HMONITOR monitor = targetMonitor();
    Com<IDXGIDevice> dxgiDevice;
    Com<IDXGIAdapter> adapter;
    Com<IDXGIOutput> output;
    if (SUCCEEDED(as(device.get(), dxgiDevice)) && SUCCEEDED(dxgiDevice->GetAdapter(adapter.put())))
      for (UINT i = 0;; ++i) {
        Com<IDXGIOutput> o;
        if (adapter->EnumOutputs(i, o.put()) != S_OK) break;
        DXGI_OUTPUT_DESC od{};
        if (SUCCEEDED(o->GetDesc(&od)) && od.Monitor == monitor) {
          output.swap(o);
          break;
        }
      }
    if (!output.get()) {
      if (!loggedDuplicationAway) log("desktop duplication: the monitor is not on the viewer's card, so it cannot be duplicated here");
      loggedDuplicationAway = true;
      if (opt.backend == Backend::Duplication) return fail("the monitor is not on the viewer's card", DXGI_ERROR_UNSUPPORTED), Ended::Failed;
      /* Auto: wait for the window to leave exclusive fullscreen */
      return WaitForSingleObject(stopEvent, 500) == WAIT_OBJECT_0 ? Ended::Stop : Ended::Switch;
    }
    const bool fp16 = opt.hdr == Hdr::On || (opt.hdr == Hdr::Auto && monitorHdr(monitor));
    Com<IDXGIOutputDuplication> dup;
    auto duplicate = [&]() -> HRESULT {
      dup.clear();
      Com<IDXGIOutput5> output5;
      if (SUCCEEDED(as(output.get(), output5))) {
        const DXGI_FORMAT formats[] = {DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_B8G8R8A8_UNORM};
        const HRESULT hr = output5->DuplicateOutput1(device.get(), 0, fp16 ? 2 : 1, fp16 ? formats : formats + 1, dup.put());
        if (SUCCEEDED(hr)) return hr;
      }
      Com<IDXGIOutput1> output1;
      HRESULT hr = as(output.get(), output1);
      if (SUCCEEDED(hr)) hr = output1->DuplicateOutput(device.get(), dup.put());
      return hr;
    };
    HRESULT hr = duplicate();
    if (FAILED(hr)) return fail("could not duplicate the monitor", hr), Ended::Failed;
    {
      std::lock_guard<std::mutex> g(m);
      st.running = Backend::Duplication, st.cursorOff = true, st.borderOff = true, st.minIntervalSet = false;
    }
    DXGI_OUTDUPL_DESC dd{};
    dup->GetDesc(&dd);
    log("capturing monitor %p with desktop duplication: %ux%u, %s%s", (void *)monitor, dd.ModeDesc.Width, dd.ModeDesc.Height,
        formatText(dd.ModeDesc.Format), dd.Rotation > DXGI_MODE_ROTATION_IDENTITY ? ", rotated (not turned back)" : "");
    ULONGLONG nextCheck = GetTickCount64() + kCheckMs;
    for (;;) {
      if (stopping()) return Ended::Stop;
      if (opt.window && !IsWindow(opt.window)) {
        log("the captured window closed");
        return Ended::Closed;
      }
      if (GetTickCount64() >= nextCheck) {
        nextCheck = GetTickCount64() + kCheckMs;
        if (opt.backend == Backend::Auto && opt.window && !exclusiveFullscreen(opt.window)) {
          log("the window left exclusive fullscreen: back to windows graphics capture");
          return Ended::Switch;
        }
      }
      DXGI_OUTDUPL_FRAME_INFO info{};
      Com<IDXGIResource> res;
      hr = dup->AcquireNextFrame(100, &info, res.put());
      if (hr == DXGI_ERROR_WAIT_TIMEOUT) continue;
      if (hr == DXGI_ERROR_ACCESS_LOST) {
        /* a mode change, a desktop switch, a fullscreen application taking over: duplicate again */
        if (FAILED(hr = duplicate())) {
          if (WaitForSingleObject(stopEvent, 250) == WAIT_OBJECT_0) return Ended::Stop;
          if (FAILED(hr = duplicate())) return fail("could not duplicate the monitor again", hr), Ended::Failed;
        }
        continue;
      }
      if (FAILED(hr)) return fail("could not read a duplicated frame", hr), Ended::Failed;
      if (info.LastPresentTime.QuadPart) {   /* zero: only the pointer moved */
        countArrival();
        Com<ID3D11Texture2D> texture;
        if (SUCCEEDED(as(res.get(), texture))) {
          D3D11_TEXTURE2D_DESC desc{};
          texture->GetDesc(&desc);
          copyFrame(texture.get(), desc.Width, desc.Height, desc.Format, qpcNs(info.LastPresentTime.QuadPart), nowNs());
        }
      }
      res.clear();
      dup->ReleaseFrame();
    }
  }

  void run() {
    const HRESULT ro = RoInitialize(RO_INIT_MULTITHREADED);
    startOk = initDevice();
    SetEvent(readyEvent);
    if (startOk) {
      running = true;
      while (!stopping()) {
        const Ended e = chooseBackend() == Backend::Duplication ? runDuplication() : runWgc();
        if (e != Ended::Switch) {
          if (e == Ended::Closed) {
            std::lock_guard<std::mutex> g(m);
            closed = true;
          }
          break;
        }
      }
      running = false;
    }
    for (auto &t : slotTex) t.clear();
    for (auto &t : timing) t.disjoint.clear(), t.begin.clear(), t.end.clear();
    winrtDevice.clear();
    d3dFence.clear();
    context4.clear();
    context.clear();
    device.clear();
    if (SUCCEEDED(ro)) RoUninitialize();
  }
};

/* ---- free functions ------------------------------------------------------------------------------------------------- */

bool supported() {
  const HRESULT ro = RoInitialize(RO_INIT_MULTITHREADED);
  boolean yes = 0;
  {
    Com<capture::IGraphicsCaptureSessionStatics> statics;
    if (SUCCEEDED(factory(L"Windows.Graphics.Capture.GraphicsCaptureSession", statics))) statics->IsSupported(&yes);
  }
  if (SUCCEEDED(ro)) RoUninitialize();
  return yes != 0;
}

bool excludeFromCapture(HWND window, bool exclude) {
  if (!window) return false;
  if (!exclude) return SetWindowDisplayAffinity(window, WDA_NONE) != 0;
  if (SetWindowDisplayAffinity(window, WDA_EXCLUDEFROMCAPTURE)) return true;
  return SetWindowDisplayAffinity(window, WDA_MONITOR) != 0;   /* before Windows 10 2004: black instead of left out */
}

bool exclusiveFullscreen(HWND window) {
  QUERY_USER_NOTIFICATION_STATE state{};
  if (!window || FAILED(SHQueryUserNotificationState(&state)) || state != QUNS_RUNNING_D3D_FULL_SCREEN) return false;
  const HWND fg = GetForegroundWindow();
  return fg && (fg == window || GetAncestor(fg, GA_ROOTOWNER) == GetAncestor(window, GA_ROOTOWNER));
}

/* ---- WgcFrameSource ------------------------------------------------------------------------------------------------- */

WgcFrameSource::WgcFrameSource(const VulkanDevice &vk, const Options &options) : d_(new Impl) {
  d_->opt = options;
  d_->vk = vk;
  d_->haveVulkan = d_->fn.load(vk);
  if (vk.device && !d_->haveVulkan) d_->log("the Vulkan device lacks the win32 external memory or semaphore functions: no images");
  d_->stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  d_->readyEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  d_->publishEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
}

WgcFrameSource::~WgcFrameSource() {
  if (d_->stopEvent) SetEvent(d_->stopEvent);
  if (d_->worker.joinable()) d_->worker.join();
  {
    std::lock_guard<std::mutex> g(d_->m);
    if (d_->haveVulkan) {
      d_->dropImports();
      if (d_->fence) d_->fn.destroySemaphore(d_->vk.device, d_->fence, nullptr);
      d_->fence = VK_NULL_HANDLE;
    }
    for (HANDLE x : d_->gen.handles)
      if (x) CloseHandle(x);
    d_->gen.handles = {};
    if (d_->fenceHandle) CloseHandle(d_->fenceHandle);
    d_->fenceHandle = nullptr;
  }
  for (HANDLE x : {d_->stopEvent, d_->readyEvent, d_->publishEvent})
    if (x) CloseHandle(x);
}

bool WgcFrameSource::start() {
  if (d_->worker.joinable()) return d_->startOk;
  if (!d_->opt.window && !d_->opt.monitor) {
    d_->err = "no window or monitor to capture";
    return false;
  }
  if (!d_->stopEvent || !d_->readyEvent || !d_->publishEvent) {
    d_->err = "could not make the capture's events";
    return false;
  }
  d_->worker = std::thread([this] { d_->run(); });
  WaitForSingleObject(d_->readyEvent, INFINITE);
  return d_->startOk;
}

bool WgcFrameSource::latest(uint64_t after, framesrc::Frame &out) {
  Impl &d = *d_;
  std::lock_guard<std::mutex> g(d.m);
  if (!d.gen.id) return false;
  if (d.haveVulkan && d.importedGen != d.gen.id && d.failedGen != d.gen.id && !d.importGeneration()) {
    d.dropImports();
    d.failedGen = d.gen.id;   /* tried again on the next generation */
  }
  SlotInfo s;
  uint32_t slot = 0;
  if (!d.ring.take(after, s, slot)) return false;
  if (s.generation != d.gen.id) {
    d.ring.release(s.seq);
    return false;
  }
  /* The capture thread publishes a slot right after it submits the copy, so the copy usually has not run on the card yet. Such a
     frame is not handed out: the wait on the fence would sit on the viewer's one queue, in front of the weave and the present,
     while our D3D11 context waits for the game's time slice. It is taken on a later turn (or a newer one is), as the hook does */
  const bool vulkanImage = d.haveVulkan && d.importedGen == d.gen.id;
  if (vulkanImage) {
    uint64_t reached = 0;
    if (d.fn.counterValue(d.vk.device, d.fence, &reached) == VK_SUCCESS && reached < s.fenceValue) {
      d.ring.release(s.seq);
      d.st.notReady++;
      return false;
    }
  }
  out = framesrc::Frame{};
  out.kind = framesrc::Kind::Wgc;
  if (vulkanImage) {
    out.image = d.images[slot], out.view = d.views[slot];
    out.wait = d.fence, out.waitValue = s.fenceValue;
    out.acquireFromExternal = true;
  }
  out.format = vulkanFormat(d.gen.format);
  out.width = s.width, out.height = s.height;
  out.srgb = false;   /* desktop pixels, as Linux's capture gives them */
  out.timing.seq = s.seq;
  out.timing.presentNs = s.stampNs;   /* when the desktop composed it: the source's own beat */
  out.timing.arrivalNs = s.arrivalNs;
  out.timing.presentIndex = 0;
  d.st.taken++;
  return true;
}

void WgcFrameSource::release(const framesrc::Frame &f) {
  std::lock_guard<std::mutex> g(d_->m);
  d_->ring.release(f.timing.seq);
}

void WgcFrameSource::beat(bool wants, double refreshHz) {
  d_->wants = wants;
  (void)refreshHz;
}

bool WgcFrameSource::alive() const {
  if (!d_->running.load()) return false;
  std::lock_guard<std::mutex> g(d_->m);
  return !d_->closed && (!d_->opt.window || IsWindow(d_->opt.window));
}

Stats WgcFrameSource::stats() const {
  std::lock_guard<std::mutex> g(d_->m);
  Stats s = d_->st;
  const size_t n = std::min(d_->copyCount, kCopyTimes);
  const Summary c = summarize(std::vector<double>(d_->copyMs.begin(), d_->copyMs.begin() + n));
  s.copyMeanMs = c.mean, s.copyP99Ms = c.p99, s.copyMaxMs = c.max, s.copiesTimed = d_->copyCount;
  return s;
}

std::string WgcFrameSource::error() const {
  std::lock_guard<std::mutex> g(d_->m);
  return d_->err;
}

bool WgcFrameSource::hdr() const {
  std::lock_guard<std::mutex> g(d_->m);
  return d_->st.hdr;
}

HANDLE WgcFrameSource::frameEvent() const { return d_->publishEvent; }

std::string WgcFrameSource::describe() const {
  const Stats s = stats();
  const std::string e = error();
  char line[384];
  std::snprintf(line, sizeof line, "%s: %s %p, %ux%u%s, %llu copied, %llu skipped, copy %.2f ms%s%s%s",
                backendText(s.running == Backend::Auto ? Backend::Wgc : s.running), d_->opt.window ? "window" : "monitor",
                d_->opt.window ? (void *)d_->opt.window : (void *)d_->opt.monitor, s.width, s.height, s.hdr ? " FP16" : "",
                (unsigned long long)s.copied, (unsigned long long)(s.skippedHeld + s.skippedIdle), s.copyMeanMs,
                alive() ? "" : " · stopped", e.empty() ? "" : " · ", e.c_str());
  return line;
}

}  // namespace wgc
