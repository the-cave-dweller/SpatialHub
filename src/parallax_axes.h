#pragma once
// Optional motion of the scene relative to the screen. Lens tracking and eye separation are independent.
#include "attract.h"
#include <map>
#include <string>

namespace parallaxaxes {
enum Axes { Off, Horizontal, Both };
constexpr const char *names[] = {"off", "horizontal", "both"};
constexpr double kLimit = 0.25;  // In half-eye distances. Do not multiply this by the fast converter's gain.

struct Options {
  Axes axes = Horizontal;
  bool steady = false;
  bool configured = false;
};
inline const char *axesKey(bool video) { return video ? "parallax_axes_video" : "parallax_axes_game"; }
inline const char *steadyKey(bool video) { return video ? "parallax_steady_video" : "parallax_steady_game"; }

struct Settings {
  Options game, video;
  void update(const std::map<std::string, std::string> &values) {
    for (bool media : {false, true}) {
      auto &o = media ? video : game;
      if (const auto i = values.find(axesKey(media)); i != values.end())
        for (Axes axes : {Off, Horizontal, Both})
          if (i->second == names[axes]) o.axes = axes, o.configured = true;
      if (const auto i = values.find(steadyKey(media)); i != values.end() && (i->second == "yes" || i->second == "no"))
        o.steady = i->second == "yes";
    }
  }
};

// Apply the complete pair atomically, including when the live command replaces
// a previous one before the viewer has had time to read it.
inline std::map<std::string, std::string> change(bool media, Options o, int button) {
  if (button >= Off && button <= Both) o.axes = (Axes)button;
  else if (button == 3 && o.axes != Off) o.steady = !o.steady;
  else return {};
  return {{axesKey(media), names[o.axes]}, {steadyKey(media), o.steady ? "yes" : "no"}};
}

struct Offset { double x = 0, y = 0; };
class Motion {
  attract::UpDown vertical_;
  Offset last_;
  // Keep the exact previous uniform for subpixel noise. Compare to the published
  // position so slow intentional motion is never integrated away.
  static double stable(double value, double previous) {
    if (std::abs(value) < 0.005) return 0;
    return std::abs(value - previous) < 0.005 ? previous : value;
  }
public:
  Offset project(Options o, bool depth, bool seen, double x, double y, double z, double gain, double dt) {
    if (!depth || o.axes == Off || !std::isfinite(gain) || gain == 0) {
      *this = {};
      return {};
    }
    if (o.axes == Both) {
      const bool valid = seen && std::isfinite(y) && std::isfinite(z) && z > 0;
      const double dead = o.steady ? 0.40 : 0.15;  // centimetres of tracker noise
      double adjusted = y;
      if (valid && vertical_.ready) {
        const double d = y - vertical_.rest;
        adjusted -= std::clamp(d, -dead, dead);
      }
      const double amount = attract::kDesktopVerticalGain * std::min(1.0, std::abs(gain));
      vertical_.step(valid, adjusted, z, amount, kLimit, std::clamp(dt, 0.0, 0.25));
      if (std::abs(vertical_.now) < 0.0001) {
        vertical_.now = 0.0;
        if (!valid) vertical_ = {};
      }
    } else {
      vertical_ = {};
    }
    const double v = vertical_.now;
    if (!std::isfinite(x)) x = 0;
    last_ = o.steady ? Offset{stable(x, last_.x), stable(v, last_.y)} : Offset{x, v};
    return last_;
  }
};
} // namespace parallaxaxes
