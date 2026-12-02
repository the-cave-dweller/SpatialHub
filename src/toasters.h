/* toasters.h — (2.0) the toasters' screen saver. Rodolfo: «recuerda ajustar los fondos de los tostadores», «usalas como son originalmente», «pero puedes usar
   las libres bien?, si estan las 3d usalas». The models are those of XScreenSaver's FlyingToasters (screensavers/COPYING.toasters), and how they are put
   together and fly, after it: they come from far away, and the view turns now and then. Alone: tools/prueba_meshes.cpp */
#pragma once

#include "dodge.h"
#include "meshes.h"

#include <algorithm>
#include <map>

namespace toasters {

using meshes::Draw;
using meshes::Mat;

struct Floater {
  float x = 0, y = 0, z = 0, turn = 0, dx = 0, dy = 0, dz = 0, spin = 0;
  bool toaster = true, bitten = false;
  float handle = 0, knob = 0;
  int loaded = 0;   /* which of its two slots have bread */
};

constexpr float kSize = 60.0f, kDepth = 500.0f, kTick = 1.0f / 33.0f;

struct Flight {
  std::vector<Floater> all;
  uint32_t seed = 521288629u;
  int from = 2, to = 3;
  float viewAt = 0, viewLong = 11.6f, rest = 0, viewX = 12, viewY = 28;   /* from the start, where they are seen */
  bool turning = false;

  float rnd(float most = 1.0f) {
    seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
    return most * (float)(seed % 100000u) / 100000.0f;
  }
  float bell(float most) { return (rnd(most) + rnd(most) + rnd(most)) / 3.0f; }
  static const float (&views())[8][2] {
    static const float v[8][2] = {{0, 120}, {0, -120}, {12, 28}, {12, -28}, {-10, -28}, {40, -60}, {-40, -60}, {30, 0}};
    return v;
  }
  void reset(Floater &f) {
    const float n = kSize / 2, delta = kSize / 200.0f;
    f.dx = f.dy = f.turn = f.spin = 0;
    f.dz = delta + bell(delta) - delta / 3;
    if (rnd() < 0.2f) f.dx += bell(delta * 2) - delta, f.dy += bell(delta * 2) - delta;
    if (rnd() < 0.025f) f.dz *= 10;
    f.x = (rnd() - 0.5f) * n, f.y = (rnd() - 0.5f) * n, f.z = -kDepth / 2 - rnd(delta * 4);
    f.loaded = 0, f.bitten = false;
    if (f.toaster) {
      f.knob = rnd(180) - 90, f.handle = rnd() < 0.5f ? 0.0f : 1.0f;
      if (f.handle > 0.8f && rnd() < 0.2f) f.loaded = 1 + (int)rnd(2.99f);
      if (!f.loaded && rnd() < 0.02f) f.spin = (bell(2) - 1) * (4 + bell(6));
    } else {
      f.bitten = rnd() < 0.1f;
    }
  }
  /* `many`, 1 = as it comes: 20 toasters and 25 slices */
  void step(float dt, float many) {
    const int wanted = std::max(4, std::min(90, (int)(45 * many)));
    while ((int)all.size() < wanted) {
      Floater f;
      f.toaster = all.size() % 9 < 4;
      reset(f);
      f.z = rnd(kDepth / 3.5f + kDepth / 2) - kDepth / 2;
      all.push_back(f);
    }
    all.resize((size_t)wanted);
    const float t = std::max(0.0f, std::min(0.1f, dt)) / kTick;
    for (Floater &f : all) {
      f.x += f.dx * t, f.y += f.dy * t, f.z += f.dz * t, f.turn = std::fmod(f.turn + f.spin * t, 360.0f);
      if (f.x < -kSize * 4 || f.x > kSize * 4 || f.y < -kSize * 4 || f.y > kSize * 4 || f.z > kDepth / 2) reset(f);
    }
    if (!turning) {
      rest += dt;
      if (rest > 6.6f) rest = 0, turning = rnd() < 0.2f;
    }
    if (turning) {   /* from one view to another, without a jerk at the end */
      viewAt += dt;
      const float th = std::sin(1.5707963f * std::min(1.0f, viewAt / viewLong));
      const auto &v = views();
      viewX = v[from][0] + (v[to][0] - v[from][0]) * th, viewY = v[from][1] + (v[to][1] - v[from][1]) * th;
      if (viewAt >= viewLong) viewAt = 0, viewLong = 11.6f, from = to, to = 2 + (int)rnd(5.99f), turning = false;
    }
  }
  /* the view, from the eye */
  Mat view() const {
    using namespace meshes;
    const float down = std::atan2(2.0f, 30.0f) * 57.29578f, far = std::sqrt(904.0f);
    return translate(0, 0, -far) * turn(down, 0) * turn(viewX, 0) * turn(viewY, 1) * scale(0.5f, 0.5f, 0.5f) * translate(0, 0, -kDepth / 2.5f);
  }
  /* where they will pass nearer than `plane` (as far from the eye) in the next `ahead` seconds, on a screen of `sw` x `sh` points */
  std::vector<dodge::Threat> threats(float plane, float ahead, float sw, float sh) const {
    std::vector<dodge::Threat> out;
    const Mat v = view();
    const float tall = 2.7474774f;
    for (const Floater &f : all)
      for (int k = 0; k <= 6; k++) {
        const float t = ahead * (float)k / 6.0f / kTick;
        const float x = f.x + f.dx * t, y = f.y + f.dy * t, z = f.z + f.dz * t;
        const float ex = v[0] * x + v[4] * y + v[8] * z + v[12], ey = v[1] * x + v[5] * y + v[9] * z + v[13], ez = v[2] * x + v[6] * y + v[10] * z + v[14];
        const float d = -ez;
        const float half = sh * 0.5f, r = (f.toaster ? 4.4f : 1.6f) * tall / std::max(d, 1.0f) * half;   /* with its wings, and a slice */
        if (d > plane || r > sh * 0.45f) continue;   /* one that fills the screen as it goes by the eye cannot be dodged */
        out.push_back({sw * 0.5 + ex * tall / d * half, half - ey * tall / d * half, r});
      }
    return out;
  }
  /* what is drawn, as it is seen */
  std::vector<Draw> draws(const meshes::File &m) const {
    using namespace meshes;
    std::map<std::string, const Part *> at;
    for (const Part &p : m.parts) at[p.name] = &p;
    std::vector<Draw> out;
    auto put = [&](const Mat &model, const char *name, std::array<float, 3> c, std::array<float, 3> s, float tight, float picture = 0) {
      const auto it = at.find(name);
      if (it == at.end()) return;
      Draw d;
      d.model = model * turn(-90, 0) * turn(180, 2) * scale(6, 6, 6);
      for (int k = 0; k < 3; k++) d.colour[k] = c[(size_t)k], d.shine[k] = s[(size_t)k];
      d.colour[3] = picture, d.shine[3] = tight, d.first = it->second->first, d.n = it->second->n;
      out.push_back(d);
    };
    const Mat view = this->view();   /* the eye is at 0, 2, 30 and looks at the middle */
    for (const Floater &f : all) {
      const Mat here = view * translate(f.x, f.y, f.z) * turn(f.turn, 2);
      if (here[14] > -1.0f - 12.0f || here[14] < -250.0f) continue;   /* too near, or too far, to be seen */
      if (!f.toaster) {
        put(here * scale(0.7f, 0.7f, 0.7f), f.bitten ? "toast2" : "toast", {0.8f, 0.8f, 0.8f}, {0, 0, 0}, 1, 2);
        continue;
      }
      const Mat back = here * turn(180, 1);
      put(back, "toaster", {1, 1, 1}, {1, 1, 1}, 20, 1);
      put(here * translate(0, 1.01f, 0) * scale(0.91f, 0.91f, 0.91f), "toaster_slots", {0.3f, 0.3f, 0.4f}, {0.4f, 0.4f, 0.7f}, 128);
      put(back * translate(0, -0.4f, -2.38f) * scale(0.33f, 0.33f, 0.33f), "toaster_handle2", {0.3f, 0.3f, 0.4f}, {0.4f, 0.4f, 0.7f}, 128);
      put(here * translate(0, -1.1f, 3) * scale(0.3f, 0.3f, 0.3f) * translate(0, f.handle * 4.8f, 0), "toaster_handle", {0.8f, 0.1f, 0.1f}, {1, 1, 1}, 20);
      put(back * translate(1, -1.5f, -3) * scale(0.08f, 0.08f, 0.08f) * turn(f.knob, 2), "toaster_knob", {0.8f, 0.1f, 0.1f}, {0, 0, 0}, 1);
      put(back * translate(0, -2.3f, 0), "toaster_base", {0.5f, 0.5f, 0.5f}, {1, 1, 1}, 20);
      for (int s = 0; s < 2; s++) {
        const Mat side = s == 0 ? here * translate(-4.8f, 0, 0) : here * translate(4.8f, 0, 0) * scale(-1, 1, 1);
        put(side, "toaster_wing", {0.7f, 0.7f, 0.7f}, {1, 1, 1}, 20);
        put(side * scale(0.5f, 0.5f, 0.5f) * translate(-2, -1, 0), "toaster_jet", {0.7f, 0.7f, 0.7f}, {1, 1, 1}, 20);
      }
      if (f.loaded) {
        const Mat in = here * translate(0, 1.01f, 0) * scale(0.91f, 0.91f, 0.91f) * turn(90, 2) * turn(90, 1) * translate(0, 0.72f, -0.95f);
        if (f.loaded & 1) put(in, "toast", {0.8f, 0.8f, 0.8f}, {0, 0, 0}, 1, 2);
        if (f.loaded & 2) put(in * translate(0, -1.46f, 0), "toast", {0.8f, 0.8f, 0.8f}, {0, 0, 0}, 1, 2);
      }
    }
    return out;
  }
};

}  // namespace toasters
