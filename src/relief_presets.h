/* relief_presets.h — the three presets of the relief (soft, medium, intense) with the network or with the game's depth, as
   rendimiento.h has them for the performance mode. Rodolfo: «los nuevos valores para el modo neural y esas cosas», «Mídelos y
   créalos».

   THREE FIGURES, the ones of the relief's menu: the margin of reach (reach.h), the strength and the head's parallax. Medium is
   what there was before: nobody sees a change on updating.

   THE STRENGTH, in percent, only in Auto. 100 = the gain Auto computed until now, the largest one that leaves 2 % of the map
   stuck to each per-eye limit with the plane on the subject. Below 100 it multiplies that gain. Above 100 the gain stays at the
   same rule and the screen's plane moves towards the even one, the one that uses the two limits by the same: MEASURED with the
   viewer's own log (30 Nov and 1 Dec, 345 useful samples over videos in 28 sessions, one every 5 s; the first of each session is
   the starting values and was thrown away), the plane is at 24 % of the map's range and only 72 % of what the two limits allow is
   used, because the outer one stops it. So there is more relief WITHOUT more reach, which is what doubled the edges (x1.44 and
   x2.88, rejected on 26 Nov).

   THE VALUES, calculated on those samples (and 19 of a game with DLSS; none of Native or Neural over a game: there they are the same by
   the same formula) and contested by three judges and a skeptic. Over a video: soft 0.70 times today's relief (27.6 px between the
   eyes against 39.7), intense x1.13 (46.2 px; no sample under 8 %, gain at most x1.23, the subject 4.5 px out against 5.6). Over a
   game: soft x0.70, intense x1.13 (47.5 against 42.0 px, gain at most x1.20). In the OEM mode the intense one is only x1.04 of relief:
   with its bar at 12 the margin of 20 already reaches x1.44. All that with `pivote = 0,3`: with the factory pivot, 0, the plane is already on
   the subject and a strength above 100 does nothing in 62 % of the samples over a video (intense is x1.09 there, its margin). NOBODY HAS SEEN THEM on the panel. Nobody knows either how Native, Neural
   over a game, a pivot of 0 or sitting at more than a metre are. To test it alone: tools/prueba_relief.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace relief {

inline constexpr int kStrengthLeast = 60, kStrengthMost = 150, kStrengthDefault = 100;
inline int strengthIn(int v) { return std::max(kStrengthLeast, std::min(kStrengthMost, v)); }

/* what Auto's gain is multiplied by, and how far the plane goes to the even one (0 = it stays, 1 = all the way) */
inline float gainFactor(int strength) { return std::min(1.0f, (float)strengthIn(strength) / 100.0f); }
inline float balance(int strength) {
  return std::max(0.0f, (float)(strengthIn(strength) - 100) / (float)(kStrengthMost - 100));
}

/* Samsung's limits per eye (inwards and outwards, share of the width) and the plane that reaches both at once */
inline constexpr float kInner = 0.0026f, kOuter = 0.0033f;
inline float evenPlane(float low, float high) { return low + (high - low) * kInner / (kInner + kOuter); }

/* how much of the move is done with that range: an almost flat scene has nothing to share out and its quantiles are noise */
inline float rangeShare(float low, float high) { return std::max(0.0f, std::min(1.0f, (high - low - 0.08f) / 0.12f)); }

/* the screen's plane in Auto: `rest` is the one without any of this (with a pivot, behind the subject). It never goes in front of
   the SUBJECT: without that, in a third of the samples the subject was left behind the screen, and the pivot is there for it to come
   out. With share 0 the offset is exactly 0: the plane is `rest`, as before. What is smoothed is the map's two quantiles, as slowly as
   the focus is (0.06 per estimation of 1/6 s, that is 2.7 s, with its same 0.01 of rest), so that each map's noise does not pump the
   image (the share of the move that a small range gives goes 8 % with 0.01 of noise); smoothing the OFFSET made it go past and come
   back, because `rest` was already moving (SIMULATED: 4.5 px with share 1). At once on a shot change. The share (a preset pressed)
   comes in 0.3 s. DepthNet takes one step per map, so the signs and the HUD are left at the very plane the lattice gets with that map.
   MEASURED with 600 of the network's maps (10 moving scenes with noise, 20 maps per second) and this code: the whole image jumps
   0.06 px per map of median as without it, and p99 0.42 px without it, 0.45 with share 0.3, 0.43 with 0.4 and 0.53 with 1 */
inline constexpr double kEvenSeconds = 2.7, kShareSeconds = 0.3;
struct Plane {
  float low = -1.0f, high = -1.0f, share = 0.0f;
  float follow(float rest, float subject, float lowNow, float highNow, float shareWanted, double dt, bool cut) {
    const double step = std::max(0.0, std::min(0.5, dt));
    if (cut || low < 0.0f) {
      low = lowNow, high = highNow;
    } else {
      const float k = 1.0f - (float)std::exp(-step / kEvenSeconds);
      if (std::fabs(lowNow - low) >= 0.01f) low += (lowNow - low) * k;
      if (std::fabs(highNow - high) >= 0.01f) high += (highNow - high) * k;
    }
    if (std::fabs(shareWanted - share) < 0.01f) share = shareWanted;
    else share += (shareWanted - share) * (1.0f - (float)std::exp(-step / kShareSeconds));
    if (share == 0.0f) return 0.0f;
    return share * rangeShare(low, high) * (std::min(evenPlane(low, high), std::max(rest, subject)) - rest);
  }
};

/* Auto's gain (share of the width per unit of the map) with that plane and that reach. With the plane moved from `rest`, no more
   than `mostShared` times the one it had: the reach of x1.44, which doubled the edges, was x1.25 over today's x1.15, so the margin
   and the move together stay under that */
inline float mostShared(int margin) { return std::max(1.0f, 1.25f * 1.15f / (1.0f + (float)margin / 100.0f)); }
inline float autoGain(float plane, float rest, float low, float high, float reach, float least, float most, float shared) {
  auto at = [&](float p) {
    const float g = std::min(kOuter * reach / std::max(high - p, 0.02f), kInner * reach / std::max(p - low, 0.02f));
    return std::max(least, std::min(g, most));
  };
  return plane == rest ? at(rest) : std::min(at(plane), shared * at(rest));
}

/* whose they are, as the viewer numbers them: over a video, in the OEM mode (its rule is Samsung's: no strength) and over a game in
   Native, DLSS or Neural */
enum Whose { kNobody = 0, kVideo = 1, kOem = 2, kGame = 3 };
struct Preset {
  int margin;     /* of reach, percent */
  int strength;   /* percent */
  int parallax;   /* of the head, percent of the real geometry */
};
inline constexpr Preset kVideoPresets[3] = {{0, 80, 40}, {15, 100, 60}, {25, 115, 70}};
inline constexpr Preset kGamePresets[3] = {{0, 80, 100}, {15, 100, 150}, {20, 120, 200}};
inline constexpr Preset kOemPresets[3] = {{0, 100, 100}, {15, 100, 150}, {20, 100, 200}};
inline const Preset *presetsOf(int whose) {
  return whose == kVideo ? kVideoPresets : whose == kOem ? kOemPresets : whose == kGame ? kGamePresets : nullptr;
}
/* which of the three those figures are; -1 = by hand. A parallax that is off (0), was never set (< 0) or that nothing tracks counts as any */
inline int which(int whose, int margin, int strength, int parallax) {
  const Preset *p = presetsOf(whose);
  if (!p) return -1;
  for (int k = 0; k < 3; k++)
    if (margin == p[k].margin && (whose == kOem || strength == p[k].strength) && (parallax <= 0 || parallax == p[k].parallax)) return k;
  return -1;
}
/* whether a preset pressed changes the head's parallax, from the one there is: not for who has it off, nor over a video where
   `paralaje_video` was never written (the general `paralaje` rules there: medium would not be what it was) */
inline bool takesParallax(int own) { return own > 0; }

/* a strength written in serve.conf: a whole number within its slider, or the default («1,2», «auto» and an empty one are not it) */
inline int strengthFrom(const std::string &text) {
  char *end = nullptr;
  const long v = std::strtol(text.c_str(), &end, 10);
  while (end && *end == ' ') end++;
  return !text.empty() && end && *end == '\0' && v >= kStrengthLeast && v <= kStrengthMost ? (int)v : kStrengthDefault;
}

}  // namespace relief
