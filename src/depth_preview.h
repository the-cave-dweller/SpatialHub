#pragma once

#include "depth_diagnostics.h"
#include "desk3d.h"
#include "rendimiento.h"
#include "wm.h"

#include <memory>
#include <optional>

struct DesktopDepthPointer {
  std::optional<float> position;
  bool active = false;
};

// Resolve the shortcut on press. KWin's active output can differ from that of the focused window.
inline std::string depthPreviewOutput(const std::vector<WindowMonitor::Salida> &outputs, const std::string &pointed,
                                      const std::string &focused, const std::string &preferred) {
  for (const auto *name : {&pointed, &focused, &preferred})
    for (const auto &screen : outputs)
      if (!screen.name.empty() && screen.name == *name && screen.w > 0 && screen.h > 0) return screen.name;
  for (const auto &screen : outputs)
    if (!screen.name.empty() && screen.w > 0 && screen.h > 0) return screen.name;
  return {};
}

/* The 2D desktop's map in the diagnostic palette, opaque RGBA of `width` x `height`: Performance mode's height cue under
   the windows and each window at its place in the stack. What stands ahead of the screen plane goes in orange and what
   rests on it in cyan, as in the viewer's map. */
inline std::vector<uint8_t> desktopDepthImage(const std::vector<desk3d::Window> &stack, const WindowMonitor::Salida &screen,
                                              int width, int height) {
  if (width <= 0 || height <= 0) return {};
  std::vector<uint8_t> ground((size_t)width * height), gray, owner;
  for (int y = 0; y < height; ++y) {
    const auto level = (uint8_t)std::lround(255.0f * rendimiento::groundDepth((y + 0.5f) / height));
    std::fill_n(ground.begin() + (size_t)y * width, width, level);
  }
  desk3d::Depths depths;
  depths.now = desk3d::places(stack, false, true);
  desk3d::paint(stack, depths, screen.x, screen.y, screen.w, screen.h, width, height, gray, &owner, nullptr, &ground);
  constexpr double tolerance = 0.01;
  std::vector<depthdiag::Tone> tones(stack.size() + 1, depthdiag::Tone::Depth);
  for (size_t i = 0; i < stack.size(); ++i) {
    const auto place = depths.now.find(stack[i].uuid);
    if (place == depths.now.end()) continue;
    if (place->second > desk3d::kPlane + tolerance) tones[i + 1] = depthdiag::Tone::Relief;
    else if (place->second >= desk3d::kPlane - tolerance) tones[i + 1] = depthdiag::Tone::Plane;
  }
  std::vector<uint8_t> image(gray.size() * 4);
  for (size_t p = 0; p < gray.size(); ++p) {
    const auto tone = tones[std::min<size_t>(owner[p], tones.size() - 1)];
    const auto color = depthdiag::shade(gray[p] / 255.0f, tone);
    uint8_t *pixel = image.data() + p * 4;
    for (int c = 0; c < 3; ++c) pixel[c] = (uint8_t)std::lround(255.0f * color[c]);
    pixel[3] = 255;
  }
  return image;
}

class DesktopDepthPreview {
public:
  DesktopDepthPreview();
  ~DesktopDepthPreview();

  bool visible() const;
  void toggle(const std::string &output = {});
  // The settings panel asks for a state on its own display instead of toggling.
  void set(const std::string &output, bool show);
  // How much of the desktop shows through the map side, from 0 to 1.
  void setImageBlend(float blend);
  float imageBlend() const;
  const std::string &requestedOutput() const;
  const std::string &displayedOutput() const;
  int fd() const;
  void hide();
  DesktopDepthPointer step(const WindowMonitor::Salida &output, const depthdiag::Divider &divider);

private:
  struct Impl;
  std::unique_ptr<Impl> d;
};
