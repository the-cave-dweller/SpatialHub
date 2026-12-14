#pragma once
/* frame_source.h — where the viewer's frames of a game come from, and when the game presented each one
   (docs/PORT-WINDOWS.md, «Frame sources»).

   Weft (weft.h, fgvideo.h) is the same on every system: it takes a real frame as a Vulkan image and the moment it belongs
   to (FgVideo::nuevoReal(src, ahora)), and plans the generated ones between that moment and the last. What changes is
   where the frame comes from:
     Capture  Linux: KWin's screencast over PipeWire (capture.h), or the layer's direct frames (direct_frames.h). The
              moment is the frame's arrival.
     Hook     Windows: our DirectX hook inside the game (src/windows/dx, capa/dx_share.h). Every frame the game presents,
              exactly once, with its present time on the machine's shared clock (capa/shared_region.h): no frame is
              repeated or skipped by a compositor, and the moment is the game's own.
     Wgc      Windows, with no injection (a game on the anticheat list, a window that is not a game): Windows Graphics
              Capture of the window or the monitor, Codex's src/windows/capture.cpp. Frames as the desktop composes them,
              stamped with WGC's SystemRelativeTime (the same QueryPerformanceCounter clock, in 100 ns units).
   The viewer asks a FrameSource once a turn for the newest frame. The source owns the image (imported from the hook's
   shared texture, uploaded from host slots, or WGC's texture shared into Vulkan) until the viewer releases it, which it
   does once its own copy of it is done on its card (the hook's slot stays held until then: capa/dx_share.h).

   PresentClock turns the present times into Weft's moments: the game's interval (the median of the last ones, so a
   hitch does not move it), and each present put on that grid, which takes out the jitter of how the frame got here
   without hiding a real late frame. A capture source feeds it arrival times instead and gets the same.

   Pure except for the Vulkan handle types. tools/test_frame_source.cpp walks PresentClock and the source choice. */
#include <vulkan/vulkan.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

namespace framesrc {

enum class Kind : uint8_t { None, Capture, Hook, Wgc };

inline const char *kindText(Kind k) {
  switch (k) {
    case Kind::Capture: return "capture";
    case Kind::Hook: return "hook";
    case Kind::Wgc: return "windows graphics capture";
    default: return "none";
  }
}

struct Timing {
  uint64_t seq = 0;            /* the source's own frame number, rising */
  uint64_t presentNs = 0;      /* when the game presented it, on the shared clock; 0 = not known (a capture) */
  uint64_t arrivalNs = 0;      /* when the viewer got it */
  uint64_t presentIndex = 0;   /* the game's present count; 0 = not known */
};

struct Frame {
  Kind kind = Kind::None;
  VkImage image = VK_NULL_HANDLE;     /* in VK_IMAGE_LAYOUT_GENERAL, the source's until release */
  VkImageView view = VK_NULL_HANDLE;
  VkFormat format = VK_FORMAT_UNDEFINED;
  uint32_t width = 0, height = 0;
  /* a timeline semaphore the viewer's submission waits for before it reads the image (the hook's shared fence), or none */
  VkSemaphore wait = VK_NULL_HANDLE;
  uint64_t waitValue = 0;
  bool srgb = false;                  /* the bytes are sRGB-encoded in a UNORM image */
  /* the image's memory belongs to another API (the hook's shared texture): the viewer's first command on it acquires it from
     VK_QUEUE_FAMILY_EXTERNAL into its own queue family (GENERAL to GENERAL), and gives it back after reading */
  bool acquireFromExternal = false;
  Timing timing;
};

class FrameSource {
public:
  virtual ~FrameSource() = default;
  virtual Kind kind() const = 0;
  /* the newest frame after `after` (a Timing::seq). False = nothing new */
  virtual bool latest(uint64_t after, Frame &out) = 0;
  /* the viewer's copy of `f` is done on its card: the source may reuse what it holds */
  virtual void release(const Frame &f) = 0;
  /* every turn while the viewer shows the game: keeps the producer going (the hook copies only while asked) */
  virtual void beat(bool wants, double refreshHz) = 0;
  virtual bool alive() const = 0;   /* the producer is there (the hook was heard from, the capture runs) */
  virtual std::string describe() const = 0;
};

/* Which source for a game. The hook when it is in the game and heard from; WGC otherwise (no injection: anticheat, the
   launcher was not used, a window that is not a game); on Linux, the capture. `hookAllowed` false: the game is on the
   anticheat list (src/anticheat.h), so even a hook that somehow is there is not used */
inline Kind choose(bool windows, bool hookAlive, bool hookAllowed, bool wgcAvailable) {
  if (!windows) return Kind::Capture;
  if (hookAlive && hookAllowed) return Kind::Hook;
  return wgcAvailable ? Kind::Wgc : Kind::None;
}

/* WGC's SystemRelativeTime (100 ns units of the QueryPerformanceCounter clock) on the shared clock */
inline uint64_t wgcTimeNs(int64_t systemRelativeTime) { return systemRelativeTime > 0 ? (uint64_t)systemRelativeTime * 100ull : 0; }

class PresentClock {
public:
  static constexpr size_t kWindow = 31;   /* the intervals the median is taken over */

  /* one frame, at `ns` (its present time, or its arrival). Returns its moment in seconds, on the game's grid */
  double add(uint64_t ns) {
    if (last_ && ns <= last_) return smoothed_;   /* the same frame again, or a clock that went back */
    if (last_) {
      const double d = (double)(ns - last_) * 1e-9;
      if (d < 1.0) {   /* a pause (a menu, a loading screen) is not an interval */
        gaps_[next_] = d;
        next_ = (next_ + 1) % kWindow;
        count_ = std::min(count_ + 1, kWindow);
      }
    }
    const double t = (double)ns * 1e-9;
    const double iv = interval();
    if (!last_ || iv <= 0.0) {
      smoothed_ = t;
    } else {
      const double predicted = smoothed_ + iv;
      const double off = t - predicted;
      /* within half an interval: jitter, followed slowly. Beyond: a real late or early frame (a hitch, a skipped one) */
      smoothed_ = off > -0.5 * iv && off < 0.5 * iv ? predicted + 0.15 * off : t;
    }
    last_ = ns;
    frames_++;
    return smoothed_;
  }
  /* the game's interval in seconds; 0 until there are a few */
  double interval() const {
    if (count_ < 3) return 0.0;
    std::array<double, kWindow> v{};
    std::copy(gaps_.begin(), gaps_.begin() + count_, v.begin());
    std::nth_element(v.begin(), v.begin() + count_ / 2, v.begin() + count_);
    return v[count_ / 2];
  }
  double fps() const {
    const double iv = interval();
    return iv > 0.0 ? 1.0 / iv : 0.0;
  }
  /* no frame for more than three intervals (or a quarter of a second before the interval is known) */
  bool stalled(uint64_t nowNs) const {
    if (!last_ || nowNs <= last_) return false;
    const double since = (double)(nowNs - last_) * 1e-9, iv = interval();
    return since > (iv > 0.0 ? 3.0 * iv : 0.25);
  }
  uint64_t frames() const { return frames_; }
  void reset() { *this = PresentClock{}; }

private:
  std::array<double, kWindow> gaps_{};
  size_t next_ = 0, count_ = 0;
  uint64_t last_ = 0, frames_ = 0;
  double smoothed_ = 0.0;
};

}  // namespace framesrc
