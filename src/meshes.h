/* meshes.h — (2.0) solids for a screen saver: a file with parts (triangles, with their normals) and pictures, and what is drawn of it in each frame. Numbers
   as the little-endian processors have them. After its first line, the notice of whoever made them */
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace meshes {

struct Part {
  std::string name;
  uint32_t first = 0, n = 0;
};
struct Picture {
  int w = 0, h = 0;
  std::vector<uint8_t> rgba;
};
struct File {
  std::string notice;
  std::vector<Part> parts;
  std::vector<float> verts;   /* six per vertex: where it is, and its normal */
  std::vector<Picture> pictures;
};
/* false if it is not what it should be: it comes from the network */
inline bool read(const std::string &b, File &out) {
  out = File{};
  static const char kFirst[] = "SHMESH1\n";
  if (b.compare(0, sizeof kFirst - 1, kFirst) != 0) return false;
  size_t at = b.find('\0');
  if (at == std::string::npos) return false;
  out.notice = b.substr(sizeof kFirst - 1, at - (sizeof kFirst - 1));
  at++;
  auto number = [&](uint32_t &v) {
    if (b.size() - at < 4) return false;
    std::memcpy(&v, b.data() + at, 4);
    at += 4;
    return true;
  };
  uint32_t n = 0;
  if (!number(n) || n == 0 || n > 64) return false;
  for (uint32_t k = 0; k < n; k++) {
    if (b.size() - at < 24) return false;
    Part p;
    p.name = std::string(b.data() + at, 16).c_str();
    at += 16;
    if (!number(p.first) || !number(p.n)) return false;
    out.parts.push_back(p);
  }
  if (!number(n) || n == 0 || n > 60000 || (b.size() - at) / 24 < n) return false;
  out.verts.resize((size_t)n * 6);
  std::memcpy(out.verts.data(), b.data() + at, (size_t)n * 24);
  at += (size_t)n * 24;
  for (float v : out.verts)
    if (!std::isfinite(v) || std::fabs(v) > 1000.0f) return false;
  for (const Part &p : out.parts)
    if (p.n > n || p.first > n - p.n || p.n % 3) return false;
  if (!number(n) || n > 8) return false;
  for (uint32_t k = 0; k < n; k++) {
    uint32_t w = 0, h = 0;
    if (!number(w) || !number(h) || w == 0 || h == 0 || w > 512 || h > 512 || b.size() - at < (size_t)w * h * 3) return false;
    Picture p;
    p.w = (int)w, p.h = (int)h;
    p.rgba.resize((size_t)w * h * 4);
    for (size_t i = 0; i < (size_t)w * h; i++) {
      for (int c = 0; c < 3; c++) p.rgba[i * 4 + (size_t)c] = (uint8_t)b[at + i * 3 + (size_t)c];
      p.rgba[i * 4 + 3] = 255;
    }
    at += (size_t)w * h * 3;
    out.pictures.push_back(std::move(p));
  }
  return at == b.size();
}

/* ---- matrices, by columns, as the card takes them ---- */
using Mat = std::array<float, 16>;
inline Mat identity() { return {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; }
inline Mat operator*(const Mat &a, const Mat &b) {
  Mat o{};
  for (int c = 0; c < 4; c++)
    for (int r = 0; r < 4; r++)
      for (int k = 0; k < 4; k++) o[(size_t)(c * 4 + r)] += a[(size_t)(k * 4 + r)] * b[(size_t)(c * 4 + k)];
  return o;
}
inline Mat translate(float x, float y, float z) {
  Mat m = identity();
  m[12] = x, m[13] = y, m[14] = z;
  return m;
}
inline Mat scale(float x, float y, float z) { return {x, 0, 0, 0, 0, y, 0, 0, 0, 0, z, 0, 0, 0, 0, 1}; }
/* degrees, around that axis (0 x, 1 y, 2 z) */
inline Mat turn(float degrees, int axis) {
  const float a = degrees * 0.017453293f, c = std::cos(a), s = std::sin(a);
  if (axis == 0) return {1, 0, 0, 0, 0, c, s, 0, 0, -s, c, 0, 0, 0, 0, 1};
  if (axis == 1) return {c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, 0, 0, 0, 1};
  return {c, s, 0, 0, -s, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
}

/* one part, where it goes and what it is made of. What the card takes in one go (128 bytes at most) */
struct Draw {
  Mat model = identity();                     /* to what the eye sees: x to the right, y up, z towards it */
  float colour[4] = {1, 1, 1, 0};             /* and what picture it has: 0 none, 1 the first one, as a reflection, 2 the second one, over it */
  float shine[4] = {1, 1, 1, 20};             /* its light, and how tight it is */
  uint32_t first = 0, n = 0;
};

}  // namespace meshes
