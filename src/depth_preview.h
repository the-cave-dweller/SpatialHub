#pragma once

#include "wm.h"

#include <memory>

class DesktopDepthPreview {
public:
  DesktopDepthPreview();
  ~DesktopDepthPreview();

  bool visible() const;
  void toggle();
  void hide();
  void step(const WindowMonitor::Salida &output);

private:
  struct Impl;
  std::unique_ptr<Impl> d;
};
