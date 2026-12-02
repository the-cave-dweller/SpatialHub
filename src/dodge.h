/* dodge.h — (1.98) the windows, as pictures, out of the way of what comes towards the front in a screen saver. Rodolfo: «que se esquiven en vivo, pero
   recordar la posición de las ventanas para regresarlas a su lugar cuando termine el fondo», «no necesariamente a la orilla, pero que no se crucen».
   Each one goes to the nearest place where nothing will pass in front of it in the next moments, and back to its own once that one has been clear
   for a while; it moves like a spring, never by jumps. The real windows are not touched. Alone: tools/prueba_dodge.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace dodge {

struct Rect {
  double x = 0, y = 0, w = 0, h = 0;
  double cx() const { return x + w / 2; }
  double cy() const { return y + h / 2; }
};
/* where something will pass in front of the windows: a circle, in the same points */
struct Threat {
  double x = 0, y = 0, r = 0;
};
inline bool hits(const Rect &a, const Threat &t, double margin) {
  const double nx = std::max(a.x - margin, std::min(t.x, a.x + a.w + margin)), ny = std::max(a.y - margin, std::min(t.y, a.y + a.h + margin));
  return (nx - t.x) * (nx - t.x) + (ny - t.y) * (ny - t.y) < t.r * t.r;
}
inline int hitCount(const Rect &a, const std::vector<Threat> &all, double margin) {
  int n = 0;
  for (const Threat &t : all) n += hits(a, t, margin);
  return n;
}
inline double overlap(const Rect &a, const Rect &b) {
  const double w = std::min(a.x + a.w, b.x + b.w) - std::max(a.x, b.x), h = std::min(a.y + a.h, b.y + b.h) - std::max(a.y, b.y);
  return w > 0 && h > 0 ? w * h : 0.0;
}

struct Card {
  Rect home, at, goal;
  double vx = 0, vy = 0;
  double clear = 0;      /* how long its own place has been free */
  double planned = 0;    /* when its goal was chosen */
  bool away = false;
};

constexpr double kBack = 2.2;    /* seconds of its place free before it goes back */
constexpr double kSpring = 7.0;  /* rad/s: it settles in some 0.6 s */

/* the screen measures `sw` x `sh`; `going`: the screen saver ends, and all of them go back to their place, faster */
inline void step(std::vector<Card> &cards, const std::vector<Threat> &threats, double sw, double sh, double dt, double now, bool going = false) {
  const double margin = 0.012 * sh;
  for (size_t k = 0; k < cards.size(); k++) {
    Card &c = cards[k];
    if (going) {
      c.goal = c.home, c.away = false;
    } else {
      const bool homeBusy = hitCount(c.home, threats, margin) > 0;
      c.clear = homeBusy ? 0.0 : c.clear + dt;
      const bool goalBusy = hitCount(c.goal, threats, margin) > 0;
      if (!c.away && homeBusy) c.away = true, c.planned = -1e9;
      if (c.away && c.clear >= kBack) c.away = false, c.goal = c.home;
      if (c.away && (goalBusy || c.planned < -1e8) && now - c.planned > 0.25) {   /* somewhere else: the nearest place that is free */
        c.planned = now;
        Rect best = c.goal;
        double bestScore = 1e18;
        const double reach[] = {0.12, 0.24, 0.36, 0.50, 0.66};
        for (double r : reach)
          for (int a = 0; a < 16; a++) {
            const double ang = a * 0.3926991;
            Rect t = c.home;
            t.x += std::cos(ang) * r * sw, t.y += std::sin(ang) * r * sh;
            /* at least half of it in sight */
            t.x = std::max(-t.w * 0.5, std::min(sw - t.w * 0.5, t.x)), t.y = std::max(-t.h * 0.5 + 0.02 * sh, std::min(sh - t.h * 0.5, t.y));
            const int busy = hitCount(t, threats, margin);
            double crowd = 0;   /* not on top of the others */
            for (size_t j = 0; j < cards.size(); j++)
              if (j != k) crowd += overlap(t, cards[j].goal) / std::max(1.0, t.w * t.h);
            const double moved = std::hypot(t.cx() - c.at.cx(), t.cy() - c.at.cy()) / sw;
            const double score = busy * 1000.0 + crowd * 2.0 + moved + 0.3 * std::hypot(t.cx() - c.home.cx(), t.cy() - c.home.cy()) / sw;
            if (score < bestScore) bestScore = score, best = t;
          }
        c.goal = best;
      }
    }
    /* like a spring with as much damping as it takes not to bounce */
    const double w = going ? kSpring * 1.6 : kSpring, d = std::min(dt, 0.05);
    for (double *p : {&c.at.x, &c.at.y}) {
      double &v = p == &c.at.x ? c.vx : c.vy;
      const double to = p == &c.at.x ? c.goal.x : c.goal.y;
      v += (w * w * (to - *p) - 2.0 * w * v) * d;
      *p += v * d;
    }
  }
}
/* all of them are back where they were */
inline bool home(const std::vector<Card> &cards, double near) {
  for (const Card &c : cards)
    if (std::fabs(c.at.x - c.home.x) > near || std::fabs(c.at.y - c.home.y) > near) return false;
  return true;
}

}  // namespace dodge
