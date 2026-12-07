/* saver_windows.cpp — see saver_windows.h */
#include "saver_windows.h"

#include "desk3d.h"
#include "desk_panels.h"
#include "penguins.h"
#include "screensavers.h"
#include "wm.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <thread>
#include <unistd.h>

struct SaverWindows::Impl {
  WindowMonitor wm;
  std::string connector;
  std::thread thread, panelsThread;
  std::atomic<bool> quit{false}, full{false};
  mutable std::mutex lock;   /* what follows is of more than one thread */
  std::string id;
  int many = 100, speed = 100;
  bool covers = false;
  std::vector<Box> boxes;
  std::vector<float> folk;
  desk3d::Display screen;
  std::vector<desk3d::Window> panels;

  static double clockNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
  void run();
  void watchPanels();
};

void SaverWindows::Impl::watchPanels() {
  double at = -60.0;
  while (!quit) {
    desk3d::Display s;
    {
      std::lock_guard<std::mutex> g(lock);
      s = screen;
    }
    if (s.w > 0 && clockNow() - at > 15.0) {
      at = clockNow();
      const std::vector<desk3d::Window> found = desk3d::panelsOn(s);
      std::lock_guard<std::mutex> g(lock);
      panels = found;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(40));
  }
}

void SaverWindows::Impl::run() {
  bool dirty = true;
  wm.setOnChange([&] { dirty = true; });
  desk3d::Focus focus;
  desk3d::Depths depths;
  desk3d::Display here;
  std::vector<desk3d::Window> stack, panelsNow;
  std::map<std::string, double> to;
  penguins::Troupe troupe;
  double lookedAt = -10.0, screensAt = -10.0, steppedAt = clockNow();
  while (!quit) {
    wm.waitAndDispatch(12);
    const double now = clockNow();
    std::string which;
    int manyNow = 100, speedNow = 100;
    bool coversNow = false;
    if (now - screensAt > 1.0) {
      screensAt = now;
      for (const WindowMonitor::Salida &o : wm.outputs())
        if (o.name == connector && o.w > 0 && o.h > 0) here = {o.name, false, o.x, o.y, o.w, o.h};
      dirty = true;
    }
    {
      std::lock_guard<std::mutex> g(lock);
      which = id, manyNow = many, speedNow = speed, coversNow = covers;
      screen = here;
      panelsNow = panels;
    }
    if ((dirty && now - lookedAt > 0.010) || now - lookedAt > 0.2) {
      lookedAt = now, dirty = false;
      std::vector<std::string> order;
      std::vector<desk3d::Window> seen;
      bool anyFull = false;
      if (wm.stackingOrder(&order)) {
        for (const std::string &u : order) {
          WindowInfo i;
          /* (2.6.27) as the desktop session: windows kept out of captures (overlays) are not ones to peek from */
          if (!wm.find(u, i) || i.minimized() || i.pid == (uint32_t)::getpid() || (i.states & WindowInfo::ExcludeFromCapture) || i.w == 0 || i.h == 0) continue;
          seen.push_back({i.uuid, i.x, i.y, (int)i.w, (int)i.h, i.active(), (i.states & WindowInfo::KeepAbove) != 0});
          anyFull = anyFull || (i.fullscreen() && desk3d::areaOn(seen.back(), here) * 2.0 > (double)i.w * i.h);
        }
        full = anyFull;
        stack = focus.on(seen, here);
        stack.insert(stack.end(), panelsNow.begin(), panelsNow.end());
        to = desk3d::places(stack, true);
      }
    }
    const double dt = std::max(0.0, now - steppedAt);
    steppedAt = now;
    depths.step(to, dt);
    if (here.w <= 0) continue;
    std::vector<Box> b;
    penguins::World world;
    world.w = here.w, world.h = here.h, world.floorY = here.h, world.size = 0.030 * here.w, world.full = full.load();
    for (const desk3d::Window &v : stack) {
      const auto it = depths.now.find(v.uuid);
      if (it == depths.now.end()) continue;
      const double x = v.x - here.x, y = v.y - here.y;
      b.push_back({(float)(x / here.w), (float)(y / here.w), (float)v.w / (float)here.w, (float)v.h / (float)here.w, (float)it->second, v.uuid});
      penguins::Ledge l;
      if (!v.above && !coversNow && penguins::ledgeOn(v.uuid, v.x, v.y, v.w, v.h, it->second, here.x, here.y, here.w, here.h, l)) world.ledges.push_back(l);
    }
    for (const desk3d::Window &p : panelsNow)
      if (!coversNow && p.y > here.y + here.h / 2 && p.w > here.w / 2) world.floorY = std::min(world.floorY, (double)(p.y - here.y));
    const int kind = screensavers::folkOf(which);
    std::vector<float> f = kind >= 1 && kind <= 4 ? troupe.step(world, kind, manyNow, speedNow / 100.0, dt) : std::vector<float>();
    std::lock_guard<std::mutex> g(lock);
    boxes.swap(b), folk.swap(f);
  }
}

SaverWindows::SaverWindows() : d(new Impl) {}
SaverWindows::~SaverWindows() { stop(); }
bool SaverWindows::start(const std::string &connector, std::string *err) {
  if (!d->wm.open(err)) return false;
  d->wm.settle(50);
  d->connector = connector;
  d->thread = std::thread([this] { d->run(); });
  d->panelsThread = std::thread([this] { d->watchPanels(); });
  return true;
}
void SaverWindows::stop() {
  d->quit = true;
  if (d->thread.joinable()) d->thread.join();
  if (d->panelsThread.joinable()) d->panelsThread.join();
}
void SaverWindows::saver(const std::string &id, int many, int speed, bool covers) {
  std::lock_guard<std::mutex> g(d->lock);
  d->id = id, d->many = many, d->speed = speed, d->covers = covers;
}
std::vector<SaverWindows::Box> SaverWindows::boxes() const {
  std::lock_guard<std::mutex> g(d->lock);
  return d->boxes;
}
std::vector<float> SaverWindows::folk() const {
  std::lock_guard<std::mutex> g(d->lock);
  return d->folk;
}
bool SaverWindows::fullScreen() const { return d->full.load(); }
