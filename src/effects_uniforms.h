#pragma once
/* effects_uniforms.h — an effect's uniform buffer on the processor: the values the settings give its controls, and the ones
   the runtime gives the uniforms with a `source` annotation (timer, frametime, framecount, random, date, pingpong,
   bufready_depth). Shared by the viewer's Vulkan chain (efectos_vk.cpp) and the Windows hook's in-game runtimes
   (src/windows/dx/fx_runtime_d3d11.cpp, fx_runtime_d3d9.cpp): the buffer's layout is the module's (reshadefx computes each uniform's offset for its
   code generator: std140-like for SPIR-V, HLSL's packing for HLSL), and what goes in each place is the same in both.

   Header-only: reshadefx's module description and nothing else. tools/test_effects_core.cpp checks it on a compiled .fx. */
#include "efectos.h"

#include "effect_module.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <random>
#include <string>
#include <vector>

namespace efectos {
namespace uniforms {

inline const reshadefx::annotation *annotation(const std::vector<reshadefx::annotation> &v, const char *n) {
  for (const auto &a : v)
    if (a.name == n) return &a;
  return nullptr;
}

/* a value in the uniform buffer, in its type (bools go as 32-bit uint, as ReShade's SPIR-V leaves them). `floats`: D3D9's
   shader model 3 keeps every uniform in float registers whatever its type, and ReShade writes ints there as floats and
   bools as 0.0 and 1.0 */
inline void write(std::vector<uint8_t> &d, uint32_t off, const reshadefx::type &t, int comp, double v, bool floats = false) {
  const size_t o = (size_t)off + (size_t)comp * 4u;
  if (o + 4 > d.size()) return;
  if (floats && !t.is_floating_point()) {
    const float f = t.is_boolean() ? (v != 0.0 ? 1.0f : 0.0f) : t.is_signed() ? (float)std::lround(v) : (float)std::max(0L, std::lround(v));
    std::memcpy(d.data() + o, &f, 4);
  } else if (t.is_floating_point()) {
    const float f = (float)v;
    std::memcpy(d.data() + o, &f, 4);
  } else if (t.is_boolean()) {
    const uint32_t u = v != 0.0 ? 1u : 0u;
    std::memcpy(d.data() + o, &u, 4);
  } else if (t.is_signed()) {
    const int32_t i = (int32_t)std::lround(v);
    std::memcpy(d.data() + o, &i, 4);
  } else {
    const uint32_t u = (uint32_t)std::max(0L, std::lround(v));
    std::memcpy(d.data() + o, &u, 4);
  }
}

/* the controls' values: the .fx's initializers, then what the settings say (`Name`, `Name[1]`); uniforms with a source are
   left to fillSources */
inline void fillValues(std::vector<uint8_t> &data, const reshadefx::effect_module &m, const Efecto &settings, bool floats = false) {
  for (const reshadefx::uniform &u : m.uniforms) {
    if (annotation(u.annotations, "source") || !u.type.is_numeric()) continue;
    const int n = (int)std::min<uint32_t>(16, u.type.components() * std::max<uint32_t>(1, u.type.is_array() ? u.type.array_length : 1));
    if (u.has_initializer_value)
      for (int k = 0; k < n; k++)
        write(data, u.offset, u.type, k,
              u.type.is_floating_point() ? (double)u.initializer_value.as_float[k]
              : u.type.is_signed()        ? (double)u.initializer_value.as_int[k]
                                          : (double)u.initializer_value.as_uint[k],
              floats);
    if (u.type.is_matrix() || u.type.is_array()) continue;
    for (int k = 0; k < (int)u.type.rows; k++) {
      const std::string clave = u.type.rows > 1 ? u.name + "[" + std::to_string(k) + "]" : u.name;
      const std::string *v = settings.valor(clave);
      if (!v) continue;
      const double x = *v == "true" ? 1.0 : *v == "false" ? 0.0 : std::strtod(v->c_str(), nullptr);
      write(data, u.offset, u.type, k, x, floats);
    }
  }
}

/* what the runtime knows this frame, for the uniforms with a source */
struct Frame {
  double sinceStart = 0.0;   /* seconds since the chain started (timer) */
  double delta = 1.0 / 60.0; /* seconds since the last frame (frametime, pingpong) */
  uint64_t count = 0;        /* frames (framecount) */
  bool depthReady = false;   /* the DEPTH texture holds a depth this frame (bufready_depth) */
};

/* the uniforms the program sets (ReShade's `source` annotations). `rng`: the runtime's own generator, kept across frames.
   key, mousepoint, overlay_open and the others stay at zero: no runtime of ours gives them */
inline void fillSources(std::vector<uint8_t> &data, const reshadefx::effect_module &m, const Frame &f, std::mt19937 &rng,
                        bool floats = false) {
  for (const reshadefx::uniform &u : m.uniforms) {
    const auto *s = annotation(u.annotations, "source");
    if (!s) continue;
    const std::string &src = s->value.string_data;
    if (src == "timer") write(data, u.offset, u.type, 0, f.sinceStart * 1000.0, floats);
    else if (src == "frametime") write(data, u.offset, u.type, 0, f.delta * 1000.0, floats);
    else if (src == "framecount") write(data, u.offset, u.type, 0, (double)(f.count % 0x7fffffff), floats);
    else if (src == "random") {
      int lo = 0, hi = 32767;
      if (const auto *a = annotation(u.annotations, "min")) lo = a->value.as_int[0];
      if (const auto *a = annotation(u.annotations, "max")) hi = a->value.as_int[0];
      if (hi < lo) std::swap(lo, hi);
      for (uint32_t k = 0; k < u.type.rows; k++) write(data, u.offset, u.type, (int)k, lo + (int)(rng() % (uint32_t)(hi - lo + 1)), floats);
    } else if (src == "date") {
      const time_t now = std::time(nullptr);
      struct tm lt {};
#ifdef _WIN32
      localtime_s(&lt, &now);
#else
      localtime_r(&now, &lt);
#endif
      const double v[4] = {(double)lt.tm_year + 1900, (double)lt.tm_mon + 1, (double)lt.tm_mday, (double)(lt.tm_hour * 3600 + lt.tm_min * 60 + lt.tm_sec)};
      for (uint32_t k = 0; k < u.type.rows && k < 4; k++) write(data, u.offset, u.type, (int)k, v[k], floats);
    } else if (src == "pingpong") {
      /* goes back and forth between min and max at `step` per second: (value, direction) */
      float lo = 0.0f, hi = 1.0f, step = 1.0f;
      if (const auto *a = annotation(u.annotations, "min")) lo = a->type.is_floating_point() ? a->value.as_float[0] : (float)a->value.as_int[0];
      if (const auto *a = annotation(u.annotations, "max")) hi = a->type.is_floating_point() ? a->value.as_float[0] : (float)a->value.as_int[0];
      if (const auto *a = annotation(u.annotations, "step")) step = a->type.is_floating_point() ? a->value.as_float[0] : (float)a->value.as_int[0];
      float v = 0.0f, dir = 1.0f;
      std::memcpy(&v, data.data() + u.offset, 4);
      if (u.type.rows > 1) std::memcpy(&dir, data.data() + u.offset + 4, 4);
      if (dir == 0.0f) dir = 1.0f;
      v += dir * step * (float)f.delta;
      if (v >= hi) v = hi, dir = -1.0f;
      if (v <= lo) v = lo, dir = 1.0f;
      write(data, u.offset, u.type, 0, v, floats);
      if (u.type.rows > 1) write(data, u.offset, u.type, 1, dir, floats);
    } else if (src == "bufready_depth") {
      write(data, u.offset, u.type, 0, f.depthReady ? 1.0 : 0.0, floats);
    }
  }
}

/* some uniform has a source: the chain has to run again every frame even if its picture did not change */
inline bool hasSources(const reshadefx::effect_module &m) {
  for (const auto &u : m.uniforms)
    if (annotation(u.annotations, "source")) return true;
  return false;
}

/* the uniform buffer's size, rounded to 16 bytes and at least 16 (both APIs bind whole 16-byte rows) */
inline uint32_t bufferSize(const reshadefx::effect_module &m) { return std::max<uint32_t>(16, (m.total_uniform_size + 15u) & ~15u); }

}  // namespace uniforms
}  // namespace efectos
