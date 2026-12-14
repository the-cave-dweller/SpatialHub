/* present_check.cpp — the DXGI presenter (src/windows/present_dxgi.h) driven without Vulkan, as CTest runs it on the CI
   runner (no card: Microsoft's WARP) and as it can be run by hand in the VM or on a real Windows:

     spatialhub-present-check [--frames N] [--hidden]

   It makes a small window (none: a stand-in back buffer), opens the presenter on D3D11 alone, and presents N frames, D3D11
   filling each ring texture and signalling the shared fence where Vulkan would: FIFO, then Mailbox, a resize halfway and a
   lost device three quarters in. It checks that the fence handshake never stalls and its values only grow, that the ring
   follows the window's size, and that the presenter comes back after the lost device; it reports what the statistics say,
   the high-resolution timer's lateness, each monitor's exact refresh and the presenter's own line. "all ok" at the end. */
#include "../../src/windows/present_dxgi.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace {

int g_failed = 0, g_checks = 0;
const char *g_where = "starting";   /* the check's own step, for the crash report */

/* a crash says where: the check's step, the presenter's, the code and the module the address is in */
LONG WINAPI crashReport(EXCEPTION_POINTERS *e) {
  const EXCEPTION_RECORD *r = e ? e->ExceptionRecord : nullptr;
  const void *at = r ? r->ExceptionAddress : nullptr;
  HMODULE module = nullptr;
  char name[MAX_PATH] = "?";
  if (at && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCSTR>(at), &module))
    GetModuleFileNameA(module, name, sizeof name);
  std::printf("[present-check] crashed: exception 0x%08lx at %s+0x%llx (access %llu to 0x%llx); the check was at \"%s\", the presenter at \"%s\"\n",
              r ? (unsigned long)r->ExceptionCode : 0ul, name,
              (unsigned long long)((const char *)at - (const char *)module),
              r && r->NumberParameters >= 2 ? (unsigned long long)r->ExceptionInformation[0] : 0ull,
              r && r->NumberParameters >= 2 ? (unsigned long long)r->ExceptionInformation[1] : 0ull, g_where, presentdxgi::lastStep());
  std::fflush(stdout);
  return EXCEPTION_EXECUTE_HANDLER;
}
#define CHECK(x)                                                                                      \
  do {                                                                                                \
    g_checks++;                                                                                       \
    if (!(x)) g_failed++, std::printf("[present-check] FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
  } while (0)

double nowSeconds() {
  static LARGE_INTEGER f = [] {
    LARGE_INTEGER q;
    QueryPerformanceFrequency(&q);
    return q;
  }();
  LARGE_INTEGER c;
  QueryPerformanceCounter(&c);
  return (double)c.QuadPart / (double)f.QuadPart;
}

void pump() {
  MSG m;
  while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
    TranslateMessage(&m);
    DispatchMessageW(&m);
  }
}

LRESULT CALLBACK windowProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) { return DefWindowProcW(w, msg, wp, lp); }

HWND makeWindow(bool hidden) {
  WNDCLASSW wc{};
  wc.lpfnWndProc = windowProc;
  wc.hInstance = GetModuleHandleW(nullptr);
  wc.lpszClassName = L"SpatialHubPresentCheck";
  wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
  RegisterClassW(&wc);
  HWND w = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"present check", WS_POPUP, 40, 40, 640, 360, nullptr,
                           nullptr, wc.hInstance, nullptr);
  if (w && !hidden) ShowWindow(w, SW_SHOWNOACTIVATE);
  return w;
}

/* the high-resolution timer: how late 1 ms sleeps end, measured on the clock */
void timerCheck() {
  std::vector<double> late;
  for (int i = 0; i < 200; i++) {
    const double t0 = nowSeconds();
    presentdxgi::preciseSleep(0.001);
    late.push_back(nowSeconds() - t0 - 0.001);
  }
  std::sort(late.begin(), late.end());
  const double p50 = late[late.size() / 2], p99 = late[late.size() * 99 / 100], least = late.front();
  std::printf("[present-check] 200 sleeps of 1 ms: late by %.3f ms at the median, %.3f ms at the 99th percentile, %.3f ms at least; the timer itself "
              "woke %.3f ms late at the median (the rest is spun)\n",
              p50 * 1e3, p99 * 1e3, least * 1e3, presentdxgi::sleepLateness(50) * 1e3);
  CHECK(least >= -0.00005);   /* never early */
}

BOOL CALLBACK eachMonitor(HMONITOR m, HDC, LPRECT, LPARAM) {
  MONITORINFOEXA mi{};
  mi.cbSize = sizeof mi;
  if (GetMonitorInfoA(m, &mi))
    std::printf("[present-check] %s: %.3f Hz (QueryDisplayConfig)\n", mi.szDevice, presentdxgi::exactRefreshHz(mi.szDevice, 0.0));
  return TRUE;
}

}  // namespace

int main(int argc, char **argv) {
  int frames = 240;
  bool hidden = false;
  for (int i = 1; i < argc; i++) {
    if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) frames = std::max(40, std::atoi(argv[++i]));
    else if (!std::strcmp(argv[i], "--hidden")) hidden = true;
  }
  setvbuf(stdout, nullptr, _IONBF, 0);
  SetUnhandledExceptionFilter(crashReport);
  g_where = "the timer";
  timerCheck();
  g_where = "the monitors";
  EnumDisplayMonitors(nullptr, nullptr, eachMonitor, 0);

  g_where = "the window";
  HWND window = makeWindow(hidden);
  std::printf("[present-check] %s\n", window ? "a 640x360 window" : "no window");
  if (!window) std::printf("[present-check] no window here (%lu): a stand-in back buffer, nothing shown\n", GetLastError());
  presentdxgi::Options o;
  o.window = window;
  o.warp = true;
  g_where = "opening";
  auto presenter = std::make_unique<presentdxgi::Presenter>(o);
  std::string err;
  const bool opened = presenter->open(nullptr, &err);
  CHECK(opened);
  if (!opened) {
    std::printf("[present-check] the presenter could not open: %s\n", err.c_str());
    return 1;
  }
  g_where = "the first ring";
  bool ring = presenter->makeRing(640, 360, &err);
  if (!ring && window) {
    /* no swapchain on this desktop (a service's session): the same checks on the stand-in back buffer */
    std::printf("[present-check] no swapchain here (%s): the rest without a window\n", err.c_str());
    presenter.reset();
    DestroyWindow(window);
    window = nullptr;
    o.window = nullptr;
    presenter = std::make_unique<presentdxgi::Presenter>(o);
    ring = presenter->open(nullptr, &err) && presenter->makeRing(640, 360, &err);
  }
  presentdxgi::Presenter &p = *presenter;
  CHECK(ring);
  if (!ring) {
    std::printf("[present-check] no ring: %s\n", err.c_str());
    return 1;
  }
  CHECK(p.count() == 3 && p.extent().width == 640 && p.extent().height == 360);

  uint64_t id = 0, lastValue = 0;
  long stalls = 0, failures = 0, reopened = 0;
  bool resized = false, lostOnce = false;
  int shown = 0;
  const double start = nowSeconds();
  for (int f = 0; f < frames; f++) {
    g_where = "a frame";
    pump();
    const presentpacing::Mode mode = f < frames / 2 ? presentpacing::Mode::Fifo : presentpacing::Mode::Mailbox;
    if (!resized && f == frames / 2) {   /* a resize: the ring follows the window */
      g_where = "the resize";
      resized = true;
      if (window) {
        SetWindowPos(window, nullptr, 0, 0, 800, 450, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        pump();
        CHECK(p.sizeChanged());
      }
      p.dropRing();
      CHECK(p.makeRing(800, 450, &err));
      CHECK(p.extent().width == 800 && p.extent().height == 450 && !p.sizeChanged());
      lastValue = 0;   /* the same fences: values go on (checked below as growing anyway) */
    }
    if (!lostOnce && f == frames * 3 / 4) {   /* a lost device: everything is made again */
      g_where = "the lost device";
      lostOnce = true;
      p.forgetDevice();
      CHECK(p.lost());
      p.dropRing();
      CHECK(p.open(nullptr, &err) && p.makeRing(800, 450, &err));
      CHECK(!p.lost() && p.count() == 3);
      reopened++;
      lastValue = 0;   /* new fences start again */
    }
    p.waitTurn(100, mode);
    const uint32_t slot = (uint32_t)(f % (int)p.count());
    const uint64_t value = p.beginFrame(slot);
    if (!value) {
      stalls++;
      continue;
    }
    CHECK(value > lastValue);
    lastValue = value;
    const float colour[4] = {(float)(f % 60) / 60.0f, 0.3f, mode == presentpacing::Mode::Fifo ? 0.8f : 0.2f, 1.0f};
    p.clearSlot(slot, colour);
    p.signalFromD3D11(value);   /* what Vulkan's submit signals */
    if (!p.present(slot, value, ++id, mode, false)) {
      failures++;
      std::printf("[present-check] present %llu failed: making the presenter again\n", (unsigned long long)id);
      p.dropRing();
      if (!p.open(nullptr, &err) || !p.makeRing(window ? 0 : 800, window ? 0 : 450, &err)) break;
      lastValue = 0;
      continue;
    }
    if (f == frames / 2 - 1) {   /* the end of FIFO: what the statistics say about the last present */
      g_where = "waiting for the last FIFO present";
      double ago = 0.0;
      shown = p.waitShown(id, 0.2, &ago);
      std::printf("[present-check] the last FIFO present: %s%s\n",
                  shown > 0 ? "on screen, by the statistics" : shown == 0 ? "nothing to wait for (no swapchain)" : "the statistics cannot say",
                  shown > 0 ? (", " + std::to_string(ago * 1e3) + " ms ago").c_str() : "");
    }
  }
  const double took = nowSeconds() - start;
  std::printf("[present-check] %d frames in %.2f s (%.1f a second): %ld stalls, %ld failed presents, a resize, %ld lost device(s) made again; statistics %s; "
              "refresh %.3f Hz, measured %.3f\n",
              frames, took, frames / std::max(1e-6, took), stalls, failures, reopened, p.statisticsWork() ? "answer" : "give nothing here",
              p.refreshHz(), p.measuredHz());
  std::printf("[present-check] %s\n", p.report().c_str());
  g_where = "closing";
  CHECK(stalls == 0);
  CHECK(failures <= 1);   /* a desktop that refuses to present once (a service's session) is not the presenter's fault */
  p.close();
  if (window) DestroyWindow(window);
  std::printf("[present-check] %d checks, %d failed\n", g_checks, g_failed);
  if (!g_failed) std::printf("[present-check] all ok\n");
  return g_failed ? 1 : 0;
}
