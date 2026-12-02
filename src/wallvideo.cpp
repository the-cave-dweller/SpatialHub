/* wallvideo.cpp — see wallvideo.h */
#include "wallvideo.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>

#ifdef HAVE_MPV
#include <mpv/client.h>
#include <mpv/render.h>
#endif

struct WallVideo::Impl {
  std::string path;
  std::mutex lock;
  std::condition_variable wake;
  bool due = false;
  std::atomic<bool> quit{false};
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
    s->wake.notify_all();
  }
  void run();
#endif
};

#ifdef HAVE_MPV
void WallVideo::Impl::run() {
  std::vector<uint8_t> store, out;
  while (!quit.load()) {
    {
      std::unique_lock<std::mutex> g(lock);
      wake.wait_for(g, std::chrono::milliseconds(200), [this] { return due || quit.load(); });
      if (quit.load()) break;
      if (!due) continue;
      due = false;
    }
    if (!(mpv_render_context_update(render) & MPV_RENDER_UPDATE_FRAME)) continue;
    int64_t vw = 0, vh = 0;
    if (mpv_get_property(mpv, "dwidth", MPV_FORMAT_INT64, &vw) < 0 || mpv_get_property(mpv, "dheight", MPV_FORMAT_INT64, &vh) < 0 || vw < 2 || vh < 2) continue;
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
    out.resize((size_t)nw * nh * 4);
    for (int y = 0; y < nh; y++) std::copy(base + stride * y, base + stride * y + (size_t)nw * 4, out.begin() + (long)((size_t)nw * 4 * y));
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
  if (mpv_initialize(d->mpv) < 0 || mpv_render_context_create(&d->render, d->mpv, p) < 0) {
    if (err) *err = "mpv could not be prepared";
    close();
    return false;
  }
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
  if (d->render) mpv_render_context_free(d->render), d->render = nullptr;
  if (d->mpv) mpv_terminate_destroy(d->mpv), d->mpv = nullptr;
#endif
  d->path.clear();
  d->fresh = false, d->due = false;
  d->front.clear();
}

bool WallVideo::playing() const { return !d->path.empty(); }
const std::string &WallVideo::path() const { return d->path; }

void WallVideo::pause(bool on) {
#ifdef HAVE_MPV
  if (!d->mpv) return;
  int flag = on ? 1 : 0;
  mpv_set_property_async(d->mpv, 0, "pause", MPV_FORMAT_FLAG, &flag);
#else
  (void)on;
#endif
}

bool WallVideo::take(std::vector<uint8_t> &rgba, int &w, int &h) {
  std::lock_guard<std::mutex> g(d->lock);
  if (!d->fresh) return false;
  d->fresh = false;
  rgba.swap(d->front);
  w = d->w, h = d->h;
  return true;
}
