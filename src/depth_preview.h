#pragma once

#include "depth_diagnostics.h"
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

class DesktopDepthPreview {
public:
  DesktopDepthPreview();
  ~DesktopDepthPreview();

  bool visible() const;
  void toggle(const std::string &output = {});
  const std::string &requestedOutput() const;
  const std::string &displayedOutput() const;
  int fd() const;
  void hide();
  DesktopDepthPointer step(const WindowMonitor::Salida &output, const depthdiag::Divider &divider);

private:
  struct Impl;
  std::unique_ptr<Impl> d;
};
