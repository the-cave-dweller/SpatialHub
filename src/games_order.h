/* games_order.h — (v1.74) Juegos' list by name, cut by letter, and the strip of letters outside its edge. Rodolfo: «divide la seccion de
   juegos por letra y añade un scroll fuera del borde de la seccion que sea justo por letra, como en android con el lanzador niagara», «no
   por default, que haya un boton de sort by name». Alone: tools/prueba_games_order.cpp */
#pragma once

#include <algorithm>
#include <cmath>
#include <string>

namespace games {

/* the name as it is sorted: lower case, without accents and without what is not a letter or a digit at its start */
inline std::string sortKey(const std::string &name) {
  std::string k;
  for (size_t i = 0; i < name.size(); i++) {
    const unsigned char c = (unsigned char)name[i];
    if (c < 0x80) {
      k += (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
    } else if (c == 0xC3 && i + 1 < name.size()) {   /* Latin-1's letters, in UTF-8: á is a, ñ is n */
      const unsigned char d = (unsigned char)name[++i] & 0x1F;
      static const char kPlain[] = "aaaaaaaceeeeiiiidnooooo-ouuuuypy";
      k += d < sizeof kPlain - 1 ? kPlain[d] : '~';
    } else {
      k += (char)c;
    }
  }
  size_t at = 0;
  while (at < k.size() && (unsigned char)k[at] < 0x80 && !((k[at] >= 'a' && k[at] <= 'z') || (k[at] >= '0' && k[at] <= '9'))) at++;
  return at < k.size() ? k.substr(at) : k;
}
/* its letter: A to Z, and # for the rest (digits, other scripts) */
inline std::string letterOf(const std::string &name) {
  const std::string k = sortKey(name);
  return !k.empty() && k[0] >= 'a' && k[0] <= 'z' ? std::string(1, (char)(k[0] - 32)) : std::string("#");
}
inline bool before(const std::string &a, const std::string &b) {
  const std::string la = letterOf(a), lb = letterOf(b);
  if ((la == "#") != (lb == "#")) return lb == "#";   /* # at the end */
  return sortKey(a) < sortKey(b);
}

/* the strip: `n` letters down a list `h` tall, in its middle, at most `most` apart. Where letter `k` is, from the list's top */
constexpr float kStep = 25.0f;
inline float stripStep(int n, float h, float most = kStep) { return n > 0 ? std::min(most, h / (float)n) : 0.0f; }
inline float stripY(int k, int n, float h, float most = kStep) {
  const float step = stripStep(n, h, most);
  return 0.5f * (h - step * (float)n) + step * ((float)k + 0.5f);
}
inline int stripAt(float y, int n, float h, float most = kStep) {
  const float step = stripStep(n, h, most);
  if (n <= 0 || step <= 0.0f) return -1;
  return std::max(0, std::min(n - 1, (int)std::floor((y - 0.5f * (h - step * (float)n)) / step)));
}
/* (3.0.56) the same place, not rounded to a letter: 0 on the first one's middle, n - 1 on the last one's (Ajustes' index, dragged) */
inline float stripPlace(float y, int n, float h, float most = kStep) {
  const float step = stripStep(n, h, most);
  if (n <= 0 || step <= 0.0f) return -1.0f;
  return std::max(0.0f, std::min((float)(n - 1), (y - 0.5f * (h - step * (float)n)) / step - 0.5f));
}
/* the wave around the mouse: 1 on it, fading over some three letters */
inline float wave(float dy) { return std::exp(-(dy * dy) / (2.0f * 34.0f * 34.0f)); }

}  // namespace games
