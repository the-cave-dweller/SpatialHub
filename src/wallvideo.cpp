/* wallvideo.cpp — see wallvideo.h */
#include "wallvideo.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

#ifdef HAVE_MPV
#include <dlfcn.h>
#include <mpv/client.h>
#include <mpv/render.h>

/* (2.8.5) libmpv is opened when the first wallpaper or screen saver video starts, not linked: the core starts without it and
   its ~165 libraries, and mpv is an optional package. Built against the headers, so every call keeps its exact type. */
namespace {
struct MpvApi {
#define WALLVIDEO_MPV_CALLS(X)                                                                                         \
  X(mpv_create) X(mpv_set_option_string) X(mpv_set_option) X(mpv_initialize) X(mpv_observe_property)                \
  X(mpv_set_wakeup_callback) X(mpv_command) X(mpv_wait_event) X(mpv_error_string) X(mpv_set_property_async)          \
  X(mpv_terminate_destroy) X(mpv_render_context_create) X(mpv_render_context_set_update_callback)                    \
  X(mpv_render_context_update) X(mpv_render_context_render) X(mpv_render_context_free)
#define WALLVIDEO_MPV_MEMBER(name) decltype(&::name) name = nullptr;
  WALLVIDEO_MPV_CALLS(WALLVIDEO_MPV_MEMBER)
#undef WALLVIDEO_MPV_MEMBER
  std::string error;
};

const MpvApi &mpvApi() {
  static const MpvApi api = [] {
    MpvApi a;
    void *lib = nullptr;
    // API 2 is the soname of the headers this file is built against.
    for (const char *name : {"libmpv.so.2", "libmpv.so"})
      if ((lib = ::dlopen(name, RTLD_NOW | RTLD_LOCAL))) break;
    if (!lib) {
      a.error = "mpv is not installed (libmpv was not found)";
      return a;
    }
    bool all = true;
#define WALLVIDEO_MPV_LOAD(name)                                          \
  a.name = reinterpret_cast<decltype(&::name)>(::dlsym(lib, #name));     \
  all = all && a.name;
    WALLVIDEO_MPV_CALLS(WALLVIDEO_MPV_LOAD)
#undef WALLVIDEO_MPV_LOAD
    if (!all) {
      a = MpvApi{};
      a.error = "the installed libmpv is missing part of its render API";
    }
    return a;
  }();
  return api;
}
}  // namespace
#endif

struct WallVideo::Impl {
  std::string path;
  std::atomic<int> volume{0};
  std::function<bool()> audioAllowed;
  std::mutex lock;
  std::condition_variable wake;
  bool due = false, quit = false, paused = false;   /* under lock */
  std::thread thread;
  std::vector<uint8_t> front;   /* under `lock` */
  int w = 0, h = 0;
  bool fresh = false;
#ifdef HAVE_MPV
  const MpvApi *api = nullptr;
  mpv_handle *mpv = nullptr;
  mpv_render_context *render = nullptr;
  static void onUpdate(void *data) {
    Impl *s = static_cast<Impl *>(data);
    std::lock_guard<std::mutex> g(s->lock);
    s->due = true;
    s->wake.notify_one();
  }
  void run(int initialVolume);
#endif
};

#ifdef HAVE_MPV
namespace {
enum Request : uint64_t { kWidth = 1, kHeight, kPause, kVolume, kAudioTrack };
// Match Qt AudioOutput's linear amplitude by inverting mpv's cubic gain.
double mpvVolume(int percent) { return 100.0 * std::cbrt(percent / 100.0); }
}

void WallVideo::Impl::run(int initialVolume) {
  std::vector<uint8_t> store, out;
  int64_t vw = 0, vh = 0;
  bool pendingFrame = false, appliedPause = false;
  std::optional<bool> pendingPause;
  int appliedVolume = initialVolume, requestedVolume = initialVolume, sent = 0;
  bool trackEnabled = initialVolume > 0;
  uint64_t audioRequest = 0;
  using Clock = std::chrono::steady_clock;
  auto checkAt = Clock::time_point::min();
  bool allowed = true;
  for (;;) {
    bool wantPause, playerUpdate;
    {
      std::unique_lock<std::mutex> g(lock);
      const auto ready = [this] { return due || quit; };
      if (audioAllowed && volume.load() > 0) wake.wait_until(g, checkAt, ready);
      else wake.wait(g, ready);
      if (quit) break;
      playerUpdate = due;
      due = false;
      wantPause = paused;
    }
    const int preferred = volume.load();
    if (audioAllowed && preferred > 0) {
      const auto now = Clock::now();
      if (now >= checkAt) {
        allowed = audioAllowed();
        checkAt = now + std::chrono::milliseconds(50);
      }
    } else {
      checkAt = Clock::time_point::min();
    }
    const int gain = allowed ? preferred : 0;
    bool syncAudio = gain != requestedVolume;
    requestedVolume = gain;
    if (!playerUpdate && !syncAudio) continue;
    // A zero timeout is safe on the render thread. A synchronous property
    // lookup can block on the very frame that this thread still has to draw.
    for (;;) {
      const mpv_event *event = api->mpv_wait_event(mpv, 0);
      if (event->event_id == MPV_EVENT_NONE) break;
      if (event->event_id == MPV_EVENT_PROPERTY_CHANGE) {
        const auto *p = static_cast<const mpv_event_property *>(event->data);
        const int64_t value = p->format == MPV_FORMAT_INT64 ? *static_cast<const int64_t *>(p->data) : 0;
        if (event->reply_userdata == kWidth) vw = value;
        if (event->reply_userdata == kHeight) vh = value;
      } else if (event->event_id == MPV_EVENT_SET_PROPERTY_REPLY && event->reply_userdata == kPause && pendingPause) {
        if (event->error >= 0) appliedPause = *pendingPause;
        pendingPause.reset();
      } else if (event->event_id == MPV_EVENT_SET_PROPERTY_REPLY && audioRequest && event->reply_userdata == audioRequest) {
        if (event->error >= 0) {
          if (audioRequest == kVolume) appliedVolume = sent;
          else trackEnabled = sent != 0;
          syncAudio = true;
        }
        audioRequest = 0;
      } else if (event->event_id == MPV_EVENT_FILE_LOADED) {
        syncAudio = true;
      } else if (event->event_id == MPV_EVENT_END_FILE) {
        const auto *end = static_cast<const mpv_event_end_file *>(event->data);
        if (end->reason == MPV_END_FILE_REASON_ERROR) {
          std::fprintf(stderr, "[wallpaper] mpv could not play the file: %s\n", api->mpv_error_string(end->error));
          return;
        }
      }
    }
    // The viewer reports visibility on every refresh. Only send transitions,
    // with at most one reply outstanding so fast changes cannot be reordered.
    if (!pendingPause && wantPause != appliedPause) {
      int flag = wantPause;
      if (api->mpv_set_property_async(mpv, kPause, "pause", MPV_FORMAT_FLAG, &flag) >= 0) pendingPause = wantPause;
    }
    // Set the gain before selecting a track. Serialize replies so the last
    // control change wins even when the user toggles during an audio restart.
    if (syncAudio && !audioRequest) {
      sent = gain;
      if (appliedVolume != gain) {
        double value = mpvVolume(gain);
        if (api->mpv_set_property_async(mpv, kVolume, "volume", MPV_FORMAT_DOUBLE, &value) >= 0) audioRequest = kVolume;
      } else if (trackEnabled != (gain > 0)) {
        const char *track = gain > 0 ? "auto" : "no";
        if (api->mpv_set_property_async(mpv, kAudioTrack, "aid", MPV_FORMAT_STRING, &track) >= 0) audioRequest = kAudioTrack;
      }
    }
    if (api->mpv_render_context_update(render) & MPV_RENDER_UPDATE_FRAME) pendingFrame = true;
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
    if (api->mpv_render_context_render(render, p) < 0) continue;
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
WallVideo::WallVideo(std::function<bool()> audioAllowed) : WallVideo() { d->audioAllowed = std::move(audioAllowed); }
WallVideo::~WallVideo() { close(); }

bool WallVideo::open(const std::string &path, bool loop, std::string *err) {
  close();
#ifdef HAVE_MPV
  if (path.empty()) return false;
  const MpvApi &loaded = mpvApi();
  if (!loaded.mpv_create) {
    if (err) *err = loaded.error;
    return false;
  }
  d->api = &loaded;
  d->mpv = d->api->mpv_create();
  if (!d->mpv) {
    if (err) *err = "mpv could not start";
    return false;
  }
  for (const auto &o : std::vector<std::pair<const char *, const char *>>{{"config", "no"}, {"terminal", "no"}, {"vo", "libmpv"}, {"audio-file-auto", "no"}, {"sid", "no"}, {"hwdec", "auto-copy-safe"},
                                                                          {"keep-open", "yes"}, {"osc", "no"}, {"load-scripts", "no"}, {"ytdl", "no"}, {"loop-file", loop ? "inf" : "no"}})
    d->api->mpv_set_option_string(d->mpv, o.first, o.second);
  char renderApi[] = "sw";
  mpv_render_param p[] = {{MPV_RENDER_PARAM_API_TYPE, renderApi}, {MPV_RENDER_PARAM_INVALID, nullptr}};
  const int preferred = d->volume.load();
  const int initialVolume = preferred && d->audioAllowed && !d->audioAllowed() ? 0 : preferred;
  double volume = mpvVolume(initialVolume);
  if (d->api->mpv_set_option_string(d->mpv, "aid", initialVolume ? "auto" : "no") < 0 ||
      d->api->mpv_set_option(d->mpv, "volume", MPV_FORMAT_DOUBLE, &volume) < 0 ||
      d->api->mpv_initialize(d->mpv) < 0 || d->api->mpv_render_context_create(&d->render, d->mpv, p) < 0 ||
      d->api->mpv_observe_property(d->mpv, kWidth, "dwidth", MPV_FORMAT_INT64) < 0 ||
      d->api->mpv_observe_property(d->mpv, kHeight, "dheight", MPV_FORMAT_INT64) < 0) {
    if (err) *err = "mpv could not be prepared";
    close();
    return false;
  }
  d->api->mpv_set_wakeup_callback(d->mpv, &Impl::onUpdate, d.get());
  d->api->mpv_render_context_set_update_callback(d->render, &Impl::onUpdate, d.get());
  const char *cmd[] = {"loadfile", path.c_str(), nullptr};
  if (d->api->mpv_command(d->mpv, cmd) < 0) {
    if (err) *err = "the video could not be opened";
    close();
    return false;
  }
  d->path = path;
  d->quit = false;
  d->thread = std::thread([this, initialVolume] { d->run(initialVolume); });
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
  if (d->mpv) d->api->mpv_set_wakeup_callback(d->mpv, nullptr, nullptr);
  if (d->render) {
    d->api->mpv_render_context_set_update_callback(d->render, nullptr, nullptr);
    d->api->mpv_render_context_free(d->render);
    d->render = nullptr;
  }
  if (d->mpv) d->api->mpv_terminate_destroy(d->mpv), d->mpv = nullptr;
#endif
  d->path.clear();
  std::lock_guard<std::mutex> g(d->lock);
  d->fresh = d->due = d->paused = false;
  d->front.clear();
}

bool WallVideo::available(std::string *why) {
#ifdef HAVE_MPV
  const MpvApi &api = mpvApi();
  if (why) *why = api.error;
  return api.mpv_create != nullptr;
#else
  if (why) *why = "built without mpv";
  return false;
#endif
}

bool WallVideo::playing() const { return !d->path.empty(); }
const std::string &WallVideo::path() const { return d->path; }

void WallVideo::audio(bool enabled, int volume) {
  const int gain = enabled ? std::clamp(volume, 0, 100) : 0;
  if (gain == d->volume.load()) return;
#ifdef HAVE_MPV
  std::lock_guard<std::mutex> g(d->lock);
  d->due = true;
  d->wake.notify_one();
#endif
  d->volume = gain;
}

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
