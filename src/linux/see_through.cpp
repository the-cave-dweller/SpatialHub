/* see_through.cpp — see see_through.h */
#include "see_through.h"

#include "capture.h"
#include "desktop_window.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <utility>

namespace desk3d {

namespace {
double clockNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

constexpr unsigned kVideoHz = 12, kDesktopHz = 2, kWindowHz = 1;   /* a 4K picture is 33 MB for the compositor to read: only when it changes, and few */
constexpr double kPictureWait = 2.0;                /* a window that gives no picture is taken for an opaque one */
constexpr double kRest = 3.0;                       /* the captures outlive a drag or an effect */
constexpr double kChecks[] = {0.0, 0.5, 1.0, 2.0, 4.0, 8.0};   /* after a change: several, as each one can catch text moving */

/* The latest picture of a stream. The callback is of PipeWire's thread. */
struct Stream {
  struct Shared {
    std::mutex lock;
    SeePicture small;
    int w = 0, h = 0;
    uint64_t count = 0;
    bool animated = false, glass = false;
    SeeSampleClock cadence;
    std::shared_ptr<const SeeVideoPicture> latest;
  };
  std::shared_ptr<Shared> shared = std::make_shared<Shared>();
  std::unique_ptr<WindowCapture> capture;
  uint64_t taken = 0;
  double openedAt = 0.0;

  bool open(const std::string &what, bool output, unsigned hz, int w, int h, bool desktop = false) {
    capture = std::make_unique<WindowCapture>();
    shared = std::make_shared<Shared>(), taken = 0, openedAt = clockNow();
    capture->preferSize(w, h);
    capture->setMemoryConsumer(hz, [s = shared, desktop, expectedW = w, expectedH = h](const uint8_t *px, int w, int h, int stride, uint32_t format) {
      if (desktop && (w != expectedW || h != expectedH)) return;
      const double at = clockNow();
      bool live = false, native = true, glass = false;
      if (desktop) {
        std::lock_guard<std::mutex> g(s->lock);
        live = s->animated, glass = s->glass;
        native = s->cadence.native(at, live);
      }
      SeePicture small;
      if (native && !seePicture(px, w, h, stride, format, 1, small)) return;
      std::shared_ptr<SeeVideoPicture> sample;
      if (live) {
        sample = std::make_shared<SeeVideoPicture>();
        sample->image = native ? videoSample(small) : videoSample(px, w, h, stride, format);
        if (!sample->image.valid()) return;
        sample->at = at;
        if (glass) sample->soft = glassSample(sample->image);
      }
      std::lock_guard<std::mutex> g(s->lock);
      if (native) s->small = std::move(small), s->w = w, s->h = h, ++s->count;
      if (desktop) s->cadence.note(at, native), s->latest = std::move(sample);
    });
    if (output ? capture->startOutput(what) : capture->start(what)) return true;
    capture.reset();
    return false;
  }
  void close() {
    if (capture) capture->stop();
    capture.reset();
  }
  void pump() {
    if (capture) capture->pump();
  }
  std::shared_ptr<const SeeVideoPicture> takeVideo(bool animated, double t, bool &refresh) {
    std::lock_guard<std::mutex> g(shared->lock);
    shared->animated = animated;
    refresh = shared->cadence.needsFinal(t);
    return std::move(shared->latest);
  }
  bool take(SeePicture &small, int &w, int &h) {
    std::lock_guard<std::mutex> g(shared->lock);
    if (shared->count == taken) return false;
    taken = shared->count, small = std::move(shared->small), w = shared->w, h = shared->h;
    return true;
  }
};

struct Probe {
  int w = 0, h = 0;       /* in the desktop's points */
  int x = 0, y = 0;
  double retryAt = 0;
  bool active = false;
  bool opaque = false, asked = false;
  bool waitedForGlass = false;
  Stream stream;
  SeePicture picture;
  SeeVerdict verdict;
  TitleGap gap;
};
}  // namespace

bool SeeScene::samePlaces(const SeeScene &o) const {
  const auto same = [](const std::vector<Window> &a, const std::vector<Window> &b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const Window &x, const Window &y) {
      return x.uuid == y.uuid && x.x == y.x && x.y == y.y && x.w == y.w && x.h == y.h && x.above == y.above && x.flat == y.flat && x.dodges == y.dodges;
    });
  };
  return desktopId == o.desktopId && levels == o.levels && firstDock == o.firstDock && guestApps == o.guestApps && screen.connector == o.screen.connector && same(stack, o.stack) && same(blocked, o.blocked) &&
         screen.x == o.screen.x && screen.y == o.screen.y && screen.w == o.screen.w && screen.h == o.screen.h &&
         pixelsW == o.pixelsW && pixelsH == o.pixelsH;
}
bool SeeScene::operator==(const SeeScene &o) const {
  return samePlaces(o) && stack == o.stack && ground == o.ground && groundW == o.groundW && groundH == o.groundH;
}

bool SeeThrough::allowed() {
  static const bool on = [] {
    const char *e = std::getenv("SPATIALHUB_SEE_THROUGH");
    return !(e && e[0] == '0');
  }();
  return on;
}

void SeeThrough::start(const std::string &connector, std::function<void()> changed) {
  if (!allowed() || thread_.joinable()) return;
  connector_ = connector, changed_ = std::move(changed), quit_ = false;
  thread_ = std::thread([this] { run(); });
}

void SeeThrough::stop() {
  {
    std::lock_guard<std::mutex> g(lock_);
    quit_ = true;
    ready_.reset(), readyScene_.reset();
  }
  wake_.notify_all();
  if (thread_.joinable()) thread_.join();
}

void SeeThrough::scene(std::shared_ptr<const SeeScene> wanted, bool suspend, bool dragging) {
  bool dropped = false;
  {
    std::lock_guard<std::mutex> g(lock_);
    std::array<float, 8> rects{};
    const auto compatible = [&](const std::shared_ptr<const SeeScene> &from) {
      return from && wanted && (from->samePlaces(*wanted) || from->translationTo(*wanted, rects));
    };
    // Keep the capture worker in the mask's original coordinates. The viewer gets
    // each new position with its depth map, including during the final rebuild.
    if (dragging && compatible(scene_)) wanted = scene_;
    if (dragging_ == dragging && suspended_ == suspend &&
        (scene_ == wanted || (scene_ && wanted && *scene_ == *wanted))) return;
    if (ready_ && !compatible(readyScene_)) ready_.reset(), readyScene_.reset(), dropped = true;
    if (dragging != dragging_) {
      std::printf("[full3d] desktop drag: %s, mask %s, live feed %s\n", dragging ? "start" : "end",
                  ready_ ? "retained" : "pending", ready_ && ready_->video ? "on" : "off");
      std::fflush(stdout);
    }
    dragging_ = dragging;
    suspended_ = suspend;
    scene_ = std::move(wanted);
    ++revision_;
  }
  wake_.notify_all();
  if (dropped) changed_();
}

std::shared_ptr<const SeeThroughFrame> SeeThrough::frame(const SeeScene *displayed, std::array<float, 8> &rects) const {
  std::lock_guard<std::mutex> g(lock_);
  rects = {};
  if (!ready_ || !readyScene_ || !displayed) return {};
  if (!readyScene_->samePlaces(*displayed) && !readyScene_->translationTo(*displayed, rects)) return {};
  return ready_;
}

void SeeThrough::run() {
  DesktopWindows desktops;
  bool desktopsAsked = false;
  double lookupStarted = 0, reportMissing = 0;
  DesktopStartup startup;
  std::map<std::string, Probe> probes;
  Stream desktop, screen;
  std::string desktopId;
  std::shared_ptr<const SeeBackdrop> backdrop;
  SeePicture screenPicture;
  UnderGlass under;
  std::shared_ptr<const SeeScene> now;
  bool dragging = false;
  std::vector<uint8_t> owners;
  std::vector<int> bare;
  int w = 0, h = 0;
  uint64_t handled = 0, serial = 0, mapSerial = 0;
  size_t extraFront=0;
  double rotateAt=0;
  double sceneAt = -10.0, checkAt = -10.0;
  size_t check = std::size(kChecks);
  SeeMotion motion;
  bool shown = false, edge = false;
  auto video = std::make_shared<SeeVideo>();
  double sampledAt = -10.0;
  SeePicture pending;
  std::string told, frontsTold;
  std::shared_ptr<const SeePicture> soft;
  uint64_t softSerial = 0;
  unsigned actual = 0, nativeFrames = 0;
  double reportAt = 0;

  const auto closeDesktop = [&] {
    desktop.close(), desktopId.clear(), backdrop.reset(), motion = {}, pending = {};
    soft.reset(), softSerial = 0;
    video = std::make_shared<SeeVideo>();
    sampledAt = -10.0;
    actual = nativeFrames = 0;
    reportAt = clockNow();
  };
  const auto closeAll = [&] {
    under = {};
    probes.clear(), closeDesktop(), screen.close(), check = std::size(kChecks);
  };
  for (;;) {
    bool repaint = false, places = false, suspended = false;
    {
      std::unique_lock<std::mutex> g(lock_);
      const bool waiting = screen.capture || check < std::size(kChecks) ||
                           std::any_of(probes.begin(), probes.end(), [](const auto &p) { return p.second.stream.capture && !p.second.picture.valid(); });
      const bool open = waiting || desktop.capture || std::any_of(probes.begin(), probes.end(), [](const auto &p) { return p.second.stream.capture != nullptr; });
      const auto news = [&] { return quit_ || revision_ != handled; };
      if (open) wake_.wait_for(g, std::chrono::milliseconds(desktop.capture && motion.count && now ? 20 : waiting ? 30 : 150), news);
      else if (now && (edge || startup.due > 0 || std::any_of(probes.begin(),probes.end(),[](auto &p){return p.second.retryAt>0;}))) wake_.wait_for(g, std::chrono::milliseconds(500), news);
      else wake_.wait(g, news);
      if (quit_) break;
      suspended = suspended_;
      if (revision_ != handled) {
        handled = revision_;
        places = !now || !scene_ || !scene_->samePlaces(*now);
        repaint = scene_ && (scene_ != now || !ready_);
        if (dragging && !dragging_) check = 0, checkAt = clockNow();
        dragging = dragging_;
        if (scene_) now = scene_, sceneAt = clockNow();
        else now.reset();
      }
    }
    const double t = clockNow();
    for (auto &p : probes) p.second.stream.pump();
    desktop.pump(), screen.pump();
    if (desktop.capture && !desktop.capture->running()) {
      closeDesktop();
      startup.defer(t);
    }
    if (desktopsAsked) desktops.dispatch();
    if (!now) {
      if (suspended || t - sceneAt > kRest) {
        closeAll();
        screenPicture = {};
        if (suspended) std::vector<uint8_t>().swap(owners);
      }
      continue;
    }
    if (places || owners.empty()) {
      under = {};
      if (w != now->pixelsW || h != now->pixelsH) closeAll();
      w = now->pixelsW, h = now->pixelsH;
      owners = seeOwners(now->stack, now->blocked, now->screen, w, h, true);
      edge = hasDesktopEdge(owners, w, h);
      bare.assign(256, 0);
      for (const uint8_t id : owners) ++bare[id];
    }
    // Reserve a capture slot for a due retry before counting live streams.
    for (auto &entry : probes) {
      Probe &p = entry.second;
      if (p.retryAt>0 && t>=p.retryAt) {
        p.retryAt=0, p.opaque=false, p.asked=false;
        p.picture={}, p.verdict={}, p.gap={};
      }
    }
    // The focused capture must survive a fully overlapping starting position.
    // This also keeps the four-stream budget when several apps are open.
    std::vector<size_t> candidates;
    const auto front = [&](size_t i) {
      const auto &v=now->stack[i];
      const auto d=now->levels.find(v.uuid);
      return v.above || v.active || (d!=now->levels.end() && d->second>=kPlane-0.002);
    };
    for (size_t i = 0; i < now->stack.size() && i < 254; ++i)
      if (!now->stack[i].flat && !now->stack[i].dodges &&
          (now->stack[i].active || bare[i+1] > 64 || (front(i) && areaOn(now->stack[i],now->screen)>0)))
        candidates.push_back(i);
    std::sort(candidates.begin(), candidates.end(), [&](size_t a, size_t b) {
      if (now->stack[a].active != now->stack[b].active) return now->stack[a].active;
      if (front(a)!=front(b)) return front(a);
      if (front(a)) return a>b;
      return bare[a+1]>bare[b+1];
    });
    // Keep focus and the nearest apps live. When there are more front
    // surfaces, time-share the final stream. Retain their last valid alpha
    // while geometry remains unchanged. Never open a fifth app stream.
    std::vector<size_t> fronts;
    for (size_t i:candidates) {
      const auto p=probes.find(now->stack[i].uuid);
      if (front(i) && i<now->firstDock && (p==probes.end() || !p->second.opaque)) fronts.push_back(i);
    }
    std::array<bool,255> resting{};
    if (fronts.size()>kSeeWindows) {
      const size_t first=kSeeWindows-1, count=fronts.size()-first;
      if (t>=rotateAt && !dragging) {
        extraFront=rotateAt>0 ? (extraFront+1)%count : 0;
        rotateAt=t+3.0;
      }
      for(size_t k=first;k<fronts.size();++k)
        resting[fronts[k]]=k!=first+extraFront%count;
    } else rotateAt=0;
    int asked = 0;   /* those known to be opaque cost nothing and take nobody's place */
    int dockStreams = 0;
    int64_t dockBudget = int64_t(now->screen.w)*now->screen.h/10;
    candidates.erase(std::remove_if(candidates.begin(), candidates.end(), [&](size_t i) {
      const auto p = probes.find(now->stack[i].uuid);
      if (p != probes.end() && p->second.opaque) return false;
      if (i >= now->firstDock) {
        // Up to three small 1 Hz strips. They never take a window's slot.
        const int64_t pixels = int64_t(now->stack[i].w)*now->stack[i].h;
        if (pixels > dockBudget || dockStreams >= 3) return true;
        dockBudget -= pixels;
        ++dockStreams;
        return false;
      }
      if (resting[i]) return false;
      return ++asked > kSeeWindows;
    }), candidates.end());
    for (auto it = probes.begin(); it != probes.end();) {
      const bool there = std::any_of(now->stack.begin(), now->stack.end(), [&](const Window &v) { return v.uuid == it->first; });
      it = there ? std::next(it) : probes.erase(it);
    }
    bool alphaChanged = false, translucent = false;
    for (auto &p : probes)   /* covered now: its stream rests, and it is asked again when it is seen */
      if (std::none_of(candidates.begin(), candidates.end(), [&](size_t i) { return now->stack[i].uuid == p.first; })) {
        p.second.stream.close();
        p.second.asked = false;
        // Never restore an old bar or clock mask after a resize, hide or move.
        if (std::any_of(now->stack.begin(), now->stack.end(), [&](const auto &v) { return v.above && v.uuid == p.first; }))
          p.second = Probe{};
      }
    for (const size_t i : candidates) {
      const Window &v = now->stack[i];
      Probe &p = probes[v.uuid];
      const bool dock=i>=now->firstDock;
      const bool resized = dock ? (p.w!=v.w || p.h!=v.h || p.x!=v.x || p.y!=v.y) :
                             (std::abs(p.w-v.w)>1 || std::abs(p.h-v.h)>1);
      if (p.stream.capture && !p.stream.capture->running()) {
        p.stream.close(), p.picture = {}, p.verdict = {}, p.asked = false, alphaChanged = true;
      }
      if (resized) p.stream.close(), p.picture = {}, p.verdict = {}, p.gap = {}, p.opaque = false, p.asked = false;
      if (p.active != v.active) {   /* the opacity and the blur of many themes follow the focus */
        if (p.opaque) {
          p.opaque=false, p.asked=false, p.retryAt=0;
          p.picture={}, p.verdict={}, p.gap={};
        }
        check = 0, checkAt = t;
      }
      if (resized) p.w = v.w, p.h = v.h, p.x=v.x, p.y=v.y, p.retryAt=0, p.waitedForGlass=false;
      p.active = v.active;
      if (resting[i]) {
        if (p.stream.capture) p.stream.close(),p.asked=false;
        translucent = translucent || p.picture.valid();
        continue;
      }
      if (!p.asked) {
        p.asked=true;
        p.opaque=!p.stream.open(v.uuid,false,kWindowHz,v.w*w/now->screen.w,v.h*h/now->screen.h);
        if (p.opaque) p.retryAt=t+(dock ? 3 : 10);
      }
      SeePicture fresh;
      int pw = 0, ph = 0;
      if (p.stream.capture && p.stream.take(fresh, pw, ph)) {
        const double sx = (double)now->pixelsW / now->screen.w, sy = (double)now->pixelsH / now->screen.h;
        if (dock ? fitPanel(fresh,v,now->screen,w,h) : (std::fabs(pw - sx * v.w) <= 2.0 && std::fabs(ph - sy * v.h) <= 2.0)) {   /* otherwise it carries a menu that hangs over */
          const bool same = sameAlpha(fresh, p.picture);
          p.picture = std::move(fresh);
          p.verdict.fit(p.picture.w, p.picture.h);
          if (!same) {
            alphaChanged = true;
            const auto guest = now->guestApps.find(v.uuid);
            p.gap = dock ? TitleGap{} : titleGap(p.picture,guest != now->guestApps.end() && guest->second);
            // The only opening on a dock may be a single row.
            p.opaque = !dock && !p.gap.end && seeThroughShare(p.picture) < kSeeShare;
            // The viewer can map a solid first buffer before its floating
            // decoration and glass arrive. Recheck once at the same size.
            if (p.opaque && guest!=now->guestApps.end() && !p.waitedForGlass) {
              p.waitedForGlass=true;
              p.retryAt=t+kPictureWait;
            }
            if (!p.opaque) check = 0, checkAt = t;
          }
        }
      }
      if (p.stream.capture && !p.picture.valid() && t - p.stream.openedAt > kPictureWait) {
        p.opaque=true;
        p.retryAt=t+(dock ? 3 : 10);
      }
      if (p.opaque && p.stream.capture) p.stream.close();
      translucent = translucent || (!p.opaque && p.picture.valid());
    }
    if (!translucent) screen.close(), check = std::size(kChecks);
    if (!translucent && !edge) {
      if (desktop.capture || backdrop) closeDesktop();
      startup = {};
    } else {
      // Prefer the panel observer's output match. A second script can be
      // registered by KWin without ever publishing its initial geometry.
      if (now->desktopId.empty() && !desktopsAsked) {
        desktopsAsked = true;
        lookupStarted = t;
        desktops.start();
        desktops.dispatch();
      }
      const std::string id = now->desktopId.empty() ? desktops.on(now->screen) : now->desktopId;
      if (id != desktopId && desktop.capture) closeDesktop();
      if (id.empty() && t - lookupStarted > 5.0 && t >= startup.due) {
        desktopsAsked = false;
        startup.defer(t);
      } else if (!id.empty() && !desktop.capture && t >= startup.due) {
        if (desktop.open(id, false, kVideoHz, w, h, true)) desktopId = id;
        else startup.defer(t);
      }
      if (!backdrop && t >= reportMissing) {
        std::printf("[full3d] desktop mask: %s, %dx%d, edge %d, translucent %d, retries %d\n",
                    id.empty() ? "looking for Plasma" : desktop.capture ? "waiting for pixels" : "waiting for stream",
                    w, h, int(edge), int(translucent), startup.failures);
        std::fflush(stdout);
        reportMissing = t + 10;
      }
    }
    SeePicture fresh;
    int pw = 0, ph = 0;
    if (desktop.capture) {
      if (desktop.take(fresh, pw, ph) && pw == now->pixelsW && ph == now->pixelsH) {
        pending = std::move(fresh);
        startup = {};
        ++nativeFrames;
      } else if (startup.expired(t, desktop.openedAt, backdrop || pending.valid())) {
        closeDesktop();
        startup.defer(t);
        std::printf("[full3d] desktop mask: no usable first frame, retry in %.0f s\n", startup.due-t);
        std::fflush(stdout);
        continue;
      }
      bool refresh = false;
      auto sample = desktop.takeVideo(motion.count != 0, t, refresh);
      if (sample && motion.count) {
        ++actual;
        std::atomic_store(&video->latest, std::move(sample));
        if (shown) changed_();
      }
      if (refresh) {
        // A damage-driven producer can stop after a reduced frame. Reacquire the
        // final native picture without removing the published coverage or projection.
        desktop.close();
        if (!desktop.open(desktopId, false, kVideoHz, now->pixelsW, now->pixelsH, true)) closeDesktop();
      }
      if (t - reportAt >= 15.0) {
        if (actual) std::printf("[full3d] desktop feed: %.1f live/s, %.1f native/s, %u live frames\n",
                                actual / (t - reportAt), nativeFrames / (t - reportAt), actual), std::fflush(stdout);
        actual = nativeFrames = 0;
        reportAt = t;
      }
    }
    // Publish only the newest video frame. The native icon texture, coverage and
    // temporal checks stay at 2 Hz, including the last picture after playback stops.
    if (pending.valid() && t - sampledAt >= 1.0 / kDesktopHz) {
      sampledAt = t;
      fresh = std::move(pending);
      pw = fresh.w, ph = fresh.h;
      auto next = std::make_shared<SeeBackdrop>();
      next->to = ph;
      if (backdrop && backdrop->picture.w == pw && backdrop->picture.h == ph) {
        const size_t row = (size_t)pw * 4;
        const auto differs = [&](int y) { return std::memcmp(&fresh.px[y * row], &backdrop->picture.px[y * row], row) != 0; };
        while (next->from < ph && !differs(next->from)) ++next->from;
        while (next->to > next->from && !differs(next->to - 1)) --next->to;
        next->previous = backdrop->serial;
        const size_t wasMoving = motion.count;
        motion.update(t, backdrop->picture, fresh);
        repaint = repaint || wasMoving != motion.count;
      } else motion.start(t, (size_t)pw * ph);
      if (next->to > next->from) {
        next->serial = ++serial, next->picture = std::move(fresh);
        backdrop = std::move(next);
        repaint = true;
        // A video changes twice a second. Do not restart a screen capture on every sample.
        if (translucent && check == std::size(kChecks) && t - checkAt >= kChecks[std::size(kChecks) - 1])
          check = std::size(kChecks) - 1, checkAt = t;
      }
    }
    if (!motion.count && std::atomic_load(&video->latest))
      std::atomic_store(&video->latest, std::shared_ptr<const SeeVideoPicture>{});
    if (motion.settle(t)) {
      repaint = true;
      if (translucent) check = 0, checkAt = t;
    }
    const bool wasShown = std::exchange(shown, backdrop && motion.shown(t));
    if (shown && !wasShown) repaint = true;
    if (!shown) {   // Check transparency while learning which pixels move.
      std::lock_guard<std::mutex> g(lock_);
      if (revision_ == handled && ready_) ready_.reset(), readyScene_.reset(), changed_();
    }
    if ((places || (shown && !wasShown)) && translucent) check = 0, checkAt = t;
    /* the check: one picture of the screen, against the last ones of the windows and the desktop */
    // The screen moved relative to the probe. Comparing against the anchor
    // would incorrectly reject valid tiles. Keep pumping desktop and alpha.
    if (dragging) {
      if (screen.capture) screen.close();
      check = std::size(kChecks);
    }
    if (!dragging && translucent && backdrop && !screen.capture && check < std::size(kChecks) && t - checkAt >= kChecks[check])
      if (!screen.open(connector_, true, 5, now->pixelsW, now->pixelsH)) check = std::size(kChecks);
    bool judged = false;
    if (screen.capture && !backdrop) screen.close();
    if (screen.capture && backdrop) {
      if (screen.take(screenPicture, pw, ph)) {
        for (const size_t i : candidates) {
          Probe &p = probes[now->stack[i].uuid];
          if (!p.opaque && p.picture.valid())
            judgeSeeThrough(screenPicture, backdrop->picture, p.picture, seeOrigin(now->stack[i], now->screen, w, h),
                            owners, (uint8_t)(i + 1), p.verdict, motion.moving, p.gap,
                            now->guestApps.count(now->stack[i].uuid) != 0);
        }
        judged = true;
      }
      if (judged || t - screen.openedAt > kPictureWait) {
        screen.close();
        if (check < std::size(kChecks)) ++check;
      }
    }
    if (!shown || (!repaint && !alphaChanged && !judged)) continue;
    std::shared_ptr<SeeThroughFrame> next;
    int good = 0, bad = 0;
    if ((translucent || edge) && backdrop) {
      std::vector<SeeWindow> windows;
      unsigned docks = 0, fixed = 0, guests = 0, accepted = 0;
      for (const size_t i : candidates) {
        const Probe &p = probes[now->stack[i].uuid];
        if (p.opaque || !p.picture.valid()) continue;
        good += p.verdict.count(true), bad += p.verdict.count(false);
        const auto &v = now->stack[i];
        const auto guest = now->guestApps.find(v.uuid);
        const bool windowsApp = guest != now->guestApps.end(), dock = i >= now->firstDock;
        docks += dock;
        fixed += v.above && !dock;
        guests += windowsApp;
        accepted += windowsApp && p.verdict.count(true) > 0;
        windows.push_back({(uint8_t)(i + 1), seeOrigin(v, now->screen, w, h), &p.picture, p.verdict.usable(true, windowsApp), p.verdict.cols,
                           v.active && !v.above, windowsApp && !guest->second ? TitleGap{} : p.gap, dock, windowsApp});
      }
      next = std::make_shared<SeeThroughFrame>();
      if (motion.count && std::atomic_load(&video->latest)) next->video = video;
      paintSeeThrough(owners, windows, w, h, now->ground.get(), now->groundW, now->groundH, *next, motion.moving);
      next->backdrop = backdrop;
      if (alphaChanged && !judged) under={};
      if (judged && !dragging && screenPicture.w==w && screenPicture.h==h)
        under.measure(screenPicture,now->screen,now->stack,now->blocked,now->levels,windows);
      if (under.image && !dragging) {
        next->underCount=under.paint(windows,w,h,next->rg);
        if(next->underCount) next->under=under.image;
      }
      prepareSlit(now->stack, now->blocked, now->screen, now->levels, windows, *next);
      {
        std::lock_guard<std::mutex> g(desktop.shared->lock);
        desktop.shared->glass = next->softCount || next->tintCount;
      }
      if (next->softCount || next->tintCount || next->under) {
        if (softSerial != backdrop->serial) soft = glassSample(backdrop->picture), softSerial = backdrop->serial;
        next->soft = soft;
      }
      char status[320];
      std::snprintf(status, sizeof status, "[full3d] fixed surfaces: %u docks, %u pinned, panel correction %s, Windows %u/%zu, %u verified, Windows correction %s, floating gap %s, glass %s, Windows glass %s, rear slit %s, glass bridges %s, tint %s, panel rim %s, rear glass %s",
                    docks, fixed, next->dockCount ? "yes" : "no", guests, now->guestApps.size(), accepted,
                    next->guestCount ? "yes" : "no", next->guestGap ? "yes" : "no", next->soft ? "on" : "off",
                    next->guestSoft ? "yes" : "no", next->rearPixels ? "yes" : "no", next->glassBridges ? "yes" : "no",
                    next->tintCount ? "yes" : "no", next->rimCount ? "yes" : "no", next->under ? "yes" : "no");
      if (frontsTold != status) frontsTold = status, std::printf("%s\n", status), std::fflush(stdout);
      const double seen = next->seen;
      const size_t local = next->localCount;
      const int gapRows = next->gapRows;
      if (seen <= 0.0 && !edge && !local && !next->under) next.reset();
      char line[232];
      std::snprintf(line, sizeof line, "[full3d] see-through: %zu windows, %.1f %% of the screen, %d valid tiles, %d rejected, edges %s, local motion %s, focused alpha %zu px, title gap %d rows",
                    windows.size(), 100.0 * seen, good, bad, edge ? "on" : "off", motion.count ? "video" : "no", local, gapRows);
      if (told != line) told = line, std::printf("%s\n", line), std::fflush(stdout);
    }
    // The renderer also takes lock_. Compare the immutable map (16+ MB at
    // UHD) off-lock, and publish only if the snapshot is still current.
    std::shared_ptr<const SeeThroughFrame> previous;
    {
      std::lock_guard<std::mutex> g(lock_);
      if (revision_ != handled) continue;
      previous = ready_;
    }
    const bool sameMask=next && previous && next->w==previous->w && next->h==previous->h &&
                        next->rg==previous->rg;
    if (next) next->mapSerial=sameMask ? previous->mapSerial : ++mapSerial;
    const bool same = (!next && !previous) || (sameMask && next->backdrop==previous->backdrop &&
        next->video==previous->video && next->slit==previous->slit && next->under==previous->under &&
        next->soft==previous->soft && next->tintCount==previous->tintCount);
    bool changed = false;
    {
      std::lock_guard<std::mutex> g(lock_);
      if (revision_ != handled || ready_ != previous) continue;
      if (readyScene_ && next && !readyScene_->samePlaces(*now)) changed = true;
      readyScene_ = next ? now : nullptr;
      if (!same) ready_ = std::move(next), changed = true;
    }
    if (changed) changed_();
  }
  closeAll();
}

}  // namespace desk3d
