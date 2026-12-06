/* prueba_skeleton_peek.cpp — (2.6.27) where the skeletons of «Esqueletos bailando» peek from (src/penguins.h, Troupe with folk 4), read back
   from what the weave gets, as skeletons.frag reads it: only from the edges of the screen or beside a real window, and never bigger than that
   window allows. Rodolfo: «hay esqueletos que se muestran asomándose, pero directamente en el centro de la pantalla».
   With PNG_DIR set, it also draws a few frames on the CPU (a port of skeletons.frag's peeker) there.
   (2.6.29) And, from skeletons.frag itself, that those that peek are drawn after every other figure, in front of them (Rodolfo: «que los
   esqueletos que se asoman siempre vayan frente a los otros»), with the depth the weave gets nearer than the figure they cover. Run it from
   the repository's folder.
   g++ -std=c++17 -O2 -Isrc -DHAVE_PNG tools/prueba_skeleton_peek.cpp src/pngsave.cpp -lpng -o /tmp/skeleton_peek && PNG_DIR=/tmp/x /tmp/skeleton_peek */
#include "glutil.h"
#include "penguins.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(c, what)                                      \
  do {                                                      \
    const bool ok_ = (c);                                   \
    if (!ok_) ++failures;                                   \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what); \
  } while (0)

using namespace penguins;

/* one of those that peek, as skeletons.frag gets it */
struct Seen {
  double x, y, depth, tall, out;
  int code;
  bool edge() const { return (code & 128) != 0; }
  bool top() const { return (code & 4) != 0; }
};
/* skeletons.frag, peekTall: in widths of the screen */
static double tallOf(double z, int code) {
  const double n = (double)((code >> 10) & 31);
  if (code & 128) return n > 0 ? 0.02 * n : 0.30;
  const double t = 0.050 + 0.090 * z;
  return n > 0 ? t * n / 32.0 : t;
}
static std::vector<Seen> read(const std::vector<float> &f, double sw) {
  std::vector<Seen> all;
  for (size_t k = 0; k + 3 < f.size(); k += 4) {
    const int code = (int)std::floor(f[k + 3]);
    if (!(code & 512)) continue;   /* the crowd, which folk 4 does not have */
    all.push_back({f[k] * sw, f[k + 1] * sw, f[k + 2], tallOf(f[k + 2], code) * sw, f[k + 3] - std::floor(f[k + 3]), code});
  }
  return all;
}
/* where it is allowed: on an edge of the screen, kept to it, or on the side of one of the windows, fitting it */
static std::string wrong(const World &w, const Seen &s) {
  const double e = 0.75;
  if (s.edge()) {
    if (s.tall * kSkeletonReach > kEdgeInto * std::min(w.w, w.floorY) + e) return "too big for the edge";
    if (s.top()) {
      if (std::fabs(s.y - w.floorY) > e) return "from the bottom, but not at it";
      if (std::fabs(s.x - w.w / 2) < w.w / 6) return "from the middle third of the bottom";
      return "";
    }
    const bool fromLeft = (s.code & 64) != 0;
    if (std::fabs(s.x - (fromLeft ? 0.0 : w.w)) > e || s.y < 0 || s.y > w.floorY) return "from a side, but not at it";
    return "";
  }
  for (size_t k = 0; k < w.ledges.size(); k++) {
    const Ledge &l = w.ledges[k];
    const bool on = s.top() ? std::fabs(s.y - l.y) < e && s.x >= l.x - e && s.x <= l.x + l.w + e
                            : std::fabs(s.x - ((s.code & 64) ? l.x + l.w : l.x)) < e && s.y >= l.y - e && s.y <= l.y + l.h + e;
    if (!on || std::fabs(s.depth - std::max(0.02, l.depth - 0.02)) > 1e-3) continue;
    if (kSkeletonAlong * s.tall > (s.top() ? l.w : l.h) * kSkeletonOfSide + e) return "bigger than a third of its window's side";
    /* what stays behind is inside its window, and what comes out is in sight: not covered by a window over it, and on the screen */
    const double t = s.tall;
    const bool inside = s.top() ? s.x - kTopAcross * t >= l.x - e && s.x + kTopAcross * t <= l.x + l.w + e && l.y + kTopIn * t <= l.y + l.h + e
                                : ((s.code & 64) ? s.x - kSideIn * t >= l.x - e : s.x + kSideIn * t <= l.x + l.w + e) && s.y - kSideUp * t >= l.y - e &&
                                      s.y + kSideDown * t <= l.y + l.h + e;
    if (!inside) return "what hides of it pokes out of its window";
    const double out = kSkeletonReach * t, ox = s.top() ? 0.0 : (s.code & 64) ? out : -out, oy = s.top() ? -out : 0.0;
    if (!Hider::clear(w, k, s.x + ox, s.y + oy)) return "it comes out where it is not seen (off the screen or under another window)";
    return "";
  }
  return "not on the side of any window";
}

/* ---- the drawing, on the CPU: skeletons.frag's peeker and peek, and head.glsl's helpers ---- */
struct V2 {
  double x, y;
};
static V2 operator+(V2 a, V2 b) { return {a.x + b.x, a.y + b.y}; }
static V2 operator-(V2 a, V2 b) { return {a.x - b.x, a.y - b.y}; }
static V2 operator*(V2 a, double k) { return {a.x * k, a.y * k}; }
static V2 operator*(V2 a, V2 b) { return {a.x * b.x, a.y * b.y}; }
static double dot(V2 a, V2 b) { return a.x * b.x + a.y * b.y; }
static double len(V2 a) { return std::sqrt(dot(a, a)); }
static V2 mixv(V2 a, V2 b, double t) { return a + (b - a) * t; }
static double clamp01(double v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static double smooth(double a, double b, double v) {
  v = clamp01((v - a) / (b - a));
  return v * v * (3 - 2 * v);
}
static double segment(V2 p, V2 a, V2 b) {
  const V2 d = b - a;
  return len(p - a - d * clamp01(dot(p - a, d) / dot(d, d)));
}
static double boxed(V2 p, V2 h, double r) {
  const V2 q = {std::fabs(p.x) - h.x + r, std::fabs(p.y) - h.y + r};
  return len({std::max(q.x, 0.0), std::max(q.y, 0.0)}) + std::min(std::max(q.x, q.y), 0.0) - r;
}
struct C4 {
  double r = 0, g = 0, b = 0, a = 0;
};
static void lay(C4 &o, const double c[3], double d, double px) {
  const double a = clamp01(0.5 - d / px);
  o.r += (c[0] - o.r) * a, o.g += (c[1] - o.g) * a, o.b += (c[2] - o.b) * a, o.a = o.a + (1 - o.a) * a;
}
static const double kBone[3] = {0.97, 0.96, 0.91}, kInk[3] = {0.07, 0.07, 0.09}, kWhite[3] = {1, 1, 1}, kHat[3] = {0.16, 0.15, 0.20};
static C4 peeker(V2 p, int code, double e, bool grip, double px) {
  C4 o;
  const bool top = (code & 4) != 0;
  const int look = (code >> 3) & 7, gaze = code & 3;
  const double hold = smooth(0.0, 0.22, e), head = smooth(0.12, 1.0, e);
  double gx = gaze == 0 ? 0.0 : gaze == 1 ? -1.0 : 1.0;
  if ((code & 64) == 0) gx = -gx;
  if (grip) {
    double b = 1.0;
    for (int h = 0; h < 2; h++) {
      if (!top && h == 1) break;
      const double at = top ? (h == 0 ? -0.190 : 0.190) : -0.215;
      for (int f = 0; f < 4; f++) {
        const double along = at + 0.030 * (f - 1.5), l = (f == 0 || f == 3 ? 0.044 : 0.060) * hold;
        V2 q = top ? V2{p.x - along, p.y} : V2{p.y - along, p.x};
        if (code & 128) q.y = -q.y;
        b = std::min(b, segment(q, {0, 0.016 * hold}, {0, -l}) - 0.0115);
        b = std::min(b, len(q - V2{0, -l * 0.45}) - 0.0150);
        b = std::min(b, len(q - V2{0, 0.010}) - 0.0165);
      }
    }
    lay(o, kInk, b - 0.010, px);
    lay(o, kBone, b, px);
    if (hold < 0.01) o.a = 0;
    return o;
  }
  const V2 skull = top ? V2{0, -0.24 + (0.060 + 0.24) * head} : V2{-0.22 + (0.070 + 0.22) * head, 0};
  const double tilt = top ? 0.12 * gx : 0.42 * head;
  V2 q = p - skull;
  q = {std::cos(tilt) * q.x - std::sin(tilt) * q.y, std::sin(tilt) * q.x + std::cos(tilt) * q.y};
  const V2 neck = skull + (top ? V2{0, -0.13} : V2{-0.055, -0.125}), hip = neck + (top ? V2{0, -0.30} : V2{-0.12, -0.28});
  double b = segment(p, neck, hip) - 0.018;
  b = std::min(b, segment(p, neck, skull + (top ? V2{0, -0.06} : V2{-0.02, -0.07})) - 0.018);
  V2 along = neck - hip;
  along = along * (1.0 / len(along));
  const V2 across = {-along.y, along.x};
  for (int k = 0; k < 3; k++) {
    V2 r = p - mixv(neck, hip, 0.20 + 0.18 * k);
    r = {dot(r, across), dot(r, along)};
    b = std::min(b, std::max(std::fabs(len(r * V2{1.0, 1.9} + V2{0, 0.055}) - (0.108 - 0.010 * k)) - 0.015, -r.y - 0.058));
  }
  if (!top) {
    const V2 should = neck + V2{0.07, -0.050}, elbow = mixv(should, {0.02, -0.215}, 0.5) + V2{0.055 * head, -0.045};
    b = std::min(b, std::min(segment(p, should, elbow), segment(p, elbow, {0.008, -0.215})) - 0.015);
    b = std::min(b, std::min(len(p - elbow) - 0.024, segment(p, neck + V2{-0.08, -0.030}, should) - 0.013));
  }
  b = std::min(b, std::min(len((q - V2{0, 0.018}) * V2{1.0, 1.02}) - 0.102, boxed(q - V2{0, -0.082 - 0.016 * (gaze == 0 ? 0.0 : 1.0)}, {0.058, 0.042}, 0.02)));
  const bool hatted = look % 2 == 1;
  const double hat = hatted ? std::min(boxed(q - V2{0, 0.088}, {0.128, 0.015}, 0.013), boxed(q - V2{0, 0.155}, {0.072, 0.067}, 0.012)) : 1.0;
  lay(o, kInk, std::min(b, hat) - 0.020, px);
  lay(o, kBone, b, px);
  for (int k = -1; k <= 1; k += 2) {
    const V2 r = q - V2{0.041 * k, 0.012};
    lay(o, kInk, len(r * V2{1.0, 0.84}) - 0.031, px);
    lay(o, kWhite, len(r - V2{0.013 * gx, 0.002}) - 0.0115, px);
  }
  lay(o, kInk, std::max(std::fabs(q.x) * 1.6 + (q.y + 0.022) - 0.013, -(q.y + 0.050)), px);
  for (int k = -1; k <= 1; k++) lay(o, kInk, boxed(q - V2{0.025 * k, -0.084}, {0.0045, 0.022}, 0.003), px);
  if (hatted) lay(o, kHat, hat, px);
  return o;
}
/* a frame: the ground, the windows (grey, with a title bar), and those that peek, hidden by the windows nearer than them */
static bool draw(const World &w, const std::vector<Seen> &all, const std::string &path, int iw) {
  const int ih = (int)std::lround(iw * w.h / w.w);
  const double k = w.w / iw;
  std::vector<uint8_t> px((size_t)iw * ih * 4);
  for (int j = 0; j < ih; j++)
    for (int i = 0; i < iw; i++) {
      const double sx = (i + 0.5) * k, sy = (j + 0.5) * k;
      double r = 0.020 + 0.07 * sy / w.h, g = 0.018 + 0.057 * sy / w.h, b = 0.045 + 0.085 * sy / w.h, near = 0.0;
      for (const Ledge &l : w.ledges)
        if (sx >= l.x && sx < l.x + l.w && sy >= l.y && sy < l.y + l.h) {
          const bool bar = sy < l.y + 30, rim = sx < l.x + 2 || sx > l.x + l.w - 3 || sy > l.y + l.h - 3;
          r = g = b = bar ? 0.30 + 0.25 * l.depth : rim ? 0.15 : 0.78 + 0.12 * l.depth, near = l.depth;
        }
      if (sy >= w.floorY) r = g = b = 0.12, near = 0.99;
      for (const Seen &s : all) {
        const double tall = s.tall / w.w, d = s.depth, ps = 1.0 / (tall * iw);
        V2 p = {(sx / w.w - s.x / w.w) / tall, -(sy / w.w - s.y / w.w) / tall};
        if (std::fabs(p.x) > 0.75 || std::fabs(p.y) > 0.65) continue;
        if ((s.code & 64) == 0) p.x = -p.x;
        if (s.edge() && (s.top() ? p.y : p.x) < -0.05) continue;
        for (int part = 0; part < 2; part++) {
          const double dd = part ? d + 0.030 : d;
          if (dd <= near) continue;
          const C4 c = peeker(p, s.code, s.out, part == 1, ps);
          r += (c.r - r) * c.a, g += (c.g - g) * c.a, b += (c.b - b) * c.a;
        }
      }
      uint8_t *q = &px[((size_t)j * iw + i) * 4];
      q[0] = (uint8_t)std::lround(255 * clamp01(r)), q[1] = (uint8_t)std::lround(255 * clamp01(g)), q[2] = (uint8_t)std::lround(255 * clamp01(b)), q[3] = 255;
    }
  return glPngSave(path, iw, ih, px.data());
}

struct Case {
  const char *name;
  double w, h, floorY;
  std::vector<Ledge> ledges;
};
int main() {
  const char *dir = std::getenv("PNG_DIR");
  const std::vector<Case> cases = {
      {"no-windows", 2560, 1440, 1396, {}},
      {"one-big-window", 2560, 1440, 1396, {{"big", 480, 220, 1600, 950, 0.78}}},
      {"several-windows", 2560, 1440, 1396,
       {{"far", 120, 160, 900, 620, 0.44}, {"small", 1180, 260, 300, 210, 0.60}, {"tiny", 1620, 980, 150, 110, 0.62}, {"mid", 1500, 420, 820, 560, 0.66},
        {"use", 700, 640, 860, 600, 0.78}}},
      {"crt-4x3", 1600, 1200, 1200, {{"term", 420, 360, 760, 480, 0.78}}},
      {"ultrawide", 5120, 1440, 1396, {{"left", 300, 200, 1700, 1000, 0.70}, {"right", 2900, 260, 1800, 900, 0.78}}},
  };
  for (const Case &c : cases) {
    World w;
    w.w = c.w, w.h = c.h, w.floorY = c.floorY, w.size = 0.030 * c.w, w.ledges = c.ledges;
    for (int many : {45, 100}) {
      Troupe t;
      int beside = 0, bottoms = 0, sides = 0, shots = 0, lateral = 0;
      double biggest = 0;
      std::string bad;
      for (int f = 0; f < 60 * 240; f++) {
        const std::vector<Seen> all = read(t.step(w, 4, many, 1.0, 1.0 / 60.0), w.w);
        for (const Seen &s : all) {
          const std::string why = wrong(w, s);
          if (!why.empty() && bad.empty())
            bad = why + " (" + std::to_string((int)s.x) + "," + std::to_string((int)s.y) + " tall " + std::to_string((int)s.tall) + ")";
          if (s.edge()) bottoms += s.top(), sides += !s.top(), biggest = std::max(biggest, s.tall);
          else beside++;
        }
        for (const Seen &s : all)   /* one lateral frame of each screen, with the head well out */
          if (dir && many == 45 && !lateral && s.edge() && !s.top() && s.out > 0.9 && f > 60 * 20)
            lateral = draw(w, all, std::string(dir) + "/" + c.name + "-lateral.png", (int)std::min(1600.0, c.w / 2)) ? 1 : -1;
        if (dir && many == 45 && shots < 3 && f % 600 == 450 && all.size() >= (c.ledges.empty() ? 1u : 2u) && f > 60 * 20) {
          bool out = false;
          for (const Seen &s : all) out = out || s.out > 0.5;
          if (out && draw(w, all, std::string(dir) + "/" + c.name + "-" + std::to_string(++shots) + ".png", (int)std::min(1600.0, c.w / 2))) {}
        }
      }
      char what[200];
      std::snprintf(what, sizeof what, "%s, %d %%: every peek at an edge or beside a window, and within its size%s%s", c.name, many, bad.empty() ? "" : ": ",
                    bad.c_str());
      CHECK(bad.empty(), what);
      std::snprintf(what, sizeof what, "%s, %d %%: from the sides (%d) and the bottom (%d) of the screen%s", c.name, many, sides, bottoms,
                    c.ledges.empty() ? ", and nothing else without windows" : ", and beside the windows");
      CHECK(sides > 600 && bottoms > 600 && (c.ledges.empty() ? beside == 0 : beside > 300), what);
      std::snprintf(what, sizeof what, "%s, %d %%: the biggest at the edge, %.0f points, comes %.0f %% into the screen's shorter side", c.name, many, biggest,
                    100.0 * biggest * kSkeletonReach / std::min(w.w, w.floorY));
      CHECK(biggest * kSkeletonReach <= kEdgeInto * std::min(w.w, w.floorY) + 1, what);
    }
  }
  {   /* the rule for a window, alone: a small one gets a small skeleton, a tiny one none */
    const Ledge small{"s", 1000, 500, 300, 210, 0.60}, big{"b", 400, 200, 1600, 950, 0.78};
    const double fs = Hider::fit(small, 1, 0.45, 0.58, 2560), fb = Hider::fit(big, 1, 0.45, 0.76, 2560);
    const double was = skeletonTall(0.58) * 2560;   /* what it was drawn at before, whatever the window */
    char what[200];
    std::snprintf(what, sizeof what, "beside a 300 x 210 window: %.0f points tall (it was %.0f), a big window keeps the whole one", fs * was, was);
    CHECK(fs < 1.0 && kSkeletonAlong * fs * was <= 210.0 / 3.0 + 0.5 && fb == 1.0, what);
    World w;
    w.w = 2560, w.h = 1440, w.floorY = 1396, w.ledges = {{"tiny", 1200, 600, 150, 110, 0.78}};
    Hider h;
    bool none = true;
    for (int f = 0; f < 60 * 120; f++) h.step(w, 1.0 / 60.0, 56), none = none && h.behind.empty();
    CHECK(none, "a window too small for even a little skeleton has none");
  }
  {   /* without the windows (SaverWindows could not start): the bare screen, and still from its edges */
    Troupe t;
    const World w = bareScreen(2560, 1440);
    int edge = 0, other = 0;
    std::string bad;
    for (int f = 0; f < 60 * 120; f++)
      for (const Seen &s : read(t.step(w, 4, 45, 1.0, 1.0 / 60.0), w.w)) {
        if (s.edge()) edge++;
        else other++;
        if (bad.empty()) bad = wrong(w, s);
      }
    char what[160];
    std::snprintf(what, sizeof what, "without the windows known, they still peek from the screen's edges (%d), and from nothing else", edge);
    CHECK(edge > 1000 && other == 0 && bad.empty(), what);
  }
  {   /* a window on the whole screen, in the plain screen saver (the weave's how.z = 0): the edges still, none beside the windows */
    Troupe t;
    World w;
    w.w = 2560, w.h = 1440, w.floorY = 1440, w.size = 0.030 * w.w;
    w.ledges = {{"behind", 300, 300, 900, 600, 0.44}, {"full", 0, 0, 2560, 1440, 0.78}};
    int edge = 0, besideDrawn = 0, edgeDrawn = 0;
    for (int f = 0; f < 60 * 120; f++)
      for (const Seen &s : read(t.step(w, 4, 100, 1.0, 1.0 / 60.0), w.w)) {
        edge += s.edge();
        if (peekDrawn(s.code, s.depth, false)) (s.edge() ? edgeDrawn : besideDrawn)++;
      }
    char what[160];
    std::snprintf(what, sizeof what, "with a window on the whole screen, the edge ones are drawn (%d of %d) and none beside a window (%d)", edgeDrawn, edge,
                  besideDrawn);
    CHECK(edge > 1000 && edgeDrawn == edge && besideDrawn == 0, what);
    CHECK(peekDrawn(512 + 64, 0.40, false) == false && peekDrawn(512 + 64, 0.76, true) && peekDrawn(512 + 128 + 64, 0.92, false),
          "the rule as the shader has it: beside a window only over the windows, at the edges always");
  }
  {   /* its window closes, moves or goes under another one while it is out: it never stays in the air */
    World w;
    w.w = 2560, w.h = 1440, w.floorY = 1396, w.size = 0.030 * w.w;
    w.ledges = {{"a", 500, 300, 900, 700, 0.60}, {"b", 1500, 500, 800, 600, 0.78}};
    Troupe t;
    int closed = 0, moved = 0, covered = 0, after = 0;
    std::string bad;
    for (int f = 0; f < 60 * 600; f++) {
      const std::vector<Seen> all = read(t.step(w, 4, 100, 1.0, 1.0 / 60.0), w.w);
      for (const Seen &s : all)
        if (bad.empty()) bad = wrong(w, s);
      for (const Seen &s : all) {
        if (!s.edge() && s.out > 0.5 && f % 97 == 0) {   /* now and then, something happens to the window it peeks from */
          for (Ledge &l : w.ledges) {
            const bool its = s.top() ? std::fabs(s.y - l.y) < 1 : std::fabs(s.x - ((s.code & 64) ? l.x + l.w : l.x)) < 1;
            if (!its) continue;
            const int what = (closed + moved + covered) % 3;
            if (what == 0) l.id += "x", closed++;                       /* closed (and another one opened in its place) */
            else if (what == 1) l.x += 140, l.y -= 60, l.w -= 300, moved++;   /* moved and made smaller */
            else w.ledges.push_back({"over" + std::to_string(covered++), s.x - 200, s.y - 200, 400, 400, 0.85});
            break;
          }
          after = f;
        }
      }
      if (w.ledges.size() > 6) w.ledges.resize(2);
      if (f % 1200 == 0) w.ledges = {{"a", 500, 300, 900, 700, 0.60}, {"b", 1500, 500, 800, 600, 0.78}};
    }
    char what[200];
    std::snprintf(what, sizeof what, "windows closed (%d), moved (%d) or covered (%d) under one that peeks: it never stays out of them%s%s", closed, moved,
                  covered, bad.empty() ? "" : ": ", bad.c_str());
    CHECK(closed > 3 && moved > 3 && covered > 3 && after > 0 && bad.empty(), what);
  }
  {   /* another monitor: the windows in desktop points, this output at 2560,0 (the Odyssey's 3840 x 2160 at scale 1.5 is 2560 x 1440 points) */
    const double ox = 2560, oy = 0, ow = 2560, oh = 1440, scale = 1.5;
    struct Win {
      const char *id;
      double x, y, w, h;
    };
    const std::vector<Win> desk = {{"first", 300, 200, 1200, 800}, {"across", 2000, 300, 1400, 900}, {"here", 3600, 400, 1000, 700},
                                   {"below", 2800, 1500, 900, 600}};
    World w;
    w.w = ow, w.h = oh, w.floorY = oh, w.size = 0.030 * ow;
    for (const Win &d : desk) {
      Ledge l;
      if (ledgeOn(d.id, d.x, d.y, d.w, d.h, 0.70, ox, oy, ow, oh, l)) w.ledges.push_back(l);
    }
    CHECK(w.ledges.size() == 2 && w.ledges[0].id == "across" && w.ledges[0].x == -560 && w.ledges[1].x == 1040,
          "another monitor's windows are left out, and those of this one are relative to it");
    Troupe t;
    int beside = 0;
    bool pixels = true;
    std::string bad;
    for (int f = 0; f < 60 * 300; f++) {
      const std::vector<float> folk = t.step(w, 4, 100, 1.0, 1.0 / 60.0);
      for (const Seen &s : read(folk, w.w)) {
        if (bad.empty()) bad = wrong(w, s);
        if (s.edge()) continue;
        beside++;
        /* where the weave draws it, in the output's own pixels, is that window's edge in its pixels */
        const double px = s.x / w.w * ow * scale, py = s.y / w.w * ow * scale;
        bool at = false;
        for (const Win &d : desk)
          at = at || (s.top() ? std::fabs(py - (d.y - oy) * scale) < 1.5 : std::fabs(px - ((s.code & 64) ? d.x + d.w - ox : d.x - ox) * scale) < 1.5);
        pixels = pixels && at;
      }
    }
    char what[200];
    std::snprintf(what, sizeof what, "on a monitor at 2560,0 with scale 1.5: %d peeks, all at a window's edge in its pixels%s%s", beside,
                  bad.empty() ? "" : ": ", bad.c_str());
    CHECK(beside > 300 && pixels && bad.empty(), what);
  }
  {   /* (2.6.29) where one that peeks and another figure overlap, the one that peeks is in front: in skeletons.frag's draw(), it is drawn
         after the rows, the one on a window and the owl (put paints over what is there), and in peek() the depth the weave gets where it
         covers one is that figure's and a little nearer, not its own window's */
    std::ifstream f("screensavers/skeletons.frag");
    std::stringstream b;
    b << f.rdbuf();
    const std::string frag = b.str(), drawAt = "\nvoid draw()\n";
    const size_t from = frag.find(drawAt), peekAt = frag.find("\nvoid peek(int k, int code)");
    const std::string draw = from == std::string::npos ? std::string() : frag.substr(from), peekBody = peekAt == std::string::npos ? std::string() : frag.substr(peekAt, 1400);
    const size_t peeks = draw.find("peek(k, code)");
    bool after = !draw.empty() && peeks != std::string::npos && draw.find("peek(", peeks + 1) == std::string::npos;
    for (const char *other : {"row(l", "onWindow(t", "owl(t)", "notes(l"}) after = after && draw.rfind(other) != std::string::npos && draw.rfind(other) < peeks;
    CHECK(after, "in skeletons.frag those that peek are drawn once, after the rows, the one on a window, the notes and the owl: in front of them");
    CHECK(peekBody.find("float was = g_near;") != std::string::npos && peekBody.find("was > g_near ? min(1.0, was + 0.005) : g_near") != std::string::npos,
          "and where one covers another figure, the weave gets it nearer than that figure (3D)");
  }
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
