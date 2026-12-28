/* desk_session.cpp — see desk_session.h */
#include "desk_session.h"

#include "ajuste.h"
#include "bususuario.h"
#include "desk_reveal.h"
#include "desktop_popups.h"
#include "desk_panels.h"
#include "guest_game_depth.h"
#include "hub_visibility.h"
#include "pantallas.h"
#include "penguins.h"
#include "preferencias.h"
#include "screensavers.h"
#include "util.h"
#include "video_regions.h"
#include "wallpaper.h"
#include "wallvideo.h"
#include "wm.h"
#include "image_viewer.h"
#ifdef HAVE_CAPTURE
#include "capture.h"
#include "see_through.h"
#endif
#ifdef HAVE_ORT
#include "depth.h"
#endif

#include <unistd.h>
#include <sys/eventfd.h>

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <set>
#include <thread>
#include <sys/stat.h>

namespace desk3d {

namespace {
double clockNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

std::vector<Display> displaysOf(WindowMonitor &wm) {
  std::vector<Display> all;
  const std::vector<pantallas::Pantalla> known = pantallas::lista();
  for (const WindowMonitor::Salida &o : wm.outputs()) {
    Display d{o.name, false, o.x, o.y, o.w, o.h};
    for (const pantallas::Pantalla &p : known)
      if (p.conector == o.name) d.is3D = p.clase == pantallas::Con3D;
    all.push_back(d);
  }
  return all;
}

void packDepthMap(const std::vector<uint8_t> &depth, const std::vector<uint8_t> &owners,
                  const desk3d::WindowTilt &tilt, std::vector<uint8_t> &rg) {
  const size_t size = depth.size();
  rg.resize(size * 2);
  const uint8_t *src = depth.data();
  uint8_t *dst = rg.data();
  if (tilt.front[2] == 0.0f) {
    for (size_t k = 0; k < size; ++k) {
      dst[k * 2] = src[k];
      dst[k * 2 + 1] = src[k];
    }
  } else {
    const uint8_t *owner = owners.data();
    for (size_t k = 0; k < size; ++k) {
      dst[k * 2] = src[k];
      dst[k * 2 + 1] = tilt.pivot[owner[k]];
    }
  }
}

}  // namespace

struct Session::Impl {
  WindowMonitor wm;
  std::string connector;
  std::thread thread;
  std::atomic<bool> quit{false}, out{false}, gone{false};
  std::atomic<bool> placementEnabled{true};
  /* (2.0) our window is not where the screen starts: where it should go (see misplaced()) */
  std::atomic<bool> off{false};
  std::atomic<int> offX{0}, offY{0}, offW{0}, offH{0};
  std::atomic<int> seenX{0}, seenY{0}, seenW{0}, seenH{0};   /* (2.4.1) where it was and how large */

  /* (3.5.14) written when a map is painted or the reveal strips change (desk_session.h, wakeFd) */
  const int wake = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
  void wakeViewer() const {
    if (wake < 0) return;
    const uint64_t one = 1;
    [[maybe_unused]] const ssize_t written = ::write(wake, &one, sizeof one);
  }

  mutable std::mutex lock;   /* what follows is also of the viewer's thread */
  std::vector<uint8_t> map;
  int mw = 0, mh = 0;
  bool fresh = false;
  std::chrono::steady_clock::time_point freshSince;   /* (3.5.14) when `fresh` last turned true */
  int windows = 0;
  long painted = 0;
  double paintMs = 0.0;

  /* ---- the videos ---- */
  std::vector<uint8_t> small;   /* the last small copy, not looked at yet */
  int smallSide = 0;
  struct Video {
    int id = 0;
    std::string window;
    videoregions::Box box;   /* where it is now, from 0 to 1 */
    // A paint snapshot can keep using this map while the network publishes a newer one.
    std::shared_ptr<const std::vector<uint8_t>> map;
    int side = 0;
    double askedAt = -10.0, amount = 0.0;
    bool here = true;
  };
  std::vector<Video> videos;
  int nextId = 1, lastGiven = 0;
  bool netReady = false, netBusy = false, videosMoved = false, videosOn = true;
  bool performance = false;   /* (2.6.17) the settings' depth mode is performance mode: depth from the image, no network */
  /* (2.6.17) a video wallpaper has waited too long for the network: the videos in windows let it go first */
  bool wallWaiting = false;
  /* (2.6.17) a mono video screen saver that covers the screen: when the viewer last said so, its map from the network and the one drawn */
  double saverVideoAt = -10.0, saverAskedAt = -10.0, saverFadeAt = 0.0;
  std::vector<uint8_t> saverMap;
  int saverSide = 0, saverShownSide = 0;
  bool saverNew = false;
  ReliefFade saverRelief;
  int backdrop = kPlain, many = 100, speed = 100;
  bool revealEnabled = true, bothSides = false;
  std::string saverId;
  bool saverCovers = false;
  std::vector<uint8_t> wallMap;   /* the network's, of the wallpaper */
  int wallSide = 0;
  bool wallNew = false;
  std::shared_ptr<const WallpaperReference> wallpaperReference;
  std::atomic<double> wallSeen{1.0};
  std::atomic<bool> full{false};
  std::atomic<bool> gamePlaying{false};
  std::atomic<bool> saverOnOutput{false};
  std::vector<float> folk;   /* under `lock` */
  std::vector<Session::Seen> seenWindows;   /* (2.2) under `lock` */
  long netMaps = 0;
  double netMs = 0.0;
  std::string model;
  int gpu = 0;
  std::thread netThread;
  std::condition_variable work;
  bool hasWork = false;
  Part workPart;
  std::vector<uint8_t> workPx;
  int workSide = 0;
  void net();

  /* what is asked of Plasma and KWin over the bus, in a thread of its own: an answer can take long */
  std::thread busThread;
  std::atomic<bool> flat{false};   /* an effect has the windows out of their place (desk3d::flattens) */
  std::atomic<bool> refreshEffects{false};
  std::atomic<bool> wobbly{true};   /* keep the wider margin until KWin reports whether the effect is loaded */
  std::atomic<float> headSide{0.0f};   /* (2.0) where the head is, for those effects (desk3d::turnTowards) */
  std::atomic<bool> gazeTilt{false};
  std::array<float, 4> gazeFront{};   // The focused window's bounds, committed with its depth and mask.
  std::vector<Window> panels;      /* under `lock` */
  bool panelsNew = false;
  std::atomic<bool> docksMissing{false};
  std::unique_ptr<DesktopPopups> replacement, retired; // handoff under lock
  Display busScreen;               /* under `lock` */
  void bus();

#ifdef HAVE_CAPTURE
  std::thread revealThread;
  mutable std::mutex revealLock;
  std::condition_variable revealWork;
  std::optional<RevealTarget> wantedReveal;
  std::shared_ptr<const RevealFrame> readyReveal;
  uint64_t revealRevision = 0;
  std::shared_ptr<const SeeScene> mapScene, takenScene;  // paired with depth, under lock
  SeeThrough seeThrough;   /* (3.6.32) the desktop seen through the translucent windows */
  void setReveal(std::optional<RevealTarget> wanted);
  void runReveal();
#endif

  void run();
  bool lookAfterOwn(const std::vector<WindowInfo> &all, const std::string &back, double now, const Display &screen);
  double orderedAt = -10.0, activeAt = -10.0;
  bool said = false, saidFull = false;
};

#ifdef HAVE_CAPTURE
void Session::Impl::setReveal(std::optional<RevealTarget> wanted) {
  std::lock_guard<std::mutex> g(revealLock);
  if (wantedReveal == wanted) return;
  wantedReveal = std::move(wanted);
  if (readyReveal) readyReveal.reset(), wakeViewer();   /* the viewer drops the stale strips at once */
  ++revealRevision;
  revealWork.notify_one();
}

void Session::Impl::runReveal() {
  uint64_t handled = 0;
  while (!quit.load()) {
    std::unique_lock<std::mutex> g(revealLock);
    revealWork.wait(g, [&] { return quit.load() || handled != revealRevision; });
    if (quit.load()) break;
    handled = revealRevision;
    if (!wantedReveal) continue;
    const auto invalid = [&] { return quit.load() || handled != revealRevision; };
    if (revealWork.wait_for(g, std::chrono::duration<double>(kRevealSettle), invalid)) continue;
    const RevealTarget target = *wantedReveal;
    const uint64_t revision = handled;
    g.unlock();

    WindowCapture capture;
    auto publisher = std::make_shared<RevealPublisher>(target);
    capture.setMemoryConsumer(target.captureHz(), [this, publisher, revision](const uint8_t *px, int w, int h, int stride, uint32_t fmt) {
      {
        std::lock_guard<std::mutex> lock(revealLock);
        if (quit.load() || revealRevision != revision) return;
      }
      if (!publisher->update(px, w, h, stride, fmt)) return;
      std::lock_guard<std::mutex> lock(revealLock);
      if (!quit.load() && revealRevision == revision) readyReveal = publisher->frame(), wakeViewer();
    });
    if (!capture.start(target.rear.uuid)) continue;
    const double deadline = clockNow() + 1.5;
    bool received = false;
    while (capture.running()) {
      capture.pump();
      g.lock();
      received = received || readyReveal != nullptr;
      const bool done = invalid() || (!received && clockNow() >= deadline) ||
                        revealWork.wait_for(g, std::chrono::milliseconds(32), invalid);
      g.unlock();
      if (done) break;
    }
    capture.stop();
    std::lock_guard<std::mutex> lock(revealLock);
    if (revealRevision == revision && readyReveal) readyReveal.reset(), wakeViewer();
  }
}
#endif

/* the viewer's window. True when it is left out */
bool Session::Impl::lookAfterOwn(const std::vector<WindowInfo> &all, const std::string &back, double now, const Display &screen) {
  for (const WindowInfo &w : all) {
    if (w.pid != (uint32_t)::getpid()) continue;
    const bool excluded = (w.states & WindowInfo::ExcludeFromCapture) != 0;
    /* (2.0) where it is: KWin moves it now and then. MEASURED on 1 Dec, after changing the CRT's mode in the display settings: at 0,91 instead of
       0,0, and the whole picture 91 points lower than what the mouse points at (Rodolfo: «en la captura muestra mi cursor en preferir eficiencia,
       pero lo tengo en integrado») */
    /* (2.4.1) and its size: MEASURED on 2 Dec, Full 3D mode started with the CRT (DP-7, 1920x1440) active: our window at 0,0 of DP-4 but
       1920x1440 instead of 2560x1440. KWin had put it first on the CRT and cut it to fit, and moving it kept that size: the whole desktop
       squeezed into three quarters of the width, and the real one showing on the right (Rodolfo: «se abrió así») */
    if (screen.w > 0 && screen.h > 0) {
      offX.store(screen.x), offY.store(screen.y), offW.store(screen.w), offH.store(screen.h);
      seenX.store(w.x), seenY.store(w.y), seenW.store((int)w.w), seenH.store((int)w.h);
      off.store(w.x != screen.x || w.y != screen.y || (w.w > 0 && (int)w.w != screen.w) || (w.h > 0 && (int)w.h != screen.h));
    }
    std::string err;
    if (excluded && !said) {
      said = true;
      std::printf("[full3d] our window is left out of the captures\n");
      std::fflush(stdout);
    }
    if (!placementEnabled.load()) {
      if (!excluded && now - orderedAt > 0.25) {
        orderedAt = now;
        wm.setState(w.uuid, WindowInfo::ExcludeFromCapture, true, &err);
        wm.flush();
      }
      return excluded;
    }
    if (now - orderedAt > 0.25) {
      bool asked = false;
      /* left out of the captures, on top of everything, and neither in the task bar nor in Alt+Tab: it is not a window to go to */
      for (uint32_t s : {(uint32_t)WindowInfo::ExcludeFromCapture, (uint32_t)WindowInfo::KeepAbove, (uint32_t)WindowInfo::SkipTaskbar, (uint32_t)WindowInfo::SkipSwitcher})
        if (!(w.states & s)) wm.setState(w.uuid, s, true, &err), asked = true;
      /* (2.4.1) and never at full screen: KWin gives it the size of the screen it has it on, which may be another one (the service asked for it
         until 2.4.1; see main.cpp). Out of it, misplaced() gives it back its place and its size */
      if (w.fullscreen()) {
        wm.setState(w.uuid, WindowInfo::Fullscreen, false, &err), asked = true;
        if (!saidFull) std::printf("[full3d] our window was at full screen (%d,%d %ux%u): taken out of it\n", w.x, w.y, w.w, w.h), std::fflush(stdout);
      }
      saidFull = w.fullscreen();
      if (asked) orderedAt = now, wm.flush();
    }
    if (w.active() && !back.empty() && now - activeAt > 0.25) {
      activeAt = now;
      wm.setState(back, WindowInfo::Active, true, &err);
      wm.flush();
    }
    return excluded;
  }
  return false;
}

void Session::Impl::run() {
  bool dirty = true, geometryDirty = false, haveOrder = false;
  wm.setOnChange([&] {
    dirty = true;
    refreshEffects = true;
  }, true);
  Focus focus;
  PanelLayout panelLayout;
  auto popups = std::make_unique<DesktopPopups>();
  popups->start();
  Depths depths;
  Display screen;
  std::vector<Window> stack;
  std::vector<std::string> order;
  std::map<std::string, double> to;
  std::string back;   /* the last window that had the focus, ours aside */
  double orderAt = -10.0, stackAt = -10.0, controlAt = -10.0, screensAt = -10.0, steppedAt = clockNow();
  const double initialOrderDeadline = steppedAt + 0.25;
#ifdef HAVE_CAPTURE
  double outputScale = 1.0;
  int outputW = 0, outputH = 0;   /* the screen's own pixels */
  bool seeNeedsUpdate = true, wasDragging = false;
  StaticFronts fronts;
  std::map<std::string, bool> guestApps;
  std::map<std::string, std::pair<double, guestwin::DesktopMode>> guestPolicy;
  std::shared_ptr<const SeeScene> nextScene;
  std::shared_ptr<const std::vector<uint8_t>> seeGround;
  bool seeGroundNew = false;
  double sampledGroundAt = -10.0;
  bool revealNeedsUpdate = true;
  int revealBackdropWas = kPlain;
#endif
  bool moving = true, again = true, gazeWas = false;
  std::vector<Window> panelsNow;
  std::set<std::string> flatAppsNow;
  [[maybe_unused]] std::set<std::string> guests;   /* windows with a virtual machine's picture */
  const std::string rulesPath = ajuste::rutaServeConf();
  long long rulesStamp = -2;
  double rulesAt = -10.0;
  bool bothSidesNow = false;
  Moves moves;
  double flatNow = 0.0, headDrawn = 0.0;
  Wallpaper wallpaper;
  int folkWas = 0;   /* who goes about on the windows now (screensavers::One) */
  penguins::Troupe troupe;
  std::vector<uint8_t> ground;
  int wallSideNow = 0, backdropWas = kPlain;
  double relief = 0.0, reliefDrawn = -1.0;
  ReliefFade wallRelief;   /* (2.0) the wallpaper's map, and the previous one while the new one comes in (reliefFadeFor) */
  double groundRelief = -1.0;
  int groundWidth = 0, groundHeight = 0;
  std::shared_ptr<const WallpaperReference> referenceUsed;
  bool saverWas = false;
  videoregions::Finder finder;
  bool hubOpen = false;   /* our settings panel is on the screen (see below) */
  std::vector<uint8_t> grounds, rg, top, grey, seenSmall;
  std::vector<Video> shown;
  constexpr double geometryInterval = 1.0 / 240.0;
  while (!quit.load()) {
    wm.waitAndDispatch((moving || geometryDirty) ? 4 : folkWas ? 12 : 25);
    const double now = clockNow();
    if (now - rulesAt > 0.35) {
      rulesAt = now;
      struct stat info {};
      const long long stamp = ::stat(rulesPath.c_str(), &info) == 0
          ? (long long)info.st_mtim.tv_sec * 1000000000LL + info.st_mtim.tv_nsec + info.st_size : -1;
      if (stamp != rulesStamp) {
        rulesStamp = stamp;
        std::set<std::string> flatRules;
        for (const auto &[app, mode] : ajuste::leerAutoEnServeConf())
          if (mode == "flat") flatRules.insert(app);
        if (flatRules != flatAppsNow) flatAppsNow = std::move(flatRules), geometryDirty = true;
      }
    }
    if (now - screensAt > 1.0) {   /* where the screen is, and whether it still is */
      screensAt = now;
      bool there = false;
      for (const WindowMonitor::Salida &o : wm.outputs()) {
        if (o.name != connector || o.w <= 0 || o.h <= 0) continue;
        there = true;
        if (o.x != screen.x || o.y != screen.y || o.w != screen.w || o.h != screen.h) geometryDirty = again = true;
        screen = {o.name, true, o.x, o.y, o.w, o.h};
#ifdef HAVE_CAPTURE
        const double scale = o.pw > 0 ? (double)o.pw / o.w : 1.0;
        revealNeedsUpdate = revealNeedsUpdate || geometryDirty || scale != outputScale;
        outputScale = scale;
        const int across = o.pw > 0 ? o.pw : o.w, down = o.ph > 0 ? o.ph : o.h;
        seeNeedsUpdate = seeNeedsUpdate || geometryDirty || across != outputW || down != outputH;
        outputW = across, outputH = down;
#endif
      }
      gone = !there;
      std::lock_guard<std::mutex> g(lock);
      busScreen = screen;
      if (panelsNew) panelsNow = panels, panelsNew = false, geometryDirty = again = true;
      if (replacement && !retired) {
        retired=std::move(popups);
        popups=std::move(replacement);
        geometryDirty=again=true;
#ifdef HAVE_CAPTURE
        seeNeedsUpdate=true;
#endif
      }
    }
    const bool popupsMoved = popups->update();
    if (popupsMoved || geometryDirty) {
      auto layout = PanelLayout::match(panelsNow, popups->docks(), screen);
      docksMissing = !layout.fallback.empty() && !layout.hidden && layout.visible.empty();
      if (layout.fallback != panelLayout.fallback || layout.visible != panelLayout.visible || layout.hidden != panelLayout.hidden) {
        if (panelLayout.visible.size() != layout.visible.size() || panelLayout.hidden != layout.hidden ||
            panelLayout.fallback.size() != layout.fallback.size()) {
          std::printf("[full3d] panels: %zu visible, %zu hidden, %zu estimated\n",
                      layout.visible.size(), layout.hidden, layout.fallback.size());
          std::fflush(stdout);
        }
        panelLayout = std::move(layout);
        geometryDirty = again = true;
      }
    }
    if (popupsMoved) again = true;
    const bool geometryArrived = wm.takeGeometryChanged();
    geometryDirty = geometryDirty || geometryArrived;
    {
      std::lock_guard<std::mutex> g(lock);
      if (bothSidesNow != bothSides) bothSidesNow = bothSides, geometryDirty = true;
    }
#ifdef HAVE_CAPTURE
    if (geometryArrived) setReveal(std::nullopt), revealNeedsUpdate = seeNeedsUpdate = true;
#endif
    // Apply geometry using the last complete order while the compositor answers a refresh.
    const bool orderReady = wm.takeStackingOrder(order);
    if (orderReady) haveOrder = true;
    const bool refreshOrder = (dirty && now - orderAt > 0.010) || now - orderAt > 0.2;
    if (refreshOrder && wm.requestStackingOrder()) {
      orderAt = now, dirty = false;
    }
    if (orderReady || (geometryDirty && now - stackAt >= geometryInterval)) {
      stackAt = now, geometryDirty = false;
      if (haveOrder) {
        std::vector<Window> seen;
        guests.clear();
#ifdef HAVE_CAPTURE
        std::map<std::string, bool> integrated;
#endif
        bool anyFull = false;
        for (const std::string &u : order) {
          WindowInfo i;
          if (!wm.find(u, i) || i.minimized() || i.pid == (uint32_t)::getpid() || (i.states & WindowInfo::ExcludeFromCapture) || i.w == 0 || i.h == 0) continue;
          // Some Plasma releases also surface docks in the ordinary task
          // list. A second owner would block the alpha of the entire panel.
          if (popups->docks().count(i.uuid)) continue;
          seen.push_back({i.uuid, i.x, i.y, (int)i.w, (int)i.h, i.active(), (i.states & WindowInfo::KeepAbove) != 0});
          seen.back().flat = imageviewer::matches(i.appId) ||
                             (!flatAppsNow.empty() && flatAppsNow.count(strLower(i.appId)) != 0);
          const auto kind = guestwin::kindOf(i.appId);
          if (kind == guestwin::Kind::Screen) guests.insert(i.uuid);
#ifdef HAVE_CAPTURE
          if (kind == guestwin::Kind::AppWindow) {
            auto &cached = guestPolicy[i.uuid];
            if (now >= cached.first) {
              cached = {now + 0.75, guestwin::desktopMode(i.appId, guestwin::commandOf(i.pid))};
            }
            if (cached.second == guestwin::DesktopMode::Off) guests.insert(i.uuid);
            else integrated[i.uuid] = cached.second == guestwin::DesktopMode::Floating;
          }
#endif
          anyFull = anyFull || (i.fullscreen() && areaOn(seen.back(), screen) * 2.0 > (double)i.w * i.h);
        }
#ifdef HAVE_CAPTURE
        for (auto it = guestPolicy.begin(); it != guestPolicy.end();)
          it = integrated.count(it->first) || guests.count(it->first) ? std::next(it) : guestPolicy.erase(it);
        if (guestApps != integrated) guestApps.swap(integrated), seeNeedsUpdate = true;
#endif
        full = anyFull;
        std::vector<Window> next = focus.on(seen, screen);
        /* (2.0) what comes onto the 3D screen and goes, said: to know what was there when something flickered */
        {
          static std::map<std::string, std::string> there;
          std::map<std::string, std::string> now1;
          for (const Window &w : next) {
            WindowInfo i;
            if (wm.find(w.uuid, i)) now1[w.uuid] = i.appId + " «" + i.title.substr(0, 40) + "» " + WindowInfo::stateList(i.states);
          }
          for (const auto &n : now1)
            if (!there.count(n.first)) std::printf("[full3d] on the 3D screen: %s\n", n.second.c_str());
          for (const auto &t : there)
            if (!now1.count(t.first)) std::printf("[full3d] off the 3D screen: %s\n", t.second.c_str());
          if (now1.size() != there.size() || !std::equal(now1.begin(), now1.end(), there.begin(), [](const auto &a, const auto &b) { return a.first == b.first; })) std::fflush(stdout);
          there.swap(now1);
        }
        /* An overlapping window may hide a dodge panel. Use that estimate for layer ownership, while the depth pass keeps the footprint stable. */
        for (const Window &p : panelLayout.fallback) {
          const bool mayHide = p.dodges && std::any_of(next.begin(), next.end(), [&](const Window &w) {
            return !w.above && w.x < p.x + p.w && p.x < w.x + w.w && w.y < p.y + p.h && p.y < w.y + w.h;
          });
          if (!mayHide) next.push_back(p);
        }
        std::map<std::string, double> targets = places(next, backdropWas != kPlain || saverWas, bothSidesNow);
        const bool layoutChanged = next != stack || targets != to;
        again = again || layoutChanged;
#ifdef HAVE_CAPTURE
        revealNeedsUpdate = revealNeedsUpdate || layoutChanged;
        seeNeedsUpdate = seeNeedsUpdate || layoutChanged;
#endif
        stack.swap(next);
        to.swap(targets);
      }
      std::lock_guard<std::mutex> g(lock);
      windows = (int)stack.size();
    }
    if (orderReady || now - controlAt > 0.2) {
      controlAt = now;
      const std::vector<WindowInfo> all = wm.windows();
      for (const WindowInfo &w : all)
        if (w.active() && w.pid != (uint32_t)::getpid()) back = w.uuid;
      if (back.empty() && !stack.empty()) back = stack.back().uuid;
      out = lookAfterOwn(all, back, now, screen);
      hubOpen = hubvisibility::on(screen.connector);
    }
    /* the videos: what a new small copy says, and how much of each one's depth there is now */
    int side = 0;
    {
      std::lock_guard<std::mutex> g(lock);
      if (!small.empty()) seenSmall.swap(small), small.clear(), side = smallSide;
    }
    std::vector<std::string> names;
    std::vector<videoregions::Box> boxes;
    if (screen.w > 0 && screen.h > 0)
      for (const Window &v : stack) {
        if (v.above || v.flat) continue;
        names.push_back(v.uuid);
        boxes.push_back({(double)(v.x - screen.x) / screen.w, (double)(v.y - screen.y) / screen.h, (double)(v.x + v.w - screen.x) / screen.w,
                         (double)(v.y + v.h - screen.y) / screen.h});
      }
    if (hubOpen) {
      /* while the hub is open no video is looked for, and what was seen is forgotten: it starts afresh when it closes */
      if (!finder.regions.empty()) std::printf("[full3d] the hub is open: no videos looked for under it\n"), std::fflush(stdout);
      finder = videoregions::Finder{};
    } else if (side > 0) {
      const int gw = 480, gh = std::max(videoregions::kCell, screen.w > 0 ? 480 * screen.h / screen.w : 270);
      grey.resize((size_t)gw * gh);
      for (int y = 0; y < gh; y++)
        for (int x = 0; x < gw; x++) {
          const uint8_t *s = &seenSmall[((size_t)(y * side / gh) * side + (size_t)(x * side / gw)) * 4];
          grey[(size_t)y * gw + x] = (uint8_t)((s[0] * 54 + s[1] * 183 + s[2] * 19) >> 8);
        }
      finder.look(grey.data(), gw, gh, videoregions::seenIn(gw / videoregions::kCell, gh / videoregions::kCell, boxes), names, boxes, {}, now);
    } else {
      finder.follow(names, boxes);
    }
    const bool desktopBusy = full.load() || gamePlaying.load();
    const bool deforming = wobbly.load();
    const bool edgesChanged = moves.step(stack, now, deforming);
    const double dt = std::max(0.0, now - steppedAt);
    /* the wallpaper: where it is seen, and its own relief if that is what is chosen */
    int chosen = kPlain, folkNow = 0, manyNow = 100, speedNow = 100;
    bool saverNow = false, covers = false;
    {
      std::lock_guard<std::mutex> g(lock);
      saverNow = !saverId.empty() && !desktopBusy, covers = saverCovers, folkNow = screensavers::folkOf(saverId), manyNow = many, speedNow = speed;
      chosen = netReady || (backdrop != kRelief3d && backdrop != kMoving) ? backdrop : kPlain;
    }
    if (chosen != backdropWas || saverNow != saverWas) backdropWas = chosen, saverWas = saverNow, dirty = again = true;
    const int topW = 1920, topH = screen.w > 0 ? std::max(1, 1920 * screen.h / screen.w) : 0;
    bool wallWaits = false;
    if (!desktopBusy && (chosen == kRelief3d || chosen == kMoving) && side > 0 && flatNow <= 0.0 && moves.loose.empty() && (int)top.size() == topW * topH) {
      wallpaper.look(seenSmall, side, [&](int x, int y) { return top[(size_t)(y * topH / side) * topW + (size_t)(x * topW / side)] == 0; });
      std::shared_ptr<const WallpaperReference> reference;
      {
        std::lock_guard<std::mutex> g(lock);
        if (chosen == kRelief3d) reference = wallpaperReference;
      }
      if (wallpaper.due(now, chosen == kMoving) || (reference && reference != referenceUsed && wallpaper.part() >= 0.25)) {
        std::lock_guard<std::mutex> g(lock);
        const bool saverFirst = now - saverVideoAt < kSaverVideoHold;   /* (2.6.17) it covers the wallpaper */
        if (!netBusy && !saverFirst) {
          referenceUsed = reference;
          netBusy = hasWork = true;
          workPart = Part{};
          workPart.id = -1, workSide = wallpaper.side;
          workPx = wallpaper.whole(now, reference ? reference->cover(wallpaper.side, screen.w, screen.h) : std::vector<uint8_t>{});
          work.notify_all();
        } else if (!saverFirst) {
          wallWaits = chosen == kMoving && now - wallpaper.doneAt >= kVideoWallpaperWait;
        }
      }
    }
    {
      std::lock_guard<std::mutex> g(lock);
      wallWaiting = wallWaits;
      if (wallNew) {
        wallNew = false;
        /* (2.0) little by little: swapped at once, the icons and the wallpaper jumped in depth each time the network made it again */
        wallRelief.arrive(wallMap);
        wallSideNow = wallSide, reliefDrawn = -1.0;
        groundRelief = -1.0;
      }
    }
    if (wallRelief.fade < 1.0) {
      reliefDrawn = -1.0, again = true;
      if (wallRelief.advance(dt, reliefFadeFor(chosen))) groundRelief = -1.0;
    }
    folkWas = folkNow;
    const bool hasFlock = folkNow >= 1 && folkNow <= 4;
    if (hasFlock && saverNow) {
      penguins::World world;
      world.w = screen.w, world.h = screen.h, world.floorY = screen.h, world.size = 0.030 * screen.w, world.full = full.load();
      for (const Window &p : panelsNow)
        if (!covers && p.y > screen.y + screen.h / 2 && p.w > screen.w / 2) world.floorY = std::min(world.floorY, (double)(p.y - screen.y));
      for (const Window &v : stack)
        if (!v.above && !covers)
          if (const auto it = depths.now.find(v.uuid); it != depths.now.end()) world.ledges.push_back({v.uuid, (double)(v.x - screen.x), (double)(v.y - screen.y), (double)v.w, (double)v.h, it->second});
      std::vector<float> now1 = troupe.step(world, folkNow, manyNow, speedNow / 100.0, dt);
      std::lock_guard<std::mutex> g(lock);
      folk.swap(now1);
    } else if (!hasFlock && !folk.empty()) {
      troupe = penguins::Troupe{};
      std::lock_guard<std::mutex> g(lock);
      folk.clear();
    }
    {   /* (2.2) where the windows are, for what goes around them */
      std::vector<Session::Seen> seen;
      if (saverNow && !covers && screen.w > 0)
        for (const Window &v : stack)
          if (const auto it = depths.now.find(v.uuid); it != depths.now.end())
            seen.push_back({(float)(v.x - screen.x) / (float)screen.w, (float)(v.y - screen.y) / (float)screen.w, (float)v.w / (float)screen.w, (float)v.h / (float)screen.w, (float)it->second});
      std::lock_guard<std::mutex> g(lock);
      seenWindows.swap(seen);
    }
    const double reliefGoal = (chosen == kRelief3d || chosen == kMoving) && !wallRelief.now.empty() ? 1.0 : 0.0;
    relief += std::max(-dt / 0.6, std::min(dt / 0.6, reliefGoal - relief));
    if (relief != reliefDrawn) again = true;
    bool changing = false;
    {
      std::lock_guard<std::mutex> g(lock);
      for (Video &v : videos) v.here = false;
      for (const videoregions::Region &r : finder.regions) {
        if (!r.sure || !videosOn) continue;
        Video *known = nullptr;
        for (Video &v : videos)
          if (!v.here && v.window == r.window && videoregions::overlap(v.box, r.box) > 0.3) known = &v;
        if (!known) {
          videos.push_back({}), known = &videos.back(), known->id = nextId++, known->window = r.window;
          /* (2.0) said, to know what it took for a video (Rodolfo: «mi notificación parpadeó», «de serein»: the count said 1 video then) */
          std::printf("[full3d] a video in %s at %.2f,%.2f %.2fx%.2f of the screen\n", r.window.c_str(), r.box.x0, r.box.y0, r.box.x1 - r.box.x0, r.box.y1 - r.box.y0);
          std::fflush(stdout);
        }
        if (known->box.x0 != r.box.x0 || known->box.y0 != r.box.y0 || known->box.x1 != r.box.x1 || known->box.y1 != r.box.y1) changing = true;
        known->box = r.box, known->here = true;
      }
      for (Video &v : videos) {
        const double goal = v.here && v.map ? 1.0 : 0.0, was = v.amount;
        v.amount += std::max(-dt / 0.5, std::min(dt / 0.5, goal - v.amount));
        changing = changing || v.amount != was;
      }
      for (const Video &v : videos)
        if (!v.here && v.amount <= 0.0) std::printf("[full3d] the video in %s is gone\n", v.window.c_str()), std::fflush(stdout);
      videos.erase(std::remove_if(videos.begin(), videos.end(), [](const Video &v) { return !v.here && v.amount <= 0.0; }), videos.end());
      changing = changing || videosMoved;
      videosMoved = false;
      if (changing) shown = videos;
    }
    again = again || changing;
    // A reappearing dodge panel is already painted on the plane. Its entry must not delay rear-window recovery.
    for (const Window &v : stack)
      if (v.flat || v.dodges) depths.now[v.uuid] = kPlane;
    const bool depthsMoving = depths.step(to, dt);
    moving = depthsMoving || changing || edgesChanged;
    const double flatGoal = flat.load() ? 1.0 : 0.0, flatWas = flatNow;
    flatNow += std::max(-dt / 0.25, std::min(dt / 0.12, flatGoal - flatNow));   /* flat at once, back more slowly */
    if (flatNow != flatWas) moving = true;
#ifdef HAVE_CAPTURE
    bool allowReveal;
    int revealBackdrop;
    {
      std::lock_guard<std::mutex> g(lock);
      allowReveal = revealEnabled && !desktopBusy;
      revealBackdrop = backdrop;
    }
    if (allowReveal && !full.load() && !hubOpen && !saverNow && !gone.load() && !geometryDirty &&
        moves.loose.empty() && !depthsMoving && flatNow == 0.0) {
      if (revealNeedsUpdate || revealBackdrop != revealBackdropWas) {
        setReveal(revealTargetForBackdrop(stack, screen, depths, outputScale, revealBackdrop));
        revealNeedsUpdate = false;
        revealBackdropWas = revealBackdrop;
      }
    } else {
      setReveal(std::nullopt);
      revealNeedsUpdate = true;
    }
#endif
#ifdef HAVE_CAPTURE
    // Ordinary videos have a live desktop feed. SBS has a separate pair of views and no
    // corresponding Plasma picture. Geometry events are coalesced for up to one
    // 240 Hz tick. Keep the last complete pair until the next stack is ready.
    const bool dragging = moves.draggingFocus(stack, now, deforming) && !guests.count(moves.loose.begin()->first);
    if (dragging != wasDragging) seeNeedsUpdate = true, wasDragging = dragging;
    if (popupsMoved || geometryDirty || (!dragging && fronts.due(now))) seeNeedsUpdate = true;
    if (allowReveal && !full.load() && !hubOpen && !saverNow && !gone.load() && (moves.loose.empty() || dragging) && flatNow == 0.0 &&
        revealBackdrop != kStereo && haveOrder && screen.w > 0 && screen.h > 0 && outputW > 0 && outputH > 0) {
      const bool settled = relief == reliefGoal && wallRelief.fade >= 1.0;
      if (relief <= 0.0 && seeGround) seeGround.reset(), seeNeedsUpdate = true;
      const bool sampleGround = revealBackdrop == kMoving ? now - sampledGroundAt >= 0.25 : settled;
      if (relief > 0.0 && sampleGround && seeGroundNew) {
        sampledGroundAt = now;
        seeGround = std::make_shared<const std::vector<uint8_t>>(ground);
        seeGroundNew = false, seeNeedsUpdate = true;
      }
      if (seeNeedsUpdate && !geometryDirty) {
        SeeScene scene{stack, panelLayout.fallback, screen, outputW, outputH, seeGround, groundWidth, groundHeight};
        scene.desktopId = popups->desktopOn(screen);
        scene.guestApps = guestApps;
        scene.levels = to;
        for (Window &v : scene.stack) v.flat = v.flat || guests.count(v.uuid) != 0;
        scene.firstDock = fronts.prepare(scene.stack, panelLayout, now, dragging);
        for (const auto &p : popups->visible()) scene.blocked.push_back(p.second);
        if (!nextScene || !nextScene->samePlaces(scene)) again = true;
        nextScene = std::make_shared<const SeeScene>(std::move(scene));
        seeThrough.scene(nextScene, false, dragging);
        seeNeedsUpdate = false;
      }
    } else {
      nextScene.reset();
      if (!fronts.previous.empty()) fronts = {};
      seeThrough.scene(nullptr, desktopBusy);
      seeNeedsUpdate = true;
    }
#endif
    const double headNow = headSide.load();
    const bool gazeEnabled = gazeTilt.load();
    if (gazeEnabled != gazeWas) moving = true;
    gazeWas = gazeEnabled;
    if (flatNow > 0.0 && std::fabs(headNow - headDrawn) > 0.01) moving = true;   /* (2.0) the card turns with the head */
    steppedAt = now;
    // Keep the video handoff waiting for the first real desktop map unless KWin cannot provide an order.
    const bool initialOrderReady = haveOrder || orderAt < 0.0 || now >= initialOrderDeadline;
    if ((moving || again) && initialOrderReady && screen.w > 0 && screen.h > 0) {
      again = moving;
      const auto a = std::chrono::steady_clock::now();
      const int w = 1920, h = std::max(1, 1920 * screen.h / screen.w);
      if (shown.empty()) {
        std::lock_guard<std::mutex> g(lock);
        shown = videos;
      }
      std::vector<Content> contents;
      for (const Video &v : shown)
        if (v.map)
          contents.push_back({v.window, screen.x + v.box.x0 * screen.w, screen.y + v.box.y0 * screen.h, screen.x + v.box.x1 * screen.w, screen.y + v.box.y1 * screen.h,
                              v.map->data(), v.side, v.side, v.amount});
      if (relief > 0.0 && relief != reliefDrawn && (relief != groundRelief || w != groundWidth || h != groundHeight)) {
        groundOf(wallRelief.shown(), wallSideNow, w, h, relief, ground);
        groundRelief = relief;
        groundWidth = w, groundHeight = h;
#ifdef HAVE_CAPTURE
        seeGroundNew = true;
#endif
      }
      reliefDrawn = relief;
      bool trackedDrag = false;
#ifdef HAVE_CAPTURE
      // Only remove the uncertain edge ramp when native coverage can actually
      // trim this very map. Keep the fallback for resize, deformation and startup.
      if (dragging && nextScene) {
        std::array<float, 8> rects{};
        trackedDrag = !!seeThrough.frame(nextScene.get(), rects);
      }
#endif
      paint(stack, depths, screen.x, screen.y, screen.w, screen.h, w, h, grounds, &top,
            trackedDrag ? nullptr : &moves.loose, relief > 0.0 ? &ground : nullptr);
      size_t open = 0;
      for (size_t k = 0; k < top.size(); k += 3) open += top[k] == 0;
      wallSeen = top.empty() ? 0.0 : 3.0 * (double)open / (double)top.size();
      paintContents(stack, depths, contents, screen.x, screen.y, screen.w, screen.h, w, h, grounds, top);
      stabilizeDodgePanels(panelLayout.fallback, screen, w, h, grounds, gazeEnabled ? &top : nullptr);
      paintOverlays(panelLayout.visible, screen, w, h, grounds, top);
      turnTowards(grounds, w, h, flatNow, headNow);
      if (!saverNow) paintOverlays(popups->visible(), screen, w, h, grounds, top);
      headDrawn = headNow;
      WindowTilt tilt;
      if (gazeEnabled && !full.load() && !hubOpen && !saverNow && flatNow == 0.0 && (moves.loose.empty() || trackedDrag))
        tilt = windowTilt(stack, screen);
      const auto &gazeBounds = tilt.front;
      packDepthMap(grounds, top, tilt, rg);
      std::lock_guard<std::mutex> g(lock);
      bool changedPlacement = false;
#ifdef HAVE_CAPTURE
      changedPlacement = nextScene && (!mapScene || !mapScene->samePlaces(*nextScene));
      mapScene = nextScene;
#endif
      if (changedPlacement || mw != w || mh != h || map != rg || gazeFront != gazeBounds) {
        if (!fresh) freshSince = std::chrono::steady_clock::now();
        map.swap(rg), mw = w, mh = h, fresh = true;
        gazeFront = gazeBounds;
        wakeViewer();   /* after `fresh`: a viewer that drains and then looks at fresh() misses nothing */
      }
      painted++, paintMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
    }
    shown.clear();
  }
}

/* Poll the panels and effects without blocking depth updates. */
void Session::Impl::bus() {
#ifdef HAVE_SDBUS
  sd_bus *bus = nullptr;
  if (abrirBusUsuario(&bus) < 0) return;
  auto ownerChanged = [](sd_bus_message *message, void *state, sd_bus_error *) -> int {
    const char *name = nullptr, *before = nullptr, *after = nullptr;
    if (sd_bus_message_read(message, "sss", &name, &before, &after) > 0)
      static_cast<std::atomic<bool> *>(state)->store(after && *after);
    return 0;
  };
  auto watchActivity = [&](const std::string &name, std::atomic<bool> &active) {
    if (name.empty()) return;
    const std::string match = "type='signal',sender='org.freedesktop.DBus',path='/org/freedesktop/DBus',"
        "interface='org.freedesktop.DBus',member='NameOwnerChanged',arg0='" + name + "'";
    sd_bus_add_match(bus, nullptr, match.c_str(), ownerChanged, &active);
    sd_bus_message *owner = nullptr;
    int present = 0;
    if (sd_bus_call_method(bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                           "NameHasOwner", nullptr, &owner, "s", name.c_str()) >= 0 &&
        sd_bus_message_read(owner, "b", &present) > 0) active.store(present != 0);
    sd_bus_message_unref(owner);
  };
  watchActivity(wallpaper::kGameActivity, gamePlaying);
  watchActivity(wallpaper::saverActivityName(connector), saverOnOutput);
  double panelsAt = -60.0, effectsAt = -10.0, wobblyAt = -10.0;
  double wallpaperAt = -60.0, retryAt = 0, retryDelay = 2;
  std::unique_ptr<DesktopPopups> probe;
  double probeUntil = 0;
  std::string referencePath;
  wallpaper::depth(connector, true, WallVideo::available());   /* the desktop's wallpaper leaves the videos of two images to us; on leaving, it plays them again, flat */
  while (!quit.load()) {
    while (sd_bus_process(bus, nullptr) > 0) {}
    const double now = clockNow();
    Display screen;
    bool staticRelief = false;
    std::unique_ptr<DesktopPopups> old;
    {
      std::lock_guard<std::mutex> g(lock);
      screen = busScreen;
      old=std::move(retired);
      staticRelief = backdrop == kRelief3d;
    }
    // Loading and unloading KWin scripts can block. Only replace a silent
    // observer after the new one has actually matched a panel on this output.
    if (!docksMissing.load()) {
      probe.reset();
      retryAt=now+2;
      retryDelay=2;
    } else if (probe) {
      probe->update();
      const auto found=PanelLayout::match(panels,probe->docks(),screen);
      if (found.hidden || !found.visible.empty()) {
        std::lock_guard<std::mutex> g(lock);
        if (!replacement) replacement=std::move(probe);
        retryAt=now+10;
      } else if (now>=probeUntil) probe.reset();
    } else if (now>=retryAt && !gamePlaying.load() && !full.load()) {
      probe=std::make_unique<DesktopPopups>();
      probe->start();
      probeUntil=now+1.5;
      retryAt=now+retryDelay;
      retryDelay=std::min(60.0,retryDelay*3);
    }
    if (screen.w > 0 && staticRelief && !gamePlaying.load() && !full.load() && now - wallpaperAt > 15.0) {
      wallpaperAt = now;
      const auto keys = wallpaper::keysFor(connector, pantallas::lista());
      const std::string path = wallpaper::systemPicture(connector, keys);
      if (path != referencePath) {
        auto reference = std::make_shared<WallpaperReference>();
        if (path.empty() || !prefs::readWallpaperImage(path, reference->rgba, reference->width, reference->height)) reference.reset();
        std::lock_guard<std::mutex> g(lock);
        wallpaperReference = std::move(reference);
        referencePath = path;
      }
    }
    if (screen.w > 0 && now - panelsAt > 15.0) {
      panelsAt = now;
      const std::vector<Window> found = panelsOn(screen);
      std::lock_guard<std::mutex> g(lock);
      panels = found, panelsNew = true;
    }
    if (now - wobblyAt > 1.0) {
      wobblyAt = now;
      sd_bus_message *reply = nullptr;
      int loaded = 0;
      if (sd_bus_call_method(bus, "org.kde.KWin", "/Effects", "org.kde.kwin.Effects", "isEffectLoaded", nullptr, &reply, "s", "wobblywindows") >= 0 &&
          sd_bus_message_read(reply, "b", &loaded) >= 0) wobbly = loaded != 0;
      sd_bus_message_unref(reply);
    }
    // A minimize or restore can start between periodic polls. Coalesce layout events before checking KWin again.
    const double sinceEffects = now - effectsAt;
    if ((sinceEffects >= 0.02 && refreshEffects.exchange(false)) || sinceEffects >= 0.1) {
      effectsAt = now;
      char **names = nullptr;
      bool any = false;
      sd_bus_error error = SD_BUS_ERROR_NULL;
      if (sd_bus_get_property_strv(bus, "org.kde.KWin", "/Effects", "org.kde.kwin.Effects", "activeEffects", &error, &names) >= 0 && names) {
        for (char **n = names; *n; n++) {
          any = any || flattens(*n);
          std::free(*n);
        }
        std::free(names);
      }
      sd_bus_error_free(&error);
      if (any != flat.load()) {
        flat = any;
        std::printf("[full3d] %s\n", any ? "an effect takes the windows out of their place: one card, turned to the head" : "back from the effect");
        std::fflush(stdout);
      }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  wallpaper::depth(connector, false);
  sd_bus_flush_close_unref(bus);
#endif
}

/* the network, on each video's part of the screen and on the wallpaper. (2.6.17) It follows the depth mode of the settings: a switch
   between performance mode and the network while the desktop is on used to keep the one it started with, and a network that did not
   open (no model yet, no room on the card) left the video wallpaper flat until the next session: it is tried again now and then */
void Session::Impl::net() {
#ifdef HAVE_ORT
  constexpr double kRetrySeconds = 30.0;
  DepthNet depth;
  std::string err;
  std::unique_lock<std::mutex> g(lock);
  int last = 0, openFor = -1;   /* the mode it is open for: 0 the network, 1 performance mode; -1 not open */
  int failedFor = -1;
  double failedAt = -1e9;
  while (!quit.load()) {
    const int wanted = performance ? 1 : 0;
    if (openFor != wanted) {
      if (failedFor == wanted && clockNow() - failedAt < kRetrySeconds) {
        work.wait_for(g, std::chrono::seconds(1), [this, wanted] { return quit.load() || (performance ? 1 : 0) != wanted; });
        continue;
      }
      g.unlock();
      depth.cierra();
      depth.setImageOnly(wanted == 1);
      depth.setFollowNoNetworkEnv(false);
      err.clear();
      const bool ok = depth.init(model, &err, gpu);
      g.lock();
      if (!ok) {
        if (failedFor != wanted) std::fprintf(stderr, "[full3d] the videos and the wallpaper go without depth: %s\n", err.c_str());
        failedFor = wanted, failedAt = clockNow(), openFor = -1;
        netReady = netBusy = hasWork = false;
        continue;
      }
      std::printf("[full3d] the network of the videos and the wallpaper: %s%s\n", depth.device().c_str(), wanted ? " (performance mode)" : "");
      std::fflush(stdout);
      openFor = wanted, failedFor = -1, last = 0;
      netReady = true;
    }
    work.wait(g, [this, wanted] { return hasWork || quit.load() || (performance ? 1 : 0) != wanted; });
    if (quit.load()) break;
    if (!hasWork) continue;   /* the mode changed: open the other one first */
    const Part part = workPart;
    std::vector<uint8_t> px;
    px.swap(workPx);
    const int side = workSide;
    hasWork = false;
    g.unlock();
    std::vector<uint8_t> out;
    if (part.id != last) depth.olvidar();   /* it is another video: nothing of the previous one's map */
    last = part.id;
    const bool ok = depth.estimate(px.data(), side, side, out, &err);
    g.lock();
    netBusy = false;
    if (!ok) {
      static bool told = false;
      if (!told) std::fprintf(stderr, "[full3d] the network: %s\n", err.c_str());
      told = true;
      continue;
    }
    if (part.id == kSaverPart) {   /* (2.6.17) the screen saver's video */
      saverMap.swap(out), saverSide = depth.size(), saverNew = true;
      continue;
    }
    if (part.id < 0) {   /* the wallpaper's */
      wallMap.swap(out), wallSide = depth.size(), wallNew = true;
      continue;
    }
    netMaps++, netMs += depth.lastMs();
    for (Video &v : videos) {
      if (v.id != part.id) continue;
      v.map = out.empty() ? nullptr : std::make_shared<const std::vector<uint8_t>>(std::move(out));
      v.side = depth.size();
      videosMoved = true;
      break;
    }
  }
#endif
}

void Session::look(const std::vector<uint8_t> &rgba, int side) {
  if (side <= 0 || rgba.size() < (size_t)side * side * 4) return;
  std::lock_guard<std::mutex> g(d->lock);
  d->small = rgba, d->smallSide = side;
}

bool Session::due(Part &part) {
  std::lock_guard<std::mutex> g(d->lock);
  const double now = clockNow();
  if (!d->netReady || d->netBusy || !d->videosOn || d->wallWaiting || now - d->saverVideoAt < kSaverVideoHold) return false;
  Impl::Video *next = nullptr;   /* the one that has waited the longest */
  for (Impl::Video &v : d->videos)
    if (v.here && now - v.askedAt > 1.0 / 15.0 && (!next || v.askedAt < next->askedAt)) next = &v;
  if (!next) return false;
  next->askedAt = now;
  d->netBusy = true;
  part.id = next->id;
  const videoregions::Box &b = next->box;
  const double x0 = std::max(0.0, b.x0), y0 = std::max(0.0, b.y0);
  part.at[0] = (float)x0, part.at[1] = (float)y0, part.at[2] = (float)(std::min(1.0, b.x1) - x0), part.at[3] = (float)(std::min(1.0, b.y1) - y0);
  return true;
}

void Session::choose(const Options &o, int backdrop) {
  std::lock_guard<std::mutex> g(d->lock);
  d->videosOn = o.videos, d->backdrop = backdrop, d->revealEnabled = o.depth > 0;
  d->bothSides = o.bothSides;
}
bool Session::saverVideo(bool on, const uint8_t *rgbx, int w, int h, std::vector<uint8_t> &map, int &side) {
  const double now = clockNow();
  bool ask = false;
  {
    std::lock_guard<std::mutex> g(d->lock);
    if (!on) {
      const bool had = !d->saverRelief.now.empty();
      d->saverVideoAt = -10.0, d->saverNew = false, d->saverRelief = ReliefFade{};
      if (had) map.clear(), side = 0;
      return had;
    }
    d->saverVideoAt = now;
    ask = rgbx && w > 1 && h > 1 && d->netReady && !d->netBusy && now - d->saverAskedAt >= kSaverVideoEvery;
    if (ask) d->netBusy = true, d->saverAskedAt = now;
  }
  if (ask) {
    std::vector<uint8_t> small((size_t)kSaverVideoSide * kSaverVideoSide * 4);
    sampleSquare(rgbx, w, h, kSaverVideoSide, small);
    std::lock_guard<std::mutex> g(d->lock);
    d->workPart = Part{};
    d->workPart.id = kSaverPart, d->workSide = kSaverVideoSide;
    d->workPx.swap(small);
    d->hasWork = true;
    d->work.notify_all();
  }
  std::lock_guard<std::mutex> g(d->lock);
  bool changed = false;
  if (d->saverNew) {
    d->saverNew = false;
    d->saverRelief.arrive(d->saverMap);
    d->saverShownSide = d->saverSide, changed = true;
  }
  const double dt = std::max(0.0, std::min(0.1, now - d->saverFadeAt));
  d->saverFadeAt = now;
  changed = d->saverRelief.advance(dt, reliefFadeFor(kMoving)) || changed;
  if (!changed || d->saverRelief.now.empty()) return false;
  map = d->saverRelief.shown(), side = d->saverShownSide;
  return true;
}
void Session::performance(bool on) {
  std::lock_guard<std::mutex> g(d->lock);
  if (d->performance == on) return;
  d->performance = on;
  d->work.notify_all();
}
void Session::saver(const std::string &id, int many, int speed, bool covers) {
  std::lock_guard<std::mutex> g(d->lock);
  d->saverId = id, d->many = many, d->speed = speed, d->saverCovers = covers;
}
std::vector<float> Session::folk() const {
  std::lock_guard<std::mutex> g(d->lock);
  return d->folk;
}
std::vector<Session::Seen> Session::windows() const {
  std::lock_guard<std::mutex> g(d->lock);
  return d->seenWindows;
}
bool Session::fullScreen() const { return d->full.load(); }
bool Session::backgroundPaused() const { return fullScreen() || d->gamePlaying.load(); }
bool Session::saverPresent() const { return d->saverOnOutput.load(); }
double Session::wallpaperSeen() const { return d->wallSeen.load(); }

void Session::give(const Part &part, std::vector<uint8_t> &rgba, int side) {
  std::lock_guard<std::mutex> g(d->lock);
  d->workPart = part, d->workSide = side;
  d->workPx = rgba;
  d->hasWork = true;
  d->work.notify_all();
}

Session::Session() : d(new Impl) {}
Session::~Session() {
  stop();
  if (d->wake >= 0) ::close(d->wake);
}

std::string Session::pick(const std::string &asked, bool any, std::string *err) {
  WindowMonitor wm;
  std::string why;
  if (!wm.open(&why)) {
    if (err) *err = why;
    return {};
  }
  wm.settle(50);
  const std::vector<Display> all = displaysOf(wm);
  if (asked.empty()) {
    const int i = only3D(all);
    if (i < 0 && err) *err = "there is no 3D monitor: Full 3D mode waits for one";
    return i < 0 ? std::string() : all[(size_t)i].connector;
  }
  for (const Display &d : all)
    if (d.connector == asked && (d.is3D || any)) return d.connector;
  if (err) *err = asked + " is not a 3D monitor: it is left out of Full 3D mode";
  return {};
}

bool Session::where(const std::string &connector, Display &screen) {
  WindowMonitor wm;
  if (!wm.open(nullptr)) return false;
  wm.settle(50);
  for (const Display &d : displaysOf(wm))
    if (d.connector == connector && d.w > 0 && d.h > 0) return screen = d, true;
  return false;
}

bool Session::start(const std::string &connector, const std::string &model, int gpu, std::string *err, bool placeWindow) {
  if (!d->wm.open(err)) return false;
  d->wm.settle(50);
  d->connector = connector;
  d->model = model, d->gpu = gpu;
  d->placementEnabled = placeWindow;
  d->thread = std::thread([this] { d->run(); });
  d->busThread = std::thread([this] { d->bus(); });
#ifdef HAVE_CAPTURE
  d->revealThread = std::thread([this] { d->runReveal(); });
  d->seeThrough.start(connector, [this] { d->wakeViewer(); });
#endif
  /* (2.6.17) always: performance mode needs no model, and a missing one is looked for again (net) */
  d->netThread = std::thread([this] { d->net(); });
  return true;
}

void Session::enablePlacement() { d->placementEnabled = true; }

void Session::stop() {
  d->quit = true;
#ifdef HAVE_CAPTURE
  {
    std::lock_guard<std::mutex> g(d->revealLock);
    d->readyReveal.reset();
    d->revealWork.notify_one();
  }
  if (d->revealThread.joinable()) d->revealThread.join();
  d->seeThrough.stop();
#endif
  {
    std::lock_guard<std::mutex> g(d->lock);
    d->work.notify_all();
  }
  if (d->thread.joinable()) d->thread.join();
  if (d->netThread.joinable()) d->netThread.join();
  if (d->busThread.joinable()) d->busThread.join();
}

bool Session::leftOut() const { return d->out.load(); }
void Session::head(float side) { d->headSide.store(std::max(-1.0f, std::min(1.0f, side))); }
bool Session::screenGone() const { return d->gone.load(); }
bool Session::misplaced(int &x, int &y, int &w, int &h, int seen[4]) const {
  if (!d->off.load()) return false;
  x = d->offX.load(), y = d->offY.load(), w = d->offW.load(), h = d->offH.load();
  if (seen) seen[0] = d->seenX.load(), seen[1] = d->seenY.load(), seen[2] = d->seenW.load(), seen[3] = d->seenH.load();
  return true;
}

bool Session::take(std::vector<uint8_t> &rg, int &w, int &h, std::array<float, 4> &gazeFront, double *lateMs) {
  std::lock_guard<std::mutex> g(d->lock);
  if (!d->fresh) return false;
  d->fresh = false;
  if (lateMs) *lateMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - d->freshSince).count();
  rg = d->map, w = d->mw, h = d->mh;
  gazeFront = d->gazeFront;
#ifdef HAVE_CAPTURE
  d->takenScene = d->mapScene;
#endif
  return true;
}

bool Session::fresh() const {
  std::lock_guard<std::mutex> g(d->lock);
  return d->fresh;
}

int Session::wakeFd() const { return d->wake; }

void Session::drainWake() {
  if (d->wake < 0) return;
  uint64_t n = 0;   /* one read empties an eventfd that is not a semaphore */
  [[maybe_unused]] const ssize_t got = ::read(d->wake, &n, sizeof n);
}

void Session::gazeTilt(bool on) { d->gazeTilt.store(on); }

std::shared_ptr<const RevealFrame> Session::reveal() const {
#ifdef HAVE_CAPTURE
  std::lock_guard<std::mutex> g(d->revealLock);
  return d->readyReveal;
#else
  return {};
#endif
}

std::shared_ptr<const SeeThroughFrame> Session::seeThrough(std::array<float, 8> &rects) const {
  rects = {};
#ifdef HAVE_CAPTURE
  // Only the viewer calls take() and seeThrough(). A video can defer take()
  // until a fresh capture, so never use the producer's newer position here.
  return d->seeThrough.frame(d->takenScene.get(), rects);
#else
  return {};
#endif
}

std::string Session::told() const {
  std::lock_guard<std::mutex> g(d->lock);
  char t[200];
  std::snprintf(t, sizeof t, "%d windows, %ld maps of %dx%d, %.2f ms each · %zu videos, %ld of their maps, %.1f ms each", d->windows, d->painted, d->mw, d->mh,
                d->painted ? d->paintMs / (double)d->painted : 0.0, d->videos.size(), d->netMaps, d->netMaps ? d->netMs / (double)d->netMaps : 0.0);
  return t;
}

}  // namespace desk3d
