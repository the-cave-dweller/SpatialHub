/* solids.h — (2.2) screen savers of solids that fly towards you, like the toasters (toasters.h), for the ones that look well in 3D of
   XScreenSaver's. Rodolfo: «make a list for the original ones listed after the download and check which would look fine for 3d, then do what
   you did with the flying toasters, convert them, with an option to dodge windows as default», «non good looking ones like random screens or low
   res 3d models need to be ignored», «si, esos». Their solids are our own, made by maths (tools/screensaver_solids.py), after the idea of each
   original: each scene is a .mesh with its parts and a style here (how big, how many, what colours, whether they turn on their own axle). They
   come from far, turn as they go, and your windows get out of their way (dodge.h). The 40 to do are in docs/SCREENSAVERS-3D.md.
   Alone: tools/prueba_meshes.cpp */
#pragma once

#include "dodge.h"
#include "meshes.h"
#include "screensavers.h"
#include "toasters.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace solids {

using meshes::Draw;
using meshes::Mat;

struct Style {
  float size = 4.5f;     /* the parts fit in a sphere of one: this big, as the toasters with their wings (4.4) */
  float radius = 4.5f;   /* how big it looks for the windows that get out of its way */
  int count = 30;        /* at 100 % */
  float spin = 70.0f;    /* the fastest turn, degrees per second */
  bool axle = false;     /* it turns on its own axle (z of the part), as a gear, leaning slowly; if not, it tumbles */
  float reflect = 1.0f;  /* 1: the colour over the reflection of its first picture (metal, glass); 0: plain */
  float tight = 40.0f;   /* how tight its shine is */
  std::vector<std::array<float, 3>> colours;
};

/* each scene's (screensavers.h, folk 7) */
inline const Style *styleOf(const std::string &id) {
  static const Style kGears = {4.5f, 4.5f, 26, 90.0f, true, 1.0f, 60.0f, {{0.95f, 0.72f, 0.28f}, {0.85f, 0.87f, 0.92f}, {0.86f, 0.50f, 0.34f}, {0.78f, 0.20f, 0.18f}}};
  static const Style kSuper = {4.5f, 4.5f, 30, 80.0f, false, 0.0f, 50.0f,
                               {{0.92f, 0.32f, 0.30f}, {0.30f, 0.62f, 0.95f}, {0.98f, 0.78f, 0.25f}, {0.40f, 0.82f, 0.48f}, {0.78f, 0.42f, 0.92f}}};
  static const Style kPoly = {4.5f, 4.5f, 32, 70.0f, false, 1.0f, 30.0f,
                              {{0.55f, 0.80f, 1.00f}, {1.00f, 0.62f, 0.45f}, {0.70f, 1.00f, 0.70f}, {1.00f, 0.90f, 0.55f}, {0.92f, 0.70f, 1.00f}}};
  static const Style kSpiky = {4.5f, 4.5f, 22, 60.0f, false, 1.0f, 70.0f, {{0.95f, 0.95f, 1.00f}, {1.00f, 0.80f, 0.45f}, {0.75f, 0.90f, 1.00f}}};
  static const Style kKnots = {4.5f, 4.5f, 24, 50.0f, false, 0.0f, 60.0f,
                               {{0.98f, 0.45f, 0.20f}, {0.25f, 0.75f, 0.95f}, {0.95f, 0.85f, 0.30f}, {0.55f, 0.90f, 0.40f}, {0.95f, 0.40f, 0.70f}}};
  if (id == "gears") return &kGears;
  if (id == "superquadrics") return &kSuper;
  if (id == "polyhedra") return &kPoly;
  if (id == "spikyballs") return &kSpiky;
  if (id == "knots") return &kKnots;
  return nullptr;
}

struct Floater {
  float x = 0, y = 0, z = 0, dx = 0, dy = 0, dz = 0;
  float tiltA = 0, tiltB = 0, dTiltA = 0, dTiltB = 0;   /* where its axle points, and how that changes */
  float angle = 0, spin = 0;                            /* about its axle */
  float scale = 1.0f;
  int part = 0, colour = 0;
};

/* the same field and eye as the toasters' (toasters.h): they come from far, and the view turns now and then */
struct Flight {
  Style st;
  std::vector<Floater> all;
  uint32_t seed = 2654435761u;
  int parts = 1;
  int from = 2, to = 3;
  float viewAt = 0, viewLong = 11.6f, rest = 0, viewX = 12, viewY = 28;
  bool turning = false;

  float rnd(float most = 1.0f) {
    seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
    return most * (float)(seed % 100000u) / 100000.0f;
  }
  float bell(float most) { return (rnd(most) + rnd(most) + rnd(most)) / 3.0f; }
  void reset(Floater &f) {
    const float n = toasters::kSize / 2, delta = toasters::kSize / 200.0f;
    f.dx = f.dy = 0;
    f.dz = delta + bell(delta) - delta / 3;
    if (rnd() < 0.2f) f.dx += bell(delta * 2) - delta, f.dy += bell(delta * 2) - delta;
    f.x = (rnd() - 0.5f) * n, f.y = (rnd() - 0.5f) * n, f.z = -toasters::kDepth / 2 - rnd(delta * 4);
    f.tiltA = rnd(360), f.tiltB = rnd(180) - 90;
    f.dTiltA = (bell(2) - 1) * st.spin * (st.axle ? 0.15f : 0.6f), f.dTiltB = (bell(2) - 1) * st.spin * (st.axle ? 0.10f : 0.5f);
    f.angle = rnd(360), f.spin = (rnd() < 0.5f ? -1.0f : 1.0f) * (0.35f + rnd(0.65f)) * st.spin;
    f.scale = 0.8f + bell(0.5f);
    f.part = (int)rnd((float)parts - 0.001f);
    f.colour = st.colours.empty() ? 0 : (int)rnd((float)st.colours.size() - 0.001f);
  }
  void step(float dt, float many) {
    const int wanted = std::max(4, std::min(90, (int)((float)st.count * many)));
    while ((int)all.size() < wanted) {
      Floater f;
      reset(f);
      f.z = rnd(toasters::kDepth / 3.5f + toasters::kDepth / 2) - toasters::kDepth / 2;
      all.push_back(f);
    }
    all.resize((size_t)wanted);
    const float t = std::max(0.0f, std::min(0.1f, dt)) / toasters::kTick, secs = std::max(0.0f, std::min(0.1f, dt));
    for (Floater &f : all) {
      f.x += f.dx * t, f.y += f.dy * t, f.z += f.dz * t;
      f.angle = std::fmod(f.angle + f.spin * secs, 360.0f);
      f.tiltA = std::fmod(f.tiltA + f.dTiltA * secs, 360.0f), f.tiltB = std::fmod(f.tiltB + f.dTiltB * secs, 360.0f);
      const float k = toasters::kSize * 4;
      if (f.x < -k || f.x > k || f.y < -k || f.y > k || f.z > toasters::kDepth / 2) reset(f);
    }
    if (!turning) {
      rest += dt;
      if (rest > 6.6f) rest = 0, turning = rnd() < 0.2f;
    }
    if (turning) {
      viewAt += dt;
      const float th = std::sin(1.5707963f * std::min(1.0f, viewAt / viewLong));
      const auto &v = toasters::Flight::views();
      viewX = v[from][0] + (v[to][0] - v[from][0]) * th, viewY = v[from][1] + (v[to][1] - v[from][1]) * th;
      if (viewAt >= viewLong) viewAt = 0, viewLong = 11.6f, from = to, to = 2 + (int)rnd(5.99f), turning = false;
    }
  }
  Mat view() const {
    using namespace meshes;
    const float down = std::atan2(2.0f, 30.0f) * 57.29578f, far = std::sqrt(904.0f);
    return translate(0, 0, -far) * turn(down, 0) * turn(viewX, 0) * turn(viewY, 1) * scale(0.5f, 0.5f, 0.5f) * translate(0, 0, -toasters::kDepth / 2.5f);
  }
  std::vector<dodge::Threat> threats(float plane, float ahead, float sw, float sh) const {
    std::vector<dodge::Threat> out;
    const Mat v = view();
    const float tall = 2.7474774f;
    for (const Floater &f : all)
      for (int k = 0; k <= 6; k++) {
        const float t = ahead * (float)k / 6.0f / toasters::kTick;
        const float x = f.x + f.dx * t, y = f.y + f.dy * t, z = f.z + f.dz * t;
        const float ex = v[0] * x + v[4] * y + v[8] * z + v[12], ey = v[1] * x + v[5] * y + v[9] * z + v[13], ez = v[2] * x + v[6] * y + v[10] * z + v[14];
        const float d = -ez, half = sh * 0.5f, r = st.radius * f.scale * tall / std::max(d, 1.0f) * half;
        if (d > plane || r > sh * 0.45f) continue;   /* one that fills the screen as it goes by the eye cannot be dodged */
        out.push_back({sw * 0.5 + ex * tall / d * half, half - ey * tall / d * half, r});
      }
    return out;
  }
  std::vector<Draw> draws(const meshes::File &m) {
    using namespace meshes;
    parts = std::max(1, (int)m.parts.size());
    std::vector<Draw> out;
    const Mat view = this->view();
    for (const Floater &f : all) {
      const Mat here = view * translate(f.x, f.y, f.z);
      if (here[14] > -1.0f - 12.0f || here[14] < -250.0f || m.parts.empty()) continue;   /* too near, or too far, to be seen */
      const meshes::Part &p = m.parts[(size_t)std::min(f.part, (int)m.parts.size() - 1)];
      Draw d;
      const float s = st.size * f.scale;
      d.model = here * turn(f.tiltA, 1) * turn(f.tiltB, 0) * turn(f.angle, 2) * scale(s, s, s);
      const std::array<float, 3> c = st.colours.empty() ? std::array<float, 3>{0.9f, 0.9f, 0.9f} : st.colours[(size_t)f.colour];
      for (int k = 0; k < 3; k++) d.colour[k] = c[(size_t)k], d.shine[k] = 1.0f;
      d.colour[3] = m.pictures.empty() ? 0.0f : st.reflect, d.shine[3] = st.tight;
      d.first = p.first, d.n = p.n;
      out.push_back(d);
    }
    return out;
  }
};

/* the toasters' or one of these, by the scene: what the saver and Full 3D mode move */
struct AnyFlight {
  int folk = 0;
  std::string id;
  toasters::Flight toast;
  Flight solid;
  void use(const std::string &scene) {
    if (scene == id) return;
    id = scene, folk = screensavers::folkOf(scene);
    toast = toasters::Flight{}, solid = Flight{};
    if (const Style *s = styleOf(scene)) solid.st = *s;
  }
  void step(float dt, float many) { folk == 7 ? solid.step(dt, many) : toast.step(dt, many); }
  std::vector<Draw> draws(const meshes::File &m) { return folk == 7 ? solid.draws(m) : toast.draws(m); }
  std::vector<dodge::Threat> threats(float plane, float ahead, float sw, float sh) const {
    return folk == 7 ? solid.threats(plane, ahead, sw, sh) : toast.threats(plane, ahead, sw, sh);
  }
};

}  // namespace solids
