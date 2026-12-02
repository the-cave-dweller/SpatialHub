#pragma once

#include <memory>
#include <string>

class DesktopDepthPreview {
public:
  DesktopDepthPreview();
  ~DesktopDepthPreview();

  bool visible() const;
  void toggle();
  void hide();
  void step(const std::string &window, const std::string &output, const std::string &model, int gpu);

private:
  struct Impl;
  std::unique_ptr<Impl> d;
};
