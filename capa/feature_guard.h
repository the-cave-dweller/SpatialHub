/* feature_guard.h — Smoke, the layer's crash monitor: its own features must not slow or break a game (3.0.24). Rodolfo named
   it «Smoke»; in the Spanish interface, «Smoke (monitor anticrasheo)». Its log lines start with [smoke].

   Rodolfo, 7 Dec 2026, after Spyro Reignited Trilogy ran at 8 FPS in the 3D session: «que busque que esto no pase en futuros
   juegos» and «para prevenir bugs». MEASURED that day: the depth copy (2560x1440 D24_UNORM_S8_UINT straight into the
   computer's memory) took the game from 246 FPS (layer off, same session) to 8, and nothing said so. The copy itself is fixed
   (spatialhub_layer.cpp, «the stop in the card's memory»); this is the net for the next thing nobody has measured yet.

   Every per-game feature of the layer that does work inside the game's frames registers here (Feature, below): the depth
   copy and the HUD mask. A new one adds its name to kKeys and calls worked()/hold() like the others.
   NOT THE NEURAL PLUGIN'S HOOK (3.0.54). Rodolfo: «Smoke no debe considerar el neural para hacer eso, debe excluirlo». Smoke
   watched it from 3.0.24 to 3.0.52 and, in Raji, switched it off for good for its own price (18.1 ms a frame with it, 3.9
   without it): the plugin got no frame and its foveation read «waiting». The plugin has its own safety (spatialhub-neural
   0.5.4: a watchdog steps aside when the card runs none of its holds), so Smoke never watches, holds, measures or switches
   it off, and an old `neural-hook` line in the per-game memory is dropped when read (kRetired).
   The layer tells Smoke, on each present, which features recorded work in that frame. Smoke watches the game's
   frame intervals while they work:
     - TRIGGER: the frame time over the last second (frameTimeOf) is slow (under 30 FPS), or one frame took longer than half a
       second (a stall), or it is far worse than the best one seen with the same features working. A copy is also measured
       once on its own after Params::firstProbe seconds (no baseline otherwise);
     - PROBE: then ONE active feature is held off for a moment (Params::probe seconds) and the game's intervals without it
       are measured. Probes go in the order of kKeys; a feature that came out clear waits Params::gap seconds before it is
       probed again, twice as long after each clear one;
     - VERDICT: if with the feature the frames are more than Params::ratio times and Params::minExtraMs longer (only for the
       copies: a chosen effect would never be judged by that, 3.0.54), or it alone takes the game under
       30 FPS from over 45, twice in a row, the feature goes to its REDUCED way if it has one (kCanReduce: the
       depth copy and the HUD mask, kReducedPerSecond times per second, unless that would still take more than
       Params::reducedBudget of each second) and is measured again; still guilty, it is switched
       OFF for this game (for the depth copy the viewer's depth network takes over: the 3D stays, estimated). The layer logs
       why, writes it in ~/.config/spatialhub/smoke (the launcher shows one notice, «profundidad reducida» or
       «profundidad estimada», and the bug report capture lists it) and from then on it starts that way in that game.
       `spatialhub smoke on APPID [FEATURE]` turns it back on; a newer SpatialHub tries it once again by itself;
       `spatialhub smoke keep APPID [FEATURE]` keeps it whole in that game whatever it costs.
   NO MODES. Rodolfo asked for «Estricto / Flexible / Apagado» in Ajustes «si no suena a mala idea». Measured in the test: a
   strict mode (no reduced step, one confirmation) acts on a hopeless copy in 1.7 s instead of 4.6 and loses the game's depth
   where reduced would keep it; with the budget rule above the hopeless case already skips the reduced step, so the only
   difference left is under three seconds once per game, against losing the game's depth. One behaviour fits everybody;
   SPATIALHUB_SMOKE=0 turns it off for debugging.
   A device error (VK_ERROR_DEVICE_LOST) while a feature had worked in the last two seconds switches it off the same way,
   without a probe (there is no game left to measure).
   A game that is slow by itself is probed now and then and never loses anything: without the feature it is as slow. A
   loading screen's long frame starts a probe that comes out clear.

   Pure C++ (no Vulkan): tools/test_feature_guard.cpp drives it with made-up frame times. */
#pragma once
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

namespace fguard {

enum Feature : int { kDepthCopy = 0, kHudMask, kCount };
inline const char *const kKeys[kCount] = {"depth-copy", "hud-mask"};
/* (3.0.54) features Smoke no longer guards: their lines in the per-game memory are not applied and go at the next write */
inline const char *const kRetired[] = {"neural-hook"};
inline bool retired(const std::string &k) {
  for (const char *r : kRetired)
    if (k == r) return true;
  return false;
}
/* (3.0.24) Features with a cheaper way of working. Rodolfo: «que si puede hallar forma de mantener el 3D mejor». A guilty one
   goes first to REDUCED (the layer does it fewer times per second: kReducedPerSecond; the viewer keeps the last map in
   between) and is measured again; only if it still slows the game is it switched off. For the depth copy, off means the
   viewer's depth network takes over (the 3D stays, estimated, and costs the game nothing) */
inline const bool kCanReduce[kCount] = {true, true};
/* (3.0.54) plumbing (copies that should cost nearly nothing) against a chosen effect, which has its own price (Params): a
   chosen effect added here is only switched off when it sinks the game, never for being slower than without it */
inline const bool kIsPlumbing[kCount] = {true, true};
constexpr unsigned kReducedPerSecond = 10;
inline const char *key(int f) { return f >= 0 && f < kCount ? kKeys[f] : "?"; }
inline int featureOf(const std::string &k) {
  for (int f = 0; f < kCount; f++)
    if (k == kKeys[f]) return f;
  return -1;
}

struct Params {
  double window = 1.0;        /* the "with the feature" median: the last second of frames */
  double minWindow = 0.6;     /* how much of it before deciding anything */
  double slowFrame = 1.0 / 30.0;
  double stall = 0.5;
  double degrade = 2.0;       /* x the best median seen with the same features */
  double probe = 0.8, probeSkip = 0.15, probeMax = 2.5;
  /* guilty: far slower with it (ratio and minExtraMs), or it alone takes the game under 30 FPS from over 45. The copies
     (depth, HUD) are plumbing that should cost nearly nothing: 1.5x and 3 ms. A chosen effect has its own price and is never
     judged by a ratio, only by sinking the game. What taught it, when Smoke still watched the neural hook: MEASURED on 7 Dec 2026 in Raji with the neural model ON,
     10.4 ms per frame with the hook and 5.7-6.3 without it; later that day, 18.1 ms with it and 3.9 without it (55 FPS
     against 256, the network's 14 ms at 1080p on an RTX 4090). The 2.5x-and-8-ms rule of 3.0.24 switched it off for good in
     Raji, the plugin's foveation then read «waiting» for the rest of the run and Rodolfo saw the effect gone («ya no se carga
     nada»). A game at 55 FPS with the effect the user chose is not a broken game (3.0.54) */
  double ratio = 1.5, minExtraMs = 3.0;
  double firstProbe = 3.0;
  double reducedBudget = 0.3;   /* the reduced way must leave the game at least 70 % of each second */    /* a copy that has worked this long is measured once, even if nothing looks slow */
  double underFps = 30.0, overFps = 45.0;
  int confirm = 2;
  double gap = 20.0, recheck = 1.0;
  int maxProbes = 12;         /* per feature and device: a game cannot be probed for ever */
  double recentWork = 0.5;    /* a feature counts as working if it worked in the last half second */
};

enum Kind : int { kProbe = 1, kClear, kSuspect, kOff, kReduced };
struct Event {
  int feature = -1, kind = 0;
  double onMs = 0.0, offMs = 0.0;
  std::string why;
};

/* the frame time a window stands for: the mean without its single longest frame. The mean, not the median: a copy that costs
   60 ms ten times a second leaves the median untouched and the game hitching (measured in the test). Without the longest
   one: a loading screen's single long frame does not count */
inline double frameTimeOf(std::vector<double> v) {
  if (v.empty()) return 0.0;
  if (v.size() >= 4) v.erase(std::max_element(v.begin(), v.end()));
  double s = 0.0;
  for (double x : v) s += x;
  return s / (double)v.size();
}

// The legacy store records both device loss and measured cost as "off". Only
// Smoke's own measured verdict may be bypassed when a different card reads the depth.
inline bool performanceOff(const std::string &why) {
  // The game which wrote the record may have used a different decimal separator.
  int end = 0;
  std::sscanf(why.c_str(), "%*[0-9]%*1[.,]%*1[0-9] ms per frame with it, %*[0-9]%*1[.,]%*1[0-9] ms without it%n", &end);
  return end > 0 && static_cast<size_t>(end) == why.size();
}

class Guard {
public:
  explicit Guard(Params p = Params()) : p_(p) {}

  /* the layer recorded work of feature f in the frame being built */
  void worked(int f) {
    if (f >= 0 && f < kCount) worked_ |= 1u << f;
  }
  /* the layer must not do f now: probing it, or switched off */
  bool hold(int f) const { return f >= 0 && f < kCount && (off(f) || probing_ == f); }
  bool off(int f) const {
    return f >= 0 && f < kCount && off_[f] && (!protectedDepth(f) || depthSafetyOff_);
  }
  bool setSplitDepth(bool split) {
    if (splitDepth_ == split) return false;
    splitDepth_ = split;
    if (probing_ == kDepthCopy) probing_ = -1;
    confirmed_[kDepthCopy] = 0;
    return true;
  }
  /* the layer does f at most kReducedPerSecond times per second */
  bool reduced(int f) const { return f >= 0 && f < kCount && reduced_[f] && !off_[f] && !protectedDepth(f); }
  /* the user said «leave it whole in this game» (`spatialhub smoke keep`): never measured, reduced or switched off, except by
     a device loss */
  void exempt(int f) {
    if (f >= 0 && f < kCount) exempt_[f] = true;
  }
  // Restore without emitting a new verdict. A performance verdict stays
  // available for the next single-card reader, but never limits a split one.
  void restore(int f, const std::string &level, const std::string &reason) {
    if (f < 0 || f >= kCount) return;
    if (level == "reduced") {
      reduced_[f] = kCanReduce[f];
    } else {
      off_[f] = true;
      if (f == kDepthCopy) depthSafetyOff_ = !performanceOff(reason);
    }
  }
  bool workedNow(int f) const { return f >= 0 && f < kCount && (worked_ & (1u << f)); }
  bool recentlyWorked(int f, double t, double within) const { return f >= 0 && f < kCount && lastWork_[f] > 0.0 && t - lastWork_[f] <= within; }
  int probing() const { return probing_; }

  /* A device error takes precedence over any current or remembered performance decision. */
  void forceOff(int f, const std::string &why) {
    if (f < 0 || f >= kCount) return;
    const bool safetyUpgrade = f == kDepthCopy && !depthSafetyOff_;
    if (off_[f] && !safetyUpgrade) return;
    if (safetyUpgrade) depthSafetyOff_ = true;
    off_[f] = true;
    if (probing_ == f) probing_ = -1;
    events_.push_back({f, kOff, 0.0, 0.0, why});
  }

  /* on each of the game's presents */
  void present(double t) {
    const uint32_t w = worked_;
    worked_ = 0;
    for (int f = 0; f < kCount; f++)
      if (w & (1u << f)) {
        if (firstWork_[f] <= 0.0) firstWork_[f] = t;
        lastWork_[f] = t;
      }
    if (last_ < 0.0) {
      last_ = t;
      return;
    }
    const double dt = t - last_;
    last_ = t;
    if (probing_ >= 0) {
      const double el = t - probeAt_;
      if (el >= p_.probeSkip) offSamples_.push_back(dt);
      if ((el >= p_.probe && offSamples_.size() >= 3) || el >= p_.probeMax) finishProbe(t);
      return;
    }
    uint32_t active = 0;
    for (int f = 0; f < kCount; f++)
      if (!protectedDepth(f) && !off_[f] && !exempt_[f] && recentlyWorked(f, t, p_.recentWork)) active |= 1u << f;
    if (active != activeMask_) {   /* another set of features: another "best" and another window */
      activeMask_ = active, best_ = 0.0;
      window_.clear(), windowSince_ = t;
    }
    if (!active) return;
    window_.push_back({t, dt});
    while (!window_.empty() && window_.front().t < t - p_.window) window_.erase(window_.begin());
    if (window_.size() < 3 || t - windowSince_ < p_.minWindow) return;
    std::vector<double> v;
    for (const Sample &s : window_) v.push_back(s.dt);
    const double on = frameTimeOf(v);
    const bool slow = on > p_.slowFrame, stall = dt > p_.stall;
    const bool worse = best_ > 0.0 && on > p_.degrade * best_ && (on - best_) * 1e3 > p_.minExtraMs;
    if (best_ <= 0.0 || on < best_) best_ = on;
    const bool trigger = slow || stall || worse;
    for (int f = 0; f < kCount; f++) {
      if (!(active & (1u << f)) || t < nextProbe_[f] || probes_[f] >= p_.maxProbes) continue;
      /* (a copy is also measured once on its own: without a baseline a game at 250 FPS taken to 40 looks fine) */
      const bool first = !trigger && kCanReduce[f] && probes_[f] == 0 && firstWork_[f] > 0.0 && t - firstWork_[f] >= p_.firstProbe;
      const bool again = recheck_[f];   /* a verdict half way (suspected, or just reduced) is finished even if nothing looks slow now */
      if (!trigger && !first && !again) continue;
      /* (3.0.54) an effect can only be guilty by taking the game under 30 FPS: frames merely slower than its best do not
         hold it off (each probe takes the effect off the screen for most of a second) */
      if (!kIsPlumbing[f] && !first && !again && !slow && !stall) continue;
      recheck_[f] = false, firstCheck_ = first;
      probing_ = f, probeAt_ = t, onMs_ = on * 1e3, offSamples_.clear();
      probes_[f]++;
      events_.push_back({f, kProbe, onMs_, 0.0, first ? "its first check" : stall ? "a stalled frame" : slow ? "slow frames" : "frames slower than before"});
      return;
    }
  }

  bool pop(Event *e) {
    if (events_.empty()) return false;
    *e = events_.front();
    events_.erase(events_.begin());
    return true;
  }

private:
  struct Sample {
    double t, dt;
  };
  void finishProbe(double t) {
    const int f = probing_;
    probing_ = -1;
    window_.clear(), windowSince_ = t;
    const double offMs = frameTimeOf(offSamples_) * 1e3;
    /* (3.0.54) only the plumbing is judged by how much slower it makes the game; an effect only by sinking it */
    const bool far = kIsPlumbing[f] && onMs_ > p_.ratio * offMs && onMs_ - offMs > p_.minExtraMs;
    const bool sinks = onMs_ > 1000.0 / p_.underFps && offMs < 1000.0 / p_.overFps;
    const bool guilty = offSamples_.size() >= 3 && (far || sinks);
    char why[160];
    std::snprintf(why, sizeof why, "%.1f ms per frame with it, %.1f ms without it", onMs_, offMs);
    if (!guilty) {
      /* a first check that came out clear does not delay a real trigger */
      confirmed_[f] = 0, nextProbe_[f] = firstCheck_ ? t + p_.recheck : t + p_.gap * (double)(1 << std::min(clears_[f]++, 4));   /* 20, 40, 80... s */
      events_.push_back({f, kClear, onMs_, offMs, why});
      return;
    }
    if (++confirmed_[f] >= p_.confirm) {
      /* first the cheaper way, measured again after a moment; unless even kReducedPerSecond copies would take more than
         kReducedBudget of each second (MEASURED, Spyro's old copy: ~90 ms each, 0.9 s per second): then straight off */
      const double perSecondReduced = (onMs_ - offMs) * 1e-3 * kReducedPerSecond;
      if (kCanReduce[f] && !reduced_[f] && perSecondReduced <= p_.reducedBudget) {
        reduced_[f] = true, confirmed_[f] = 0, nextProbe_[f] = t + 2.0 * p_.recheck, recheck_[f] = true;
        events_.push_back({f, kReduced, onMs_, offMs, why});
        return;
      }
      off_[f] = true;
      events_.push_back({f, kOff, onMs_, offMs, why});
      return;
    }
    nextProbe_[f] = t + p_.recheck, recheck_[f] = true;
    events_.push_back({f, kSuspect, onMs_, offMs, why});
  }

  bool protectedDepth(int f) const { return f == kDepthCopy && splitDepth_; }
  bool splitDepth_ = false, depthSafetyOff_ = false;
  Params p_;
  uint32_t worked_ = 0, activeMask_ = 0;
  double last_ = -1.0, best_ = 0.0, windowSince_ = 0.0;
  std::vector<Sample> window_;
  int probing_ = -1;
  double probeAt_ = 0.0, onMs_ = 0.0;
  std::vector<double> offSamples_;
  bool off_[kCount] = {}, reduced_[kCount] = {}, recheck_[kCount] = {}, exempt_[kCount] = {};
  bool firstCheck_ = false;
  double lastWork_[kCount] = {}, firstWork_[kCount] = {}, nextProbe_[kCount] = {};
  int probes_[kCount] = {}, confirmed_[kCount] = {}, clears_[kCount] = {};
  std::vector<Event> events_;
};

/* ---- the per-game memory: ~/.config/spatialhub/smoke ----
   One line per game and feature:  <appid> <feature> = off|reduced|kept <unix time> <SpatialHub version> <why>
   Written by the layer (inside the game), read by the layer, the launcher (its notice), `spatialhub smoke` and the bug
   report capture. A line from another SpatialHub version is not applied: a newer version tries the feature again */
struct Record {
  std::string app, feature, version, why;
  long when = 0;
  std::string level = "off";   /* off | reduced | kept (the user's: Smoke leaves it alone in that game) */
};

inline std::string storePath() {
  if (const char *o = std::getenv("SPATIALHUB_SMOKE_FILE"); o && *o) return o;   /* tests */
  const char *x = std::getenv("XDG_CONFIG_HOME");
  std::string base = x && *x ? x : std::string(std::getenv("HOME") ? std::getenv("HOME") : "/tmp") + "/.config";
  return base + "/spatialhub/smoke";
}

inline std::vector<Record> readStore(const std::string &path) {
  std::vector<Record> out;
  FILE *f = std::fopen(path.c_str(), "re");
  if (!f) return out;
  char line[1024];
  while (std::fgets(line, sizeof line, f)) {
    if (line[0] == '#' || line[0] == '\n') continue;
    char app[64] = {}, feat[64] = {}, ver[64] = {};
    long when = 0;
    int n = 0;
    char level[16] = {};
    if (std::sscanf(line, "%63s %63s = %15s %ld %63s %n", app, feat, level, &when, ver, &n) < 5) continue;
    if (retired(feat)) continue;   /* (3.0.54) e.g. an old `neural-hook = off`: never applied, gone at the next write */
    Record r;
    r.level = level;
    r.app = app, r.feature = feat, r.when = when, r.version = ver;
    if (n > 0) {
      r.why = line + n;
      while (!r.why.empty() && (r.why.back() == '\n' || r.why.back() == ' ')) r.why.pop_back();
    }
    out.push_back(r);
  }
  std::fclose(f);
  return out;
}

inline bool writeStore(const std::string &path, const std::vector<Record> &recs) {
  const size_t slash = path.rfind('/');
  if (slash != std::string::npos) ::mkdir(path.substr(0, slash).c_str(), 0755);
  const std::string tmp = path + ".tmp-" + std::to_string((long)::getpid());
  FILE *f = std::fopen(tmp.c_str(), "we");
  if (!f) return false;
  std::fprintf(f, "# SpatialHub: layer features switched off in a game because they slowed or broke it (feature_guard.h).\n"
                  "# `spatialhub smoke on APPID [FEATURE]` turns one back on; a newer SpatialHub version tries it again by itself.\n");
  for (const Record &r : recs)
    std::fprintf(f, "%s %s = %s %ld %s %s\n", r.app.c_str(), r.feature.c_str(), r.level.c_str(), r.when, r.version.empty() ? "-" : r.version.c_str(),
                 r.why.c_str());
  const bool ok = std::fclose(f) == 0;
  return ok && std::rename(tmp.c_str(), path.c_str()) == 0;
}

/* replaces that game's line for that feature */
inline bool remember(const std::string &path, const Record &r) {
  std::vector<Record> recs = readStore(path), kept;
  for (const Record &x : recs)
    if (!(x.app == r.app && x.feature == r.feature)) kept.push_back(x);
  kept.push_back(r);
  return writeStore(path, kept);
}

/* removes that game's lines (one feature, or all with an empty one); how many went */
inline int forget(const std::string &path, const std::string &app, const std::string &feature) {
  std::vector<Record> recs = readStore(path), kept;
  int gone = 0;
  for (const Record &x : recs)
    if (x.app == app && (feature.empty() || x.feature == feature)) gone++;
    else kept.push_back(x);
  if (gone) writeStore(path, kept);
  return gone;
}

}  // namespace fguard
