// How far ahead of its image the game's depth runs, measured when a pairing is sure and held between sure pairings.
//
// The layer hands over each frame's depth as soon as the card writes it. The image of that same frame reaches the
// viewer later: the rest of the frame, a neural pass, the frame generation's hold, the compositor and the capture.
// The matcher (game_depth_alignment.h) pairs them only when the picture moves enough to tell three depths apart, and
// otherwise returns the newest depth, which belongs to a later frame than the image on screen. The pipeline's delay
// does not change between two maps, so what a sure pairing measured stays valid for a while. Nothing here moves an
// image: it only says how many depths back to read.
#pragma once

#include <algorithm>
#include <cmath>

namespace game_depth {

struct LeadHold {
  static constexpr double kValidFor = 2.0;   // seconds a measurement is trusted
  static constexpr double kKeep = 0.65;      // depths the exact answer may drift before the held one changes

  double lead = 0.0;         // seconds the newest depth is ahead of the image that arrives with it
  double measuredAt = -1.0;  // monotonic seconds; negative = never
  int held = -1;             // the last answer of framesBack

  bool valid(double now) const { return measuredAt >= 0.0 && now >= measuredAt && now - measuredAt <= kValidFor; }

  // A sure pairing: the guide that arrived `guideAge` seconds ago shows the frame `lag` depths back, and the depths
  // come `interval` seconds apart.
  void measure(int lag, double interval, double guideAge, double now) {
    if (!(interval > 0.0) || lag < 0 || !(guideAge >= 0.0)) return;
    const double seen = lag * interval - guideAge;
    lead = valid(now) ? 0.5 * (lead + seen) : seen;
    measuredAt = now;
  }

  // How many depths back to read for a map that reaches the screen `ahead` seconds from now, at most `most`.
  // -1 = nothing to hold: the caller keeps its own choice.
  int framesBack(double interval, double ahead, double now, int most) {
    if (!valid(now) || !(interval > 0.0) || most < 0) return held = -1;
    const double exact = std::clamp((lead - ahead) / interval, 0.0, double(most));
    if (held < 0 || held > most || std::fabs(exact - held) > kKeep) held = int(std::lround(exact));
    return held;
  }
};

} // namespace game_depth
