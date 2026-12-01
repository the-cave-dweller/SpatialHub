/* pipes.h — (2.0) the pipes of their screen saver. Rodolfo: «haz uno de pipes, como los de windows, pero donde los tubos aparezcan en planos aprovechando la
   profundidad»: they grow by cells in five planes, each one at its depth, and now and then go from one to the next. What there is in each cell goes to the
   card as a small picture (screensavers/pipes.frag says what each colour of it is). Alone: tools/prueba_pipes.cpp */
#pragma once

#include <algorithm>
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

struct Field {
  std::vector<Cell> cells{(size_t)(kW * kH * kPlanes)};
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
  bool isFree(int c) const { return c >= 0 && cells[(size_t)c].owner < 0; }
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
      p.eaten += (float)(dt * 26.0);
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
