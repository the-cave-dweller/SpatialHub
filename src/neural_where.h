/* neural_where.h — (2.7.3) where neural rendering acts in the game the viewer is over, for the labels of the depth source.

   The pill's capsule and the FPS box say where the game's depth comes from: «DLSS» or «Nativa». While neural rendering is at work in
   that game they also say where: «Antes de DLSS · NR», «Después de DLSS · NR» (and «Nativa · NR antes de DLSS» for the native depth).
   Who works is one of the two renderers:
     - SpatialHub's own, when its plugin is holding the game's frames: its status file says where (`placement_now`, which already
       reflects Auto and the fall from before DLSS to after it, neural_switch.h);
     - Neural Forge, from its own status: before the upscaler, after DLSS, or both. On the finished frame the labels stay as they were.
   Neural Forge's status is a run of its command line, so it is not asked on the frame that is drawn: a thread of the viewer looks once
   a second, only while the label is being asked for, and only for a game opened with Neural Forge in it. The frame reads what it left. */
#pragma once

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>

#include "neural_switch.h"

namespace neuralwhere {

enum class At { Off = 0, Before = 1, After = 2, Both = 3 };
/* (2.7.5) who acts inside the game, wherever in the frame: for the viewer's own neural pass, which stands aside for either
   (neural_viewer_host.h). Neural Forge on the finished frame counts here, where the labels leave it out */
enum class Who { Nobody = 0, Ours = 1, Forge = 2 };
inline Who who(const neuralswitch::Plugin &plugin, const nfctl::Now &forge) {
  if (plugin.found && plugin.holding) return Who::Ours;
  switch (forge.acting) {
    case nfctl::Acting::BeforeDlss:
    case nfctl::Acting::AfterDlss:
    case nfctl::Acting::BeforeAndAfter:
    case nfctl::Acting::FinishedFrame: return Who::Forge;
    default: return Who::Nobody;
  }
}

/* PURE: where the neural rendering acts, from what each renderer says. `plugin`: SpatialHub's status (found = false: none);
   `forge`: what Neural Forge's status says it does (nfctl::Now; NoGame when it was not asked) */
inline At decide(const neuralswitch::Plugin &plugin, const nfctl::Now &forge) {
  if (plugin.found && plugin.holding) return plugin.placementNow == "after" ? At::After : At::Before;
  switch (forge.acting) {
    case nfctl::Acting::BeforeDlss: return At::Before;
    case nfctl::Acting::AfterDlss: return At::After;
    case nfctl::Acting::BeforeAndAfter: return At::Both;
    default: return At::Off;   /* off, paused, not on its Proton, the finished frame or nobody: today's labels */
  }
}

namespace detail {
inline double seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
struct Poller {
  std::mutex mutex;
  std::string app;                    /* the game's id, as its status file says it («730390»), or empty for any */
  long pid = 0;                       /* the game's process, to know what it was opened with */
  std::atomic<int> value{0};
  std::atomic<int> inside{0};         /* (2.7.5) Who */
  std::atomic<double> askedAt{-1e9};
  std::atomic<bool> running{false};
};
inline Poller &poller() {
  static Poller p;
  return p;
}
inline void loop() {
  Poller &p = poller();
  for (;;) {
    std::this_thread::sleep_for(std::chrono::seconds(1));
    if (detail::seconds() - p.askedAt.load() > 5.0) {   /* nobody looks at the label: nothing is asked of anything */
      p.value.store(0), p.inside.store(0);
      continue;
    }
    std::string app;
    long pid = 0;
    {
      std::lock_guard<std::mutex> lock(p.mutex);
      app = p.app, pid = p.pid;
    }
    const neuralswitch::Plugin plugin = neuralswitch::pluginOf(app);
    nfctl::Now forge;
    if (!(plugin.found && plugin.holding)) {
      /* Neural Forge's command line is only run for a game that has its layer in it */
      const long process = plugin.found ? plugin.pid : pid;
      if (process > 0 && !nfctl::cli().empty() && neuralswitch::loadedIn(process).forge) forge = nfctl::nowOf(nfctl::status(0.0));
    }
    p.value.store((int)decide(plugin, forge));
    p.inside.store((int)who(plugin, forge));
  }
}
}  // namespace detail

/* What was last seen for the game `app` (its Steam id or its executable's name) running as process `pid`. Every frame may ask:
   it only reads what the thread left. The first answer comes a second after the first question */
inline At now(const std::string &app, long pid) {
  detail::Poller &p = detail::poller();
  {
    std::lock_guard<std::mutex> lock(p.mutex);
    if (p.app != app || p.pid != pid) p.app = app, p.pid = pid;
  }
  p.askedAt.store(detail::seconds());
  if (!p.running.exchange(true)) std::thread(detail::loop).detach();
  return (At)p.value.load();
}

/* (2.7.5) the same question for the viewer's own neural pass: who acts inside the game `app` running as `pid`, from what the
   thread last saw. It keeps the thread looking, as now() does */
inline Who insideNow(const std::string &app, long pid) {
  now(app, pid);
  return (Who)detail::poller().inside.load();
}

}  // namespace neuralwhere
