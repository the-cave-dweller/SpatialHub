#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string_view>

namespace depthdiag {

constexpr float kGrabRadius = 14.0f;
constexpr float kCenter = 0.5f;
constexpr float kMin = 0.04f;
constexpr float kMax = 0.96f;
// How much of the picture shows through the map side: at half, the map's edges can be checked against the image's.
constexpr float kImageBlend = 0.5f;

inline bool fromController(std::string_view action) {
  return action == "mando" || action.substr(0, 6) == "mando:";
}

// The settings panel names the state it wants ("show:OUTPUT", "hide:OUTPUT"); "panel:OUTPUT" toggles, as the wheel does.
inline std::optional<bool> requestedState(std::string_view action) {
  if (action.substr(0, 5) == "show:") return true;
  if (action.substr(0, 5) == "hide:") return false;
  return std::nullopt;
}

inline bool fromPanel(std::string_view action) {
  return action.substr(0, 6) == "panel:" || requestedState(action).has_value();
}

inline std::string_view requestedOutput(std::string_view action) {
  if (!fromController(action) && !fromPanel(action)) return {};
  const auto colon = action.find(':');
  return colon == std::string_view::npos ? std::string_view{} : action.substr(colon + 1);
}

/* The map's palette, the same one weave.frag paints: grey for the depth (white = near), orange over what has relief
   towards the viewer, with the map's own shading, and cyan over what rests on the screen plane. */
enum class Tone { Depth, Relief, Plane };

inline std::array<float, 3> shade(float depth, Tone tone) {
  depth = std::clamp(depth, 0.0f, 1.0f);
  std::array<float, 3> color{depth, depth, depth};
  const auto mix = [&](float r, float g, float b, float amount) {
    color = {color[0] + (r - color[0]) * amount, color[1] + (g - color[1]) * amount, color[2] + (b - color[2]) * amount};
  };
  if (tone == Tone::Relief) {
    const float shadow = 0.3f + 0.7f * depth;
    mix(1.0f * shadow, 0.45f * shadow, 0.05f * shadow, 0.85f);
  } else if (tone == Tone::Plane) {
    mix(0.0f, 0.85f, 1.0f, 0.9f);
  }
  return color;
}

inline float triggerDelta(float lt, float rt, float dt) {
  return ((rt > 0.08f ? rt : 0.0f) - (lt > 0.08f ? lt : 0.0f)) * std::clamp(dt, 0.0f, 0.05f) * 0.85f;
}

struct Divider {
  float position = kCenter;
  float x = kCenter, y = kCenter;
  bool cursor = false, dragging = false;

  void set(float value) { position = std::isfinite(value) ? std::clamp(value, kMin, kMax) : kCenter; }

  void showCursor() {
    if (cursor) return;
    x = position;
    y = kCenter;
    cursor = true;
  }

  void hideCursor() { cursor = dragging = false; }

  bool near(float width) const { return width > 0.0f && std::abs(x - position) * width <= kGrabRadius; }

  void hold(bool pressed, float width) {
    if (pressed) showCursor();
    dragging = pressed && near(width);
  }

  void step(float lx, float ly, float lt, float rt, float dt, float width, float height) {
    dt = std::clamp(dt, 0.0f, 0.05f);
    const float tilt = std::hypot(lx, ly);
    if (tilt > 0.18f && dt > 0.0f && width > 0.0f && height > 0.0f) {
      showCursor();
      const float travel = (std::min(tilt, 1.0f) - 0.18f) / 0.82f;
      const float distance = dt * (60.0f + 1300.0f * travel * travel) / tilt;
      x = std::clamp(x + lx * distance / width, 0.0f, 1.0f);
      y = std::clamp(y + ly * distance / height, 0.0f, 1.0f);
      if (dragging) set(x);
    }
    const float delta = triggerDelta(lt, rt, dt);
    if (delta != 0.0f && !dragging) set(position + delta);
  }

  bool operator==(const Divider &other) const {
    return position == other.position && x == other.x && y == other.y &&
           cursor == other.cursor && dragging == other.dragging;
  }
  bool operator!=(const Divider &other) const { return !(*this == other); }
};

struct PointerDrag {
  bool active = false;
  float offset = 0.0f;

  bool press(Divider &divider, float pointerX, float width) {
    offset = pointerX - divider.position * width;
    active = width > 0 && std::abs(offset) <= kGrabRadius;
    if (active) divider.hideCursor();
    return active;
  }

  void move(Divider &divider, float pointerX, float width) const {
    if (active && width > 0) divider.set((pointerX - offset) / width);
  }
};

}  // namespace depthdiag
