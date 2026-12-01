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
#include <cstdlib>
#include <vector>

namespace haz {

/* the arrivals of the video's frames: the pace (frames per second) and where each one falls, whatever they dance (the compositor only
   sends them on its own refreshes) and with extra ones among them (the mouse, the player's bar): MEASURED in the log, a video of 60
   brings from 62 to 65 a second. The pace is the one whose comb gathers the arrivals of the last seconds best (their resultant, 0 to
   1): against it the extra ones only add noise, while counting them, or fitting a comb from the mean, moves it */
struct Pace {
  double period = 0.0;      /* seconds between frames, 0 = not known */
  double tooth = -1.0;      /* when the last one was due */
  long long teeth = 0;      /* how many have been due: which frame of the video that one is */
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
    const double counted = byCount(hzPanel);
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
    if (!stays && best < enough(bestF, hzPanel)) {
      if (stillCounts(hzPanel)) bestF = 1.0 / period, stays = true;
      else if (counted > 0.0) bestF = counted, stays = known() && std::fabs(counted * period - 1.0) < 0.02;
    }
    gathered = best;
    const bool present = known() && std::fabs(bestF * period - 1.0) < 0.02;
    if (!stays && bestF != counted && best < enough(bestF, hzPanel, present)) {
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
    if (wantedLooks < (known() ? 3 : (best >= 0.5 || bestF == counted) && std::fabs(mean - bestF) < 0.15 * bestF ? 1 : 2)) return;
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
    teeth++;
  }
  void frame(double t) {
    if (base < 0.0 || n == 0) base = t;
    if (n >= kKeep) drop(t);
    if (n < kKeep) at[n++] = (float)(t - base);
    last = t;
    if (!(period > 0.0) || tooth < 0.0) return;
    const double m = std::floor((t - tooth) / period + 0.5);
    if (m > 0.0) teeth += (long long)m;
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
  /* (v1.71) with two refreshes per frame (60 on a panel at 120), a frame that falls on the next refresh falls half a turn away, and those that
     dance between one and the other gather nothing: how many arrive says it, if they come one, two or three refreshes apart and keep a clock's
     count (a game that averages half the panel does not). 0 = no */
  double byCount(double hzPanel) const {
    if (n < 100 || mean < 40.0 || std::fabs(hzPanel / mean - 2.0) > 0.015) return 0.0;
    int apart = 0, kept = 0;
    for (int i = 1; i < n; i++) {
      const double r = (double)(at[i] - at[i - 1]) * hzPanel;
      apart += r > 0.4 && r < 3.6;
    }
    for (int i = 48; i < n; i++) kept += std::fabs((double)(at[i] - at[i - 48]) * hzPanel - 96.0) < 1.5;
    return apart >= (n - 1) * 97 / 100 && kept >= (n - 48) * 9 / 10 ? mean : 0.0;
  }
  /* and the pace there was, while about as many arrive: some repaints, or some lost */
  bool stillCounts(double hzPanel) const {
    if (!known() || n < 100 || std::fabs(hzPanel * period - 2.0) > 0.009 || mean * period < 0.95 || mean * period > 1.15) return false;
    int near = 0;
    for (int i = 1; i < n; i++) near += (double)(at[i] - at[i - 1]) * hzPanel < 4.6;
    return near >= (n - 1) * 95 / 100;
  }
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
  int uneven = 0;          /* (v1.71) so many refreshes of the panel per CRT refresh, whatever the frames: each one is lit `flashes` times or one more */
  bool made = false;       /* (v1.78) with `uneven`: a frame is generated for each CRT refresh, at its moment (madeTimes) */
  double frames = 0.0;     /* the ones it is for */
};
constexpr double kFlickerFloor = 58.0;   /* below it whole-screen flicker is seen: each frame is lit again, as a cinema's shutter does */
/* with fewer refreshes per CRT refresh there is next to nothing to darken, and its beating with the panel's is seen: at 150 on 165 the trail
   goes down 9 % for a 15 Hz shimmer (worked out with the shader's arithmetic) */
constexpr double kMinRefreshes = 1.3, kBackRefreshes = 1.325;
/* (v1.71) with a whole number of refreshes per CRT refresh nothing beats. With any other the light of each CRT refresh falls now on so many
   refreshes of the panel and now on one fewer, and that is seen as a tremor, the more the darker the pixel. WORKED OUT with the shader's
   arithmetic (a dark grey, gain 0.5): 60 on 165, 15 % at 15 Hz and 58 % at 45; 72 on 165 (a film), 23 % at 21 Hz; 96 on 165, 24 % at 27 Hz,
   when around 15 to 25 Hz from 1 % on is seen. With 2 or 3 whole refreshes, nothing under the CRT's own rate */
constexpr double kWholeTolerance = 0.0045;   /* 60 on 119.88 is a whole one: it slips a refresh every 8 s, a thousandth */
inline bool isWhole(double n, int least) {
  const double m = std::floor(n + 0.5);
  return m >= (double)least && std::fabs(n - m) <= kWholeTolerance * m;
}
/* how many times each frame is lit for its CRT refreshes to last a whole number of the panel's (two or more); 0 = it cannot be */
inline int wholeFlashes(double frames, double hzPanel) {
  if (!(frames > 9.0)) return 0;
  for (int k = 1; frames * k * 2.0 <= 1.01 * hzPanel; k++)
    if (frames * k >= kFlickerFloor && isWhole(hzPanel / (frames * k), 2)) return k;
  return 0;
}
/* the panel's refreshes per CRT refresh when it is the panel who sets the pace: over 70 Hz it is not seen to flicker, and the more refreshes
   the less trail. 0 = the panel has not enough of them */
inline int ownRefreshes(double hzPanel) {
  int best = hzPanel / 2.0 >= kFlickerFloor ? 2 : 0;
  for (int m = 3; hzPanel / m >= 70.0; m++) best = m;
  return best;
}
/* (v1.78) with frame generation, the frames can be made to measure: the CRT at half the panel's Hz, where nothing trembles, and one generated
   for each of its refreshes, at its own moment between two of the video's. Rodolfo, with a film by 2 on 165: «el modo auto del crt parpadea,
   solo lo veo bien cuando lo muevo a 165» (where the beam does nothing). WORKED OUT with the shader's arithmetic at his gain of 1: 96.25 on
   165, 25 % at 27.5 Hz in a 40 % grey and up to 29 %; 82.5, nothing. So many at most of each one that arrives: 82.5 from 24 are 3.44 */
constexpr int kMostMade = 4;
/* and the refreshes each one that arrives has to last, over those of a CRT refresh: only the newest is kept, so each one has to be taken after
   it has come, whatever its arrival and the viewer's turn dance, and before the next one does (films and 30 on 165; not 60) */
constexpr double kMadeRoom = 2.2;
constexpr double kUnevenFlashes = 2.6;   /* fewer times each frame, and one more or less is a stumble: a film at 82.5 is lit 3.4 times */
/* `generated`: of each frame that arrives more than one comes out, and each one is lit the same number of times · `least`: kUnevenFlashes, with
   some room for the beat there is not to come and go · `arriving`: (v1.78) the frames that come, when the others can be generated at any
   moment between two of them (0 = they cannot) */
inline Beat beatFor(double frames, double hzPanel, bool generated = false, double least = kUnevenFlashes, double arriving = 0.0) {
  Beat b;
  if (!(frames > 9.0) || !(hzPanel > 30.0)) return b;
  b.frames = frames;
  if (const int k = wholeFlashes(frames, hzPanel); k > 0) {
    b.flashes = k, b.hz = frames * k;
    return b;
  }
  if (const int m = ownRefreshes(hzPanel); m > 0 && generated && arriving > 9.0 && hzPanel / frames >= kMinRefreshes) {   /* (v1.78) */
    const double crt = hzPanel / m, each = crt / arriving;
    if (each > 1.02 && each <= (double)kMostMade && hzPanel / arriving >= (double)m + kMadeRoom) {
      b.uneven = m, b.hz = crt, b.made = true;
      return b;
    }
  }
  /* (v1.71) a film on a panel at 165: no number of flashes is whole. The CRT at half the panel's and each frame lit three times or four: it
     lasts six refreshes or eight (36 or 48 ms), when without the beam it lasts six or seven; a television of 60 Hz gives it 33 and 50 ms */
  if (const int m = ownRefreshes(hzPanel); m > 0 && !generated && frames < kFlickerFloor) {
    if (hzPanel / m >= least * frames) {
      b.uneven = m, b.hz = hzPanel / m, b.flashes = (int)std::floor(b.hz / frames);
      return b;
    }
    /* each frame lasts a whole number of refreshes, and odd (24 on 119.88, five: «Movie Mode · 120 Hz»): no beam goes with them without
       trembling at the film's own rate or undoing them */
    if (isWhole(hzPanel / frames, 2)) {
      b.flashes = 1, b.tooSlow = true;
      return b;
    }
  }
  while (frames * b.flashes < kFlickerFloor) b.flashes++;
  while (b.flashes > 1 && hzPanel / (frames * b.flashes) < kMinRefreshes) b.flashes--;
  b.hz = frames * b.flashes;
  if (hzPanel / b.hz < kMinRefreshes) b.hz = 0.0, b.flashes = 1, b.needless = true;
  if (b.hz < kFlickerFloor && !b.needless) b.hz = 0.0, b.flashes = 1, b.tooSlow = true;   /* 30 on a panel at 60 */
  return b;
}

/* (v1.71) the rate of the monitor that goes with those frames. Rodolfo, to «¿sigo con que el haz cambie los Hz del monitor?»: «Sigue con
   los Hz». A video of 60 on the G90XF: 119.88, two whole refreshes per frame, instead of 2.75 */
struct Mode {
  int index = -1;
  double hz = 0.0;
};
constexpr double kLeastPanel = 100.0;   /* below it there are no two refreshes for a CRT that does not flicker */
/* of the monitor's modes (all of the size of the present one), the one with a whole number of refreshes per CRT refresh, the fastest if there
   are several; if there is none, the one that gives each frame exactly one refresh (60 by 2 at 119.88: nothing is left to remove and no
   frame lasts more than another). index -1 = none, the monitor stays as it was */
inline Mode modeFor(const std::vector<Mode> &modes, double frames) {
  Mode best;
  bool bestTwo = false;
  for (const Mode &m : modes) {
    if (m.hz < kLeastPanel) continue;
    const bool two = wholeFlashes(frames, m.hz) > 0, one = frames >= kFlickerFloor && isWhole(m.hz / frames, 1) && m.hz / frames < 1.5;
    if (!two && !one) continue;
    if (best.index < 0 || (two && !bestTwo) || (two == bestTwo && m.hz > best.hz)) best = m, bestTwo = two;
  }
  return best;
}
/* when it is asked for: the monitor goes black for a moment, so only for a pace that stays, and not one after another */
struct RateKeeper {
  static constexpr double kSure = 4.0, kOff = 4.0, kGap = 12.0, kLongestGap = 300.0;
  int wish = -2;               /* the index that has been wanted since `since` (-1 = its own, the one it had) */
  double since = -1.0, changedAt = -1.0, offSince = -1.0, gap = kGap;

  /* `on`: the beam goes by itself over a video and is allowed to · `frames`: the ones that come out, arriving at their pace (0 = not known now) ·
     `own`: the mode the monitor had, `present`: the one it has. Returns the one to put, -1 = nothing to do */
  int step(double now, bool on, double frames, const std::vector<Mode> &modes, int own, int present) {
    if (!on) {
      wish = -2;
      if (offSince < 0.0) offSince = now;
      if (own < 0 || present == own || now - offSince < kOff) return -1;
      if (changedAt >= offSince && now - changedAt < gap) return -1;   /* it did not take it: less and less often */
      return put(now, own);
    }
    offSince = -1.0;
    if (!(frames > 9.0)) {   /* paused, or its pace is being looked for: as it is */
      since = now;
      return -1;
    }
    const int want = modeFor(modes, frames).index;
    if (want != wish) wish = want, since = now;
    const int target = want >= 0 ? want : own;
    if (target < 0 || target == present || now - since < kSure) return -1;
    if (changedAt >= 0.0 && now - changedAt < gap) return -1;
    return put(now, target);
  }

 private:
  int put(double now, int index) {
    gap = changedAt >= 0.0 && now - changedAt < 90.0 ? std::min(kLongestGap, 2.0 * gap) : kGap;   /* videos one after another: less and less */
    changedAt = now, since = now;
    return index;
  }
};

/* the beam itself, refresh by refresh: the phase goes from 0 (top) to 1. `n` refreshes per CRT refresh, and a nudge each refresh
   towards where the frames put it. (v1.71) The nudge is known before painting (plan) and the shader paints just that stretch, so the light
   is the same however much it is nudged: with the stretch of 1/n, as before, each nudge put as much light more or less.
   The CRT refreshes go in groups: one for each frame of the video, as many as its frames that come out (generated or lit again). The
   new frame is taken only when a group starts, so the dance it has to bear is that of the video's frame, not that of the CRT's */
struct Beam {
  double phase = 0.0;
  uint64_t cycle = 0;
  int group = 1, place = 0;      /* CRT refreshes per group, and which one of them this is */
  bool fresh = true;             /* this refresh starts a CRT refresh */
  int astray = 0;                /* how many refreshes in a row the frames have said the group starts elsewhere */
  bool owed = false;             /* among the refreshes the viewer has lost there was one to take the frame on: it is taken on this one */
  bool counted = false;          /* (v1.71) the panel sets the CRT's pace: the frame is taken on the first CRT refresh of each frame that is due */
  long long shown = 0;
  bool due = false;
  double slide = 0.0;            /* (v1.71) turns left to move, at the fastest nudge (Drive::side) */
  int side = 0;
  int turn = 0, takeOn = -1;     /* (v1.71) with two refreshes per frame, which of the two this one is and on which the frame is taken; -1 = it is not so */
  double step = 0.0;             /* what this refresh advances: 1/step are the shader's refreshes per CRT refresh */
  static constexpr double kMostNudge = 0.006, kGain = 0.03;

  bool takes() const { return counted ? due : takeOn >= 0 ? turn == takeOn || owed : (fresh && place == 0) || owed; }   /* it is when the new frame is taken */
  /* which frame of the video is due now; asked on every turn, presented or not */
  void follow(bool byCount, long long frame) {
    counted = byCount;
    if (!byCount) due = false;
    else if (fresh && frame != shown) due = true, shown = frame;
  }
  /* `k` refreshes of the panel have gone by without the viewer painting them: the CRT's went by too */
  void skip(double n, int k) {
    bool was = fresh, owing = takes();
    for (; k > 0; k--) plan(n, 0.0), tick(), was = was || fresh, owing = owing || takes();
    fresh = was, owed = owing;
  }
  void setGroup(int g) {
    g = std::max(1, g);
    if (g != group) group = g, place = 0, astray = 0;
  }
  /* where the beam is inside its group, in turns of the group */
  double at() const { return ((double)place + phase) / (double)group; }
  /* before painting. `off`: how far the group is from where it should be (in its turns, -0.5 to 0.5), 0 if it runs free */
  void plan(double n, double off) {
    const double inCycles = off * (double)group;
    /* half a CRT refresh, which is what a change of side asks for, is slid and not counted */
    wrong = std::fabs(inCycles) < 0.65 ? 0.0 : std::floor(inCycles + 0.5);
    moved = slide > 0.0 ? std::min(kMostNudge, slide) : 0.0;
    step = 1.0 / std::max(1.0, n) + (slide > 0.0 ? moved : std::max(-kMostNudge, std::min(kMostNudge, kGain * (inCycles - wrong))));
  }
  /* on two refreshes per CRT refresh, the one a CRT refresh starts on (1 or -1, 0 = it is not looked at) and, apart, the one the frame is taken
     on: over two refreshes each row is lit once, wherever the beam is when the frame comes */
  void onSide(int s, int take) {
    if (s != 0 && side != 0 && s != side) slide += 0.5;
    if (s == 0) slide = 0.0;
    side = s, takeOn = take;
  }
  double refreshes() const { return step > 0.0 ? 1.0 / step : 1.0; }
  /* painted: the next refresh */
  void tick() {
    /* a whole CRT refresh or more: it is the count that is wrong and not the beam, which does not move */
    astray = wrong != 0.0 ? astray + 1 : 0;
    if (astray >= 12) {
      place = (int)(((long)place + (long)wrong) % group);
      if (place < 0) place += group;
      astray = 0;
    }
    owed = due = false;
    slide = std::max(0.0, slide - moved), moved = 0.0;
    turn ^= 1;
    phase += step;
    fresh = phase >= 1.0;
    if (fresh) phase -= std::floor(phase), cycle++, place = (place + 1) % group;
  }

 private:
  double moved = 0.0;
  double wrong = 0.0;            /* how many whole CRT refreshes the frames say the group is off by */
};

/* where in the group the frames are taken, in its turns: half way between one arrival and the next, which is where they have the most room
   to dance. `late`: how long after arriving the viewer sees a frame, in refreshes (0 to 1): the arrivals fall on the compositor's refreshes
   and the taking on the viewer's, and MEASURED with the test's (90 frames on 165, where there are 1.8 refreshes per frame), a margin that
   does not count it loses up to one frame in six.
   With an even whole number of refreshes per CRT refresh (30 on a panel at 120) it is taken on one of two sides (`side`, 1 or -1), a refresh
   of the panel apart, which change every 20 s (Auto::step): the lit one would always fall on the same polarity of an LCD and the image would
   stay in it */
inline double marginFor(double n, int group, int side, double late) {
  const double refreshes = std::max(1.0, n) * (double)std::max(1, group);
  const double half = 0.5 + (late - 1.0) / refreshes;
  const double even = 2.0 * std::floor(0.5 * n + 0.5);
  if (even < 2.0 || std::fabs(n - even) > 0.02) return half;
  return half + 0.49 * (double)side / refreshes;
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
  int side = 0, takeOn = -1;   /* (v1.71) two refreshes of the panel per frame: the panel sets the pace (Beam::onSide) */
  bool counted = false;    /* (v1.71) the frames are taken by count (Beam::follow), and not by the group's place */
  long long frame = 0;
  bool made = false;       /* (v1.78) a frame generated for each CRT refresh (madeTimes) */
  double into = 0.0;       /* how far into its frame this refresh is (0 to 1) */
  double each = 1.0;       /* and how much of it a CRT refresh lasts */
  bool loose = false;      /* the frames come at another pace than the beat's (it has just changed, or there is none): one is taken at every
                              CRT refresh, so that nothing holds them back */
};

/* (v1.78) the moments to generate, between the frame before (0) and the one just taken (1): that of each CRT refresh until the next one is
   taken. They go on evenly from one batch to the next, as they come out of one clock: the last of this one and the first of the next are
   `each` apart */
inline std::vector<float> madeTimes(double into, double each) {
  std::vector<float> at;
  for (double u = std::max(0.0, into); u < 0.998 && (int)at.size() < kMostMade && each > 0.05; u += each) at.push_back((float)std::max(0.004, u));
  return at;
}

/* which of those goes on this CRT refresh, `into` its frame, when the batch was asked for at `from`: by where it is and not by counting, as the
   refreshes the viewer loses go by just the same */
inline size_t madePlace(double into, double from, double each) {
  return each > 0.05 ? (size_t)std::max(0.0, std::floor((into - from) / each + 0.5)) : 0;
}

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

/* (v1.71) with two refreshes per frame (60 on 119.88), on which of the two the frame is taken. Only one of them gets every frame while their
   arrivals dance between one refresh and the next, which with the clocks a thousandth apart is for a moment every 8 s. The good one is known
   beforehand: if they come earlier and earlier, the one they reach just in time, and if later and later, the one where they wait a refresh */
struct Taking {
  int on = 0;                  /* Beam::turn */
  double at = -1.0, last = -1.0;   /* when it last changed, and when one was last taken */
  int since = 0;               /* how many frames have arrived since the last one taken */
  double seen = -1.0;          /* when the newest was seen */
  int waits = -1, drift = 0;   /* how many refreshes the last one waited, and where that goes: 1 earlier and earlier, -1 later and later */
  int stays = -1;              /* and the one that has lasted: a stray one now and then is not going anywhere */
  double sameSince = -1.0, driftAt = -1.0, slipAt = -1.0;
  int slips = 0;
  long takes = 0, empty = -100, full = -100;

  void arrived(double now) { since++, seen = now; }
  void change(double now) { on ^= 1, at = now, slips = 0, sameSince = now, stays = waits = -1; }
  /* a frame is being taken · `two`: there are two refreshes per frame. False if there was nothing to take and it was not its turn: the refresh
     after a change of side */
  bool taken(double now, double hzPanel, bool two) {
    const bool again = two && since == 0 && last >= 0.0 && (now - last) * hzPanel < 1.5;
    if (again) return false;
    last = now;
    takes++;
    if (since == 0) empty = takes;
    if (since >= 2) full = takes;
    /* none and then two, or two and then none: taken on the wrong side of its arrival. Two on their own are repaints, and none on its own a
       frame that did not come */
    if (since != 1 && std::labs(empty - full) <= 3) {
      slips = slipAt >= 0.0 && now - slipAt < 1.5 ? slips + 1 : 1;
      if (two && slips >= 2) drift = full < empty ? 1 : -1, driftAt = now;   /* two and then none: they come too early */
      slipAt = now, empty = full = -100;
      if (two && slips >= 2 && now - at > 0.4) change(now);
    }
    if (since == 1 && two) {
      const int w = (int)std::floor((now - seen) * hzPanel + 0.5);
      if (w != waits) {
        waits = w, sameSince = now;
      } else if (now - sameSince > 0.7 && now - at > 1.5) {
        if (stays >= 0 && w != stays) drift = w > stays ? 1 : -1, driftAt = now;
        stays = w;
        if (drift != 0 && w != (drift > 0 ? 0 : 1)) change(now);
      }
    } else {
      sameSince = now;
    }
    if (drift != 0 && now - driftAt > 40.0) drift = 0;
    since = 0;
    return true;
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
  double panel = 0.0;      /* (v1.71) the panel's Hz the beat is for */
  Taking taking;           /* (v1.71) */
  bool make = false;       /* (v1.78) whoever generates the frames can do it at any moment between two of them */
  double evenAt = -1.0;    /* (v1.78) the turns' clock without their dance, against the panel's refreshes: a millisecond of it is a fortieth of a
                              film's frame, which would be seen as unevenness in what is generated */
  double evenClock(double now, double hzPanel) {
    const double k = evenAt < 0.0 || !(hzPanel > 30.0) ? 0.0 : std::floor((now - evenAt) * hzPanel + 0.5);
    const double due = evenAt + k / std::max(30.0, hzPanel);
    evenAt = evenAt < 0.0 || k < 0.0 || k > 8.0 ? now : due + 0.04 * (now - due);
    return evenAt;
  }
  /* the refresh that is lit: it changes every 20 s, or it would always fall on the same polarity of an LCD and the image would stay in it */
  int side = -1;
  double sideAt = -1.0;
  int sideNow(double now) {
    if (sideAt < 0.0 || now < sideAt) sideAt = now;
    if (now - sideAt >= 20.0) side = -side, sideAt = now;
    return side;
  }

  static bool same(const Beat &x, const Beat &y) {
    return x.flashes == y.flashes && x.needless == y.needless && x.tooSlow == y.tooSlow && (x.hz > 0.0) == (y.hz > 0.0) &&
           x.uneven == y.uneven && x.made == y.made && std::fabs(x.hz - y.hz) <= 0.02 * std::max(1.0, y.hz) && std::fabs(x.frames - y.frames) <= 0.02 * std::max(1.0, y.frames);
  }
  /* the viewer takes a frame now (once per group) */
  bool taken(double now, const Drive &d) { return taking.taken(now, panel, d.takeOn >= 0); }
  /* the frames that come out, at their pace and arriving now: 0 if it is not known (paused, buffering, just starting, a game's) */
  double steady(double now, int frames) const {
    return pace.known() && !byHand && pace.rateNow(now, 1.0) >= 0.7 * pace.fps() ? pace.fps() * frames : 0.0;
  }
  /* a frame that arrived at `t` and the viewer sees `now` */
  void arrived(double t, double now, double hzPanel) {
    pace.frame(t);
    taking.arrived(now);
    late += 0.03 * (std::max(0.0, std::min(1.0, (now - t) * hzPanel)) - late);
  }
  /* `frames`: how many come out of each (frame generation), 1 without it · `handHz`: the settings' own, 0 = do not fall back to it */
  Drive step(double now, double hzPanel, int frames, double handHz, double at) {
    pace.look(now, hzPanel);
    const double even = evenClock(now, hzPanel);
    /* the monitor has changed its Hz: what was chosen for the others is of no use, not even for a moment */
    const bool moved = panel > 0.0 && std::fabs(hzPanel - panel) > 0.01 * panel;
    panel = hzPanel;
    /* so many that each one already lasts about a refresh, even if at that rate the refreshes no longer let the pace be seen */
    const bool flood = !pace.known() && pace.none && pace.mean * frames > 0.85 * hzPanel;
    Beat b = beatFor(pace.fps() * frames, hzPanel, frames > 1, kUnevenFlashes + (beat.uneven ? -0.1 : 0.1), make ? pace.fps() : 0.0);
    if (flood) b = Beat{}, b.needless = true;
    /* aside and back, with room between the two */
    if (beat.needless && !moved && b.hz > 0.0 && hzPanel / (b.made ? b.frames : b.hz) < kBackRefreshes) b = beat;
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
      if (first || moved || frames != mult || now - since >= (aside ? 3.0 : 1.0) || (same(b, beat) && frames == mult)) beat = b, mult = frames;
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
    d.hz = beat.hz, d.n = hzPanel / beat.hz, d.group = byHand || beat.uneven ? 1 : mult * beat.flashes;
    /* what arrives now against what the beat expects: a 24 that becomes a 60 is not held at 24 until it is sure of it */
    const double expected = beat.made ? beat.frames / (double)std::max(1, mult) : beat.uneven ? beat.frames : beat.hz / (double)std::max(1, d.group), coming = pace.rateNow(now, 0.5);
    /* (v1.78) made to measure, the extra ones harm nothing (the newest is taken, and it is the same picture), and letting go of it is seen: over
       a film of 24 the log has up to 38 a second, with the mouse and the panel */
    d.loose = byHand || !pace.known() || (coming > (beat.made ? 2.2 : 1.45) * expected && coming - expected > (beat.made ? 24.0 : 8.0));
    /* without the frames' phase nothing moves the lit refresh: the slip of haz.h, against the LCD's retention */
    if (const double even = 2.0 * std::floor(0.5 * d.n + 0.5); (d.loose || beat.uneven) && even >= 2.0 && std::fabs(d.n - even) < 1e-3) d.n = even + 0.001;
    if (!d.loose && beat.uneven) {
      /* by count: a frame can be taken from its moment until a CRT refresh later, and that stretch is the one half way between one arrival
         and the next */
      const double perFrame = hzPanel * pace.period;
      d.counted = true;
      const double turns = ((beat.made ? even : now) - pace.tooth) / pace.period - (0.5 + (late - 1.0 - 0.5 * d.n) / perFrame);
      d.frame = pace.teeth + (long long)std::floor(turns);
      if (beat.made) d.made = true, d.into = turns - std::floor(turns), d.each = d.n / perFrame;   /* (v1.78) */
    } else if (!d.loose && d.group == 1 && isWhole(d.n, 2) && d.n < 2.5) {
      /* two refreshes per frame: nothing to lock to, as the arrivals only fall on one or on the other. The CRT goes with the panel, half way
         between two of its refreshes, and takes what there is each time */
      const double to = at < 0.5 ? 0.25 : 0.75;
      d.n = 2.0, d.hz = hzPanel / 2.0, d.side = sideNow(now), d.takeOn = taking.on, d.off = to - at;
    } else if (!d.loose) {
      d.off = phaseOff(now, pace.tooth, pace.period, marginFor(d.n, d.group, sideNow(now), late), at);
    }
    return d;
  }
};

}  // namespace haz
