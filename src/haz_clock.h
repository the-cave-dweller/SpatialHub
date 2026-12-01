/* haz_clock.h — (v1.70) ShaderBeam's clock when it goes by itself: the CRT beats with the frames that really reach the screen, in
   frequency and in phase. Rodolfo: «optimiza al maximo shaderbeam, va a ser lo que mas voy a usar».

   MEASURED in the log (30 Nov and 1 Dec, 43 times it was turned on over videos): 35 of them with the CRT at 165 Hz on the panel at
   165, one refresh per frame, where there is nothing to darken and the beam does nothing; the others, with the Hz chosen by hand and
   the frames arriving at another pace, show what moves twice. What is needed is known by the viewer, not by whoever moves a slider:
   how many frames per second come out (the video's, by how many are generated of each).

   With frames of its own for each CRT refresh a pixel stays lit one refresh of the panel (1/165 s) instead of the whole frame. If as
   many frames come out as the panel has refreshes (60 a second by 4), they already last one refresh: nothing is left to remove and
   the beam steps aside. Alone, without Vulkan or the capture: tools/prueba_haz_clock.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace haz {

/* the arrivals of the video's frames: the pace (frames per second) and where each one falls, whatever they dance (the compositor only
   sends them on its own refreshes) and with extra ones among them (the mouse, the player's bar): MEASURED in the log, a video of 60
   brings from 62 to 65 a second. The pace is the one whose comb gathers the arrivals of the last seconds best (their resultant, 0 to
   1): against it the extra ones only add noise, while counting them, or fitting a comb from the mean, moves it */
struct Pace {
  double period = 0.0;      /* seconds between frames, 0 = not known */
  double tooth = -1.0;      /* when the last one was due */
  double last = -1.0;       /* when the last one really came */
  double gathered = 0.0;    /* the resultant of the last look */
  double mean = 0.0;        /* how many arrive a second, extras included, in the last look */
  bool none = false;        /* they arrive and have no pace (a game that comes and goes); paused is not this */
  int stray = 0;            /* how many in a row did not come when they were due */
  int misses = 0;           /* looks in a row without a pace */
  int sparse = 0;           /* looks in a row in which fewer arrive than the present pace says (a 60 that is now a 30: they all fall on it) */
  double wanted = 0.0;      /* a pace other than the present one, and how many looks in a row have said it */
  int wantedLooks = 0;
  double looked = -1.0;
  static constexpr int kKeep = 1024;
  float at[kKeep] = {};     /* the arrivals, in seconds since `base` */
  double base = -1.0;
  int n = 0;

  static constexpr double kWindow = 4.0, kEnough = 0.24;

  bool known() const { return period > 0.0; }
  double fps() const { return known() ? 1.0 / period : 0.0; }
  void forget() { *this = Pace{}; }
  /* how many have come in the last `secs`, per second */
  double rateNow(double now, double secs) const {
    int k = 0;
    while (k < n && base + (double)at[n - 1 - k] > now - secs) k++;
    return (double)k / secs;
  }

  double resultant(double f) const {
    double c = 0.0, s = 0.0;
    const float w = (float)(6.283185307179586 * f);
    const int from = std::max(0, n - 400);   /* the last ones: enough, and it does not cost more with more */
    for (int k = from; k < n; k++) {
      const float a = at[k] * w;
      c += std::cos(a), s += std::sin(a);
    }
    return n > from ? std::sqrt(c * c + s * s) / (double)(n - from) : 0.0;
  }
  /* how much they would gather at best at that rate: the compositor's refreshes spread each arrival over one of them */
  static double reachable(double f, double hzPanel) {
    const double x = 3.141592653589793 * f / std::max(30.0, hzPanel);
    return x < 1e-6 ? 1.0 : std::fabs(std::sin(x) / x);
  }
  /* the highest around f, to a thousandth */
  double peak(double f, double span, double *where) const {
    double best = resultant(f), at_ = f;
    for (double step = 0.25 / std::max(1.0, span); step > 0.0008; step *= 0.5)
      for (double g : {at_ - step, at_ + step}) {
        const double r = resultant(g);
        if (r > best) best = r, at_ = g;
      }
    *where = at_;
    return best;
  }
  /* once a second: which pace. Around 60 that is some 200 sums of 240 arrivals, half a millisecond */
  void look(double now, double hzPanel) {
    if (looked >= 0.0 && now - looked < 1.0) return;
    looked = now;
    drop(now);
    const double span = n > 1 ? (double)(at[n - 1] - at[0]) : 0.0;
    if (n < 30 || span < 2.0 || now - last > 1.0) {   /* paused, or just starting: the pace there was stays */
      if (n < 30) none = false;
      return;
    }
    /* how many a second, without the stops */
    {
      const double gap = std::max(0.12, 3.0 * span / (double)(n - 1));
      double time = 0.0;
      int k = 0;
      for (int i = 1; i < n; i++)
        if ((double)(at[i] - at[i - 1]) <= gap) time += (double)(at[i] - at[i - 1]), k++;
      mean = time > 0.5 ? (double)k / time : (double)(n - 1) / span;
    }
    sparse = known() && 1.0 / period > 1.22 * mean + 0.5 ? sparse + 1 : 0;
    /* nothing arrives faster than the panel; and near its pace any train of arrivals gathers, as they all fall on its refreshes */
    const double top = std::min(1.22 * mean + 0.5, mean > 0.94 * hzPanel ? 1.1 * hzPanel : hzPanel - 3.0);
    double best = 0.0, bestF = 0.0;
    /* as many as arrive or fewer (extras), or some more (lost) */
    for (double f = std::max(9.0, 0.62 * mean); f <= top; f += 0.22 / std::max(1.0, span)) {
      const double r = resultant(f);
      if (r > best) best = r, bestF = f;
    }
    best = peak(bestF, span, &bestF);
    /* on the compositor's refreshes f and hzPanel - f gather the same: the one nearer to how many arrive, or the present one */
    const double other = hzPanel - bestF;
    if (other > 9.0 && other >= 0.62 * mean && other <= top && std::fabs(other - bestF) > 1.0) {
      double where = other;
      const double r = peak(other, span, &where);
      const bool present = known() && std::fabs(1.0 / period - where) < 0.02 * where;
      const bool otherPresent = known() && std::fabs(1.0 / period - bestF) < 0.02 * bestF;
      if (r >= 0.88 * best && !otherPresent && (present || std::fabs(where - mean) < std::fabs(bestF - mean))) best = r, bestF = where;
    }
    /* the present one, if it still gathers what it should, or if as many as it has still come with it (under the player's bar the film goes
       on): another that gathers more for a moment does not take its place */
    bool stays = false;
    if (known() && sparse < 5) {
      double where = 1.0 / period;
      const double r = peak(1.0 / period, span, &where);
      const bool whole = r * mean >= 0.55 * reachable(where, hzPanel) * where && r >= 2.4 / std::sqrt((double)n);
      if (std::fabs(where * period - 1.0) < 0.02 && ((r >= enough(where, hzPanel, true) && r >= 0.75 * best) || whole)) best = r, bestF = where, stays = true;
    }
    gathered = best;
    const bool present = known() && std::fabs(bestF * period - 1.0) < 0.02;
    if (!stays && best < enough(bestF, hzPanel, present)) {
      if (++misses >= 4) period = 0.0, none = true, wantedLooks = 0;
      return;
    }
    misses = 0, none = false;
    const double p = 1.0 / bestF;
    if (known() && std::fabs(p - period) <= 0.02 * period) {
      period += 0.25 * (p - period);
      wantedLooks = 0;
      return;
    }
    /* one that has already stopped arriving is not a new one */
    if (known() && rateNow(now, 1.0) < 0.75 * bestF) {
      wantedLooks = 0;
      return;
    }
    /* another video, or the first time: it has to be said more than once (the looks share three of their four seconds) */
    if (wantedLooks > 0 && std::fabs(p - wanted) <= 0.02 * wanted) wantedLooks++;
    else wantedLooks = 1;
    wanted = p;
    if (wantedLooks < (known() ? 3 : best >= 0.5 && std::fabs(mean - bestF) < 0.15 * bestF ? 1 : 2)) return;
    wantedLooks = 0;
    period = p, stray = 0;
    double c = 0.0, s = 0.0;   /* the teeth where the arrivals gather */
    for (int k = 0; k < n; k++) {
      const double a = 6.283185307179586 * bestF * (double)at[k];
      c += std::cos(a), s += std::sin(a);
    }
    const double phase = std::atan2(s, c) / 6.283185307179586 * p;   /* in seconds, from `base` */
    const double lastAt = (double)at[n - 1];
    tooth = base + phase + std::floor((lastAt - phase) / p + 0.5) * p;
  }
  void frame(double t) {
    if (base < 0.0 || n == 0) base = t;
    if (n >= kKeep) drop(t);
    if (n < kKeep) at[n++] = (float)(t - base);
    last = t;
    if (!(period > 0.0) || tooth < 0.0) return;
    const double m = std::floor((t - tooth) / period + 0.5);
    if (m > 12.0) {
      tooth = t, stray = 0;   /* a stop: it starts over where it comes back, at the same pace */
    } else if (m >= 0.0) {
      /* all the ones around each tooth, and not only the first one past the middle: among repaints that one is always early, and it would
         pull the tooth to its side */
      const double due = tooth + m * period, off = t - due;
      tooth = due;
      if (std::fabs(off) <= 0.42 * period) tooth += 0.05 * off, period += 0.0008 * off, stray = 0;
      else if (m >= 1.0 && ++stray >= 10) tooth = t, stray = 0;   /* not extras: the video has moved */
    }
  }

 private:
  /* what is asked of a pace: over the noise, and well over half of what it could gather on those refreshes with those extras */
  double enough(double f, double hzPanel, bool present = false) const {
    const double noise = (present ? 2.4 : 3.6) / std::sqrt((double)std::max(1, n));
    return std::max(std::min(kEnough, 0.6 * reachable(f, hzPanel)), std::max(noise, 0.55 * reachable(f, hzPanel) * std::min(1.0, f / std::max(1.0, mean))));
  }
  /* what is more than kWindow old goes out, and `base` moves on */
  void drop(double now) {
    int from = 0;
    while (from < n && base + (double)at[from] < now - kWindow) from++;
    if (n - from >= kKeep) from = n - kKeep / 2;
    if (from == 0) return;
    const double shift = from < n ? (double)at[from] : 0.0;
    for (int k = from; k < n; k++) at[k - from] = (float)((double)at[k] - shift);
    n -= from;
    base += shift;
    if (n == 0) base = -1.0;
  }
};

/* at how many Hz the CRT goes for those frames, and how many times each one is lit. 0 = there is nothing to do */
struct Beat {
  double hz = 0.0;
  int flashes = 1;
  bool needless = false;   /* about as many frames come out as the panel has refreshes: each one already lasts one, or little more */
  bool tooSlow = false;    /* the panel has not enough of them to light each frame twice, and once would flicker */
};
constexpr double kFlickerFloor = 58.0;   /* below it whole-screen flicker is seen: each frame is lit again, as a cinema's shutter does */
/* with fewer refreshes per CRT refresh there is next to nothing to darken, and its beating with the panel's is seen: at 150 on 165 the trail
   goes down 9 % for a 15 Hz shimmer (worked out with the shader's arithmetic) */
constexpr double kMinRefreshes = 1.3, kBackRefreshes = 1.325;
inline Beat beatFor(double frames, double hzPanel) {
  Beat b;
  if (!(frames > 9.0) || !(hzPanel > 30.0)) return b;
  while (frames * b.flashes < kFlickerFloor) b.flashes++;
  while (b.flashes > 1 && hzPanel / (frames * b.flashes) < kMinRefreshes) b.flashes--;
  b.hz = frames * b.flashes;
  if (hzPanel / b.hz < kMinRefreshes) b.hz = 0.0, b.flashes = 1, b.needless = true;
  if (b.hz < kFlickerFloor && !b.needless) b.hz = 0.0, b.flashes = 1, b.tooSlow = true;   /* 30 on a panel at 60 */
  return b;
}

/* the beam itself, refresh by refresh: the phase goes from 0 (top) to 1. `n` refreshes per CRT refresh, and a nudge each refresh
   towards where the frames put it, small enough that the light does not change (half a thousandth of a turn is a third of a percent).
   The CRT refreshes go in groups: one for each frame of the video, as many as its frames that come out (generated or lit again). The
   new frame is taken only when a group starts, so the dance it has to bear is that of the video's frame, not that of the CRT's */
struct Beam {
  double phase = 0.0;
  uint64_t cycle = 0;
  int group = 1, place = 0;      /* CRT refreshes per group, and which one of them this is */
  bool fresh = true;             /* this refresh starts a CRT refresh */
  int astray = 0;                /* how many refreshes in a row the frames have said the group starts elsewhere */
  bool owed = false;             /* among the refreshes the viewer has lost there was one to take the frame on: it is taken on this one */
  static constexpr double kMostNudge = 0.0015, kGain = 0.03;

  bool takes() const { return (fresh && place == 0) || owed; }   /* it is when the new frame is taken */
  /* `k` refreshes of the panel have gone by without the viewer painting them: the CRT's went by too */
  void skip(double n, int k) {
    bool was = fresh, due = takes();
    for (; k > 0; k--) tick(n, 0.0), was = was || fresh, due = due || (fresh && place == 0);
    fresh = was, owed = due;
  }
  void setGroup(int g) {
    g = std::max(1, g);
    if (g != group) group = g, place = 0, astray = 0;
  }
  /* where the beam is inside its group, in turns of the group */
  double at() const { return ((double)place + phase) / (double)group; }
  /* the next refresh. `off`: how far the group is from where it should be (in its turns, -0.5 to 0.5), 0 if it runs free */
  void tick(double n, double off) {
    const double inCycles = off * (double)group, whole = std::floor(inCycles + 0.5);
    /* a whole CRT refresh or more: it is the count that is wrong and not the beam, which does not move */
    astray = whole != 0.0 ? astray + 1 : 0;
    if (astray >= 12) {
      place = (int)(((long)place + (long)whole) % group);
      if (place < 0) place += group;
      astray = 0;
    }
    owed = false;
    const double nudge = std::max(-kMostNudge, std::min(kMostNudge, kGain * (inCycles - whole)));
    phase += 1.0 / std::max(1.0, n) + nudge;
    fresh = phase >= 1.0;
    if (fresh) phase -= std::floor(phase), cycle++, place = (place + 1) % group;
  }
};

/* where in the group the frames are taken, in its turns: half way between one arrival and the next, which is where they have the most room
   to dance. `late`: how long after arriving the viewer sees a frame, in refreshes (0 to 1): the arrivals fall on the compositor's refreshes
   and the taking on the viewer's, and MEASURED with the test's (90 frames on 165, where there are 1.8 refreshes per frame), a margin that
   does not count it loses up to one frame in six.
   With an even whole number of refreshes per CRT refresh (60 on a panel at 120) the lit one would always fall on the same polarity of an
   LCD and the image would stay in it: every 20 s it moves by about one refresh of the panel and back */
inline double marginFor(double n, int group, double now, double late) {
  const double refreshes = std::max(1.0, n) * (double)std::max(1, group);
  const double half = 0.5 + (late - 1.0) / refreshes;
  const double even = 2.0 * std::floor(0.5 * n + 0.5);
  if (even < 2.0 || std::fabs(n - even) > 0.02) return half;
  return half + (std::fmod(now, 40.0) < 20.0 ? -0.49 : 0.49) / refreshes;
}

/* how far the beam's group is from the video's frame, in turns: it has to start `margin` (in turns) after each frame is due */
inline double phaseOff(double t, double tooth, double period, double margin, double at) {
  if (!(period > 0.0)) return 0.0;
  const double off = (t - tooth) / period - margin - at;
  return off - std::floor(off + 0.5);
}

/* what the viewer tells the weave each refresh, with the beam by itself */
struct Drive {
  bool ready = false;      /* it is known at how many Hz the CRT goes; without it, the beam waits */
  bool aside = false;      /* it is known that it is of no use here, and the brightness can go back to the usual one */
  double hz = 0.0, n = 1.0, off = 0.0;
  int group = 1;
  bool loose = false;      /* the frames come at another pace than the beat's (it has just changed, or there is none): one is taken at every
                              CRT refresh, so that nothing holds them back */
};

/* which refresh of the panel this one is: the viewer presents one a turn, and the ones it does not come to paint go by just the same. Against
   a grid and not from turn to turn, as the turns dance by almost half a refresh without any being lost */
struct Grid {
  double at = -1.0;
  /* how many refreshes have been lost since the last turn (0 almost always) */
  int lost(double now, double hzPanel) {
    if (at < 0.0 || std::fabs(now - at) > 0.05 || !(hzPanel > 30.0)) {
      at = now;
      return 0;
    }
    const double late = (now - at) * hzPanel - 1.0;
    const int extra = late > 0.65 ? (int)std::min(7.0, std::floor(late + 0.35)) : 0;
    at += (double)(1 + extra) / hzPanel;
    at += 0.1 * (now - at);
    return extra;
  }
};

/* everything together: from the arrivals to what beats the beam. The viewer feeds `pace` and calls step() once per turn */
struct Auto {
  Pace pace;
  Beat beat;
  int mult = 1;            /* how many frames come out of each one that arrives */
  Beat wanted;
  int wantedMult = 0;
  double since = -1.0, noneSince = -1.0, knownSince = -1.0, idleSince = -1.0;
  double late = 0.5;       /* see marginFor */
  bool byHand = false;     /* without a pace for a while, over a game: at the Hz of its settings, as before it went by itself */

  static bool same(const Beat &x, const Beat &y) {
    return x.flashes == y.flashes && x.needless == y.needless && x.tooSlow == y.tooSlow && (x.hz > 0.0) == (y.hz > 0.0) &&
           std::fabs(x.hz - y.hz) <= 0.02 * std::max(1.0, y.hz);
  }
  /* a frame that arrived at `t` and the viewer sees `now` */
  void arrived(double t, double now, double hzPanel) {
    pace.frame(t);
    late += 0.03 * (std::max(0.0, std::min(1.0, (now - t) * hzPanel)) - late);
  }
  /* `frames`: how many come out of each (frame generation), 1 without it · `handHz`: the settings' own, 0 = do not fall back to it */
  Drive step(double now, double hzPanel, int frames, double handHz, double at) {
    pace.look(now, hzPanel);
    /* so many that each one already lasts about a refresh, even if at that rate the refreshes no longer let the pace be seen */
    const bool flood = !pace.known() && pace.none && pace.mean * frames > 0.85 * hzPanel;
    Beat b = beatFor(pace.fps() * frames, hzPanel);
    if (flood) b = Beat{}, b.needless = true;
    /* aside and back, with room between the two */
    if (beat.needless && b.hz > 0.0 && hzPanel / b.hz < kBackRefreshes) b = beat;
    const bool handy = handHz >= kFlickerFloor && hzPanel / handHz >= kMinRefreshes;
    if (!pace.known()) knownSince = -1.0;
    else if (knownSince < 0.0) knownSince = now;
    /* by hand until the pace has been there for a while: one that comes and goes does not turn the beam on and off */
    if (byHand && !flood && (knownSince < 0.0 || now - knownSince < 5.0)) {
      noneSince = now;
    } else if (pace.known() || flood) {
      noneSince = -1.0, byHand = false;
      if (!same(b, wanted) || frames != wantedMult) wanted = b, wantedMult = frames, since = now;
      /* nor is a pace that has stopped arriving (the buffering's spinner) a reason to move from the one there is */
      if (!same(b, beat) && pace.known() && pace.rateNow(now, 1.0) < 0.7 * pace.fps()) since = now;
      const bool first = beat.hz <= 0.0 && !beat.needless && !beat.tooSlow;
      const bool aside = beat.needless != b.needless;
      /* another CRT has to last a moment before it is put; another multiplier is someone's doing, and goes at once */
      if (first || frames != mult || now - since >= (aside ? 3.0 : 1.0) || (same(b, beat) && frames == mult)) beat = b, mult = frames;
    } else if (pace.none) {
      if (noneSince < 0.0) noneSince = now;
      if (now - noneSince >= (beat.hz > 0.0 ? 2.0 : 8.0) && handy) {
        beat = Beat{}, beat.hz = handHz, byHand = true, mult = 1;
        wanted = Beat{}, wantedMult = 0, since = -1.0;
      } else if (now - noneSince >= 2.0 && !handy) {
        beat = Beat{}, wanted = Beat{}, wantedMult = 0, since = -1.0, mult = 1;
      }
    }
    Drive d;
    d.ready = beat.hz > 0.0;
    d.aside = beat.needless || beat.tooSlow;
    /* waiting for long, with nothing in sight: the brightness goes back, without a beam there is nothing to dim for */
    if (d.ready || d.aside) idleSince = -1.0;
    else if (idleSince < 0.0) idleSince = now;
    if (!d.ready && !d.aside && now - idleSince >= 8.0 && !(handy && pace.none)) d.aside = true;
    if (!d.ready) return d;
    d.hz = beat.hz, d.n = hzPanel / beat.hz, d.group = byHand ? 1 : mult * beat.flashes;
    /* what arrives now against what the beat expects: a 24 that becomes a 60 is not held at 24 until it is sure of it */
    const double expected = beat.hz / (double)std::max(1, d.group), coming = pace.rateNow(now, 0.5);
    d.loose = byHand || !pace.known() || (coming > 1.45 * expected && coming - expected > 8.0);
    /* without the frames' phase nothing moves the lit refresh: the slip of haz.h, against the LCD's retention */
    if (const double even = 2.0 * std::floor(0.5 * d.n + 0.5); d.loose && even >= 2.0 && std::fabs(d.n - even) < 1e-3) d.n = even + 0.001;
    if (!d.loose) d.off = phaseOff(now, pace.tooth, pace.period, marginFor(d.n, d.group, now, late), at);
    return d;
  }
};

}  // namespace haz
