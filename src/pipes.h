/* pipes.h — (2.0) the pipes of their screen saver. Rodolfo: «haz uno de pipes, como los de windows, pero donde los tubos aparezcan en planos aprovechando la
   profundidad»: they grow by cells in five planes, each one at its depth, and now and then go from one to the next. What there is in each cell goes to the
   card as a small picture (screensavers/pipes.frag says what each colour of it is). Alone: tools/prueba_pipes.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <vector>

namespace pipes {

constexpr int kW = 32, kH = 20, kPlanes = 5;
/* the sides of a cell: to the right, the left, down, up, to the nearer plane, to the farther one; and none */
enum Side { kRight, kLeft, kDown, kUp, kNear, kFar, kNone };
inline Side opposite(Side s) { return s == kNone ? kNone : (Side)(s ^ 1); }

struct Cell {
  int owner = -1;
  Side in = kNone, out = kNone;
  bool ball = false;
  float done = 0;   /* how much of it is there, from 0 to 1 */
};
struct Pipe {
  int colour = 0, id = 0;
  std::deque<int> cells;   /* from its beginning */
  bool growing = true, leaving = false;
  float eaten = 0;
};

/* (2.2) a window, which the pipes go around: in widths of the screen, as the drawing measures, and how near it is (saver_windows.h) */
struct Hole {
  float x = 0, y = 0, w = 0, h = 0, near = 0;
};
/* where each plane is and how big its cells are, as screensavers/head.glsl and pipes.frag have them with the windows in sight: layerAt(l, 3) and
   cellAt(l). `over`: nothing is at full screen, so the nearest plane comes out */
inline float planeNear(int l, bool over) { return l < 3 ? 0.05f + 0.31f * (float)l / 4.0f : l == 3 ? 0.68f : over ? 0.86f : -1.0f; }
inline float cellSize(int l) { return 0.034f + 0.052f * (float)l / 4.0f; }

struct Field {
  std::vector<Cell> cells{(size_t)(kW * kH * kPlanes)};
  std::vector<uint8_t> blocked = std::vector<uint8_t>((size_t)(kW * kH * kPlanes), 0);   /* (2.2) in front of a window: no pipe goes there */
  std::deque<Pipe> all;
  uint32_t seed = 1180217u;
  int nextId = 0;
  double wait = 0;

  double rnd() {
    seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
    return (double)(seed % 100000u) / 100000.0;
  }
  static int at(int x, int y, int l) { return (l * kH + y) * kW + x; }
  /* the cell on that side, or -1 */
  static int next(int c, Side s) {
    int x = c % kW, y = c / kW % kH, l = c / kW / kH;
    if (s == kRight) x++;
    else if (s == kLeft) x--;
    else if (s == kDown) y++;
    else if (s == kUp) y--;
    else if (s == kNear) l++;
    else if (s == kFar) l--;
    else return -1;
    return x < 0 || y < 0 || l < 0 || x >= kW || y >= kH || l >= kPlanes ? -1 : at(x, y, l);
  }
  bool isFree(int c) const { return c >= 0 && cells[(size_t)c].owner < 0 && !blocked[(size_t)c]; }
  /* (2.2) the windows, which stay where they are: in the planes that would be seen over one, its cells are taken, and a pipe that is already
     there goes away. In the planes behind it the pipes go on, and the window hides them. `ratio`: the screen's height over its width */
  void around(const std::vector<Hole> &holes, float ratio, bool over) {
    std::fill(blocked.begin(), blocked.end(), (uint8_t)0);
    for (int l = 0; l < kPlanes; l++) {
      const float d = planeNear(l, over), size = cellSize(l);
      if (d < 0) continue;
      for (const Hole &h : holes) {
        if (h.near >= d + 0.004f) continue;   /* it is nearer than the plane: it hides the pipes there */
        /* the cells that touch it: the drawing puts cell g at the middle + (g - kW / 2) * size */
        const int x0 = std::max(0, (int)std::floor((h.x - 0.5f) / size + kW * 0.5f)), x1 = std::min(kW - 1, (int)std::floor((h.x + h.w - 0.5f) / size + kW * 0.5f));
        const int y0 = std::max(0, (int)std::floor((h.y - 0.5f * ratio) / size + kH * 0.5f)), y1 = std::min(kH - 1, (int)std::floor((h.y + h.h - 0.5f * ratio) / size + kH * 0.5f));
        for (int y = y0; y <= y1; y++)
          for (int x = x0; x <= x1; x++) blocked[(size_t)at(x, y, l)] = 1;
      }
    }
    for (Pipe &p : all)
      if (std::any_of(p.cells.begin(), p.cells.end(), [&](int c) { return blocked[(size_t)c] != 0; })) {
        if (p.growing && !p.cells.empty()) {
          Cell &k = cells[(size_t)p.cells.back()];
          k.out = kNone, k.ball = true;
        }
        p.growing = false, p.leaving = true;
      }
  }
  size_t used() const {
    size_t n = 0;
    for (const Pipe &p : all) n += p.cells.size();
    return n;
  }
  /* where it goes out of that cell, having come in by `in` */
  Side choose(int c, Side in, double &straight) {
    Side best = kNone;
    const Side ahead = opposite(in);
    straight = 0;
    if (ahead != kNone && isFree(next(c, ahead)) && rnd() < (ahead >= kNear ? 0.15 : 0.74)) return ahead;
    Side free[6];
    int n = 0;
    for (int s = 0; s < 6; s++)
      if ((Side)s != in && isFree(next(c, (Side)s)) && (s < kNear || rnd() < 0.35)) free[n++] = (Side)s;
    if (n) best = free[std::min(n - 1, (int)(rnd() * n))];
    return best;
  }
  void enter(Pipe &p, int c, Side in) {
    Cell &k = cells[(size_t)c];
    double straight = 0;
    k.owner = p.id, k.in = in, k.done = 0;
    k.out = choose(c, in, straight);
    k.ball = in == kNone || k.out == kNone || (k.out != opposite(in) && rnd() < 0.35);
    p.cells.push_back(c);
  }
  bool begin() {
    for (int t = 0; t < 60; t++) {
      const int c = at(2 + (int)(rnd() * (kW - 4)), 2 + (int)(rnd() * (kH - 4)), (int)(rnd() * kPlanes * 0.9999));
      if (!isFree(c)) continue;
      Pipe p;
      p.id = nextId++, p.colour = (int)(rnd() * 8.0) & 7;
      all.push_back(p);
      enter(all.back(), c, kNone);
      return true;
    }
    return false;
  }
  /* `cellsPerSecond`, how fast they grow; `many` at once; `most` cells in all: beyond that, the oldest ones go away from their beginning */
  void step(double dt, double cellsPerSecond, int many, size_t most) {
    dt = std::max(0.0, std::min(0.1, dt));
    int growing = 0;
    for (Pipe &p : all) growing += p.growing;
    wait -= dt;
    if (growing < many && wait <= 0) begin(), wait = 0.25 + 0.6 * rnd();
    for (Pipe &p : all) {
      if (!p.growing) continue;
      float left = (float)(dt * cellsPerSecond);
      while (left > 0 && p.growing) {
        const int c = p.cells.back();
        Cell &k = cells[(size_t)c];
        const float end = k.out == kNone ? 0.5f : 1.0f, take = std::min(left, end - k.done);
        k.done += take, left -= take;
        if (k.done < end) break;
        const int n = k.out == kNone ? -1 : next(c, k.out);
        if (!isFree(n) || p.cells.size() > 90) {   /* somebody else took it, or it is long enough */
          k.out = kNone, k.ball = true, p.growing = false;
          break;
        }
        enter(p, n, opposite(k.out));
      }
    }
    size_t n = used();
    for (Pipe &p : all) {
      if (p.growing) continue;
      if (n > most) p.leaving = true, n -= std::min(n, p.cells.size());
      if (!p.leaving) continue;
      const bool inFront = std::any_of(p.cells.begin(), p.cells.end(), [&](int c) { return blocked[(size_t)c] != 0; });
      p.eaten += (float)(dt * (inFront ? 90.0 : 26.0));   /* (2.2) one over a window goes quickly */
      while (p.eaten >= 1.0f && !p.cells.empty()) {
        cells[(size_t)p.cells.front()] = Cell{};
        p.cells.pop_front();
        p.eaten -= 1.0f;
      }
    }
    while (!all.empty() && std::any_of(all.begin(), all.end(), [](const Pipe &p) { return p.cells.empty(); }))
      all.erase(std::find_if(all.begin(), all.end(), [](const Pipe &p) { return p.cells.empty(); }));
  }
  /* kW x (kH * kPlanes), RGBA: where it comes in + 8 * where it goes out (7 = nothing here) · its colour + 8 if there is a ball · how much of it is there */
  void picture(std::vector<uint8_t> &rgba) const {
    rgba.assign(cells.size() * 4, 0);
    std::vector<int> colour((size_t)std::max(1, nextId), 0);
    for (const Pipe &p : all) colour[(size_t)p.id] = p.colour;
    for (size_t k = 0; k < cells.size(); k++) {
      const Cell &c = cells[k];
      rgba[k * 4] = (uint8_t)(c.owner < 0 ? 7 : (int)c.in + 8 * (int)c.out);
      rgba[k * 4 + 1] = (uint8_t)(c.owner < 0 ? 0 : colour[(size_t)c.owner] + (c.ball ? 8 : 0));
      rgba[k * 4 + 2] = (uint8_t)(255.0f * std::max(0.0f, std::min(1.0f, c.done)) + 0.5f);
      rgba[k * 4 + 3] = 255;
    }
  }
};

}  // namespace pipes
