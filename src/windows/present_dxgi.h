/* present_dxgi.h — the viewer's own DXGI flip-model presenter (W2 in docs/PORT-WINDOWS.md; design: «Weft on Windows», section 3).
   Windows only.

   Why not Vulkan's swapchain: on NVIDIA's Windows default («Vulkan/OpenGL present method: Auto») a Vulkan window is layered
   on DXGI, and FIFO did not hold the old Windows viewer to the refresh (1850 presents a second), nor did present_wait say when
   a picture was shown; Weft's just in time and Mailbox's lock (fg_pacing.h) depend on that. So the viewer draws, as on Linux,
   with Vulkan, but into textures it shares with a D3D11 device on the same card, and D3D11 presents them:

     Vulkan: weave, effects, neural pass, interface -> ring texture N % 3, then signals the shared fence with N
     D3D11:  waits for N on the card, copies the texture into the back buffer, signals its copy fence with N, Present

   The swapchain is FLIP_DISCARD with three buffers, the frame-latency waitable object and a maximum latency of one frame:
   with one buffer on screen and one queued, the third is where Mailbox's newer frame goes, so DXGI can drop the queued one
   and Present(0) does not block (with two, Mailbox ran at the refresh with blocking presents). FIFO and just in time still
   hold one queued frame, by the maximum latency.
   FIFO and just in time are Present(1), Mailbox Present(0) (present_pacing.h, callFor). GetLastPresentCount and
   GetFrameStatistics say which present reached the screen and at which vblank's QPC time: that feeds JustInTime and LockWatch
   through VkWeave::waitPresented and presentDone, as vkWaitForPresentKHR does on Linux. Waits sleep on a high-resolution
   waitable timer (preciseSleep). The process asks the card for the real-time scheduling class (raiseGpuPriority), which also
   lets Vulkan's real-time queue be granted. The window, when it covers a monitor, becomes a borderless topmost popup, layered
   (the game under it keeps painting) and optionally click-through, kept out of captures. HDR (SetColorSpace1, an FP16 ring)
   comes with Weft's HDR variant (W7).

   The presenter does not need the viewer: given no Vulkan device it presents what D3D11 puts in its ring
   (tools/windows/present_check.cpp drives it that way under CTest). Vulkan is reached through the caller's
   vkGetInstanceProcAddr, so it links without the Vulkan loader. A/B switches (environment): SPATIALHUB_PRESENTER=vulkan
   presents through Vulkan's swapchain as before; SPATIALHUB_DXGI_LAYERED=0 keeps the window opaque (not layered);
   SPATIALHUB_DXGI_CLICK_THROUGH=1 lets clicks and the focus through; SPATIALHUB_DXGI_TEARING=1 tears in flat (never while
   weaving); SPATIALHUB_GPU_PRIORITY=normal|high|realtime (real time by default). */
#ifndef SPATIALHUB_PRESENT_DXGI_H
#define SPATIALHUB_PRESENT_DXGI_H

#include "../present_pacing.h"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <memory>
#include <string>

namespace presentdxgi {

struct Options {
  void *window = nullptr;     /* the HWND presented into */
  bool overlay = false;       /* the window covers its monitor: borderless, topmost, out of the taskbar */
  bool layered = true;        /* with overlay: layered and opaque, so what is under it keeps painting */
  bool clickThrough = false;  /* with overlay: clicks and the focus go through */
  bool tearing = false;       /* the flat VRR experiment: Present(0) with ALLOW_TEARING when not weaving */
  bool warp = false;          /* without Vulkan and without a card (the CI runner): Microsoft's software rasterizer */
  uint32_t buffers = 3;       /* the swapchain's back buffers (2 or 3; Mailbox needs 3 not to block) */
  uint32_t ring = 3;          /* the shared textures */
};

/* the Vulkan device that draws into the ring */
struct VulkanSide {
  VkInstance instance = VK_NULL_HANDLE;
  VkPhysicalDevice physical = VK_NULL_HANDLE;
  VkDevice device = VK_NULL_HANDLE;
  uint32_t queueFamily = 0;
  PFN_vkGetInstanceProcAddr getInstanceProcAddr = nullptr;
};

class Presenter {
public:
  explicit Presenter(const Options &options);
  ~Presenter();
  Presenter(const Presenter &) = delete;
  Presenter &operator=(const Presenter &) = delete;

  /* The D3D11 device on the Vulkan device's card (by LUID; without Vulkan, the window's monitor's card, or WARP), the two
     fences, the window's style. Once, and again after a lost device. `vk` null: D3D11 alone (the ring's textures are not
     imported, and the caller signals the render fence itself: signalFromD3D11) */
  bool open(const VulkanSide *vk, std::string *err);
  bool opened() const;
  /* The swapchain (made, or resized) and the ring at the window's client size, or at w x h while the window has none
     (minimised); in Vulkan when opened with it */
  bool makeRing(uint32_t w, uint32_t h, std::string *err);
  /* the ring goes (before a resize, and at the end): waits until D3D11 has copied the last texture. The caller has waited for
     Vulkan to be idle */
  void dropRing();
  /* everything Vulkan's (the ring's images and the shared semaphore) before the Vulkan device goes */
  void closeVulkan();
  /* everything: the swapchain lets go of the window (falling back to Vulkan's swapchain, or the end) */
  void close();

  uint32_t count() const;
  VkImage image(uint32_t i) const;
  VkImageView view(uint32_t i) const;
  VkFormat format() const { return VK_FORMAT_B8G8R8A8_UNORM; }
  VkExtent2D extent() const;
  /* the shared fence as a Vulkan timeline semaphore: the frame's submit signals it with beginFrame's value */
  VkSemaphore renderSemaphore() const;

  /* the window's client area no longer matches the ring (it was resized; a minimised window does not count) */
  bool sizeChanged() const;
  /* the device was lost, or the swapchain broke: makeRing again (open again first) */
  bool lost() const;

  /* Before drawing a frame: the swapchain is ready for one more (its frame-latency object). Mailbox and tearing do not block.
     False: it was not ready within `timeoutMs` */
  bool waitTurn(uint32_t timeoutMs, presentpacing::Mode mode);
  /* Before drawing into `slot`: waits (on the processor) until D3D11's copy of the slot's previous frame is done, and gives
     the value the frame's submit signals. A late copy on a healthy device is waited for (2 s at most); 0: the device was
     removed, or the copy never finished (lost() is set) */
  uint64_t beginFrame(uint32_t slot);
  /* After the submit that signals `value`: D3D11 waits for it on the card, copies `slot` into the back buffer and presents.
     `id`: the caller's number for this present (VkWeave's present id), for waitShown and done. `weaving`: never tears.
     False: the device was lost or the swapchain broke (lost()) */
  bool present(uint32_t slot, uint64_t value, uint64_t id, presentpacing::Mode mode, bool weaving);
  /* without Vulkan: D3D11 signals the render fence itself (what Vulkan's submit does), after drawing into `slot` */
  void signalFromD3D11(uint64_t value);
  /* without Vulkan: the slot's texture filled with one colour (the check's frames) */
  void clearSlot(uint32_t slot, const float rgba[4]);

  /* Waits (`timeoutSeconds` at most) until present `id` is on screen, by the statistics. 1: it is, reached the screen
     `*agoSeconds` before this returned · 0: nothing to wait for · -1: the statistics cannot say, or the wait gave up */
  int waitShown(uint64_t id, double timeoutSeconds, double *agoSeconds);
  /* without waiting: present `id` is done (shown, or replaced by a later one) */
  bool done(uint64_t id);
  /* the statistics answered at least once, and have not failed for good */
  bool statisticsWork() const;

  /* the window's monitor's exact refresh (QueryDisplayConfig), and the one measured from the statistics (0: not yet) */
  double refreshHz() const;
  double measuredHz() const;
  bool tearingAvailable() const;
  /* clicks and the focus through the window, live (overlay only) */
  void setClickThrough(bool on);
  /* the check's way to reach the lost-device path: forgets the device as if it had been removed */
  void forgetDevice();
  /* the last 10 s, the line the presenter writes to the log by itself */
  std::string report();

private:
  struct Impl;
  std::unique_ptr<Impl> d;
};

/* The viewer's presenter, from the environment (above). Null: SPATIALHUB_PRESENTER=vulkan. `coversMonitor`: the viewer's
   window covers its monitor (not a window on the desktop), so it takes the overlay style */
std::unique_ptr<Presenter> fromEnvironment(void *window, bool coversMonitor);

/* QueryDisplayConfig's exact refresh of the display GDI names `gdiName` (GLFW's glfwGetWin32Adapter, "\\.\DISPLAY1"), when
   it is within a hertz of `rounded`; `rounded` otherwise, or when the display is not found. Asked again every few seconds */
double exactRefreshHz(const char *gdiName, double rounded);

/* Sleeps `seconds` on a high-resolution waitable timer and spins the end (present_pacing.h, SleepPlan) */
void preciseSleep(double seconds);
/* Sleeps about `seconds` on the same timer without spinning: for polls, where a late wake costs nothing */
void coarseSleep(double seconds);
/* how late this thread's timer woke, at that percentile of its last wakes, in seconds */
double sleepLateness(int percent);
/* the presenter's last step (a static string), for a crash report */
const char *lastStep();

/* The real-time scheduling class for this process on the card (D3DKMTSetProcessSchedulingPriorityClass; no administrator
   needed), before the Vulkan device is made: with it the driver also grants Vulkan's real-time queue, which this asks for
   through ODYSSEYVK_PRIORIDAD unless that is set. MEASURED by the old Windows port (30 Nov, Stray at 4K): with the game
   filling the card the viewer ran at 26 frames a second with stops of 182 ms under the normal class, at 118 with none over
   28 ms under real time. Once per process */
void raiseGpuPriority();

}  // namespace presentdxgi

#endif
