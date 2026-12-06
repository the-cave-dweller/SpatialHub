#include "depth_preview.h"

#include "overlay.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace {

bool sameOutput(const WindowMonitor::Salida &a, const WindowMonitor::Salida &b) {
  return a.name == b.name && a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

std::vector<desk3d::Window> desktopStack(WindowMonitor &monitor, const desk3d::Display &display) {
  std::vector<std::string> order;
  const bool ordered = monitor.stackingOrder(&order);
  const auto windows = monitor.windows();
  std::vector<desk3d::Window> stack;
  const auto add = [&](const WindowInfo &info) {
    if (!info.mapped || info.minimized() || info.w == 0 || info.h == 0 ||
        (info.states & WindowInfo::ExcludeFromCapture))
      return;
    const desk3d::Window window{info.uuid, info.x, info.y, (int)info.w, (int)info.h, info.active(),
                                (info.states & WindowInfo::KeepAbove) != 0};
    if (desk3d::areaOn(window, display) > 0.0) stack.push_back(window);
  };
  if (ordered) {
    for (const std::string &uuid : order) {
      WindowInfo window;
      if (monitor.find(uuid, window)) add(window);
    }
  } else {
    for (const auto &window : windows) add(window);
    std::stable_partition(stack.begin(), stack.end(), [](const desk3d::Window &w) { return !w.active && !w.above; });
  }
  return stack;
}

}  // namespace

struct DesktopDepthPreview::Impl {
  struct Frame {
    int width = 0, height = 0;
    std::vector<uint8_t> image;
  };

  bool visible = false;
  float imageBlend = depthdiag::kImageBlend;
  bool pointerActive = false;
  std::string output, requested;
  std::unique_ptr<Overlay> overlay;
  std::mutex mutex;
  std::condition_variable changed;
  std::thread worker;
  bool stopping = false, updated = false;
  WindowMonitor::Salida selected;
  uint64_t revision = 0;
  Frame frame;

  ~Impl() {
    {
      std::lock_guard<std::mutex> lock(mutex);
      stopping = true;
    }
    changed.notify_one();
    if (worker.joinable()) worker.join();
  }

  void select(const WindowMonitor::Salida &next) {
    {
      std::lock_guard<std::mutex> lock(mutex);
      if (sameOutput(next, selected)) return;
      selected = next;
      ++revision;
      frame = {};
      updated = true;
    }
    changed.notify_one();
    if (!next.name.empty() && !worker.joinable()) worker = std::thread([this] { run(); });
  }

  void run() {
    using namespace std::chrono_literals;
    uint64_t handled = 0;
    WindowMonitor::Salida screen;
    std::unique_ptr<WindowMonitor> monitor;
    std::vector<desk3d::Window> drawn;
    bool first = true;
    while (true) {
      {
        std::unique_lock<std::mutex> lock(mutex);
        const auto next = [&] { return stopping || revision != handled; };
        if (screen.name.empty()) changed.wait(lock, next);
        else changed.wait_for(lock, 350ms, next);
        if (stopping) return;
        if (revision != handled) {
          handled = revision;
          screen = selected;
          first = true;
        }
      }
      if (screen.name.empty()) {
        monitor.reset();
        drawn.clear();
        continue;
      }
      if (!monitor) {
        monitor = std::make_unique<WindowMonitor>();
        if (monitor->open()) monitor->settle();
      }
      monitor->waitAndDispatch(0);
      const desk3d::Display display{screen.name, false, screen.x, screen.y, screen.w, screen.h};
      auto stack = desktopStack(*monitor, display);
      if (!first && stack == drawn) continue;
      first = false;
      drawn = std::move(stack);

      Frame next;
      next.width = 512;
      next.height = std::max(1, next.width * screen.h / screen.w);
      next.image = desktopDepthImage(drawn, screen, next.width, next.height);
      {
        std::lock_guard<std::mutex> lock(mutex);
        if (revision != handled || stopping) continue;
        frame = std::move(next);
        updated = true;
      }
    }
  }
};

DesktopDepthPreview::DesktopDepthPreview() : d(std::make_unique<Impl>()) {}
DesktopDepthPreview::~DesktopDepthPreview() = default;

bool DesktopDepthPreview::visible() const { return d->visible; }
const std::string &DesktopDepthPreview::requestedOutput() const { return d->requested; }
const std::string &DesktopDepthPreview::displayedOutput() const { return d->output; }
int DesktopDepthPreview::fd() const { return d->overlay ? d->overlay->fd() : -1; }

void DesktopDepthPreview::hide() {
  if (!d->visible) return;
  d->visible = false;
  d->pointerActive = false;
  d->requested.clear();
  d->select({});
  d->overlay.reset();
}

void DesktopDepthPreview::toggle(const std::string &output) {
  if (d->visible && (output.empty() || output == (d->requested.empty() ? d->output : d->requested))) hide();
  else {
    d->requested = output;
    d->visible = true;
  }
}

void DesktopDepthPreview::set(const std::string &output, bool show) {
  const bool shown = d->visible && (output.empty() || output == (d->requested.empty() ? d->output : d->requested));
  if (shown != show) toggle(output);
}

float DesktopDepthPreview::imageBlend() const { return d->imageBlend; }

void DesktopDepthPreview::setImageBlend(float blend) {
  blend = std::isfinite(blend) ? std::clamp(blend, 0.0f, 1.0f) : depthdiag::kImageBlend;
  if (blend == d->imageBlend) return;
  d->imageBlend = blend;
  if (!d->overlay) return;
  d->overlay->hud().state().depthImageBlend = blend;
  d->overlay->hud().olvidaPintado();
  d->overlay->dirty();
}

DesktopDepthPointer DesktopDepthPreview::step(const WindowMonitor::Salida &monitor, const depthdiag::Divider &divider) {
  if (!d->visible || monitor.name.empty() || monitor.w <= 0 || monitor.h <= 0) return {};
  d->select(monitor);
  if (!d->overlay || d->output != monitor.name) {
    d->pointerActive = false;
    d->overlay = std::make_unique<Overlay>();
    d->overlay->setPantalla(monitor.name);
    if (!d->overlay->open()) {
      hide();
      return {};
    }
    d->output = monitor.name;
    d->overlay->hud().state().desktopDepthView = true;
    d->overlay->hud().state().depthDivider = divider;
    d->overlay->hud().state().depthImageBlend = d->imageBlend;
    {
      std::lock_guard<std::mutex> lock(d->mutex);
      d->updated = true;
    }
    d->overlay->showAsk("", "");
    std::printf("[depth preview] desktop window map on %s\n", monitor.name.c_str());
    std::fflush(stdout);
  }
  Impl::Frame frame;
  bool updated;
  {
    std::lock_guard<std::mutex> lock(d->mutex);
    updated = d->updated;
    if (updated) frame = std::move(d->frame);
    d->updated = false;
  }
  auto &hud = d->overlay->hud();
  if (updated) hud.setDepthImage(std::move(frame.image), frame.width, frame.height);
  const bool controllerChanged = !d->pointerActive && divider != hud.state().depthDivider;
  if (controllerChanged) hud.state().depthDivider = divider;
  if (updated || controllerChanged) {
    hud.olvidaPintado();
    d->overlay->dirty();
  }
  if (d->overlay->waitAndDispatch(0) < 0 || !d->overlay->askVisible()) {
    hide();
    return {};
  }
  auto pointer = d->overlay->takeDesktopDepthPointer();
  d->pointerActive = pointer.active;
  return pointer;
}
