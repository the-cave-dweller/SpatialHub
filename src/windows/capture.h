#pragma once
/* capture.h — Windows Graphics Capture as a frame source: src/frame_source.h's Wgc (docs/PORT-WINDOWS.md, «Frame
   sources»). The source for what nothing is injected into: a game on the anticheat list, a 32-bit game, a disabled hook, a
   window that is not a game, a whole monitor.

   How a frame gets to the viewer:
     - WGC captures a window (HWND) or a monitor (HMONITOR) into a free-threaded frame pool on a D3D11 device of our own,
       made on the viewer's card (the adapter whose LUID is the Vulkan device's). A capture thread takes the newest frame,
       copies it on the card into one of three textures created SHARED_NTHANDLE, and signals a shared D3D11 fence. The
       viewer imports the textures (VK_KHR_external_memory_win32, D3D11_TEXTURE handles, dedicated allocations) and the
       fence as a timeline semaphore (VK_KHR_external_semaphore_win32) once per generation, the same handshake as the hook's
       (capa/dx_share.h): latest() hands out the newest slot with the fence value to wait for, held until release().
     - Each frame is stamped with WGC's SystemRelativeTime (when the desktop composed it, on the QueryPerformanceCounter
       clock) through framesrc::wgcTimeNs, so PresentClock and Weft see the source's own beat rather than our pickup.
     - The session asks for no yellow border (IsBorderRequired, Windows 11), no cursor (IsCursorCaptureEnabled) and a lower
       MinUpdateInterval where the system has it (Windows 11 24H2): WGC otherwise caps a capture at 60 frames a second.
     - An HDR monitor (advanced color on) is captured in FP16 scRGB (R16G16B16A16_SFLOAT, linear); hdr() says so.
     - Exclusive fullscreen (a D3D9 game that still takes the monitor) shows WGC nothing: with Backend::Auto and a window
       target, while that window is the exclusive-fullscreen foreground the source switches to DXGI Desktop Duplication of
       its monitor (only when the monitor is on the viewer's card), and back when it leaves.
   excludeFromCapture() keeps the viewer's own window out of every capture (WDA_EXCLUDEFROMCAPTURE), so capturing the
   monitor the viewer covers shows what is under it.

   The Vulkan device must have VK_KHR_external_memory_win32, VK_KHR_external_semaphore_win32 and timeline semaphores (Vulkan
   1.2). Its functions are reached through `getInstanceProcAddr` (or vulkan-1.dll's), so this links without the loader;
   with no Vulkan device the source still captures, copies and counts (latest() then gives frames without an image: the
   probe's mode). Windows only; the bookkeeping is capture_slots.h, tested on Linux. tools/windows/wgc_probe.cpp measures a
   capture (frames a second, copy time on the card, stamp jitter). */
#include "../frame_source.h"
#include "capture_slots.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <vulkan/vulkan.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace wgc {

struct VulkanDevice {
  VkInstance instance = VK_NULL_HANDLE;
  VkPhysicalDevice physical = VK_NULL_HANDLE;
  VkDevice device = VK_NULL_HANDLE;
  PFN_vkGetInstanceProcAddr getInstanceProcAddr = nullptr;   /* null: vulkan-1.dll's, which the viewer has loaded */
};

enum class Backend : uint8_t { Auto, Wgc, Duplication };
enum class Hdr : uint8_t { Auto, Off, On };

const char *backendText(Backend b);

struct Options {
  HWND window = nullptr;          /* the window to capture, or */
  HMONITOR monitor = nullptr;     /* the monitor */
  Backend backend = Backend::Auto;
  Hdr hdr = Hdr::Auto;            /* Auto: FP16 when the captured monitor has advanced color on */
  bool cursor = false;
  bool border = false;
  uint32_t minUpdateIntervalUs = 1000;   /* 0: the system's default (60 frames a second at most) */
  bool timeCopies = true;                /* D3D11 timestamp queries around each copy */
  /* one line without the newline, already carrying the "[wgc] " tag; default: standard error */
  std::function<void(const char *)> log;
};

struct Stats {
  uint64_t arrived = 0;        /* frames the capture delivered */
  uint64_t copied = 0;         /* copied into a shared slot */
  uint64_t skippedHeld = 0;    /* no free slot (the viewer held two) */
  uint64_t skippedIdle = 0;    /* the viewer did not want frames */
  uint64_t taken = 0;          /* handed to the viewer */
  uint64_t notReady = 0;       /* turns that found the newest slot's copy not yet done on the card (taken a turn later) */
  uint64_t generations = 0;    /* sets of shared textures made (size or format changes) */
  double copyMeanMs = 0.0, copyP99Ms = 0.0, copyMaxMs = 0.0;   /* on the card, over the last 256 timed copies */
  uint64_t copiesTimed = 0;
  uint32_t width = 0, height = 0;
  VkFormat format = VK_FORMAT_UNDEFINED;
  Backend running = Backend::Auto;   /* Wgc or Duplication once started */
  bool hdr = false;
  bool borderOff = false, cursorOff = false, minIntervalSet = false;
};

/* Windows Graphics Capture is there (Windows 10 1903 or newer, not a server core) */
bool supported();
/* keep `window` out of every capture and duplication (WDA_EXCLUDEFROMCAPTURE, Windows 10 2004+); before 2004 it shows black
   (WDA_MONITOR). False when neither could be set */
bool excludeFromCapture(HWND window, bool exclude = true);
/* `window` is the foreground window of a Direct3D exclusive-fullscreen application */
bool exclusiveFullscreen(HWND window);

class WgcFrameSource : public framesrc::FrameSource {
public:
  WgcFrameSource(const VulkanDevice &vk, const Options &options);
  ~WgcFrameSource() override;
  WgcFrameSource(const WgcFrameSource &) = delete;
  WgcFrameSource &operator=(const WgcFrameSource &) = delete;

  /* makes the D3D11 device, the shared fence and the capture, and starts the capture thread. False: error() says why */
  bool start();

  framesrc::Kind kind() const override { return framesrc::Kind::Wgc; }
  bool latest(uint64_t after, framesrc::Frame &out) override;
  void release(const framesrc::Frame &f) override;
  void beat(bool wants, double refreshHz) override;
  bool alive() const override;
  std::string describe() const override;

  Stats stats() const;
  std::string error() const;
  bool hdr() const;
  /* an auto-reset event set each time a frame is published: a viewer or the probe can wait on it */
  HANDLE frameEvent() const;

  struct Impl;

private:
  std::unique_ptr<Impl> d_;
};

}  // namespace wgc
