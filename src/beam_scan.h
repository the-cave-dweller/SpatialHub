#pragma once
#include "haz.h"
#include "haz_clock.h"
#include <algorithm>
#include <cmath>

namespace haz {
// Demand before any scan gate, based on the requested video route. A
// 40 fps source at x6 needs all 165 available refreshes, even if a
// previous two-refresh scan delivered only 60 distinct pictures.
inline double weftDemand(double panel, double input, int multiplier, int target) {
  if (!(panel > 0.0) || !std::isfinite(input) || input < 9 || multiplier < 2) return input;
  if (target == 1 || target == 3) return panel;
  if (target == 2) return std::max(input, panel * 0.5);
  return std::min(panel, input * multiplier);
}

// Auto never changes the display mode. Prefer whole
// scans when there are spare refreshes. A partial cycle on a 165 Hz LCD
// (e.g. 165/60) creates a low beat even with perfectly regular input.
class OutputScan {
 public:
  int update(double now, double panel, int source, double pictures, double incoming,
             double presented, bool synchronized, bool weftVideo = false, bool debug = false) {
    // Weft supplies its intended output demand. The previous output can
    // be limited by the very scan this decision needs to release.
    if (weftVideo) pictures = incoming;
    const bool barsOnly = debug && pictures < 9 && incoming < 9;
    if (source <= 0 || !synchronized || !std::isfinite(panel) || panel < 2 * kFlickerFloor || panel > 1000 ||
        !std::isfinite(pictures) || !std::isfinite(incoming) || (!barsOnly && (pictures < 9 || incoming < 9))) {
      *this = OutputScan{};
      return 1;
    }
    if (source != source_ || std::abs(panel - panel_) > 0.1 || now < last_ || now - last_ > 1.6) {
      *this = OutputScan{};
      source_ = source;
      panel_ = panel;
    }
    last_ = now;
    // Use a full window *after* starting a scan. The idle viewer may have
    // presented only when a source changed during the preceding window.
    if (active_ > 1 && now - changed_ > 2.1 && presented >= 0 && presented < panel * (weftVideo ? 0.95 : 0.93)) {
      retry_ = now + 8.0;
      candidate_ = active_ = 1;
    }
    // Never probe a multi-refresh beam on overloaded Weft video.
    // Otherwise even a failed probe shows ~2 s of incomplete scans.
    // A missing or dropped presentation also cancels acquisition.
    if (weftVideo && !barsOnly && (!std::isfinite(presented) || presented < panel * 0.98)) {
      if (active_ > 1) retry_ = now + 8.0;
      candidate_ = active_ = 1;
      since_ = now;
      return 1;
    }
    if (now < retry_) return 1;
    // Input is measured before gating. If a source switches 30 -> 120 fps,
    // the currently gated output alone could never reveal that change.
    const double rate = std::max(pictures, incoming);
    int next = ownRefreshes(panel);
    while (next > 1 && rate > panel / next + (active_ == next ? 2.0 : 0.5)) --next;
    next = std::max(1, next);
    if (next != candidate_) candidate_ = next, since_ = now;
    // Acquire slowly, release promptly, and do not flick between divisors.
    // Three full source samples before arming Weft video. A single
    // still can leave the compositor busy presenting the same image.
    const double acquire = weftVideo && !barsOnly ? 3.0 : 1.45;
    if (next != active_ && (rate > 1.15 * panel / active_ || now - since_ >= (next < active_ ? 0.45 : acquire))) {
      active_ = next;
      changed_ = now;
    }
    return active_;
  }
 private:
  int source_ = 0, active_ = 1, candidate_ = 1;
  double panel_ = 0, last_ = -1, since_ = 0, changed_ = 0, retry_ = 0;
};
// If the compositor drops parts of a scan, reduce the modulation instead
// of flashing bright/dark strips. Keep the scan clock and Weft rate stable.
// The level affects modulation only, never the cycle-average light.
struct ScanProtection {
  float level = 1.0f;
  double started = -1.0, healthy = -1.0, panel = 0.0;
  float sample(double now, double hz, bool scanning, double delivered) {
    if (!scanning || hz < 30.0) { *this = {}; return 1.0f; }
    if (started < 0.0 || std::abs(hz - panel) > 0.1) {
      started = now; panel = hz; healthy = -1.0; level = 1.0f;
    }
    if (now - started < 2.0 || delivered < 0.0) return level;
    const float allowed = (float)std::clamp((delivered / hz - 0.95) / 0.04, 0.0, 1.0);
    if (allowed < level) level = allowed, healthy = -1.0;
    else if (allowed >= 0.999f) {
      if (healthy < 0) healthy = now;
      if (now - healthy >= 1.5) level = std::min(1.0f, level + 0.25f);
    } else healthy = -1.0;
    return level;
  }
};
} // namespace haz
