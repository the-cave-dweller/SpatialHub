/* prueba_haz_clock.cpp — ShaderBeam's own clock (src/haz_clock.h), alone and in the viewer's order (the arrivals, the beat, taking the
   frame, presenting, the next refresh): with the frames of a video arriving as a capture brings them (on the compositor's refreshes, with
   jumps, some lost, some extra), that every frame is shown the same number of times, that the light does not change, which CRT it chooses,
   and that nothing holds back a source whose pace changes or that has none.

     g++ -std=c++17 -O2 -Isrc tools/prueba_haz_clock.cpp -o /tmp/prueba_haz_clock && /tmp/prueba_haz_clock */
#include "haz_clock.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <functional>
#include <random>
#include <vector>

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

struct Arrival { double t; int id; };
struct Out {
  std::vector<int> times;          /* how many CRT refreshes each frame was lit */
  std::vector<double> takenAt;     /* when each new one was taken */
  double hz = 0.0, lightMin = 9.0, lightMax = 0.0;
  int changes = 0;                 /* how many times the CRT changed or went out and in */
  bool ready = false, needless = false;
  double firstReady = -1.0;
  double parity = 0.0;             /* how much more light the even refreshes give than the odd ones, in the worst row (0 to 1) */
  double onShare = 0.0;            /* how much of the time (after `settle`) the beam goes */
};
/* what the viewer suffers: one refresh in `lostOneIn` is not painted, and its turns dance by this much of a refresh */
struct Trouble { double lostOneIn = 0.0, dance = 0.0; };

/* the viewer on a panel at hzPanel: `phase` is how far (in refreshes) its turns are behind the compositor's, which is when the arrivals land */
static Out viewer(const std::vector<Arrival> &arrivals, double total, double hzPanel, int mult, double phase, double settle, double handHz = 0.0, Trouble tr = {}) {
  haz::Auto a;
  haz::Beam beam;
  Out o;
  int last = 0;
  for (const Arrival &x : arrivals) last = std::max(last, x.id);
  o.times.assign((size_t)last + 2, 0);
  const double dt = 1.0 / hzPanel;
  size_t next = 0;
  int newest = 0, taken = 0;
  double unit = 0.0, hzBefore = 0.0;
  long cycles = 0, on = 0, turns = 0;
  haz::Grid grid;
  std::mt19937 rng(77);
  std::uniform_real_distribution<double> u(0.0, 1.0);
  std::vector<double> rows[2] = {std::vector<double>(21, 0.0), std::vector<double>(21, 0.0)};
  bool presented = false;
  for (long k = 0; (double)k * dt < total; k++) {
    if (tr.lostOneIn > 0.0 && u(rng) < 1.0 / tr.lostOneIn) continue;
    const double t = ((double)k + phase + tr.dance * (2.0 * u(rng) - 1.0)) * dt;
    while (next < arrivals.size() && arrivals[next].t <= t) newest = std::max(newest, arrivals[next].id), a.arrived(arrivals[next].t, t, hzPanel), next++;
    const haz::Drive d = a.step(t, hzPanel, mult, handHz, beam.at());
    if (d.ready) {
      beam.setGroup(d.group);
      if (const int lost = presented ? grid.lost(t, hzPanel) : 0; lost > 0) beam.skip(d.n, lost);
      presented = true;
    } else {
      grid.at = -1.0, presented = false;
    }
    if (t > settle) turns++, on += d.ready;
    if (d.ready && o.firstReady < 0.0) o.firstReady = t;
    const double hzNow = d.ready ? d.hz : 0.0;
    if (t > settle && (hzNow > 0.0) != (hzBefore > 0.0)) o.changes++;
    else if (t > settle && hzNow > 0.0 && std::fabs(hzNow - hzBefore) > 0.02 * hzNow) o.changes++;
    hzBefore = hzNow;
    const bool take = !d.ready || (d.loose ? beam.fresh : beam.takes());
    if (take && newest != taken) taken = newest, o.takenAt.push_back(t);
    /* what is lit on this refresh */
    if (d.ready && beam.fresh && t > settle) o.times[(size_t)taken]++;
    if (d.ready && t > settle)
      for (int row = 0; row < 21; row++) {   /* a mid grey at half gain, as the shader does it */
        const double L = 0.2176 * d.n * 0.5, tube = (row + 0.5) / 21.0 * d.n, a0 = beam.phase * d.n, b0 = a0 + 1.0;
        for (int j = -1; j <= 1; j++) rows[k & 1][(size_t)row] += std::max(0.0, std::min(tube + j * d.n + L, b0) - std::max(tube + j * d.n, a0));
      }
    o.ready = d.ready, o.needless = a.beat.needless, o.hz = hzNow;
    if (d.ready) {
      unit += 1.0;
      const uint64_t c = beam.cycle;
      beam.tick(d.n, d.off);
      if (beam.cycle != c) {
        if (t > settle && ++cycles > 2) o.lightMin = std::min(o.lightMin, unit / d.n), o.lightMax = std::max(o.lightMax, unit / d.n);
        unit = 0.0;
      }
    }
  }
  for (int row = 0; row < 21; row++) {
    const double e = rows[0][(size_t)row], w = rows[1][(size_t)row];
    if (e + w > 0.0) o.parity = std::max(o.parity, std::fabs(e - w) / (e + w));
  }
  o.onShare = turns > 0 ? (double)on / (double)turns : 0.0;
  return o;
}

static std::vector<Arrival> video(double fps, double from, double to, double dance, double lost, double extra, unsigned seed, double hzPanel, int firstId = 1) {
  std::mt19937 rng(seed);
  std::uniform_real_distribution<double> u(0.0, 1.0);
  std::vector<Arrival> v;
  int id = firstId;
  for (double t = from; t < to; t += 1.0 / fps, id++) {
    if (u(rng) >= lost) v.push_back({t + (2.0 * u(rng) - 1.0) * dance, id});
    if (u(rng) < extra) v.push_back({t + u(rng) / fps, id});   /* the same picture again */
  }
  std::sort(v.begin(), v.end(), [](const Arrival &a, const Arrival &b) { return a.t < b.t; });
  for (Arrival &a : v) a.t = std::ceil(a.t * hzPanel) / hzPanel;   /* as the compositor sends them: on its refreshes */
  return v;
}
static double perSecond(const Out &o, double a, double b) {
  int n = 0;
  for (double t : o.takenAt) n += t >= a && t < b;
  return (double)n / (b - a);
}

int main() {
  using namespace haz;
  char t[240];
  /* which CRT for each video */
  struct { double f, panel, hz; int flashes; bool needless, slow; } want[] = {
      {23.976, 165, 71.928, 3, false, false}, {24, 165, 72, 3, false, false}, {25, 165, 75, 3, false, false}, {30, 165, 60, 2, false, false}, {47.952, 165, 95.904, 2, false, false},
      {48, 165, 96, 2, false, false}, {50, 165, 100, 2, false, false}, {59.94, 165, 59.94, 1, false, false}, {60, 165, 60, 1, false, false}, {72, 165, 72, 1, false, false},
      {96, 165, 96, 1, false, false}, {120, 165, 120, 1, false, false}, {144, 165, 0, 1, true, false}, {165, 165, 0, 1, true, false}, {180, 165, 0, 1, true, false},
      {240, 165, 0, 1, true, false}, {60, 75, 0, 1, true, false}, {24, 75, 0, 1, false, true}, {75, 75, 0, 1, true, false}, {60, 60, 0, 1, true, false}, {30, 60, 0, 1, false, true},
      {25, 75, 0, 1, false, true}, {24, 60, 0, 1, false, true}, {60, 100, 60, 1, false, false}, {60, 144, 60, 1, false, false}, {24, 120, 72, 3, false, false}};
  for (const auto &w : want) {
    const Beat b = beatFor(w.f, w.panel);
    std::snprintf(t, sizeof t, "%.3f frames on a panel at %.0f: CRT at %.2f Hz, each one lit %d time(s)%s%s", w.f, w.panel, b.hz, b.flashes, b.needless ? " (nothing to remove)" : "",
                  b.tooSlow ? " (not without flicker)" : "");
    check(std::fabs(b.hz - w.hz) < 0.01 && b.flashes == w.flashes && b.needless == w.needless && b.tooSlow == w.slow, t);
  }
  /* every frame lit the same number of times, wherever the viewer's turns fall among the compositor's */
  struct { double fps; int mult; double dance, lost, extra, most; } v[] = {
      {60, 1, 0.001, 0.0, 0.0, 0.01},     {59.94, 1, 0.002, 0.0, 0.0, 0.01}, {60, 1, 0.003, 0.0, 0.05, 0.02}, {60, 2, 0.002, 0.0, 0.0, 0.01}, {23.976, 1, 0.006, 0.0, 0.0, 0.0},
      {24, 2, 0.004, 0.0, 0.0, 0.0},      {24, 4, 0.004, 0.0, 0.0, 0.0},     {30, 1, 0.006, 0.0, 0.02, 0.0},  {30, 4, 0.003, 0.0, 0.0, 0.0},  {50, 1, 0.004, 0.0, 0.0, 0.01},
      {25, 3, 0.004, 0.0, 0.02, 0.0},     {60, 1, 0.002, 0.01, 0.02, 0.03},  {29.97, 2, 0.005, 0.0, 0.0, 0.0}, {60, 1, 0.001, 0.0, 0.08, 0.01}, {72, 1, 0.001, 0.0, 0.0, 0.01},
      {90, 1, 0.0005, 0.0, 0.0, 0.08},    {96, 1, 0.0005, 0.0, 0.0, 0.10},   {80, 1, 0.0005, 0.0, 0.0, 0.05}};
  for (const auto &c : v) {
    double worst = 0.0;
    bool locked = true;
    int changes = 0;
    for (unsigned s = 1; s <= 3; s++)
      for (double phase : {0.02, 0.2, 0.4, 0.6, 0.8, 0.98}) {
        const auto arr = video(c.fps, 0.123, 40.0, c.dance, c.lost, c.extra, s, 165.0);
        const Out o = viewer(arr, 39.0, 165.0, c.mult, phase, 12.0);
        const Beat b = beatFor(c.fps * c.mult, 165.0);
        const int each = c.mult * b.flashes;
        int wrong = 0, all = 0;
        for (int id = 1; id < (int)o.times.size(); id++) {
          const double due = 0.123 + (id - 1) / c.fps;
          if (due < 13.0 || due > 37.0) continue;
          all++, wrong += o.times[(size_t)id] != each;
        }
        worst = std::max(worst, (double)wrong / std::max(1, all));
        locked = locked && o.ready && std::fabs(o.hz - b.hz) < 0.01 * b.hz;
        changes += o.changes;
      }
    std::snprintf(t, sizeof t, "%.3f x%d, dancing %.1f ms, %.0f %% lost, %.0f %% extra: %.2f %% of the frames not lit what they should, %d changes%s", c.fps, c.mult, 1000 * c.dance,
                  100 * c.lost, 100 * c.extra, 100 * worst, changes, locked ? "" : ", NOT AT ITS PACE");
    check(locked && changes == 0 && worst <= c.most + 2.5 * c.lost + 1e-9, t);
  }
  /* on other panels */
  for (const auto &c : std::vector<std::pair<double, double>>{{60, 144}, {60, 240}, {24, 120}, {60, 100}, {30, 120}, {24, 144}, {60, 120}}) {
    double worst = 0.0;
    bool ready = true;
    for (double phase : {0.05, 0.35, 0.65, 0.95}) {
      const auto arr = video(c.first, 0.123, 40.0, 0.001, 0.0, 0.0, 2, c.second);
      const Out o = viewer(arr, 39.0, c.second, 1, phase, 12.0);
      const Beat b = beatFor(c.first, c.second);
      int wrong = 0, all = 0;
      for (int id = 1; id < (int)o.times.size(); id++) {
        const double due = 0.123 + (id - 1) / c.first;
        if (due < 13.0 || due > 37.0) continue;
        all++, wrong += o.times[(size_t)id] != b.flashes;
      }
      worst = std::max(worst, (double)wrong / std::max(1, all)), ready = ready && o.ready;
    }
    std::snprintf(t, sizeof t, "%.0f on a panel at %.0f: %.2f %% of the frames not lit what they should%s", c.first, c.second, 100 * worst, ready ? "" : ", the beam does not go");
    check(ready && worst <= 0.02, t);
  }
  /* as many as the panel has refreshes: aside, and nothing held back */
  for (double f : {144.0, 150.0, 160.0, 165.0}) {
    const Out o = viewer(video(f, 0.1, 30.0, 0.0002, 0, 0, 1, 165.0), 29.0, 165.0, 1, 0.5, 12.0);
    const double got = perSecond(o, 15.0, 28.0);
    std::snprintf(t, sizeof t, "%.0f frames on a panel at 165: %s, %.0f a second taken", f, o.ready ? "the beam goes" : o.needless ? "aside" : "it waits", got);
    check(got > 0.93 * std::min(f, 165.0), t);
  }
  /* what changes of pace, or has none, is not held back */
  auto irregular = [](double from, double to, double lo, double hi, unsigned seed, int id) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> u(0.0, 1.0);
    std::vector<Arrival> w;
    for (double x = from; x < to; x += 1.0 / (lo + (hi - lo) * u(rng))) w.push_back({std::ceil(x * 165.0) / 165.0, id++});
    return w;
  };
  for (unsigned s = 1; s <= 3; s++) {
    auto a = video(24, 0.1, 15.0, 0.003, 0, 0, s, 165.0);
    const auto b = irregular(15.0, 45.0, 55, 115, s, (int)a.size() + 5);
    a.insert(a.end(), b.begin(), b.end());
    const Out o = viewer(a, 44.0, 165.0, 1, 0.4, 5.0);
    double arrive = 0;
    for (const auto &x : b) arrive += x.t >= 24.0 && x.t < 44.0;
    const double got = perSecond(o, 24.0, 44.0), soon = perSecond(o, 16.0, 18.0);
    std::snprintf(t, sizeof t, "a video of 24 and then a game at 55 to 115: %.0f arrive a second, %.0f are taken (%.0f in the first seconds)", arrive / 20.0, got, soon);
    check(got > 0.85 * arrive / 20.0 && soon > 45.0, t);
  }
  {
    auto a = video(24, 0.1, 15.0, 0.003, 0, 0, 4, 165.0);
    const auto b = video(60, 15.0, 45.0, 0.001, 0, 0, 5, 165.0, (int)a.size() + 5);
    a.insert(a.end(), b.begin(), b.end());
    const Out o = viewer(a, 44.0, 165.0, 1, 0.4, 5.0);
    std::snprintf(t, sizeof t, "24 and then 60: %.0f a second taken in the first 4 s, %.0f after, CRT at %.1f", perSecond(o, 15.6, 19.5), perSecond(o, 24.0, 43.0), o.hz);
    check(perSecond(o, 15.6, 19.5) > 45.0 && perSecond(o, 24.0, 43.0) > 59.0 && std::fabs(o.hz - 60.0) < 0.5, t);
  }
  /* the player's bar over a film: three seconds of 60 frames do not move the CRT */
  for (double f : {24.0, 23.976, 30.0}) {
    int changes = 0;
    for (unsigned s = 1; s <= 4; s++) {
      auto a = video(f, 0.1, 40.0, 0.002, 0, 0, s, 165.0);
      const auto b = video(60, 20.0, 23.0, 0.001, 0, 0, s + 9, 165.0);
      for (const auto &x : b) {
        int id = 0;
        for (const auto &y : a) if (y.t <= x.t) id = std::max(id, y.id);
        a.push_back({x.t, id});
      }
      std::sort(a.begin(), a.end(), [](const Arrival &p, const Arrival &q) { return p.t < q.t; });
      changes += viewer(a, 39.0, 165.0, 1, 0.3, 10.0).changes;
    }
    std::snprintf(t, sizeof t, "a video of %.3f with the player's bar 3 s at 60: the CRT changes %d times", f, changes);
    check(changes == 0, t);
  }
  /* repaints at the panel's pace for a moment: no frame of the video is lost, then or after */
  for (double f : {59.94, 60.0, 50.0, 29.97, 23.976})
    for (double secs : {0.5, 1.0, 3.0}) {
      int lost = 0;
      for (unsigned s = 1; s <= 4; s++) {
        auto a = video(f, 0.1, 45.0, 0.001, 0, 0, s, 165.0);
        const size_t frames = a.size();
        const auto b = video(165, 20.0, 20.0 + secs, 0.0, 0, 0, s + 9, 165.0);
        for (const auto &x : b) {
          int id = 0;
          for (size_t i = 0; i < frames; i++) if (a[i].t <= x.t) id = std::max(id, a[i].id);
          a.push_back({x.t, id});
        }
        std::sort(a.begin(), a.end(), [](const Arrival &p, const Arrival &q) { return p.t < q.t || (p.t == q.t && p.id < q.id); });
        const Out o = viewer(a, 44.0, 165.0, 1, 0.3, 15.0);
        for (int id = 1; id < (int)o.times.size(); id++) {
          const double due = 0.1 + (id - 1) / f;
          if (due > 16.0 && due < 42.0) lost += o.times[(size_t)id] == 0;
        }
      }
      std::snprintf(t, sizeof t, "a video of %.3f with %.1f s of repaints at 165: %d frames lost in 4 runs", f, secs, lost);
      check(lost <= 6, t);
    }
  /* a pause, the player's bar on coming back, and a buffering spinner: the CRT does not move and the beam does not step aside */
  for (double f : {23.976, 25.0, 59.94}) {
    int changes = 0;
    for (double pause : {1.0, 5.0, 30.0})
      for (int kind = 0; kind < 2; kind++) {   /* 0 the bar for 3 s after it, 1 a spinner at the panel's pace before it */
        auto a = video(f, 0.1, 20.0, 0.001, 0, 0, 1, 165.0);
        const auto after = video(f, 20.0 + pause, 50.0 + pause, 0.001, 0, 0, 2, 165.0, (int)a.size() + 5);
        a.insert(a.end(), after.begin(), after.end());
        const auto extra = kind == 0 ? video(60, 20.0 + pause, 23.0 + pause, 0.001, 0, 0, 3, 165.0)
                                     : video(165, std::max(20.0, 20.0 + pause - 4.5), 20.0 + pause - 0.2, 0.0, 0, 0, 3, 165.0);
        for (const auto &x : extra) {
          int id = 0;
          for (const auto &y : a) if (y.t <= x.t) id = std::max(id, y.id);
          a.push_back({x.t, id});
        }
        std::sort(a.begin(), a.end(), [](const Arrival &p, const Arrival &q) { return p.t < q.t || (p.t == q.t && p.id < q.id); });
        changes += viewer(a, 49.0 + pause, 165.0, 1, 0.3, 12.0).changes;
      }
    std::snprintf(t, sizeof t, "%.3f, paused 1 to 30 s, with the bar or a spinner on coming back: the CRT changes %d times in 6 runs", f, changes);
    check(changes == 0, t);
  }
  /* a 60 that loses frames is not taken for a 45 */
  for (double lost : {0.03, 0.06, 0.10}) {
    int wrong = 0, changes = 0;
    for (unsigned s = 1; s <= 4; s++) {
      const Out o = viewer(video(60, 0.1, 45.0, 0.001, lost, 0, s, 165.0), 44.0, 165.0, 1, 0.4, 12.0);
      wrong += o.ready && std::fabs(o.hz - 60.0) > 1.0, changes += o.changes;
    }
    std::snprintf(t, sizeof t, "a video of 60 losing %.0f %%: at another CRT %d of 4 times, %d changes", 100 * lost, wrong, changes);
    check(wrong == 0 && changes <= 2, t);
  }
  /* one pace and then another, the double, the half or the panel's: it ends at the right one */
  {
    struct { double a, b; int mult; double secs; } c[] = {{60, 30, 1, 15}, {60, 30, 2, 15}, {60, 30, 4, 15}, {48, 24, 1, 15}, {48, 24, 4, 15}, {50, 25, 1, 15}, {50, 25, 2, 15}, {30, 60, 1, 15},
                                                          {24, 48, 1, 15}, {60, 24, 1, 15}, {165, 60, 1, 4}, {165, 24, 1, 4}, {165, 30, 1, 5}, {144, 60, 1, 4}, {165, 72, 1, 4}, {60, 50, 1, 15}};
    for (const auto &q : c) {
      int right = 0;
      for (unsigned s = 1; s <= 4; s++) {
        auto a = video(q.a, 0.1, 0.1 + q.secs, 0.0005, 0, 0, s, 165.0);
        const auto b = video(q.b, 0.1 + q.secs, q.secs + 50.0, 0.001, 0, 0, s + 20, 165.0, (int)a.size() + 5);
        a.insert(a.end(), b.begin(), b.end());
        const Out o = viewer(a, q.secs + 49.0, 165.0, q.mult, 0.4, q.secs + 25.0);
        const Beat w = beatFor(q.b * q.mult, 165.0);
        right += w.hz > 0.0 ? o.ready && std::fabs(o.hz - w.hz) < 0.02 * w.hz : o.needless;
      }
      std::snprintf(t, sizeof t, "%.0f for %.0f s and then %.0f, x%d: at the right CRT %d of 4", q.a, q.secs, q.b, q.mult, right);
      check(right == 4, t);
    }
  }
  /* repaints at the panel's pace over a video (the page scrolls, the mouse) at the start or halfway: it comes back */
  for (double f : {24.0, 30.0, 60.0}) {
    int right = 0;
    for (unsigned s = 1; s <= 4; s++)
      for (double from : {0.0, 20.0}) {
        auto a = video(f, 0.1, 70.0, 0.001, 0, 0, s, 165.0);
        const auto b = video(165, from, from + (from > 0 ? 8.0 : 2.5), 0.0, 0, 0, s + 9, 165.0);
        for (const auto &x : b) {
          int id = 0;
          for (const auto &y : a) if (y.t <= x.t) id = std::max(id, y.id);
          a.push_back({x.t, id});
        }
        std::sort(a.begin(), a.end(), [](const Arrival &p, const Arrival &q) { return p.t < q.t; });
        const Out o = viewer(a, 69.0, 165.0, 1, 0.3, 50.0);
        right += o.ready && std::fabs(o.hz - beatFor(f, 165.0).hz) < 0.02 * o.hz;
      }
    std::snprintf(t, sizeof t, "a video of %.0f with repaints at 165 at the start or halfway: at its CRT in the end %d of 8", f, right);
    check(right == 8, t);
  }
  /* the viewer loses refreshes, or its turns dance: the frames are taken just the same */
  for (const auto &c : std::vector<std::pair<double, Trouble>>{{24, {10, 0}}, {30, {10, 0}}, {24, {4, 0}}, {60, {165, 0}}, {60, {40, 0}}, {60, {0, 0.4}}, {24, {0, 0.4}}, {59.94, {800, 0.2}}}) {
    const auto a = video(c.first, 0.1, 60.0, 0.001, 0, 0, 3, 165.0);
    const Out o = viewer(a, 59.0, 165.0, 1, 0.4, 12.0, 0.0, c.second);
    const double got = perSecond(o, 14.0, 58.0);
    std::snprintf(t, sizeof t, "%.2f, the viewer losing one refresh in %.0f and dancing %.1f: %.2f a second taken", c.first, c.second.lostOneIn, c.second.dance, got);
    check(got > 0.985 * c.first, t);
  }
  /* a game whose pace wobbles does not turn the beam on and off */
  for (double wob : {0.01, 0.02, 0.03}) {
    int changes = 0;
    for (unsigned s = 1; s <= 3; s++) {
      std::mt19937 rng(s);
      std::normal_distribution<double> g(0.0, 1.0);
      std::vector<Arrival> a;
      int id = 1;
      double off = 0.0;
      for (double x = 0.1; x < 120.0; x += 1.0 / (60.0 * (1.0 + off)) * (1.0 + 0.02 * g(rng))) {
        off += -off / 60.0 + wob * std::sqrt(2.0 / 60.0) * g(rng);
        a.push_back({std::ceil(x * 165.0) / 165.0, id++});
      }
      changes += viewer(a, 119.0, 165.0, 1, 0.4, 15.0, 60.0).changes;
    }
    std::snprintf(t, sizeof t, "a game of 60 wobbling %.0f %%: %d changes in 5 minutes", 100 * wob, changes);
    check(changes <= 6, t);
  }
  /* the LCD: the lit refresh does not always fall on the same polarity */
  {
    struct { double f, panel, hand; } c[] = {{60, 120, 0}, {60, 240, 0}, {72, 144, 0}, {30, 120, 0}, {60, 165, 0}};
    for (const auto &q : c) {
      const Out o = viewer(video(q.f, 0.1, 170.0, 0.0003, 0, 0, 1, q.panel), 169.0, q.panel, 1, 0.4, 9.0);
      std::snprintf(t, sizeof t, "%.0f on a panel at %.0f: the even and the odd refreshes differ by %.2f at most", q.f, q.panel, o.parity);
      check(o.parity < 0.35, t);
    }
    auto a = irregular(0.1, 170.0, 35, 80, 4, 1);
    for (Arrival &x : a) x.t = std::ceil(x.t * 120.0) / 120.0;
    const Out o = viewer(a, 169.0, 120.0, 1, 0.4, 20.0, 60.0);
    std::snprintf(t, sizeof t, "a game without a pace on a panel at 120, at 60 by hand: %.2f at most, going %.0f %% of the time", o.parity, 100 * o.onShare);
    check(o.parity < 0.2 && o.onShare > 0.95, t);
  }
  /* once aside it comes back with a pace it goes with */
  for (const auto &c : std::vector<std::pair<double, double>>{{30, 120}, {29.97, 120}, {60, 240}}) {
    auto a = video(c.first, 0.1, 80.0, 0.0005, 0, 0, 1, c.second);
    const auto b = video(c.second, 30.0, 40.0, 0.0, 0, 0, 2, c.second);
    for (const auto &x : b) {
      int id = 0;
      for (const auto &y : a) if (y.t <= x.t) id = std::max(id, y.id);
      a.push_back({x.t, id});
    }
    std::sort(a.begin(), a.end(), [](const Arrival &p, const Arrival &q) { return p.t < q.t || (p.t == q.t && p.id < q.id); });
    const Out o = viewer(a, 79.0, c.second, 3, 0.3, 60.0);
    std::snprintf(t, sizeof t, "%.2f x3 on a panel at %.0f after 10 s of scrolling: the beam goes %.0f %% of the time", c.first, c.second, 100 * o.onShare);
    check(o.onShare > 0.99, t);
  }
  /* on and aside do not alternate at the border */
  {
    int changes = 0;
    for (unsigned s = 1; s <= 3; s++) {
      std::mt19937 rng(s);
      std::uniform_real_distribution<double> u(0.0, 1.0);
      std::vector<Arrival> a;
      int id = 1;
      for (double x = 0.1, f = 42.0; x < 60.0; x += 1.0 / f, f = std::max(41.2, std::min(42.8, f + 0.02 * (u(rng) - 0.5)))) a.push_back({std::ceil(x * 165.0) / 165.0, id++});
      changes += viewer(a, 59.0, 165.0, 3, 0.4, 12.0).changes;
    }
    std::snprintf(t, sizeof t, "41.2 to 42.8 by 3 on a panel at 165, the border: %d changes in 2.5 minutes", changes);
    check(changes <= 4, t);
  }
  /* the light: the beam's nudges, and a whole run */
  {
    Beam be;
    const double n = 165.0 / 59.94;
    double worst = 0.0;
    for (int k = 0; k < 20000; k++) {
      const double p0 = be.phase;
      be.tick(n, (k / 3000) % 2 ? 0.5 : -0.5);
      double step = be.phase - p0;
      if (step < 0.0) step += 1.0;
      worst = std::max(worst, std::fabs(step * n - 1.0));
    }
    std::snprintf(t, sizeof t, "at its fastest nudge the beam moves %.2f %% more or less than a refresh's worth", 100.0 * worst);
    check(worst < 0.006, t);
  }
  /* a pause: the pace stays, and it goes on where it comes back */
  {
    Pace p;
    double x = 0.0;
    auto play = [&](double f, double secs) {
      for (const double end = x + secs; x < end;) p.frame(x += 1.0 / f), p.look(x, 165.0);
    };
    play(60.0, 8.0);
    const double before = p.fps();
    for (int k = 0; k < 20; k++) p.look(x += 1.0, 165.0);
    check(p.known() && !p.none && std::fabs(p.fps() - before) < 0.01, "paused, the pace stays");
    play(60.0, 1.0);
    check(std::fabs(p.fps() - 60.0) < 0.05 && std::fabs(p.tooth - x) < 0.004, "after 20 s paused it goes on at the same pace, where the video is");
    play(24.0, 12.0);
    check(p.known() && std::fabs(p.fps() - 24.0) < 0.05, "and with another video, at that one's");
  }
  /* what it costs, once a second, with as many as there can be */
  for (double f : {64.0, 165.0}) {
    Pace p;
    for (double x = 0.0; x < 5.0; x += 1.0 / f) p.frame(x);
    const auto t0 = std::chrono::steady_clock::now();
    for (int k = 0; k < 50; k++) p.looked = -1.0, p.look(5.0, 165.0);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 50.0;
    std::snprintf(t, sizeof t, "looking for the pace of %.0f a second costs %.2f ms, once a second", f, ms);
    check(ms < 4.0, t);
  }
  std::printf("%s\n", bad ? "FAILED" : "all right");
  return bad != 0;
}
