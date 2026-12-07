/* penguins.h — (2.0) penguins that drop from the top of the screen and go about on the windows. Rodolfo: «tambien trae el xpenguin de vuelta», «y que
   pueda caminar entre las ventanas». After the idea of the old XPenguins, with code and drawings of our own: they fall, land on the top of a
   window (where it is seen), walk along it, jump to the next one or off it, climb up the sides, stop to look and, now and then, dance. Each one is
   as far as what it walks on, so it goes between the windows: the ones nearer pass in front of it.
   And, «see if you can do a lemmings one too»: not that game's characters, its name or its look, but a troop of rodents of our own that comes down in a
   file from the same place, marches all to the same side, goes off the edges without a thought and comes down slowly under a leaf (`march`).
   Alone: tools/prueba_penguins.cpp */
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace penguins {

/* a window, as they see it: its box in points of the screen, from the bottom of the stack to the top, and how near it is (0..1) */
struct Ledge {
  std::string id;
  double x = 0, y = 0, w = 0, h = 0, depth = 0;
};
enum Doing { kFall, kWalk, kClimb, kStand, kDance };
struct One {
  double x = 0, y = 0;   /* its feet */
  double vx = 0, vy = 0;
  int way = 1;           /* 1 to the right, -1 to the left */
  int doing = kFall;
  std::string on;        /* the window it is on; empty = the floor, or the air */
  bool floor = false;
  double depth = 0.8, lane = 0.8;   /* how near it is; and, in the air, what it may land on: what is not nearer than that */
  double phase = 0, until = 0;      /* its steps, and until when it does what it does */
  int look = 0;                     /* which one it is */
  double home = 0;                  /* when it leaves (those that come and go) */
  bool leaving = false, through = false, gone = false;   /* it goes; by the bottom of the screen; it is out */
};

constexpr double kFront = 0.83, kBack = 0.46, kOver = 0.012;   /* in the air: in front of all, or among those behind; and how much nearer than its window it walks */
constexpr double kLeafFall = 120.0;   /* under a leaf */
constexpr double kGravity = 1500.0, kMostFall = 520.0, kPace = 62.0, kClimbPace = 48.0;

struct World {
  double w = 0, h = 0, floorY = 0;   /* the screen, and where the floor is (the panel's top) */
  double size = 48;                  /* how tall they are */
  std::vector<Ledge> ledges;
  bool full = false;                 /* (3.0.46) something is at full screen there: nothing peeks in over it from the screen's edges */
};

struct Crowd {
  std::vector<One> all;
  uint32_t seed = 2463534242u;
  double time = 0, next = 0;
  bool march = false;
  bool visits = false;   /* they come and go, so that the screen does not fill up with them (the kittens) */
  int kind = 0;   /* 0 penguins, 1 rodents, 2 kittens: what is drawn */
  double gateX = -1, gateUntil = 0;   /* marching: where they come down, and until when from there */
  int gateWay = 1;

  double rnd() {
    seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
    return (double)(seed % 100000u) / 100000.0;
  }
  static const Ledge *find(const World &w, const std::string &id) {
    for (const Ledge &l : w.ledges)
      if (l.id == id) return &l;
    return nullptr;
  }
  /* is that point of the top of the window `k` seen, or does one that is over it cover it? */
  static bool seen(const World &w, size_t k, double x) {
    const double y = w.ledges[k].y - 2.0;
    for (size_t j = k + 1; j < w.ledges.size(); j++) {
      const Ledge &o = w.ledges[j];
      if (x >= o.x && x < o.x + o.w && y >= o.y && y < o.y + o.h) return false;
    }
    return true;
  }
  /* from the top of the screen, more often over a window than where there is none */
  void drop(One &p, const World &w) {
    const int look = p.look;
    p = One{};
    p.look = look;
    p.x = (0.05 + 0.90 * rnd()) * w.w, p.y = -w.size * (0.2 + rnd());
    if (!w.ledges.empty() && rnd() < 0.7) {
      const Ledge &l = w.ledges[(size_t)(rnd() * 0.9999 * (double)w.ledges.size())];
      p.x = std::max(0.0, std::min(w.w, l.x + (0.1 + 0.8 * rnd()) * l.w));
    }
    p.way = rnd() < 0.5 ? -1 : 1;
    p.lane = p.depth = rnd() < 0.6 ? kFront : kBack;
    p.home = time + 16.0 + 30.0 * rnd();
    if (visits && rnd() < 0.25) {   /* walking, from a side */
      p.x = p.way > 0 ? -w.size * 0.5 : w.w + w.size * 0.5, p.y = w.floorY, p.floor = true, p.depth = kFront;
      set(p, kWalk, 3.0 + 4.0 * rnd());
    }
    if (march) {
      if (time > gateUntil || gateX < 0) gateX = p.x, gateWay = p.way, gateUntil = time + 25.0;
      p.x = gateX, p.way = gateWay, p.y = -w.size, p.lane = p.depth = kFront;
    }
  }
  void spawn(const World &w) {
    One p;
    p.look = (int)(rnd() * 8.0);
    drop(p, w);
    all.push_back(p);
  }
  void leap(One &p, double up) {
    p.doing = kFall, p.vy = -up, p.vx = p.way * kPace * (1.1 + 0.8 * rnd());
    p.on.clear(), p.floor = false;
    p.lane = march || rnd() < 0.6 ? kFront : kBack;
    if (march) p.vx = p.way * kPace * 0.5;
  }
  void set(One &p, int doing, double seconds) { p.doing = doing, p.until = time + seconds; }

  /* `many`: how many there should be */
  void step(const World &w, double dt, int many) {
    if (w.w <= 0 || w.h <= 0) return;
    dt = std::max(0.0, std::min(0.05, dt));
    time += dt;
    if ((int)all.size() < many && time >= next) spawn(w), next = time + (march ? 0.9 : visits ? 1.0 + 4.0 * rnd() : 0.5 + 1.2 * rnd());
    if ((int)all.size() > many) all.resize((size_t)std::max(0, many));
    for (One &p : all) {
      p.phase += dt;
      if (visits && !p.leaving && p.doing != kFall && time >= p.home) {   /* off it goes, by the nearest side or, from a window, down and out */
        p.leaving = true, p.through = !p.floor && rnd() < 0.55;
        p.way = p.x < w.w * 0.5 ? -1 : 1;
        if (p.doing != kClimb) set(p, kWalk, 99.0);
      }
      double goal = p.depth;
      if (p.doing == kFall) {
        p.vy = std::min(march ? kLeafFall : kMostFall, p.vy + (march ? 0.25 : 1.0) * kGravity * dt);
        const double was = p.y;
        p.x += p.vx * dt, p.y += p.vy * dt;
        if (p.leaving && p.through) {   /* nothing stops it */
          p.gone = p.y > w.h + w.size * 1.5;
          p.depth += (p.lane - p.depth) * (1.0 - std::exp(-dt / 0.12));
          continue;
        }
        if (p.leaving && (p.x < -w.size || p.x > w.w + w.size)) p.gone = true;
        if (p.leaving) {
        } else if (p.x < 0) p.x = 0, p.way = 1, p.vx = std::fabs(p.vx);
        if (p.x > w.w) p.x = w.w, p.way = -1, p.vx = -std::fabs(p.vx);
        goal = p.lane;
        if (p.vy > 0 && !p.leaving)   /* the first top it goes through, of those it may land on */
          for (size_t k = w.ledges.size(); k-- > 0;) {
            const Ledge &l = w.ledges[k];
            if (l.depth > p.lane || p.x < l.x || p.x > l.x + l.w || was > l.y + 1.0 || p.y < l.y || l.y < w.size * 0.7 || !seen(w, k, p.x)) continue;
            p.on = l.id, p.y = l.y, p.vx = p.vy = 0;
            set(p, kWalk, 2.0 + 5.0 * rnd());
            break;
          }
        if (p.doing == kFall && p.y >= w.floorY) {
          p.y = w.floorY, p.vx = p.vy = 0, p.floor = true, p.on.clear();
          set(p, kWalk, 2.0 + 5.0 * rnd());
        }
      } else {
        const Ledge *l = p.floor ? nullptr : find(w, p.on);
        if (!p.floor && !l) {   /* its window went away */
          leap(p, 0.0);
          continue;
        }
        if (l) {
          if (p.doing != kClimb) {
            if (std::fabs(l->y - p.y) > 90.0 || p.x < l->x - 60.0 || p.x > l->x + l->w + 60.0) {   /* it was taken from under its feet */
              leap(p, 0.0);
              continue;
            }
            p.y = l->y;
          }
          goal = std::min(kFront, l->depth + kOver);
        } else {
          p.y = w.floorY;
          goal = kFront;
        }
        if (p.doing == kClimb) {   /* up the side of a window */
          p.x = p.way > 0 ? l->x : l->x + l->w;
          p.y -= kClimbPace * dt;
          size_t k = (size_t)(l - w.ledges.data());
          if (p.y <= l->y) {
            p.y = l->y, p.x += p.way * 4.0;
            set(p, kWalk, 2.0 + 4.0 * rnd());
            if (!seen(w, k, p.x)) leap(p, 120.0);
          }
        } else if (p.doing == kWalk) {
          const double before = p.x;
          p.x += p.way * kPace * dt;
          if (l) {
            const size_t k = (size_t)(l - w.ledges.data());
            const bool off = p.x < l->x || p.x > l->x + l->w, hidden = !off && !seen(w, k, p.x + p.way * 6.0);
            if (p.leaving) {
              if (off || hidden) leap(p, rnd() < 0.5 ? 0.0 : 200.0), p.lane = hidden ? kFront : p.lane;
              if (p.x < -w.size || p.x > w.w + w.size) p.gone = true;
            } else if (off || p.x < 0 || p.x > w.w) {   /* the end: back, or off it */
              if (!off || (!march && rnd() < 0.35)) p.x = before, p.way = -p.way;
              else leap(p, march || (visits && rnd() < 0.5) ? 0.0 : 180.0 + 160.0 * rnd());
            } else if (hidden) {   /* another window covers the way: back, or over it */
              p.x = before;
              if (march || rnd() < 0.5) p.way = -p.way;
              else leap(p, 420.0);
            }
          } else {
            if (p.leaving) p.gone = p.x < -w.size || p.x > w.w + w.size;
            else if (visits && (p.x < 0 || p.x > w.w)) {
              if (p.way < 0 ? p.x < 0 : p.x > w.w) p.way = -p.way;   /* it was coming in, or turns back */
            } else if (p.x < 0 || p.x > w.w) {   /* out by a side, and down again from the top; or back */
              if (march || rnd() < 0.75) {
                drop(p, w);
                continue;
              }
              p.x = before, p.way = -p.way;
            }
            for (size_t k = w.ledges.size(); !p.leaving && k-- > 0;) {   /* it comes to the side of a window that reaches down to it */
              const Ledge &o = w.ledges[k];
              const double side = p.way > 0 ? o.x : o.x + o.w;
              if ((before - side) * (p.x - side) > 0.0 || o.y > p.y - w.size || o.y + o.h < p.y - w.size * 0.5 || o.y < w.size * 0.7) continue;
              if (!march && rnd() < 0.55) p.on = o.id, p.floor = false, set(p, kClimb, 99.0);
              else if (march || rnd() < 0.5) p.way = -p.way;
              break;
            }
          }
          if (p.doing == kWalk && time >= p.until && !march && !p.leaving) {   /* something else */
            const double r = rnd();
            if (r < 0.45) set(p, kStand, 0.8 + 1.6 * rnd());
            else if (r < 0.60) set(p, kDance, 1.5 + 2.0 * rnd());
            else if (r < 0.90 || p.floor) p.way = -p.way, p.until = time + 4.0 + 6.0 * rnd();
            else leap(p, 260.0 + 160.0 * rnd());
          }
        } else if (time >= p.until) {
          if (rnd() < 0.4) p.way = -p.way;
          set(p, kWalk, 2.0 + 5.0 * rnd());
        }
      }
      p.depth += (goal - p.depth) * (1.0 - std::exp(-dt / 0.12));
    }
    all.erase(std::remove_if(all.begin(), all.end(), [](const One &p) { return p.gone; }), all.end());
  }
};

/* the ones that hide behind a window and peek: a skeleton («you can add a sketleton hiding behind a window too, as in the video»), or the head of a
   kitten. First the fingers on the edge, then the head, that looks to both sides; it hides at once, peeks once more or goes to another window.
   (2.6.27) A skeleton is never bigger than its window allows: Rodolfo saw big ones peeking in the middle of the screen, from beside small
   windows, because its size came only from how near the window was */
constexpr double kSkeletonReach = 0.26;    /* how far a skeleton's skull and hat come out of its edge, in its heights (skeletons.frag, peeker) */
constexpr double kSkeletonAlong = 0.50;    /* how much of its edge its fingers and head take up, in its heights */
constexpr double kSkeletonOfSide = 1.0 / 3.0;   /* at most this much of the window's side */
/* (2.6.27) what of a skeleton stays behind its window, in its heights (skeletons.frag, peeker): its window has to cover all of it, or a
   body hangs in the air past the window's far side or its ends. Peeking from a side: kSideIn into the window, kSideUp above the point it
   peeks from and kSideDown below it. Over the top: kTopIn down into the window, kTopAcross to each side */
constexpr double kSideIn = 0.50, kSideUp = 0.25, kSideDown = 0.50, kTopIn = 0.65, kTopAcross = 0.27;
/* (3.0.46) a window's side is the screen's own when it is this near its edge, in widths of the screen (a maximized or tiled window); and
   how much nearer than its window a kitten that peeks in from there is, so that it is seen over it */
constexpr double kAtEdge = 0.004, kInwardNear = 0.03;
/* a skeleton's height at that depth, in widths of the screen, as skeletons.frag draws it */
inline double skeletonTall(double depth) { return 0.050 + 0.090 * depth; }

struct Hider {
  std::string behind;   /* the window; empty = none now */
  int kind = 0;         /* 0 a skeleton, 1 a kitten */
  int side = 1;         /* where it peeks from: 1 the right side, -1 the left one, 0 over the top */
  /* (3.0.46) a kitten at a side of its window that is the screen's edge (a maximized window): there is no outside there, so it peeks in
     from beyond the screen, over the window. Rodolfo: «en ventana maximizada el wallpaper de gatos solo los muestra en el panel, no en los
     laterales donde también hay ventana» */
  bool inward = false;
  int look = 0, gaze = 0;   /* which one it is; and where it looks: 0 ahead, 1 to the left, 2 to the right */
  double along = 0.5;   /* where of that side, from 0 to 1 */
  double x = 0, y = 0, depth = 0, out = 0, time = 0, rest = 1.0, stay = 3.0, reach = 0;
  double scale = 1.0;   /* a skeleton: how much of skeletonTall(depth) it keeps, so that it fits its window (1 = all) */
  bool again = false;
  uint32_t seed = 88675123u;

  double rnd() {
    seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
    return (double)(seed % 100000u) / 100000.0;
  }
  /* is that point seen, or does a window over the `k`-th cover it? */
  static bool clear(const World &w, size_t k, double x, double y) {
    if (x < 0 || x >= w.w || y < 0 || y >= w.floorY) return false;
    for (size_t j = k + 1; j < w.ledges.size(); j++) {
      const Ledge &o = w.ledges[j];
      if (x >= o.x && x < o.x + o.w && y >= o.y && y < o.y + o.h) return false;
    }
    return true;
  }
  /* (3.0.46) that side of the window is the screen's edge */
  static bool atEdge(const World &w, const Ledge &l, int side) {
    const double near = std::max(2.0, kAtEdge * w.w);
    return side > 0 ? std::fabs(l.x + l.w - w.w) <= near : side < 0 ? std::fabs(l.x) <= near : false;
  }
  /* the way its head comes out: 1 to the right, -1 to the left, 0 up */
  int facing() const { return inward ? -side : side; }
  /* the scale of a skeleton at that window, side and place along it: at most kSkeletonOfSide of the side it peeks along, and with all that
     stays behind inside the window; quantized down to 1/32 as the weave gets it (addHider) */
  static double fit(const Ledge &l, int side, double along, double depth, double sw) {
    const double tall = skeletonTall(depth) * sw;
    double most = (side == 0 ? l.w : l.h) * kSkeletonOfSide / kSkeletonAlong;
    if (side == 0) most = std::min({most, l.h / kTopIn, std::min(along, 1.0 - along) * l.w / kTopAcross});
    else most = std::min({most, l.w / kSideIn, along * l.h / kSideUp, (1.0 - along) * l.h / kSideDown});
    return tall <= most ? 1.0 : std::max(0.0, std::floor(32.0 * most / tall) / 32.0);
  }
  void place(const Ledge &l, double sw = 0) {
    x = side == 0 ? l.x + along * l.w : side > 0 ? l.x + l.w : l.x;
    y = side == 0 ? l.y : l.y + along * l.h;
    depth = std::max(0.02, l.depth - 0.02);
    if (inward) x = side > 0 ? std::min(x, sw > 0 ? sw : x) : std::max(x, 0.0), depth = std::min(0.97, l.depth + kInwardNear);
    if (kind == 0 && sw > 0) scale = fit(l, side, along, depth, sw);
  }
  /* how far out of its edge it comes, in points */
  double outward(double head, double sw) const { return kind == 0 ? kSkeletonReach * tall(sw) : head; }
  /* (2.6.27) still where it may peek: what it comes out into is seen, inside the screen, and not covered by a window over its own */
  bool anchored(const World &w, size_t k, double head) const {
    const double ox = facing() * head, oy = side == 0 ? -head : 0.0;
    /* one that peeks in has the screen's edge behind it, not its window */
    return clear(w, k, x + ox, y + oy) && clear(w, k, x + ox * 0.1, y + oy * 0.1) && (inward || clear(w, k, x - ox * 0.3, y - oy * 0.3));
  }
  /* how tall it is drawn, in points */
  double tall(double sw) const { return skeletonTall(depth) * scale * sw; }
  void leave() { behind.clear(), out = 0, again = false, inward = false, rest = 1.5 + 3.5 * rnd(); }
  void begin() { time = 0, reach = 0.55 + 0.45 * rnd(), stay = 1.6 + 1.8 * rnd(); }

  /* `head`: how much of a kitten comes out at most, in points (a skeleton's comes from its size); `other`: the one that peeks at the same
     time; never from the same window, nor from the same side */
  void step(const World &w, double dt, double head, const Hider *other = nullptr) {
    time += dt;
    const Ledge *l = behind.empty() ? nullptr : Crowd::find(w, behind);
    if (!l) {
      if (!behind.empty()) leave();
      rest -= dt;
      if (rest > 0 || w.ledges.empty()) return;
      rest = 0.4;
      const size_t k = std::min(w.ledges.size() - 1, (size_t)(rnd() * (double)w.ledges.size()));
      const Ledge &o = w.ledges[k];
      const double r = rnd();
      side = r < 0.34 ? -1 : r < 0.68 ? 1 : 0;
      along = side == 0 ? 0.15 + 0.70 * rnd() : 0.20 + 0.50 * rnd();
      /* (3.0.46) a maximized window may have one at each side of the screen */
      const bool in = kind == 1 && !w.full && atEdge(w, o, side);
      if (other && !other->behind.empty() && ((other->behind == o.id && !(in && other->inward)) || other->side == side)) return;
      if (kind == 0) {   /* too small a window for even a little one */
        const double d = std::max(0.02, o.depth - 0.02), s = fit(o, side, along, d, w.w);
        if (s < 0.40) return;
        head = kSkeletonReach * skeletonTall(d) * s * w.w;
      }
      if (o.w < head * 2.5 || o.h < head * 2.5) return;
      inward = in;
      place(o, w.w);
      if (!anchored(w, k, head)) return;
      behind = o.id, look = (int)(rnd() * 8.0), again = rnd() < 0.6;
      begin();
      l = &w.ledges[k];
    }
    place(*l, w.w);
    /* (3.0.46) its window is no longer at the screen's edge, or something went to full screen: it goes */
    if (inward && (w.full || !atEdge(w, *l, side))) {
      leave();
      return;
    }
    /* (2.6.27) its window moved, shrank or went under another one: it hides at once, rather than stay out in the air */
    if (kind == 0 && (scale < 0.40 || !anchored(w, (size_t)(l - w.ledges.data()), outward(head, w.w)))) {
      leave();
      return;
    }
    const double in = kind == 0 ? 0.9 : 1.2, t = time;
    const auto ease = [](double v) { return v <= 0 ? 0.0 : v >= 1 ? 1.0 : v * v * (3.0 - 2.0 * v); };
    out = t < in ? ease(t / in) * reach : t < in + stay ? reach : reach * (1.0 - ease((t - in - stay) / 0.16));
    const double s = t - in;
    gaze = s < 0.25 || s > stay - 0.2 ? 0 : s < 0.25 + (stay - 0.45) * 0.5 ? (facing() >= 0 ? 2 : 1) : (facing() >= 0 ? 1 : 2);
    if (t > in + stay + 0.2) {
      if (t < in + stay + 1.1 && again) return;
      if (again) again = false, begin(), reach = 1.0;   /* once more, the whole head */
      else leave();
    }
  }
};

/* (2.6.27) the big skeletons that peek in from the edges of the screen now and then, which skeletons.frag drew by itself until 2.6.25.
   Moved here so that they can be tested, and kept to the edges: `slot` 0 from the left or the right side, 1 from the bottom (the floor), never from its middle third. Their size comes from the screen's shorter side, so that they never come far into it */
constexpr double kEdgeCycle = 13.0, kEdgeShown = 8.0;
constexpr double kEdgeInto = 0.22;   /* at most this much of the screen's shorter side comes into it */
constexpr double kEdgeDepth = 0.92;
inline double edgeMostTall(const World &w) { return kEdgeInto * std::min(w.w, w.floorY) / kSkeletonReach; }

struct EdgePeeker {
  int slot = 0;
  int side = 1;          /* 1 it comes in from the left edge (and looks to the right), -1 from the right one, 0 from the bottom */
  int look = 0, gaze = 0;
  double x = 0, y = 0, tall = 0, out = 0;   /* its place on the edge and its height, in points */
  double time = 0, gazeAt = 0;
  bool shown = false;
  uint32_t seed = 362436069u;

  double rnd() {
    seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
    return (double)(seed % 100000u) / 100000.0;
  }
  void choose(const World &w) {
    const double most = edgeMostTall(w);
    tall = most * (0.65 + 0.35 * rnd());
    look = (int)(rnd() * 8.0);
    if (slot == 1) {   /* from the bottom, at one of its outer thirds; its hands within that third */
      side = 0, y = w.floorY;
      const double half = 0.26 * tall, lo = 0.04 * w.w + half, hi = std::max(lo, w.w / 3.0 - half);
      const double from = lo + (hi - lo) * rnd();
      x = rnd() < 0.5 ? from : w.w - from;
    } else {
      side = rnd() < 0.5 ? 1 : -1, x = side > 0 ? 0.0 : w.w;
      y = (0.58 + 0.28 * rnd()) * w.floorY;
    }
  }
  void step(const World &w, double dt) {
    if (time == 0) time = 6.5 * slot;   /* the two, at their own moments */
    time += dt;
    const double ph = std::fmod(time, kEdgeCycle);
    if (ph > kEdgeShown) {
      shown = false, out = 0;
      return;
    }
    if (!shown) shown = true, choose(w), gazeAt = 0;
    const auto ease = [](double a, double b, double v) { v = std::max(0.0, std::min(1.0, (v - a) / (b - a))); return v * v * (3.0 - 2.0 * v); };
    out = ease(0.0, 1.6, ph) * (1.0 - ease(6.4, 8.0, ph));
    if (ph >= gazeAt) gaze = (int)(3.0 * rnd()), gazeAt = ph + 1.4;
  }
};

/* for the weave, like the rest. Its place is that of the edge. Bits 10 to 14 of a skeleton's code: its scale in 32nds (0 = whole), or, for
   one at the edge of the screen (128), its height in 0.02 of the screen's width */
inline void addHider(const Hider &h, double ox, double oy, double sw, std::vector<float> &out) {
  if (h.behind.empty() || h.out <= 0.001) return;
  const int n = h.kind == 0 && h.scale < 1.0 ? std::max(1, std::min(31, (int)std::lround(32.0 * h.scale))) : 0;
  out.push_back((float)((h.x - ox) / sw)), out.push_back((float)((h.y - oy) / sw)), out.push_back((float)h.depth);
  out.push_back((float)(h.gaze + (h.side == 0 ? 4 : 0) + 8 * (h.look & 7) + (h.facing() >= 0 ? 64 : 0) + (h.kind == 1 ? 256 : 0) + 512 + 1024 * n) +
                (float)std::min(0.998, h.out));
}
inline void addEdge(const EdgePeeker &e, double sw, std::vector<float> &out) {
  if (!e.shown || e.out <= 0.001 || sw <= 0) return;
  const int n = std::max(1, std::min(31, (int)std::floor(e.tall / sw / 0.02)));
  out.push_back((float)(e.x / sw)), out.push_back((float)(e.y / sw)), out.push_back((float)kEdgeDepth);
  out.push_back((float)(e.gaze + (e.side == 0 ? 4 : 0) + 8 * (e.look & 7) + (e.side >= 0 ? 64 : 0) + 128 + 512 + 1024 * n) + (float)std::min(0.998, e.out));
}
/* the far ones first */
inline void sortFolk(std::vector<float> &folk) {
  std::vector<std::array<float, 4>> all(folk.size() / 4);
  for (size_t k = 0; k < all.size(); k++) std::copy_n(folk.begin() + (long)(4 * k), 4, all[k].begin());
  std::stable_sort(all.begin(), all.end(), [](const std::array<float, 4> &a, const std::array<float, 4> &b) { return a[2] < b[2]; });
  for (size_t k = 0; k < all.size(); k++) std::copy_n(all[k].begin(), 4, folk.begin() + (long)(4 * k));
}

/* for the weave: four numbers each (folk, in weave.frag). `sw`: the screen's width */
inline std::vector<float> packed(const Crowd &c, double ox, double oy, double sw) {
  std::vector<const One *> order;
  for (const One &p : c.all) order.push_back(&p);
  std::stable_sort(order.begin(), order.end(), [](const One *a, const One *b) { return a->depth < b->depth; });
  std::vector<float> out;
  for (const One *p : order) {
    const double rate = p->doing == kFall ? (c.march ? 0.7 : 2.2) : p->doing == kDance ? 1.6 : p->doing == kStand ? 0.5 : 2.0;
    const double step = p->phase * rate + p->look * 0.37;
    out.push_back((float)((p->x - ox) / sw)), out.push_back((float)((p->y - oy) / sw)), out.push_back((float)p->depth);
    out.push_back((float)(p->doing + 8 * (p->look & 7) + (p->way > 0 ? 64 : 0) + (c.kind == 1 ? 128 : c.kind == 2 ? 256 : 0)) + (float)std::min(0.998, step - std::floor(step)));
  }
  return out;
}

/* (2.6.27) a window, in points of the desktop (logical, with its scale applied, as the compositor gives them), as one of the ledges of the
   output at ox, oy of ow x oh points: relative to it, and only if some of it is on it. Its edges stay where they are, also past the output's
   (a window across two monitors), so that nothing peeks from an edge that is not there */
inline bool ledgeOn(const std::string &id, double x, double y, double w, double h, double depth, double ox, double oy, double ow, double oh, Ledge &out) {
  if (w <= 0 || h <= 0 || x + w <= ox || y + h <= oy || x >= ox + ow || y >= oy + oh) return false;
  out = {id, x - ox, y - oy, w, h, depth};
  return true;
}
/* (2.6.27) the screen alone, when its windows cannot be known: they go about it, and the skeletons peek from its edges */
inline World bareScreen(double w, double h) {
  World s;
  s.w = w, s.h = h, s.floorY = h, s.size = 0.030 * w;
  return s;
}
/* (2.6.27) whether skeletons.frag draws one that peeks (keep the two the same): with a window on the whole screen (`overWindows` false, the
   weave's how.z) none beside the windows, but those at the screen's edges still peek in, as they always did */
inline bool peekDrawn(int code, double depth, bool overWindows) { return depth >= 0.0 && ((code & 128) != 0 || overWindows); }

/* all of them for a screen saver (screensavers::One::folk): 1 penguins, 2 rodents, 3 kittens, 4 only those that peek */
struct Troupe {
  Crowd crowd;
  Hider hiders[2];
  EdgePeeker edges[2];

  std::vector<float> step(const World &w, int folk, int many, double speed, double dt) {
    const int what = folk == 2 ? 1 : folk == 3 ? 2 : 0, peeking = folk < 3 ? 0 : many < 60 ? 1 : 2;
    for (int k = 0; k < peeking; k++) {   /* each one at its own moment, and not two from the same side */
      Hider &h = hiders[k];
      h.kind = folk == 3 ? 1 : 0;
      if (h.time == 0) h.seed += 7919u * (uint32_t)k, h.rest += 2.3 * k;
      h.step(w, dt, (h.kind == 1 ? 0.30 * 0.030 : 0.20 * 0.110) * w.w, peeking > 1 ? &hiders[1 - k] : nullptr);
    }
    if (what != crowd.kind || folk == 4) crowd = Crowd{}, crowd.kind = what, crowd.march = what == 1, crowd.visits = what == 2;
    if (folk != 4) crowd.step(w, dt * speed, std::max(1, std::min(22, many * 12 / 100)));
    std::vector<float> out = packed(crowd, 0, 0, w.w);
    for (int k = 0; k < peeking; k++) addHider(hiders[k], 0, 0, w.w, out);
    for (int k = 0; folk == 4 && k < 2; k++) {   /* the skeletons, also from the edges of the screen, with windows or without */
      EdgePeeker &e = edges[k];
      e.slot = k;
      if (e.time == 0) e.seed += 104729u * (uint32_t)k;
      e.step(w, dt);
      addEdge(e, w.w, out);
    }
    sortFolk(out);
    return out;
  }
};

}  // namespace penguins
