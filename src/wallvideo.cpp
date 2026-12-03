/* wallvideo.cpp — see wallvideo.h */
#include "wallvideo.h"

#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <optional>
#include <thread>

#ifdef HAVE_MPV
#include <mpv/client.h>
#include <mpv/render.h>
#endif

struct WallVideo::Impl {
  std::string path;
  std::mutex lock;
  std::condition_variable wake;
  bool due = false, quit = false, paused = false;   /* under lock */
  std::thread thread;
  std::vector<uint8_t> front;   /* under `lock` */
  int w = 0, h = 0;
  bool fresh = false;
#ifdef HAVE_MPV
  mpv_handle *mpv = nullptr;
  mpv_render_context *render = nullptr;
  static void onUpdate(void *data) {
    Impl *s = static_cast<Impl *>(data);
    std::lock_guard<std::mutex> g(s->lock);
    s->due = true;
    s->wake.notify_one();
  }
  void run();
#endif
};

#ifdef HAVE_MPV
namespace {
enum Request : uint64_t { kWidth = 1, kHeight, kPause };
}

void WallVideo::Impl::run() {
  std::vector<uint8_t> store, out;
  int64_t vw = 0, vh = 0;
  bool pendingFrame = false, appliedPause = false;
  std::optional<bool> pendingPause;
  for (;;) {
    bool wantPause;
    {
      std::unique_lock<std::mutex> g(lock);
      wake.wait(g, [this] { return due || quit; });
      if (quit) break;
      due = false;
      wantPause = paused;
    }
    // A zero timeout is safe on the render thread. A synchronous property
    // lookup can block on the very frame that this thread still has to draw.
    for (;;) {
      const mpv_event *event = mpv_wait_event(mpv, 0);
      if (event->event_id == MPV_EVENT_NONE) break;
      if (event->event_id == MPV_EVENT_PROPERTY_CHANGE) {
        const auto *p = static_cast<const mpv_event_property *>(event->data);
        const int64_t value = p->format == MPV_FORMAT_INT64 ? *static_cast<const int64_t *>(p->data) : 0;
        if (event->reply_userdata == kWidth) vw = value;
        if (event->reply_userdata == kHeight) vh = value;
      } else if (event->event_id == MPV_EVENT_SET_PROPERTY_REPLY && event->reply_userdata == kPause && pendingPause) {
        if (event->error >= 0) appliedPause = *pendingPause;
        pendingPause.reset();
      } else if (event->event_id == MPV_EVENT_END_FILE) {
        const auto *end = static_cast<const mpv_event_end_file *>(event->data);
        if (end->reason == MPV_END_FILE_REASON_ERROR) {
          std::fprintf(stderr, "[wallpaper] mpv could not play the file: %s\n", mpv_error_string(end->error));
          return;
        }
      }
    }
    // The viewer reports visibility on every refresh. Only send transitions,
    // with at most one reply outstanding so fast changes cannot be reordered.
    if (!pendingPause && wantPause != appliedPause) {
      int flag = wantPause;
      if (mpv_set_property_async(mpv, kPause, "pause", MPV_FORMAT_FLAG, &flag) >= 0) pendingPause = wantPause;
    }
    if (mpv_render_context_update(render) & MPV_RENDER_UPDATE_FRAME) pendingFrame = true;
    if (!pendingFrame || vw < 2 || vh < 2) continue;
    pendingFrame = false;
    /* as it comes, up to 3840 x 2160 */
    const double scale = std::min(1.0, std::min(3840.0 / (double)vw, 2160.0 / (double)vh));
    const int nw = std::max(2, (int)(vw * scale) & ~1), nh = std::max(2, (int)(vh * scale) & ~1);
    const size_t stride = ((size_t)nw * 4 + 63) & ~(size_t)63;
    store.resize(stride * nh + 64);
    uint8_t *base = store.data() + (64 - (reinterpret_cast<uintptr_t>(store.data()) & 63)) % 64;
    int size[2] = {nw, nh};
    size_t pitch = stride;
    char format[] = "rgb0";
    mpv_render_param p[] = {{MPV_RENDER_PARAM_SW_SIZE, size}, {MPV_RENDER_PARAM_SW_FORMAT, format}, {MPV_RENDER_PARAM_SW_STRIDE, &pitch}, {MPV_RENDER_PARAM_SW_POINTER, base}, {MPV_RENDER_PARAM_INVALID, nullptr}};
    if (mpv_render_context_render(render, p) < 0) continue;
    const size_t rowBytes = size_t(nw) * 4;
    out.resize(rowBytes * nh);
    for (int y = 0; y < nh; ++y) {
      std::copy_n(base + stride * y, rowBytes, out.data() + rowBytes * y);
    }
    std::lock_guard<std::mutex> g(lock);
    front.swap(out);
    w = nw, h = nh, fresh = true;
  }
}
#endif

WallVideo::WallVideo() : d(new Impl) {}
WallVideo::~WallVideo() { close(); }

bool WallVideo::open(const std::string &path, bool loop, std::string *err) {
  close();
#ifdef HAVE_MPV
  if (path.empty()) return false;
  d->mpv = mpv_create();
  if (!d->mpv) {
    if (err) *err = "mpv could not start";
    return false;
  }
  for (const auto &o : std::vector<std::pair<const char *, const char *>>{{"config", "no"}, {"terminal", "no"}, {"vo", "libmpv"}, {"audio", "no"}, {"sid", "no"}, {"hwdec", "auto-copy-safe"},
                                                                          {"keep-open", "yes"}, {"osc", "no"}, {"load-scripts", "no"}, {"ytdl", "no"}, {"loop-file", loop ? "inf" : "no"}})
    mpv_set_option_string(d->mpv, o.first, o.second);
  char api[] = "sw";
  mpv_render_param p[] = {{MPV_RENDER_PARAM_API_TYPE, api}, {MPV_RENDER_PARAM_INVALID, nullptr}};
  if (mpv_initialize(d->mpv) < 0 || mpv_render_context_create(&d->render, d->mpv, p) < 0 ||
      mpv_observe_property(d->mpv, kWidth, "dwidth", MPV_FORMAT_INT64) < 0 ||
      mpv_observe_property(d->mpv, kHeight, "dheight", MPV_FORMAT_INT64) < 0) {
    if (err) *err = "mpv could not be prepared";
    close();
    return false;
  }
  mpv_set_wakeup_callback(d->mpv, &Impl::onUpdate, d.get());
  mpv_render_context_set_update_callback(d->render, &Impl::onUpdate, d.get());
  const char *cmd[] = {"loadfile", path.c_str(), nullptr};
  if (mpv_command(d->mpv, cmd) < 0) {
    if (err) *err = "the video could not be opened";
    close();
    return false;
  }
  d->path = path;
  d->quit = false;
  d->thread = std::thread([this] { d->run(); });
  return true;
#else
  (void)path, (void)loop;
  if (err) *err = "built without mpv";
  return false;
#endif
}

void WallVideo::close() {
  {
    std::lock_guard<std::mutex> g(d->lock);
    d->quit = true;
    d->wake.notify_all();
  }
  if (d->thread.joinable()) d->thread.join();
#ifdef HAVE_MPV
  if (d->mpv) mpv_set_wakeup_callback(d->mpv, nullptr, nullptr);
  if (d->render) {
    mpv_render_context_set_update_callback(d->render, nullptr, nullptr);
    mpv_render_context_free(d->render);
    d->render = nullptr;
  }
  if (d->mpv) mpv_terminate_destroy(d->mpv), d->mpv = nullptr;
#endif
  d->path.clear();
  std::lock_guard<std::mutex> g(d->lock);
  d->fresh = d->due = d->paused = false;
  d->front.clear();
}

bool WallVideo::playing() const { return !d->path.empty(); }
const std::string &WallVideo::path() const { return d->path; }

void WallVideo::pause(bool on) {
#ifdef HAVE_MPV
  if (!d->mpv) return;
  std::lock_guard<std::mutex> g(d->lock);
  if (d->paused != on) {
    d->paused = on;
    d->due = true;
    d->wake.notify_one();
  }
#else
  (void)on;
#endif
}

bool WallVideo::take(std::vector<uint8_t> &rgbx, int &w, int &h) {
  std::lock_guard<std::mutex> g(d->lock);
  if (!d->fresh) return false;
  d->fresh = false;
  rgbx.swap(d->front);
  w = d->w, h = d->h;
  return true;
}
