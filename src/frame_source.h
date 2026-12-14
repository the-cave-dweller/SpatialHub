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

   Intake is what the viewer's loop holds: the source in use, the frame it is copying, and each frame's moment.

   Pure except for the Vulkan handle types. tools/test_frame_source.cpp walks PresentClock, the source choice and Intake. */
#include <vulkan/vulkan.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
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

/* The viewer's side of the sources, once a turn (vkview.cpp): which one is used (choose), the frame taken from it while the
   viewer's copy of it is on the card, and the moment Weft gets for it. Portable: on Linux nothing is attached and it stays
   idle; tools/test_frame_source.cpp walks it with a made-up source.

   Holding. A source keeps the frame it gave until release() (the hook's slot stays held: capa/dx_share.h), and the viewer
   takes no other frame of that source meanwhile. take() hands out a lease with the frame: whoever copies the frame keeps the
   lease until the copy is done on the card (VkWeave keeps it with the copy's fence, as it keeps a PipeWire buffer), and
   letting it go gives the frame back. A frame whose copy was not queued goes back as soon as its lease is dropped.

   Moments. Weft plans its frames by the moments of the real ones (FgVideo::nuevoReal(src, ahora)), on the viewer's clock
   (glfwGetTime). A frame's moment is its present time put on the game's grid (PresentClock), at the least distance from
   its arrival of the last frames: the game's own beat, without the jitter of when the turn picked it up, never after the
   arrival of those frames and about as late, so that a batch is not planned into the past. The shared clock (capa/shared_region.h)
   is turned into the viewer's by their distance, read together (the shared clock first, then the viewer's) and taken at its
   least: the viewer's read comes a little after, so a distance is never under the true one; a distance that stays more than
   2 ms away for eight frames is taken anew (the viewer's clock was set). */
class Intake {
public:
  Intake() : hold_(std::make_shared<Hold>()) {}
  ~Intake() { attach(nullptr, nullptr); }
  Intake(const Intake &) = delete;
  Intake &operator=(const Intake &) = delete;

  /* the sources this system has; nullptr = none. Not owned: detach (attach(nullptr, nullptr)) before destroying them. A
     lease still out when its source is detached is let go without calling it. Attaching starts over: the next turn picks
     again, and the frame numbers and the clock are the new sources' */
  void attach(FrameSource *hook, FrameSource *wgc) {
    hold_->live[0] = hold_->live[1] = nullptr;
    hold_ = std::make_shared<Hold>();
    hold_->live[0] = hook, hold_->live[1] = wgc;
    hook_ = hook, wgc_ = wgc;
    kind_ = Kind::None;
    restart();
  }
  bool attached() const { return hook_ || wgc_; }

  /* once a turn while the viewer shows something: keeps the hook asked (it copies only then), picks the source, and says
     whether it changed. `wants`: the viewer shows this game; `hookAllowed`: the game is not on the anticheat list */
  bool turn(bool windows, bool wants, bool hookAllowed, double refreshHz) {
    if (hook_) hook_->beat(wants && hookAllowed, refreshHz);
    const Kind k = attached() ? choose(windows, hook_ && hook_->alive(), hookAllowed, wgc_ && wgc_->alive()) : Kind::None;
    if (wgc_) wgc_->beat(wants && k == Kind::Wgc, refreshHz);
    if (k == kind_) return false;
    kind_ = k;
    restart();
    return true;
  }
  Kind kind() const { return kind_; }
  FrameSource *source() const { return kind_ == Kind::Hook ? hook_ : kind_ == Kind::Wgc ? wgc_ : nullptr; }

  /* the newest frame of the source in use after the last one accepted, with its lease; false while a frame of that source
     is still held, or nothing new. Leases are counted per source, so a switch to the other one and back (the hook's alive()
     can flap during a resize) never takes a second frame of a source whose first one is still being copied */
  bool take(Frame &out, std::shared_ptr<const void> &lease) {
    FrameSource *s = source();
    const int i = s == hold_->live[0] ? 0 : s == hold_->live[1] ? 1 : -1;
    if (i < 0 || hold_->out[i] > 0 || !s->latest(lastSeq_, out)) return false;
    hold_->out[i]++;
    std::shared_ptr<Hold> hold = hold_;
    lease = std::shared_ptr<const void>(new char(0), [hold, s, i, f = out](const void *p) {
      delete (const char *)p;
      if (s != hold->live[i]) return;   /* detached meanwhile: the source may be gone, and this Hold is no longer used */
      s->release(f);
      hold->out[i]--;
    });
    return true;
  }
  bool holding() const { return hold_->out[0] > 0 || hold_->out[1] > 0; }

  /* the frame's copy was queued: it is the newest one taken, and counted */
  void accepted(const Frame &f) {
    if (lastIndex_ && f.timing.presentIndex > lastIndex_ + 1) skipped_ += f.timing.presentIndex - lastIndex_ - 1;
    if (f.timing.presentIndex) lastIndex_ = f.timing.presentIndex;
    if (f.timing.presentNs && f.timing.arrivalNs >= f.timing.presentNs) lagSumMs_ += (double)(f.timing.arrivalNs - f.timing.presentNs) * 1e-6, lagN_++;
    lastSeq_ = f.timing.seq;
    taken_++;
  }

  /* Weft's moment for `f`, on the viewer's clock: `sharedNowNs` read first, then `viewerNow` (seconds), one right after the
     other (not as two arguments of one call: their order would be the compiler's) */
  double moment(const Frame &f, double viewerNow, uint64_t sharedNowNs) {
    const double off = viewerNow - (double)sharedNowNs * 1e-9;
    if (!haveOff_ || off < off_) {
      off_ = off, haveOff_ = true, offAway_ = 0;
    } else if (off - off_ > 0.002) {
      if (++offAway_ >= 8) off_ = off, offAway_ = 0;
    } else {
      offAway_ = 0;
    }
    const uint64_t ns = f.timing.presentNs ? f.timing.presentNs : f.timing.arrivalNs;
    if (!ns) return viewerNow;
    const double grid = clock_.add(ns);
    const double arrival = (double)(f.timing.arrivalNs ? f.timing.arrivalNs : sharedNowNs) * 1e-9;
    lags_[lagNext_] = std::max(0.0, arrival - grid);
    lagNext_ = (lagNext_ + 1) % kLags, lagCount_ = std::min(lagCount_ + 1, kLags);
    const double least = *std::min_element(lags_.begin(), lags_.begin() + lagCount_);
    double m = std::min(off_ + grid + least, viewerNow);
    if (lastMoment_ >= 0.0 && m <= lastMoment_) m = std::min(lastMoment_ + 1e-4, viewerNow);
    lastMoment_ = m;
    return m;
  }

  const PresentClock &clock() const { return clock_; }
  uint64_t taken() const { return taken_; }
  uint64_t skipped() const { return skipped_; }   /* presents the source did not hand over (the game's present count jumped) */
  /* how late frames arrive after their present, on average since the last call (ms; -1 = none had a present time) */
  double takeLagMs() {
    const double m = lagN_ ? lagSumMs_ / (double)lagN_ : -1.0;
    lagSumMs_ = 0.0, lagN_ = 0;
    return m;
  }

private:
  /* another source: its frame numbers and its clock start from nothing */
  void restart() {
    lastSeq_ = 0, lastIndex_ = 0;
    clock_.reset(), lags_ = {}, lagCount_ = 0, lagNext_ = 0, lastMoment_ = -1.0;
  }
  static constexpr size_t kLags = 15;
  /* the sources attached (hook, WGC) and the leases out of each; a detached Hold keeps nulls, so late leases call nothing */
  struct Hold {
    FrameSource *live[2] = {nullptr, nullptr};
    int out[2] = {0, 0};
  };
  FrameSource *hook_ = nullptr, *wgc_ = nullptr;
  std::shared_ptr<Hold> hold_;
  Kind kind_ = Kind::None;
  uint64_t lastSeq_ = 0, lastIndex_ = 0, taken_ = 0, skipped_ = 0, lagN_ = 0;
  double lagSumMs_ = 0.0;
  PresentClock clock_;
  std::array<double, kLags> lags_{};
  size_t lagCount_ = 0, lagNext_ = 0;
  double off_ = 0.0, lastMoment_ = -1.0;
  bool haveOff_ = false;
  int offAway_ = 0;
};

}  // namespace framesrc
