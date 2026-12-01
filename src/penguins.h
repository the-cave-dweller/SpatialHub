/* penguins.h — (2.0) penguins that drop from the top of the screen and go about on the windows. Rodolfo: «tambien trae el xpenguin de vuelta», «y que
   pueda caminar entre las ventanas». After the idea of the old XPenguins, with code and drawings of our own: they fall, land on the top of a
   window (where it is seen), walk along it, jump to the next one or off it, climb up the sides, stop to look and, now and then, dance. Each one is
   as far as what it walks on, so it goes between the windows: the ones nearer pass in front of it.
   And, «see if you can do a lemmings one too»: not that game's characters, its name or its look, but a troop of rodents of our own that comes down in a
   file from the same place, marches all to the same side, goes off the edges without a thought and comes down slowly under a leaf (`march`).
   Alone: tools/prueba_penguins.cpp */
#pragma once

#include <algorithm>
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
};

constexpr double kFront = 0.83, kBack = 0.46, kOver = 0.012;   /* in the air: in front of all, or among those behind; and how much nearer than its window it walks */
constexpr double kLeafFall = 120.0;   /* under a leaf */
constexpr double kGravity = 1500.0, kMostFall = 520.0, kPace = 62.0, kClimbPace = 48.0;

struct World {
  double w = 0, h = 0, floorY = 0;   /* the screen, and where the floor is (the panel's top) */
  double size = 48;                  /* how tall they are */
  std::vector<Ledge> ledges;
};

struct Crowd {
  std::vector<One> all;
  uint32_t seed = 2463534242u;
  double time = 0, next = 0;
  bool march = false;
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
    if ((int)all.size() < many && time >= next) spawn(w), next = time + (march ? 0.9 : 0.5 + 1.2 * rnd());
    if ((int)all.size() > many) all.resize((size_t)std::max(0, many));
    for (One &p : all) {
      p.phase += dt;
      double goal = p.depth;
      if (p.doing == kFall) {
        p.vy = std::min(march ? kLeafFall : kMostFall, p.vy + (march ? 0.25 : 1.0) * kGravity * dt);
        const double was = p.y;
        p.x += p.vx * dt, p.y += p.vy * dt;
        if (p.x < 0) p.x = 0, p.way = 1, p.vx = std::fabs(p.vx);
        if (p.x > w.w) p.x = w.w, p.way = -1, p.vx = -std::fabs(p.vx);
        goal = p.lane;
        if (p.vy > 0)   /* the first top it goes through, of those it may land on */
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
            if (off || p.x < 0 || p.x > w.w) {   /* the end: back, or off it */
              if (!off || (!march && rnd() < 0.35)) p.x = before, p.way = -p.way;
              else leap(p, march ? 0.0 : 180.0 + 160.0 * rnd());
            } else if (hidden) {   /* another window covers the way: back, or over it */
              p.x = before;
              if (march || rnd() < 0.5) p.way = -p.way;
              else leap(p, 420.0);
            }
          } else {
            if (p.x < 0 || p.x > w.w) {   /* out by a side, and down again from the top; or back */
              if (march || rnd() < 0.75) {
                drop(p, w);
                continue;
              }
              p.x = before, p.way = -p.way;
            }
            for (size_t k = w.ledges.size(); k-- > 0;) {   /* it comes to the side of a window that reaches down to it */
              const Ledge &o = w.ledges[k];
              const double side = p.way > 0 ? o.x : o.x + o.w;
              if ((before - side) * (p.x - side) > 0.0 || o.y > p.y - w.size || o.y + o.h < p.y - w.size * 0.5 || o.y < w.size * 0.7) continue;
              if (!march && rnd() < 0.55) p.on = o.id, p.floor = false, set(p, kClimb, 99.0);
              else if (march || rnd() < 0.5) p.way = -p.way;
              break;
            }
          }
          if (p.doing == kWalk && time >= p.until && !march) {   /* something else */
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
  }
};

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
    out.push_back((float)(p->doing + 8 * (p->look & 7) + (p->way > 0 ? 64 : 0) + (c.march ? 128 : 0)) + (float)std::min(0.998, step - std::floor(step)));
  }
  return out;
}

}  // namespace penguins
