/* prueba_haz_clock.cpp — ShaderBeam's own clock (src/haz_clock.h), alone and in the viewer's order (the arrivals, the beat, taking the
   frame, presenting, the next refresh): with the frames of a video arriving as a capture brings them (on the compositor's refreshes, with
   jumps, some lost, some extra), that every frame is shown the same number of times, that the light does not change, which CRT it chooses,
   and that nothing holds back a source whose pace changes or that has none.

     g++ -std=c++17 -O2 -Isrc tools/prueba_haz_clock.cpp -o /tmp/prueba_haz_clock && /tmp/prueba_haz_clock */
#include "haz_clock.h"

#include <algorithm>
#include <complex>
#include <chrono>
#include <cstdio>
#include <functional>
#include <random>
#include <string>
#include <vector>

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

struct Arrival { double t; int id; };
struct Out {
  std::vector<int> times;          /* how many CRT refreshes each frame was lit */
  std::vector<int> refreshes;      /* and how many of the panel's it stayed */
  std::vector<double> takenAt;     /* when each new one was taken */
  double hz = 0.0;
  double seam = 0.0;               /* the widest gap or overlap between what one refresh paints and the next, in turns */
  int changes = 0;                 /* how many times the CRT changed or went out and in */
  bool ready = false, needless = false;
  double firstReady = -1.0;
  double parity = 0.0;             /* how much more light the even refreshes give than the odd ones, in the worst row (0 to 1) */
  double onShare = 0.0;            /* how much of the time (after `settle`) the beam goes */
};
/* what the viewer suffers: one refresh in `lostOneIn` is not painted, and its turns dance by this much of a refresh */
struct Trouble { double lostOneIn = 0.0, dance = 0.0; };

/* the viewer on a panel at hzPanel: `phase` is how far (in refreshes) its turns are behind the compositor's, which is when the arrivals land */
static Out viewer(const std::vector<Arrival> &arrivals, double total, double hzPanel, int mult, double phase, double settle, double handHz = 0.0, Trouble tr = {},
                  const std::function<double(double)> &hzAt = {}) {
  haz::Auto a;
  haz::Beam beam;
  Out o;
  int last = 0;
  for (const Arrival &x : arrivals) last = std::max(last, x.id);
  o.times.assign((size_t)last + 2, 0), o.refreshes.assign((size_t)last + 2, 0);
  double dt = 1.0 / hzPanel, clock = 0.0;
  size_t next = 0;
  int newest = 0, taken = 0;
  double hzBefore = 0.0;
  long on = 0, turns = 0;
  haz::Grid grid;
  std::mt19937 rng(77);
  std::uniform_real_distribution<double> u(0.0, 1.0);
  std::vector<double> rows[2] = {std::vector<double>(21, 0.0), std::vector<double>(21, 0.0)};
  bool presented = false;
  for (long k = 0; clock < total; k++, clock = hzAt ? clock + dt : (double)k * dt) {
    if (hzAt) hzPanel = hzAt(clock), dt = 1.0 / hzPanel;
    if (tr.lostOneIn > 0.0 && u(rng) < 1.0 / tr.lostOneIn) continue;
    const double t = clock + (phase + tr.dance * (2.0 * u(rng) - 1.0)) * dt;
    while (next < arrivals.size() && arrivals[next].t <= t) newest = std::max(newest, arrivals[next].id), a.arrived(arrivals[next].t, t, hzPanel), next++;
    const haz::Drive d = a.step(t, hzPanel, mult, handHz, beam.at());
    if (d.ready) {
      beam.setGroup(d.group);
      if (const int lost = presented ? grid.lost(t, hzPanel) : 0; lost > 0) beam.skip(d.n, lost);
      beam.follow(d.counted, d.frame);
      beam.onSide(d.side, d.takeOn);
      beam.plan(d.n, d.off);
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
    if (d.ready && !d.loose && beam.takes()) a.taken(t, d);
    if (take && newest != taken) taken = newest, o.takenAt.push_back(t);
    /* what is lit on this refresh */
    if (d.ready && (d.takeOn >= 0 ? beam.takes() : beam.fresh) && t > settle) o.times[(size_t)taken]++;
    if (t > settle) o.refreshes[(size_t)taken]++;
    if (d.ready && t > settle)
      for (int row = 0; row < 21; row++) {   /* a mid grey at half gain, as the shader does it */
        const double n = beam.refreshes(), L = 0.2176 * n * 0.5, tube = (row + 0.5) / 21.0 * n, a0 = beam.phase * n, b0 = a0 + 1.0;
        for (int j = -1; j <= 1; j++) rows[k & 1][(size_t)row] += std::max(0.0, std::min(tube + j * n + L, b0) - std::max(tube + j * n, a0));
      }
    o.ready = d.ready, o.needless = a.beat.needless, o.hz = hzNow;
    if (d.ready) {
      /* what is painted is this stretch of the turn, from the phase: the next one has to start where it ends */
      const double paintedTo = beam.phase + 1.0 / beam.refreshes();
      beam.tick();
      const double seam = std::fabs(paintedTo - std::floor(paintedTo) - beam.phase);
      o.seam = std::max(o.seam, std::min(seam, 1.0 - seam));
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
      {23.976, 165, 82.5, 3, false, false}, {24, 165, 82.5, 3, false, false}, {25, 165, 82.5, 3, false, false}, {30, 165, 82.5, 2, false, false}, {47.952, 165, 95.904, 2, false, false},
      {48, 165, 96, 2, false, false}, {50, 165, 100, 2, false, false}, {59.94, 165, 59.94, 1, false, false}, {60, 165, 60, 1, false, false}, {72, 165, 72, 1, false, false},
      {96, 165, 96, 1, false, false}, {120, 165, 120, 1, false, false}, {144, 165, 0, 1, true, false}, {165, 165, 0, 1, true, false}, {180, 165, 0, 1, true, false},
      {240, 165, 0, 1, true, false}, {60, 75, 0, 1, true, false}, {24, 75, 0, 1, false, true}, {75, 75, 0, 1, true, false}, {60, 60, 0, 1, true, false}, {30, 60, 0, 1, false, true},
      {25, 75, 0, 1, false, true}, {24, 60, 0, 1, false, true}, {60, 100, 60, 1, false, false}, {60, 144, 60, 1, false, false}, {24, 120, 0, 1, false, true},
      {59.94, 119.88, 59.94, 1, false, false}, {60, 119.88, 60, 1, false, false}, {29.97, 119.88, 59.94, 2, false, false}, {24, 144, 72, 3, false, false}, {24, 240, 120, 5, false, false},
      {23.976, 240, 119.88, 5, false, false}, {23.976, 119.88, 0, 1, false, true}, {36, 164.98, 72, 2, false, false}, {25, 240, 80, 3, false, false}, {60, 240, 60, 1, false, false}};
  for (const auto &w : want) {
    const Beat b = beatFor(w.f, w.panel);
    std::snprintf(t, sizeof t, "%.3f frames on a panel at %.2f: CRT at %.2f Hz, each one lit %d time(s)%s%s%s", w.f, w.panel, b.hz, b.flashes, b.uneven ? " or one more" : "",
                  b.needless ? " (nothing to remove)" : "",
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
        const Beat b = beatFor(c.fps * c.mult, 165.0, c.mult > 1);
        const int each = c.mult * b.flashes;
        int wrong = 0, all = 0;
        for (int id = 1; id < (int)o.times.size(); id++) {
          const double due = 0.123 + (id - 1) / c.fps;
          if (due < 13.0 || due > 37.0) continue;
          all++, wrong += o.times[(size_t)id] != each && !(b.uneven && o.times[(size_t)id] == each + 1);
        }
        worst = std::max(worst, (double)wrong / std::max(1, all));
        locked = locked && o.ready && std::fabs(o.hz - b.hz) < 0.01 * b.hz;
        changes += o.changes;
      }
    std::snprintf(t, sizeof t, "%.3f x%d, dancing %.1f ms, %.0f %% lost, %.0f %% extra: %.2f %% of the frames not lit what they should, %d changes%s", c.fps, c.mult, 1000 * c.dance,
                  100 * c.lost, 100 * c.extra, 100 * worst, changes, locked ? "" : ", NOT AT ITS PACE");
    check(locked && changes == 0 && worst <= c.most + 2.5 * c.lost + 1e-9, t);
  }
  /* (v1.78) made to measure: a film by 2 on 165, at 82.5 and with what is shown going on evenly */
  {
    struct { double f; int mult; double panel, hz; bool made; } mk[] = {
        {24, 2, 165, 82.5, true}, {23.976, 2, 164.98, 82.49, true}, {25, 2, 165, 82.5, true}, {24, 3, 165, 82.5, true}, {24, 4, 165, 82.5, true}, {30, 2, 165, 82.5, true},
        {60, 2, 165, 120, false}, {50, 2, 165, 100, false}, {30, 2, 119.88, 60, false}, {60, 2, 119.88, 0, false}, {60, 3, 165, 0, false}, {18, 2, 165, 72, false},
        {24, 2, 240, 80, true}, {24, 2, 60, 0, false}, {24, 2, 144, 72, true}};
    for (const auto &m : mk) {
      const Beat b = beatFor(m.f * m.mult, m.panel, true, kUnevenFlashes, m.f);
      std::snprintf(t, sizeof t, "%.3f x%d on %.2f, made to measure: CRT at %.2f Hz%s", m.f, m.mult, m.panel, b.hz, b.made ? ", one generated for each refresh" : "");
      check(std::fabs(b.hz - m.hz) < 0.02 && b.made == m.made, t);
    }
    check(!beatFor(48, 165, true).made, "whoever cannot generate at any moment does not get it");
    struct { double f, dance, lost, extra, turnDance, lose; double most; } run[] = {
        {23.976, 0.002, 0, 0, 0.0, 0, 0.06}, {24, 0.004, 0, 0.05, 0.2, 0, 0.12}, {25, 0.004, 0, 0.3, 0.2, 0, 0.14}, {24, 0.004, 0, 0.6, 0.2, 0, 0.14}, {30, 0.004, 0, 0.0, 0.2, 0, 0.14},
        {24, 0.004, 0, 0.0, 0.2, 400, 0.14}};
    for (const auto &r : run) {
      double worst = 0.0, light = 0.0, off = 0.0;
      bool on = true;
      for (double phase : {0.05, 0.35, 0.65, 0.95}) {
        Auto a;
        a.make = true;
        Beam beam;
        Grid grid;
        std::mt19937 rng(5);
        std::uniform_real_distribution<double> u(0.0, 1.0);
        const auto arr = video(r.f, 0.123, 40.0, r.dance, r.lost, r.extra, 3, 165.0);
        size_t next = 0;
        int newest = 0, taken = 0;
        bool batch = false, presented = false;
        double from = 0.0, last = -1.0, lastAt = -1.0;
        std::vector<float> times;
        std::vector<double> err;
        for (long k = 0; (double)k / 165.0 < 39.0; k++) {
          if (r.lose > 0.0 && u(rng) < 1.0 / r.lose) continue;
          const double now = ((double)k + phase + r.turnDance * (2.0 * u(rng) - 1.0)) / 165.0;
          while (next < arr.size() && arr[next].t <= now) newest = std::max(newest, arr[next].id), a.arrived(arr[next].t, now, 165.0), next++;
          const Drive d = a.step(now, 165.0, 2, 0.0, beam.at());
          if (!d.ready) {
            on = on && now < 8.0;
            presented = false, grid.at = -1.0;
            continue;
          }
          beam.setGroup(d.group);
          if (const int lost = presented ? grid.lost(now, 165.0) : 0; lost > 0) beam.skip(d.n, lost);
          presented = true;
          beam.follow(d.counted, d.frame);
          beam.onSide(d.side, d.takeOn);
          beam.plan(d.n, d.off);
          if (now > 12.0) on = on && d.made && !d.loose && std::fabs(d.hz - 82.5) < 0.01;
          const bool takes = d.loose ? beam.fresh : beam.takes();
          if (takes) batch = newest != taken, taken = newest, from = d.into, times = madeTimes(d.into, d.each);
          if (beam.fresh && d.made && now > 12.0) {
            const size_t p = madePlace(d.into, from, d.each);
            const double shown = (double)taken - 1.0 + (batch && p < times.size() ? (double)times[p] : 1.0);
            if (last >= 0.0) err.push_back((shown - last) - ((double)k - lastAt) / 165.0 * r.f);   /* in frames of the video */
            last = shown, lastAt = (double)k;
          }
          beam.tick();
        }
        double sum = 0.0, most = 0.0;
        for (double e : err) sum += e * e, most = std::max(most, std::fabs(e));
        const double step = r.f / 82.5;
        off = std::max(off, most / step), worst = std::max(worst, std::sqrt(sum / std::max<size_t>(1, err.size())) / step);
        (void)light;
      }
      std::snprintf(t, sizeof t, "%.3f frames, dancing %.0f ms, %.0f %% extra%s: each one goes on what it should, off by %.1f %% of a step (the worst, %.0f %%)", r.f, 1000 * r.dance, 100 * r.extra,
                    r.lose > 0.0 ? ", refreshes lost" : "", 100 * worst, 100 * off);
      check(on && worst < r.most, t);
    }
  }
  /* (v1.71) no tremor: with a whole number of refreshes per CRT refresh, nothing under its own rate. A dark grey, half gain, the shader's way */
  {
    auto tremor = [](double n, double panel, double crt) {
      double worst = 0.0;
      const int K = 1 << 14;
      for (double tube : {0.13, 0.5, 0.77}) {
        Beam be;
        std::vector<std::complex<double>> x((size_t)K);
        double mean = 0.0;
        for (int k = 0; k < K; k++) {
          be.plan(n, 0.0);
          const double m = be.refreshes(), L = 0.05 * m * 0.5, a0 = be.phase * m, b0 = a0 + 1.0;
          double light = 0.0;
          for (int j = -1; j <= 1; j++) light += std::max(0.0, std::min(tube * m + j * m + L, b0) - std::max(tube * m + j * m, a0));
          x[(size_t)k] = light, mean += light / K;
          be.tick();
        }
        double w = 0.0;
        for (int k = 0; k < K; k++) {
          const double win = 0.5 - 0.5 * std::cos(6.283185307179586 * k / K);
          x[(size_t)k] = (x[(size_t)k] - mean) * win, w += win;
        }
        for (int i = 1, j = 0; i < K; i++) {   /* a plain FFT: every line, and not some */
          int bit = K >> 1;
          for (; j & bit; bit >>= 1) j ^= bit;
          j ^= bit;
          if (i < j) std::swap(x[(size_t)i], x[(size_t)j]);
        }
        for (int len = 2; len <= K; len <<= 1) {
          const std::complex<double> wl = std::polar(1.0, -6.283185307179586 / len);
          for (int i = 0; i < K; i += len) {
            std::complex<double> q(1.0);
            for (int k = 0; k < len / 2; k++, q *= wl) {
              const auto e = x[(size_t)(i + k)], o = x[(size_t)(i + k + len / 2)] * q;
              x[(size_t)(i + k)] = e + o, x[(size_t)(i + k + len / 2)] = e - o;
            }
          }
        }
        for (int i = 1; i < K / 2; i++) {
          const double f = panel * i / K;
          if (f >= 6.0 && f < std::min(52.0, crt - 6.0)) worst = std::max(worst, 2.0 * std::abs(x[(size_t)i]) / w / mean);
        }
      }
      return worst;
    };
    struct { double f, panel; bool whole; } c[] = {{59.94, 119.88, true}, {60, 119.88, true}, {29.97, 119.88, true}, {23.976, 164.98, true}, {25, 164.98, true}, {24, 144, true}, {60, 164.98, false}, {72, 164.98, false}, {96, 164.98, false}};
    for (const auto &q : c) {
      const Beat b = beatFor(q.f, q.panel);
      check(b.hz > 0.0, "there is a CRT to look at");
      const double w = tremor(b.uneven ? b.uneven + 0.001 : q.panel / b.hz, q.panel, b.hz);
      std::snprintf(t, sizeof t, "%.3f on a panel at %.2f: the light trembles %.1f %% at most between 6 and 52 Hz (CRT at %.2f)%s", q.f, q.panel, 100.0 * w, b.hz, q.whole ? "" : ", as there is no whole number");
      check(q.whole ? w < 0.01 : w > 0.1, t);
    }
  }
  /* (v1.71) which rate of the monitor goes with each video */
  {
    const std::vector<Mode> g90xf = {{0, 60.0}, {1, 164.98}, {2, 119.88}, {3, 59.94}}, with144 = {{0, 60.0}, {1, 164.98}, {2, 119.88}, {3, 144.0}}, fast = {{0, 60.0}, {1, 239.76}, {2, 119.88}};
    struct { const std::vector<Mode> *m; double f; int want; } c[] = {
        {&g90xf, 60, 2}, {&g90xf, 59.94, 2}, {&g90xf, 30, 2}, {&g90xf, 29.97, 2}, {&g90xf, 120, 2}, {&g90xf, 119.88, 2}, {&g90xf, 15, 2}, {&g90xf, 24, -1}, {&g90xf, 23.976, -1}, {&g90xf, 25, -1},
        {&g90xf, 48, -1}, {&g90xf, 50, -1}, {&g90xf, 72, -1}, {&g90xf, 90, -1}, {&g90xf, 96, -1}, {&g90xf, 180, -1}, {&g90xf, 240, -1}, {&g90xf, 57, -1}, {&g90xf, 82.49, 1}, {&g90xf, 165, 1}, {&with144, 24, 3},
        {&with144, 23.976, 3}, {&with144, 72, 3}, {&with144, 60, 2}, {&fast, 60, 1}, {&fast, 24, 1}, {&fast, 120, 1}};
    for (const auto &q : c) {
      const Mode got = modeFor(*q.m, q.f);
      std::snprintf(t, sizeof t, "%.3f frames on a monitor of %d modes: %s", q.f, (int)q.m->size(), got.index < 0 ? "as it is" : std::to_string(got.hz).c_str());
      check(got.index == q.want, t);
    }
    /* when it is asked for: the orders there have been, as «second:mode» */
    auto orders = [&](const std::vector<std::pair<double, double>> &plan, double total, const std::function<bool(double)> &may) {
      RateKeeper k;
      int present = 1;
      std::string o;
      for (double x = 0.0; x < total; x += 1.0 / 60.0) {
        double f = 0.0;
        for (const auto &p : plan) if (x >= p.first) f = p.second;
        const int put = k.step(x, may(x), f, g90xf, 1, present);
        if (put >= 0) {
          std::snprintf(t, sizeof t, "%s%.0f:%d", o.empty() ? "" : " ", x, put);
          o += t, present = put;
        }
      }
      return o;
    };
    auto always = [](double) { return true; };
    {   /* turned off and the monitor does not take its own back: not one order after another */
      RateKeeper k;
      int n = 0;
      for (double x = 0.0; x < 120.0; x += 1.0 / 60.0) n += k.step(x, false, 0.0, g90xf, 1, 2) >= 0;
      std::snprintf(t, sizeof t, "turned off, and the monitor does not go back: %d orders in two minutes", n);
      check(n >= 2 && n <= 6, t);
    }
    struct { const char *what; std::string got, want; } k[] = {
        {"a video of 60", orders({{0, 60}}, 60, always), "4:2"},
        {"a film", orders({{0, 24}}, 60, always), ""},
        {"its pace known after 10 s", orders({{0, 0}, {10, 59.94}}, 60, always), "14:2"},
        {"60, and paused half a minute", orders({{0, 60}, {20, 0}, {50, 60}}, 90, always), "4:2"},
        {"60 and then a film", orders({{0, 60}, {30, 24}}, 90, always), "4:2 34:1"},
        {"a film with 2 s of 60 (the player's bar)", orders({{0, 24}, {20, 60}, {22, 24}}, 60, always), ""},
        {"three seconds of each, over and over", orders({{0, 60}, {3, 24}, {6, 60}, {9, 24}, {12, 60}, {15, 24}, {18, 60}, {21, 24}}, 24, always), ""},
        {"ten seconds of each: less and less", orders({{0, 60}, {10, 24}, {20, 60}, {30, 24}, {40, 60}, {50, 24}, {60, 60}, {70, 24}}, 80, always), "4:2 16:1 44:2"},
        {"turned off", orders({{0, 60}}, 60, [](double x) { return x < 30.0; }), "4:2 34:1"},
        {"turned off and on at once", orders({{0, 60}}, 60, [](double x) { return x < 30.0 || x > 32.0; }), "4:2"},
        {"never allowed", orders({{0, 60}}, 60, [](double) { return false; }), ""}};
    for (const auto &q : k) {
      std::snprintf(t, sizeof t, "the monitor's orders with %s: «%s»", q.what, q.got.c_str());
      check(q.got == q.want, t);
    }
  }
  /* (v1.71) two refreshes per frame and a clock of its own: 60 on 119.88 slips one every 8 s, and while the arrivals dance between two refreshes
     no more than one in fifty is lost; and a phase that never leaves that border (59.94 on 119.88 starting on it) does not lose the pace */
  for (const auto &q : std::vector<std::pair<double, double>>{{60, 119.88}, {59.94, 120}, {60.05, 119.88}, {59.94, 119.88}})
    for (double dance : {0.0002, 0.001}) {
      double worst = 0.0;
      int changes = 0;
      for (double phase : {0.05, 0.5, 0.95}) {
        const Out o = viewer(video(q.first, 0.1, 100.0, dance, 0, 0, 3, q.second), 99.0, q.second, 1, phase, 12.0);
        int wrong = 0, all = 0;
        for (int id = 1; id < (int)o.times.size(); id++) {
          const double due = 0.1 + (id - 1) / q.first;
          if (due < 13.0 || due > 97.0) continue;
          all++, wrong += o.times[(size_t)id] != 1;
        }
        worst = std::max(worst, (double)wrong / std::max(1, all)), changes += o.changes;
      }
      std::snprintf(t, sizeof t, "%.2f on a panel at %.2f, dancing %.1f ms: %.2f %% of the frames not lit once, %d changes", q.first, q.second, 1000 * dance, 100 * worst, changes);
      check(worst < 0.03 && changes == 0, t);
    }
  /* repaints and lost frames on that border do not turn the beam off; a game that averages half the panel is not a video */
  for (const auto &q : std::vector<std::pair<double, double>>{{0.0, 0.02}, {0.0, 0.05}, {0.01, 0.0}, {0.02, 0.0}}) {
    int changes = 0;
    double on = 1.0;
    for (unsigned s = 1; s <= 3; s++) {
      /* as it is: the pace is found at the monitor's own rate, and then it goes to 119.88 */
      auto a = video(59.94, 0.1, 10.0, 0.001, 0, 0, s, 164.98);
      const auto b = video(59.94, 0.1 + 12.0 * 60.0 / 59.94, 186.0, 0.001, q.first, q.second, s, 119.88, (int)a.size() + 60);
      for (const auto &x : video(59.94, 10.0, 0.1 + 12.0 * 60.0 / 59.94, 0.001, 0, 0, s + 7, 164.98, (int)a.size() + 1)) a.push_back(x);
      const double to = b.front().t;
      a.insert(a.end(), b.begin(), b.end());
      const Out o = viewer(a, 185.0, 164.98, 1, 0.5, 16.0, 0.0, {}, [to](double x) { return x < to ? 164.98 : 119.88; });
      changes += o.changes, on = std::min(on, o.onShare);
    }
    std::snprintf(t, sizeof t, "59.94 on a panel at 119.88 from the border, %.0f %% lost, %.0f %% extra: the beam goes %.0f %% of the time, %d changes", 100 * q.first, 100 * q.second, 100 * on, changes);
    check(changes == 0 && on > 0.99, t);
  }
  for (double hand : {60.0, 0.0}) {
    int changes = 0;
    for (unsigned s = 1; s <= 3; s++) {
      std::mt19937 rng(s);
      std::normal_distribution<double> g(0.0, 1.0);
      std::vector<Arrival> a;
      int id = 1;
      for (double x = 0.1; x < 165.0; x += std::max(0.002, (1.0 + 0.25 * g(rng)) / 82.5)) a.push_back({std::ceil(x * 164.98) / 164.98, id++});
      changes += viewer(a, 164.0, 164.98, 1, 0.4, 15.0, hand).changes;
    }
    std::snprintf(t, sizeof t, "a game averaging 82.5 on a panel at 164.98, at %.0f by hand: %d changes in 8 minutes", hand, changes);
    check(changes <= 3, t);
  }
  for (const auto &q : std::vector<std::pair<double, double>>{{35.87, 164.98}, {36.2, 164.98}, {31.7, 164.98}}) {
    int changes = 0;
    for (unsigned s = 1; s <= 3; s++) {
      std::mt19937 rng(s);
      std::normal_distribution<double> g(0.0, 1.0);
      std::vector<Arrival> a;
      int id = 1;
      double off = 0.0;
      for (double x = 0.1; x < 120.0; x += 1.0 / (q.first * (1.0 + off))) {
        off += -off / 60.0 + 0.005 * std::sqrt(2.0 / 60.0) * g(rng);
        a.push_back({std::ceil(x * q.second) / q.second, id++});
      }
      changes += viewer(a, 119.0, q.second, 1, 0.4, 15.0).changes;
    }
    std::snprintf(t, sizeof t, "a game of %.2f on a panel at %.2f, wobbling 0.5 %%: %d changes in 5 minutes", q.first, q.second, changes);
    check(changes <= 2, t);
  }
  /* the change of side does not skip a frame */
  for (const auto &q : std::vector<std::pair<double, double>>{{30, 119.88}, {29.97, 119.88}, {20, 119.88}, {15, 119.88}, {30, 120}}) {
    const Out o = viewer(video(q.first, 0.123, 300.0, 0.001, 0, 0, 5, q.second), 299.0, q.second, 1, 0.4, 12.0);
    const int each = beatFor(q.first, q.second).flashes;
    int never = 0, wrong = 0;
    for (int id = 1; id < (int)o.times.size(); id++) {
      const double due = 0.123 + (id - 1) / q.first;
      if (due > 13.0 && due < 297.0) never += o.times[(size_t)id] == 0, wrong += o.times[(size_t)id] != each;
    }
    std::snprintf(t, sizeof t, "%.2f on a panel at %.2f for 5 minutes: %d never shown, %d not lit %d times, widest seam %.4f", q.first, q.second, never, wrong, each, o.seam);
    check(never == 0 && wrong == 0 && o.seam < 1e-9, t);
  }
  /* a film lasts on the screen what its CRT gives it, and no more */
  for (double f : {23.976, 24.0, 25.0}) {
    const Out o = viewer(video(f, 0.123, 60.0, 0.002, 0, 0, 2, 164.98), 59.0, 164.98, 1, 0.4, 12.0);
    int six = 0, eight = 0, all = 0;
    for (int id = 1; id < (int)o.refreshes.size(); id++) {
      const double due = 0.123 + (id - 1) / f;
      if (due > 13.0 && due < 57.0) all++, six += o.refreshes[(size_t)id] == 6, eight += o.refreshes[(size_t)id] == 8;
    }
    std::snprintf(t, sizeof t, "%.3f on a panel at 164.98: %d frames stay 6 refreshes, %d stay 8 and %d another number", f, six, eight, all - six - eight);
    check(six + eight >= all * 98 / 100 && six > 0 && eight > 0, t);
  }
  /* the monitor changes its Hz under it: the beam goes on at once, with the new arithmetic */
  {
    const auto hzAt = [](double x) { return x > 20.0 && x < 40.0 ? 119.88 : 164.98; };
    std::vector<Arrival> a = video(60, 0.1, 60.0, 0.0005, 0, 0, 3, 164.98);
    const Out o = viewer(a, 59.0, 164.98, 1, 0.4, 10.0, 0.0, {}, hzAt);
    std::snprintf(t, sizeof t, "a monitor that goes from 164.98 to 119.88 and back: the beam goes %.0f %% of the time, %.1f and %.1f frames a second taken", 100 * o.onShare, perSecond(o, 22.0, 39.0),
                  perSecond(o, 42.0, 58.0));
    check(o.onShare > 0.99 && perSecond(o, 22.0, 39.0) > 59.0 && perSecond(o, 42.0, 58.0) > 59.0 && o.seam < 1e-9, t);
    Auto au;
    for (double x = 0.0; x < 8.0; x += 1.0 / 120.0) {
      if (std::fmod(x, 1.0 / 60.0) < 1.0 / 120.0) au.arrived(x, x, 120.0);
      au.step(x, 120.0, 2, 0.0, 0.0);
    }
    const double go = au.steady(8.0, 2), stop = au.steady(12.0, 2);
    std::snprintf(t, sizeof t, "60 by 2, arriving and paused: %.1f and %.1f frames that come out", go, stop);
    check(std::fabs(go - 120.0) < 1.0 && stop == 0.0, t);
    const Beat g3 = beatFor(72, 164.98, true), g1 = beatFor(30, 164.98, true), n1 = beatFor(30, 164.98);
    check(g3.uneven == 0 && g1.uneven == 0 && g1.flashes == 2 && n1.uneven == 2, "generated frames are all lit the same number of times");
  }
  /* on other panels */
  for (const auto &c : std::vector<std::pair<double, double>>{{60, 144}, {60, 240}, {60, 100}, {30, 120}, {24, 144}, {60, 120}, {59.94, 119.88}, {60, 119.88}, {29.97, 119.88}, {30, 119.88},
                                                              {24, 240}, {23.976, 164.98}, {25, 164.98}}) {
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
        all++, wrong += o.times[(size_t)id] != b.flashes && !(b.uneven && o.times[(size_t)id] == b.flashes + 1);
      }
      worst = std::max(worst, (double)wrong / std::max(1, all)), ready = ready && o.ready;
    }
    std::snprintf(t, sizeof t, "%.3f on a panel at %.2f: %.2f %% of the frames not lit what they should%s", c.first, c.second, 100 * worst, ready ? "" : ", the beam does not go");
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
        const Beat w = beatFor(q.b * q.mult, 165.0, q.mult > 1);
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
    struct { double f, panel, hand; } c[] = {{60, 120, 0}, {60, 240, 0}, {72, 144, 0}, {30, 120, 0}, {60, 165, 0}, {60, 119.88, 0}, {59.94, 119.88, 0}, {29.97, 119.88, 0}, {23.976, 164.98, 0}, {25, 164.98, 0}};
    for (const auto &q : c) {
      const Out o = viewer(video(q.f, 0.1, 170.0, 0.0003, 0, 0, 1, q.panel), 169.0, q.panel, 1, 0.4, 9.0);
      std::snprintf(t, sizeof t, "%.3f on a panel at %.2f: the even and the odd refreshes differ by %.2f at most", q.f, q.panel, o.parity);
      check(o.parity < 0.35, t);
    }
    /* wherever the arrivals fall among the panel's refreshes, and however they dance */
    for (double dance : {0.0003, 0.001, 0.004}) {
      double worst = 0.0;
      for (int k = 0; k < 8; k++) worst = std::max(worst, viewer(video(59.94, 0.1 + k / 8.0 / 119.88, 170.0, dance, 0, 0, 1, 119.88), 169.0, 119.88, 1, 0.4, 9.0).parity);
      std::snprintf(t, sizeof t, "59.94 on a panel at 119.88 from 8 places, dancing %.1f ms: %.2f at most", 1000 * dance, worst);
      check(worst < 0.35, t);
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
    double worst = 0.0, apart = 0.0;
    for (int k = 0; k < 20000; k++) {
      const double p0 = be.phase;
      be.plan(n, (k / 3000) % 2 ? 0.45 : -0.45);
      const double painted = 1.0 / be.refreshes();
      be.tick();
      double step = be.phase - p0;
      if (step < 0.0) step += 1.0;
      worst = std::max(worst, std::fabs(step * n - 1.0)), apart = std::max(apart, std::fabs(step - painted));
    }
    std::snprintf(t, sizeof t, "at its fastest nudge the beam moves %.2f %% more or less than a refresh's worth, and paints the same (%.1e apart)", 100.0 * worst, apart);
    check(worst < 0.02 && worst > 0.01 && apart < 1e-9, t);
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
