#include "depth_preview.h"

#include "idioma.h"
#include "overlay.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#if defined(HAVE_ORT) && defined(HAVE_CAPTURE)
#include "capture.h"
#include "depth.h"
#endif

struct DesktopDepthPreview::Impl {
  enum class Status { Waiting, Ready, Unavailable };
  struct Selection {
    std::string window, model;
    int gpu = 0;
    bool operator==(const Selection &other) const {
      return window == other.window && model == other.model && gpu == other.gpu;
    }
  };
  struct Frame {
    Status status = Status::Waiting;
    int size = 0;
    std::vector<uint8_t> gray;
    std::vector<uint8_t> scene;
    int sceneW = 0, sceneH = 0;
  };

  bool visible = false;
  std::string output;
  std::unique_ptr<Overlay> overlay;
  std::mutex mutex;
  std::condition_variable changed;
  std::thread worker;
  bool stopping = false;
  bool updated = true;
  Selection selected;
  Frame frame;

  ~Impl() {
    {
      std::lock_guard<std::mutex> lock(mutex);
      stopping = true;
    }
    changed.notify_one();
    if (worker.joinable()) worker.join();
  }

  void select(Selection next) {
    {
      std::lock_guard<std::mutex> lock(mutex);
      if (next == selected) return;
      selected = std::move(next);
      frame = {};
      updated = true;
    }
    changed.notify_one();
#if defined(HAVE_ORT) && defined(HAVE_CAPTURE)
    if (!selected.window.empty() && !worker.joinable()) worker = std::thread([this] { run(); });
#endif
  }

#if defined(HAVE_ORT) && defined(HAVE_CAPTURE)
  void publish(const Selection &source, Frame next) {
    std::lock_guard<std::mutex> lock(mutex);
    if (!(source == selected) || stopping) return;
    frame = std::move(next);
    updated = true;
  }

  void run() {
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;
    DepthNet net;
    Selection current;
    WindowCapture capture;
    uint64_t lastFrame = 0;
    bool waitingForFrame = false;
    Clock::time_point nextRead, firstFrame;
    while (true) {
      Selection requested;
      {
        std::unique_lock<std::mutex> lock(mutex);
        changed.wait_for(lock, current.window.empty() ? 1s : 25ms, [&] { return stopping || !(selected == current); });
        if (stopping) break;
        requested = selected;
      }
      if (!(requested == current)) {
        capture.stop();
        if (requested.window.empty() || requested.model != current.model || requested.gpu != current.gpu) net.cierra();
        current = std::move(requested);
        if (current.window.empty()) continue;
        capture.soloMemoria(true);
        firstFrame = nextRead = Clock::now();
        lastFrame = capture.frameCount();
        waitingForFrame = capture.start(current.window);
        if (!waitingForFrame) publish(current, {Status::Unavailable, 0, {}, {}, 0, 0});
      }
      if (!capture.running()) continue;
      capture.pump();
      const auto now = Clock::now();
      if (now < nextRead) continue;
      if (capture.frameCount() == lastFrame) {
        if (waitingForFrame && now - firstFrame > 2s) {
          waitingForFrame = false;
          publish(current, {Status::Unavailable, 0, {}, {}, 0, 0});
        }
        nextRead = now + 250ms;
        continue;
      }
      lastFrame = capture.frameCount();
      waitingForFrame = false;
      nextRead = now + 750ms;
      int w = 0, h = 0;
      std::vector<uint8_t> rgba;
      capture.conCuadro([&](const uint8_t *pixels, int width, int height, int stride, uint32_t format) {
        if (!pixels || width <= 0 || height <= 0 || stride < width * 4) return;
        const int side = std::max({width, height, 384});
        w = std::max(1, width * 384 / side);
        h = std::max(1, height * 384 / side);
        const bool bgr = format == 0x34325258u || format == 0x34325241u;   // XR24 and AR24
        rgba.resize((size_t)w * h * 4);
        for (int y = 0; y < h; ++y) {
          const uint8_t *row = pixels + (size_t)(y * height / h) * stride;
          for (int x = 0; x < w; ++x) {
            const uint8_t *from = row + (size_t)(x * width / w) * 4;
            uint8_t *to = rgba.data() + ((size_t)y * w + x) * 4;
            to[0] = from[bgr ? 2 : 0];
            to[1] = from[1];
            to[2] = from[bgr ? 0 : 2];
            to[3] = 255;
          }
        }
      });
      if (rgba.empty()) continue;
      std::string error;
      if (!net.ready() && !net.init(current.model, &error, current.gpu)) {
        publish(current, {Status::Unavailable, 0, {}, {}, 0, 0});
        capture.stop();
        continue;
      }
      Frame result;
      if (net.estimate(rgba.data(), w, h, result.gray, &error)) {
        result.status = Status::Ready;
        result.size = net.size();
        result.scene = std::move(rgba);
        result.sceneW = w;
        result.sceneH = h;
      } else {
        result.status = Status::Unavailable;
      }
      publish(current, std::move(result));
    }
  }
#endif
};

DesktopDepthPreview::DesktopDepthPreview() : d(std::make_unique<Impl>()) {}
DesktopDepthPreview::~DesktopDepthPreview() = default;

bool DesktopDepthPreview::visible() const { return d->visible; }

void DesktopDepthPreview::hide() {
  if (!d->visible) return;
  d->visible = false;
  d->select({});
  d->overlay.reset();
}

void DesktopDepthPreview::toggle() {
  if (d->visible) hide();
  else d->visible = true;
}

void DesktopDepthPreview::step(const std::string &window, const std::string &output, const std::string &model, int gpu) {
  if (!d->visible) return;
  d->select({window, model, gpu});
  if (!d->overlay || d->output != output) {
    d->overlay = std::make_unique<Overlay>();
    d->overlay->setPantalla(output);
    std::string error;
    if (!d->overlay->open(&error)) {
      hide();
      return;
    }
    d->output = output;
    d->overlay->hud().state().compactDepthCard = true;
    d->overlay->hud().state().headPosePreview.visible = true;
    {
      std::lock_guard<std::mutex> lock(d->mutex);
      d->updated = true;
    }
    d->overlay->showAsk("", "");
  }
  Impl::Frame frame;
  bool updated;
  {
    std::lock_guard<std::mutex> lock(d->mutex);
    updated = d->updated;
    if (updated) frame = d->frame;
    d->updated = false;
  }
  if (updated) {
    const char *status = idioma::tr("No hay mapa de profundidad");
#if defined(HAVE_ORT) && defined(HAVE_CAPTURE)
    if (frame.status == Impl::Status::Waiting && !window.empty()) status = idioma::tr("Preparando la vista de profundidad…");
#endif
    d->overlay->hud().setDepthThumbnail(frame.gray, frame.size, frame.size, status,
                                        &frame.scene, frame.sceneW, frame.sceneH);
    d->overlay->dirty();
  }
  d->overlay->waitAndDispatch(0);
}
