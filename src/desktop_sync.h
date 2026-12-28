#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace desktopsync {
enum class Mode { Normal, Partial, Early };
inline Mode setting(const char *value) {
  if (value && std::strcmp(value, "early") == 0) return Mode::Early;
  if (value && std::strcmp(value, "partial") == 0) return Mode::Partial;
  return Mode::Normal;
}

// Keep the experimental scheduling policy on the measured hardware and mode.
inline bool supported(uint32_t vendor, uint32_t device, int width, int height, int hz) {
  return vendor == 0x10de && device == 0x2c02 && width == 3840 && height == 2160 && hz == 165;
}

// A single CRT scan per panel refresh does not add another presentation.
// Never change cadence during black-frame insertion or multi-refresh scans.
inline bool compatibleBeam(bool active, bool crt, float refreshes) {
  return !active || (crt && std::abs(refreshes - 1.0f) < 0.001f);
}

// A partial wait stays within the unused part of the refresh. Never sleep on input.
inline double delay(double previous, double now, int hz, bool input) {
  if (input || previous <= 0 || now < previous || hz <= 0) return 0;
  const double left = 0.67 / hz - (now - previous);
  return left > 0.0001 ? left : 0;
}

class Control {
 public:
  Mode step(Mode requested, double now, int hz, double rate, double clean) {
    if (requested == Mode::Normal || !std::isfinite(now) || !std::isfinite(clean) || hz <= 0) {
      mode_ = Mode::Normal;
      return mode_;
    }
    // A gap, a discarded commit or stale feedback breaks the clean run.
    // Limit repeated probes even if the healthy rate comes back immediately.
    const bool healthy = std::isfinite(rate) && rate >= hz * 0.985 && rate <= hz * 1.015;
    if (mode_ == Mode::Early && (!healthy || clean < 0.5)) {
      ++failures_;
      probeAt_ = now + 12.0;
      mode_ = Mode::Partial;
    }
    if (!healthy) {
      if (mode_ != Mode::Normal) retryAt_ = now + 8.0;
      return mode_ = Mode::Normal;
    }
    if (now < retryAt_ || (mode_ == Mode::Normal && clean < 0.5)) return mode_ = Mode::Normal;
    if (requested == Mode::Early && failures_ < 2 && now >= probeAt_ && clean >= 2.0)
      return mode_ = Mode::Early;
    return mode_ = Mode::Partial;
  }

 private:
  Mode mode_ = Mode::Normal;
  int failures_ = 0;
  double retryAt_ = 0, probeAt_ = 0;
};
}  // namespace desktopsync
