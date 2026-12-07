/* covered_depth.h — what the game's depth holds but the picture does not show goes back to its surroundings.
   The depth a game gives DLSS is the 3D scene's, drawn before the interface. A menu or a card drawn over the scene covers
   it in the picture, but not in the depth: the objects behind the card keep their near depth and the weave pushes the
   card's pixels forward in their shape. MEASURED with NINJA GAIDEN 2 Black's item card (7 Dec): Ryu and the creature he
   rides, hidden under the card's bottom half, were an irregular near patch on the parchment next to «Detalles».
   A near object in the scene has a silhouette in the picture: where its depth steps, the colour changes too. A hidden one
   does not. So each near blob (what stands above a grey opening of the map, which keeps floors and walls, slopes included)
   is checked along its depth steps: when few of them have a colour edge within a couple of cells, the blob is not in the
   picture and it takes the opening's depth (the surface around it).
   It touches nothing of the system. Test: tools/test_covered_depth.cpp */
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace covered_depth {

struct Settings {
  float radius = 0.20f;      /* of the map's side: blobs narrower than about twice this are looked at */
  int rise = 10;             /* levels of 255 a blob has to stand above its surroundings */
  int step = 5;              /* levels of 255 between two neighbouring cells that make a depth step */
  int colourEdge = 8;        /* levels of 255 (largest channel, on the softened copy) between two neighbours: a colour edge */
  int reach = 2;             /* cells a colour edge may be off its depth step (pairing and the small copy's blur) */
  float supported = 0.50f;   /* share of the outline's depth steps with a colour edge from which it is in the picture */
  float hidden = 0.30f;      /* and up to which it is not at all (in between, part of the way) */
  float window = 0.06f;      /* of the map's side: how far around a cell its outline is looked at */
  float partly = 0.60f;      /* a blob with less support than this is (partly) hidden; with more, it is in the picture */
  float whole = 0.45f;       /* and with less than this, all of it: going cell by cell, a card's own drawings near the
                                hidden outline kept pieces of it (MEASURED: NINJA GAIDEN 2's card, 0.30; its scene in
                                sight, 0.91 to 1.00) */
  int minArea = 40;          /* cells: smaller blobs are left to the specks' filter */
  float large = 0.15f;       /* of the map: a blob this big is half the scene, not an object, and it needs less support */
  float largePartly = 0.40f, largeWhole = 0.30f;   /* (MEASURED: Raji's near half, 0.90 as a rule and 0.45 to 0.52 for a
                                                      moment while the camera turned) */
  int minSteps = 12;         /* depth steps a blob needs before it is judged */
  float grow = 0.15f;        /* with a memory: how much a cell's weight may grow from one map to the next */
  float shrink = 0.25f;      /* and shrink */
};

struct Blob {
  int x0, y0, x1, y1;        /* its box, in cells */
  int area, steps;
  float support;
  bool hidden;
};

/* what a cell carried from the maps before (see `grow` and `shrink`); one per stream of maps */
struct Memory {
  int side = 0;
  std::vector<float> weight;
};

struct Result {
  int blobs = 0;             /* judged */
  int hidden = 0;            /* taken back to their surroundings */
  float share = 0.0f;        /* of the map that changed */
  float worstSupport = 1.0f; /* the lowest support among the judged blobs, for the log */
};

namespace detail {

/* minimum (or maximum) over a window of 2r+1 along rows or columns, with a monotonic queue: O(n) per line */
inline void slide(const std::vector<int16_t> &in, std::vector<int16_t> &out, int n, int r, bool rows, bool takeMin) {
  out.resize(in.size());
#ifdef _OPENMP
#pragma omp parallel for schedule(static)
#endif
  for (int line = 0; line < n; line++) {
    std::vector<int> q((size_t)n);   /* the queue's indices, oldest at `head` */
    size_t head = 0, tail = 0;
    const auto at = [&](int i) -> int16_t { return rows ? in[(size_t)line * n + i] : in[(size_t)i * n + line]; };
    const auto better = [takeMin](int16_t a, int16_t b) { return takeMin ? a <= b : a >= b; };
    int next = 0;
    for (int i = 0; i < n; i++) {
      for (const int hiEdge = std::min(n - 1, i + r); next <= hiEdge; next++) {
        while (tail > head && better(at(next), at(q[tail - 1]))) tail--;
        q[tail++] = next;
      }
      while (q[head] < i - r) head++;
      (rows ? out[(size_t)line * n + i] : out[(size_t)i * n + line]) = at(q[head]);
    }
  }
}

}  // namespace detail

/* `map`: side x side nearness (255 = near). `guide`: the same frame's small copy, side x side, `stride` bytes per point
   (RGBA = 4), colour in the first three. `hiddenMask` (optional): 255 where the map was changed. */
inline Result flattenHidden(std::vector<uint8_t> &map, int side, const uint8_t *guide, int stride, const Settings &s = {},
                            Memory *memory = nullptr, std::vector<uint8_t> *hiddenMask = nullptr,
                            std::vector<Blob> *report = nullptr) {
  Result res;
  const size_t n = (size_t)side * (size_t)side;
  if (hiddenMask) hiddenMask->assign(n, 0);
  if (side < 16 || map.size() != n || !guide || stride < 3) {
    if (memory) *memory = Memory{};
    return res;
  }
  const int r = std::max(2, (int)(s.radius * (float)side + 0.5f));
  /* the opening: minimum, then maximum, over a square of 2r+1. It keeps any surface wider than the square, slopes too,
     and drops what is narrower. On a map grown by r on each side with its edge repeated: otherwise a floor that rises up
     to the bottom edge would stand above its own opening there */
  const int big = side + 2 * r;
  std::vector<int16_t> a((size_t)big * big), b, c;
  for (int y = 0; y < big; y++)
    for (int x = 0; x < big; x++)
      a[(size_t)y * big + x] = map[(size_t)std::clamp(y - r, 0, side - 1) * side + (size_t)std::clamp(x - r, 0, side - 1)];
  detail::slide(a, b, big, r, true, true);
  detail::slide(b, c, big, r, false, true);
  detail::slide(c, b, big, r, true, false);
  detail::slide(b, c, big, r, false, false);
  std::vector<int16_t> opened(n);
  for (int y = 0; y < side; y++)
    for (int x = 0; x < side; x++) opened[(size_t)y * side + x] = c[(size_t)(y + r) * big + (x + r)];
  /* the blobs: what stands `rise` above the opening, 4-connected */
  std::vector<int32_t> label(n, -1);
  std::vector<int> stack;
  std::vector<std::vector<int>> blobs;
  for (size_t start = 0; start < n; start++) {
    if (label[start] >= 0 || map[start] - opened[start] < s.rise) continue;
    const int32_t id = (int32_t)blobs.size();
    blobs.emplace_back();
    std::vector<int> &cells = blobs.back();
    stack.assign(1, (int)start);
    label[start] = id;
    while (!stack.empty()) {
      const int p = stack.back();
      stack.pop_back();
      cells.push_back(p);
      const int x = p % side, y = p / side;
      const int around[4] = {x > 0 ? p - 1 : -1, x + 1 < side ? p + 1 : -1, y > 0 ? p - side : -1,
                             y + 1 < side ? p + side : -1};
      for (int q : around)
        if (q >= 0 && label[q] < 0 && map[q] - opened[q] >= s.rise) label[q] = id, stack.push_back(q);
    }
  }
  /* the colour edges, on the copy softened by 3 x 3 (rows, then columns): a parchment's or a wall's grain is not a
     silhouette */
  std::vector<uint16_t> across(n * 3);
  std::vector<uint8_t> soft(n * 3);
  for (int y = 0; y < side; y++)
    for (int x = 0; x < side; x++)
      for (int k = 0; k < 3; k++) {
        const uint8_t *row = guide + (size_t)y * side * (size_t)stride;
        across[((size_t)y * side + x) * 3 + k] = (uint16_t)(row[(size_t)std::max(0, x - 1) * stride + k] +
                                                            row[(size_t)x * stride + k] +
                                                            row[(size_t)std::min(side - 1, x + 1) * stride + k]);
      }
  for (int y = 0; y < side; y++)
    for (int x = 0; x < side; x++)
      for (int k = 0; k < 3; k++) {
        const int sum = across[((size_t)std::max(0, y - 1) * side + x) * 3 + k] + across[((size_t)y * side + x) * 3 + k] +
                        across[((size_t)std::min(side - 1, y + 1) * side + x) * 3 + k];
        soft[((size_t)y * side + x) * 3 + k] = (uint8_t)((sum + 4) / 9);
      }
  /* a colour edge within the reach of each cell: counted in a summed table */
  std::vector<int32_t> edges((size_t)(side + 1) * (side + 1), 0);
  for (int y = 0; y < side; y++)
    for (int x = 0; x < side; x++) {
      const size_t p = (size_t)y * side + x;
      const auto jump = [&](size_t q) {
        const uint8_t *u = &soft[p * 3], *v = &soft[q * 3];
        return std::max({std::abs(u[0] - v[0]), std::abs(u[1] - v[1]), std::abs(u[2] - v[2])});
      };
      const int e = (x + 1 < side && jump(p + 1) >= s.colourEdge) || (y + 1 < side && jump(p + side) >= s.colourEdge);
      const size_t i = (size_t)(y + 1) * (side + 1) + (x + 1);
      edges[i] = e + edges[i - 1] + edges[i - (side + 1)] - edges[i - (side + 1) - 1];
    }
  const auto boxSum = [&](const std::vector<int32_t> &t, int x0, int y0, int x1, int y1) {
    x0 = std::max(0, x0), y0 = std::max(0, y0), x1 = std::min(side, x1 + 1), y1 = std::min(side, y1 + 1);
    return t[(size_t)y1 * (side + 1) + x1] - t[(size_t)y0 * (side + 1) + x1] - t[(size_t)y1 * (side + 1) + x0] +
           t[(size_t)y0 * (side + 1) + x0];
  };
  /* an edge cell stands for the pair (x, x+1) or (y, y+1): one more cell after the reach */
  const auto edgeNear = [&](int x, int y) { return boxSum(edges, x - s.reach - 1, y - s.reach - 1, x + s.reach, y + s.reach) > 0; };
  /* the blobs' outlines: a cell on either side of a depth step between a blob and what is not that blob. Steps inside a blob
     (fur, a sword over a body) do not count: a hidden object has them too, and its picture is the card's */
  std::vector<int32_t> steps((size_t)(side + 1) * (side + 1), 0), backed((size_t)(side + 1) * (side + 1), 0);
  std::vector<int> blobSteps(blobs.size(), 0), blobBacked(blobs.size(), 0);
  for (int y = 0; y < side; y++)
    for (int x = 0; x < side; x++) {
      const size_t p = (size_t)y * side + x;
      int owner = -1;
      const auto look = [&](size_t q) {
        if (label[p] == label[q] || std::abs(map[p] - map[q]) < s.step) return;
        owner = label[p] >= 0 ? label[p] : label[q];
      };
      if (x + 1 < side) look(p + 1);
      if (y + 1 < side) look(p + side);
      if (x > 0) look(p - 1);
      if (y > 0) look(p - side);
      int st = 0, bk = 0;
      if (owner >= 0) {
        st = 1, bk = edgeNear(x, y);
        blobSteps[(size_t)owner]++, blobBacked[(size_t)owner] += bk;
      }
      const size_t i = (size_t)(y + 1) * (side + 1) + (x + 1);
      steps[i] = st + steps[i - 1] + steps[i - (side + 1)] - steps[i - (side + 1) - 1];
      backed[i] = bk + backed[i - 1] + backed[i - (side + 1)] - backed[i - (side + 1) - 1];
    }
  const int win = std::max(3, (int)(s.window * (float)side + 0.5f));
  /* how far each cell goes to the surface around it: 0 = as the game gave it, 1 = all the way */
  std::vector<float> weight(n, 0.0f);
  for (size_t id = 0; id < blobs.size(); id++) {
    const std::vector<int> &cells = blobs[id];
    if ((int)cells.size() < s.minArea || blobSteps[id] < s.minSteps) continue;
    res.blobs++;
    const float support = (float)blobBacked[id] / (float)blobSteps[id];
    res.worstSupport = std::min(res.worstSupport, support);
    bool any = false;
    const bool large = (float)cells.size() >= s.large * (float)n;
    const float partly = large ? s.largePartly : s.partly, whole = large ? s.largeWhole : s.whole;
    if (support < partly) {
      /* the whole blob by its support; then each cell, by the outline near it (a card may hide half an object and leave
         the other half in sight), and with too little outline near, by the whole blob's */
      const float tw = support <= whole ? 1.0f : (partly - support) / (partly - whole);
      const float wholeWeight = tw * tw * (3.0f - 2.0f * tw);
      if (wholeWeight > 0.0f) {
        /* and its fringe: what stands above the surface around it by less than `rise`, next to it (fur, a soft edge) */
        any = true;
        for (int p : cells) {
          const int x = p % side, y = p / side;
          for (int yy = std::max(0, y - s.reach); yy <= std::min(side - 1, y + s.reach); yy++)
            for (int xx = std::max(0, x - s.reach); xx <= std::min(side - 1, x + s.reach); xx++) {
              const size_t q = (size_t)yy * side + xx;
              if (map[q] > opened[q]) weight[q] = std::max(weight[q], wholeWeight);
            }
        }
      }
      for (int p : cells) {
        const int x = p % side, y = p / side;
        const int ls = boxSum(steps, x - win, y - win, x + win, y + win);
        const float sup = ls >= s.minSteps ? (float)boxSum(backed, x - win, y - win, x + win, y + win) / (float)ls : support;
        if (sup >= s.supported) continue;
        const float t = sup <= s.hidden ? 1.0f : (s.supported - sup) / (s.supported - s.hidden);
        weight[(size_t)p] = std::max(weight[(size_t)p], t * t * (3.0f - 2.0f * t));
        any = true;
      }
    }
    res.hidden += any;
    if (report) {
      Blob bl{side, side, 0, 0, (int)cells.size(), blobSteps[id], support, any};
      for (int p : cells)
        bl.x0 = std::min(bl.x0, p % side), bl.y0 = std::min(bl.y0, p / side), bl.x1 = std::max(bl.x1, p % side),
        bl.y1 = std::max(bl.y1, p / side);
      report->push_back(bl);
    }
  }
  /* from one map to the next a cell gets there in a few maps and comes back a little faster: a menu stays, while a
     depth paired with the wrong picture for a frame or two (fast motion) does not have time to dent a real object */
  if (memory) {
    if (memory->side != side || memory->weight.size() != n) memory->side = side, memory->weight.assign(n, 0.0f);
    for (size_t i = 0; i < n; i++) {
      float &m = memory->weight[i];
      m = weight[i] > m ? std::min(weight[i], m + s.grow) : std::max(weight[i], m - s.shrink);
      weight[i] = m;
    }
  }
  size_t changed = 0;
  for (size_t p = 0; p < n; p++) {
    if (weight[p] <= 0.0f || map[p] <= opened[p]) continue;
    const int target = map[p] - (int)((float)(map[p] - opened[p]) * weight[p] + 0.5f);
    if (target == map[p]) continue;
    map[p] = (uint8_t)target;
    changed++;
    if (hiddenMask) (*hiddenMask)[p] = (uint8_t)(weight[p] * 255.0f + 0.5f);
  }
  res.share = (float)changed / (float)n;
  return res;
}

}  // namespace covered_depth
