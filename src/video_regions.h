/* video_regions.h — (2.0, in the making) the videos inside the windows of the desktop, for Full 3D mode. Rodolfo: «considera que debe percibir la
   profundidad de los videos en las ventanas que los tengan». A window goes whole at its depth (desk3d.h); where it has a video, the network is
   run on that part alone and its relief goes inside the window's depth.

   How it is told: in a small grey copy of the screen, in cells of 8 x 8 points, how often each cell changes over the last second and a half. A
   video changes over a large, full and well-shaped area and goes on doing so; typing, a cursor, a spinner or a progress bar change a few cells;
   scrolling and opening a menu change many for a moment. What is on top counts: a cell belongs to the window that is seen there. The box
   grows with what is seen to move and does not shrink while the video goes on (its still parts are video too), and it is kept a while if it stops
   (a still shot), or as long as it is paused (the player says it, mpris.h).
   MEASURED on 1 Dec in a separate KWin 6.8, with mpv playing at 24 in a 900 x 518 window over a terminal: told with 0.3 ms a look, 15 times per
   second, also with another window covering all but two strips; the network, on that part alone. What covers it is in the screen's capture, so
   the network has to be given the window's own capture (WindowCapture::start), where it comes whole.
   Alone: tools/prueba_desk3d.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace videoregions {

constexpr int kCell = 8;
constexpr float kChange = 2.6f;        /* mean change of a cell between two looks, in levels out of 255: grain of a compressed still picture does not reach it */
constexpr float kMoving = 0.40f;       /* part of the last looks in which the cell changed, for it to be of a video */
constexpr double kWindow = 1.5;        /* seconds the changes are counted over */
constexpr double kConfirm = 1.8;       /* and how long a box has to go on to be one: more than a scroll or a menu */
constexpr double kHold = 4.0;          /* without moving, and not known to be paused */
constexpr int kLeastW = 8, kLeastH = 5;/* in cells: 64 x 40 points of the small copy (about 510 x 320 of a 4K screen) */
constexpr float kFull = 0.42f;         /* of its cells, those that move */
constexpr float kWhole = 0.90f;        /* from that part of the window on, it is the whole window */

struct Box {   /* from 0 to 1 of the screen */
  double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  double area() const { return std::max(0.0, x1 - x0) * std::max(0.0, y1 - y0); }
};
inline double overlap(const Box &a, const Box &b) {
  const Box c{std::max(a.x0, b.x0), std::max(a.y0, b.y0), std::min(a.x1, b.x1), std::min(a.y1, b.y1)};
  const double i = c.area(), u = a.area() + b.area() - i;
  return u > 0.0 ? i / u : 0.0;
}
struct Region {
  std::string window;
  Box box;
  bool sure = false;   /* it has gone on long enough */
  double since = 0.0, lastMoved = 0.0;
  Box windowBox;       /* where its window was: if it moves or changes size, it is looked for again */
};

struct Finder {
  int cw = 0, ch = 0, w = 0, h = 0;
  std::vector<uint8_t> last;
  std::vector<float> often;   /* per cell, 0..1 */
  std::vector<std::string> whose;   /* and which window was seen there: what another one had moved says nothing of the one that covers it */
  std::vector<Region> regions;
  double lastLook = -1.0;

  void forget() { *this = Finder{}; }

  /* a window that moves takes its videos along (its size is the same) */
  void follow(const std::vector<std::string> &names, const std::vector<Box> &boxes) {
    for (Region &r : regions)
      for (size_t i = 0; i < names.size() && i < boxes.size(); i++) {
        const Box &b = boxes[i], &was = r.windowBox;
        if (names[i] != r.window || std::fabs((b.x1 - b.x0) - (was.x1 - was.x0)) > 0.002 || std::fabs((b.y1 - b.y0) - (was.y1 - was.y0)) > 0.002) continue;
        const double dx = b.x0 - was.x0, dy = b.y0 - was.y0;
        r.box = {r.box.x0 + dx, r.box.y0 + dy, r.box.x1 + dx, r.box.y1 + dy};
        r.windowBox = b;
      }
  }

  /* a look. `grey`: w x h. `who`: for each cell (cellsW() x cellsH()), which window is seen there (an index of `names`; -1 = none). `boxes`: where
     each window is, from 0 to 1. `paused`: the windows whose player says it is paused */
  void look(const uint8_t *grey, int nw, int nh, const std::vector<int> &who, const std::vector<std::string> &names, const std::vector<Box> &boxes,
            const std::vector<std::string> &paused, double now) {
    follow(names, boxes);
    if (nw != w || nh != h || (int)last.size() != nw * nh) {
      w = nw, h = nh, cw = nw / kCell, ch = nh / kCell;
      last.assign(grey, grey + (size_t)nw * nh);
      often.assign((size_t)cw * ch, 0.0f);
      whose.assign((size_t)cw * ch, std::string());
      lastLook = now;
      return;
    }
    const double dt = std::max(1e-3, now - lastLook);
    lastLook = now;
    const float keep = (float)std::exp(-dt / (kWindow / 2.0));
    for (int cy = 0; cy < ch; cy++)
      for (int cx = 0; cx < cw; cx++) {
        int sum = 0;
        for (int y = cy * kCell; y < (cy + 1) * kCell; y++)
          for (int x = cx * kCell; x < (cx + 1) * kCell; x++) sum += std::abs((int)grey[(size_t)y * w + x] - (int)last[(size_t)y * w + x]);
        float &o = often[(size_t)cy * cw + cx];
        const size_t k = (size_t)cy * cw + cx;
        const int i = k < who.size() ? who[k] : -1;
        const std::string mine = i >= 0 && i < (int)names.size() ? names[(size_t)i] : std::string();
        if (mine != whose[k]) whose[k] = mine, o = 0.0f;
        else o = keep * o + (1.0f - keep) * ((float)sum / (float)(kCell * kCell) > kChange ? 1.0f : 0.0f);
      }
    std::copy(grey, grey + (size_t)w * h, last.begin());

    /* the windows that changed size or went: their videos are looked for again (those that moved, see follow) */
    auto indexOf = [&](const std::string &n) { return (int)(std::find(names.begin(), names.end(), n) - names.begin()); };
    regions.erase(std::remove_if(regions.begin(), regions.end(),
                                 [&](const Region &r) {
                                   const int i = indexOf(r.window);
                                   return i >= (int)names.size() || overlap(boxes[(size_t)i], r.windowBox) < 0.985;
                                 }),
                  regions.end());

    /* what moves together in one window; and, for a video another window covers in part, all that moves in it */
    struct Blob { int owner, x0, y0, x1, y1, n; };
    std::vector<Blob> blobs;
    std::map<int, Blob> all;
    std::vector<int> mark((size_t)cw * ch, -1);
    std::vector<int> todo;
    for (int start = 0; start < cw * ch; start++) {
      const int owner = start < (int)who.size() ? who[(size_t)start] : -1;
      if (mark[(size_t)start] >= 0 || owner < 0 || often[(size_t)start] < kMoving) continue;
      Blob b{owner, cw, ch, -1, -1, 0};
      todo.assign(1, start), mark[(size_t)start] = start;
      while (!todo.empty()) {
        const int c = todo.back();
        todo.pop_back();
        const int cx = c % cw, cy = c / cw;
        b.n++, b.x0 = std::min(b.x0, cx), b.x1 = std::max(b.x1, cx), b.y0 = std::min(b.y0, cy), b.y1 = std::max(b.y1, cy);
        for (int dy = -2; dy <= 2; dy++)   /* across a cell that stands still */
          for (int dx = -2; dx <= 2; dx++) {
            const int nx = cx + dx, ny = cy + dy;
            if (nx < 0 || ny < 0 || nx >= cw || ny >= ch) continue;
            const size_t k = (size_t)ny * cw + nx;
            if (mark[k] < 0 && k < who.size() && who[k] == owner && often[k] >= kMoving) mark[k] = start, todo.push_back((int)k);
          }
      }
      blobs.push_back(b);
      if (b.n >= 6) {
        const auto [it, first] = all.emplace(owner, b);
        if (!first) {
          Blob &u = it->second;
          u.x0 = std::min(u.x0, b.x0), u.y0 = std::min(u.y0, b.y0), u.x1 = std::max(u.x1, b.x1), u.y1 = std::max(u.y1, b.y1), u.n += b.n;
        }
      }
      /* a bit of a video that is known keeps it alive, however little is seen of it */
      for (Region &r : regions)
        if (r.sure && r.window == names[(size_t)owner] && (b.x0 + 0.5) * kCell / w >= r.box.x0 && (b.x1 + 0.5) * kCell / w <= r.box.x1 && (b.y0 + 0.5) * kCell / h >= r.box.y0 && (b.y1 + 0.5) * kCell / h <= r.box.y1 && b.n >= 3)
          r.lastMoved = now;
    }
    for (const auto &u : all) blobs.push_back(u.second);
    for (const Blob &m : blobs) {
      const int bw = m.x1 - m.x0 + 1, bh = m.y1 - m.y0 + 1;
      const double shape = (double)bw / std::max(1, bh);
      if (bw < kLeastW || bh < kLeastH || shape < 0.4 || shape > 4.2) continue;
      int seen = 0;   /* of its box, what is seen of that window: what covers it does not count against it */
      for (int cy = m.y0; cy <= m.y1; cy++)
        for (int cx = m.x0; cx <= m.x1; cx++) seen += who[(size_t)cy * cw + cx] == m.owner;
      if (seen < kLeastW * kLeastH || (float)m.n / (float)seen < kFull) continue;
      Box b{(double)(m.x0 * kCell) / w, (double)(m.y0 * kCell) / h, (double)((m.x1 + 1) * kCell) / w, (double)((m.y1 + 1) * kCell) / h};
      const Box &win = boxes[(size_t)m.owner];
      b.x0 = std::max(b.x0, win.x0), b.y0 = std::max(b.y0, win.y0), b.x1 = std::min(b.x1, win.x1), b.y1 = std::min(b.y1, win.y1);
      Region *same = nullptr;
      for (Region &r : regions)
        if (r.window == names[(size_t)m.owner] && (overlap(r.box, b) > 0.35 || (b.x0 >= r.box.x0 - 0.02 && b.x1 <= r.box.x1 + 0.02 && b.y0 >= r.box.y0 - 0.02 && b.y1 <= r.box.y1 + 0.02))) same = &r;
      if (!same) {
        regions.push_back({names[(size_t)m.owner], b, false, now, now, win});
        same = &regions.back();
      } else {
        same->box = {std::min(same->box.x0, b.x0), std::min(same->box.y0, b.y0), std::max(same->box.x1, b.x1), std::max(same->box.y1, b.y1)};
        same->lastMoved = now;
      }
      if (same->box.area() > kWhole * win.area()) same->box = win;
      if (now - same->since >= kConfirm) same->sure = true;
    }
    regions.erase(std::remove_if(regions.begin(), regions.end(),
                                 [&](const Region &r) {
                                   const bool held = r.sure && std::find(paused.begin(), paused.end(), r.window) != paused.end();
                                   return !held && now - r.lastMoved > (r.sure ? kHold : 0.7);
                                 }),
                  regions.end());
  }
};

/* which window is seen in each cell, from the stack (bottom to top): for look() */
inline std::vector<int> seenIn(int cw, int ch, const std::vector<Box> &boxes) {
  std::vector<int> who((size_t)std::max(0, cw) * (size_t)std::max(0, ch), -1);
  for (size_t i = 0; i < boxes.size(); i++)
    for (int cy = 0; cy < ch; cy++)
      for (int cx = 0; cx < cw; cx++) {
        const double x = (cx + 0.5) / cw, y = (cy + 0.5) / ch;
        if (x >= boxes[i].x0 && x < boxes[i].x1 && y >= boxes[i].y0 && y < boxes[i].y1) who[(size_t)cy * cw + cx] = (int)i;
      }
  return who;
}

}  // namespace videoregions
