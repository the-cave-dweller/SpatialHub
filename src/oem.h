/* oem.h — (v1.48) the OEM mode: over a game, the rules of Samsung's program on Windows. Rodolfo: «un 3er pill llamado OEM que
   literalmente sea lo mismo de windows», «imitate the samsung mode now just as you told me».

   What is imitated are its figures, read in its settings and watched on Windows (November 2026): the limits per eye, the two
   bars a game starts with (depth 10, popout -45) and the separation by what is on screen: x1 playing, x0.2 with the game's
   interface open, x0 in its menus. None of its code is here. What is NOT imitated: there the game draws two real views, here
   it is still one image and the depth the game gives, so what is behind an edge is still made up.

   THE RULE. The nearness d a game gives (0 = infinity) is linear in 1/distance, with reversed Z or without. With dc = the
   nearness left on the screen:

       shift per eye = 0.0026 * (d / dc - 1) of the width, between -0.0026 and +0.0033

   Infinity falls exactly on the inner limit, dc on the screen, and only what is nearer than dc comes out. The proportions
   between things are always the real ones, and something near coming in does not take the relief away from the rest (Auto
   rescales each map with its own percentiles). The map carries d / (2.5 dc): with the plane at 0.4 and a gain of 0.0065, the
   weave's own formula gives that rule as it is. To test it alone: tools/prueba_oem.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace oem {

constexpr float kInner = 0.0026f, kOuter = 0.0033f;   /* the limits per eye: 9.98 px inwards and 12.67 outwards at 3840 */
constexpr float kSpan = 2.5f;                          /* the map's 1 is 2.5 dc */
constexpr float kPlane = 1.0f / kSpan, kGain = kInner * kSpan;

/* the two bars: what a game starts with, and what they are worth. Depth: its own number is a tenth of the bar, and it does not
   go past x2 */
constexpr int kDepthBar = 10, kDepthBarMax = 20, kPopoutBar = -45;
inline float separation(int depthBar) { return std::max(0.0f, std::min(2.0f, (float)depthBar / 10.0f)); }
/* the share of the scene (without the sky) that stays behind the screen: 98 % at -50, 96 at -45, 60 at +50 */
inline float behind(int popoutBar) { return 0.98f - 0.38f * (float)(std::max(-50, std::min(50, popoutBar)) + 50) / 100.0f; }

/* (v1.56) what is added to Samsung's rule, with its own two sliders at the foot of the relief's menu. Rodolfo: «igual ponle algo de
   parallax al modo oem». The margin widens the separation and the limits together, so infinity stays on the inner one and the
   proportions are the same; 0 is Samsung's. The head's parallax is in percent of the real geometry (100, what it was until then);
   past 100 it may shift the two views by more than one of them, up to `headLimit` */
constexpr int kMarginDefault = 15, kHeadDefault = 150, kHeadMost = 200;
inline float widened(int margin) { return 1.0f + (float)std::max(0, std::min(50, margin)) / 100.0f; }
inline float limitsFor(float separation, int margin) { return std::max(1.0f, separation) * widened(margin); }
inline double headLimit(double gain) { return std::max(1.0, std::min(1.5, std::fabs(gain))); }

/* what dc should be, from the nearness that leaves that share behind and from the scene's median. Not nearer than a quarter of
   the median's distance: the weapon of a first person game (a tenth of the frame, a hand's breadth away) would take the whole
   scene to the inner limit */
inline float wantedConvergence(float nearness, float median) { return std::min(nearness, 4.0f * median); }

/* dc over time: still while the scene asks for less than 10 % of change; otherwise towards it with 1.5 s, in the logarithm; at
   once on a shot change */
struct Convergence {
  float dc = 0.0f;
  bool moving = false;
  void follow(float wanted, double dt, bool cut) {
    if (!(wanted > 0.0f) || !std::isfinite(wanted)) return;
    if (!(dc > 0.0f) || cut) {
      dc = wanted, moving = false;
      return;
    }
    const float off = std::log(wanted / dc);
    if (!moving && std::fabs(off) > 0.0953f) moving = true;
    if (!moving) return;
    dc *= std::exp(off * (1.0f - (float)std::exp(-std::max(0.0, std::min(0.5, dt)) / 1.5)));
    if (std::fabs(off) < 0.02f) moving = false;
  }
};

// A damaged depth stream can briefly deliver a single valid image. Keep
// estimating until three different fresh maps from the same source agree on
// availability. Never hold or replay an old map during a camera turn.
struct MapRecovery {
  int32_t pid = 0;
  uint32_t origin = 0;
  uint64_t last = 0;
  int remaining = 0;
  double at = 0;
  bool accept(int32_t owner, uint32_t source, uint64_t seq, double now, bool valid) {
    if (owner != pid || source != origin) *this = {};
    if (!valid) {
      *this = {owner, source, seq, 3, now};
      return false;
    }
    if (!remaining) return true;
    if (seq <= last) return false;
    if (now - at > 0.5) remaining = 3;
    last = seq;
    at = now;
    return --remaining == 0;
  }
};

/* what is on screen, by how much of it the game's own interface covers (`hudShare`, < 0 = not known) and whether there is a
   scene at all (`sceneless`: all sky, or the game stopped giving its depth: a menu, a loading screen) */
struct SceneState {
  enum What { kPlaying, kInterface, kMenu };
  What what = kPlaying;
  float k = 1.0f;   /* the separation's factor, already eased: 0.3 s from one to another */
  static float factor(What w) { return w == kMenu ? 0.0f : w == kInterface ? 0.2f : 1.0f; }
  float step(bool sceneless, float hudShare, double dt) {
    /* in at 60 and 25 % of the screen, out at 50 and 20: it must not come and go */
    const bool menu = sceneless || hudShare > (what == kMenu ? 0.50f : 0.60f);
    const bool open = hudShare > (what == kInterface ? 0.20f : 0.25f);
    what = menu ? kMenu : open ? kInterface : kPlaying;
    const float to = factor(what), most = (float)(std::max(0.0, std::min(0.5, dt)) / 0.3);
    k += std::max(-most, std::min(most, to - k));
    return k;
  }
};

}  // namespace oem
