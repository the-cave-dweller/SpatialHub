#pragma once
#include "pad_dashboard.h"
#include "preferencias.h"
#include <filesystem>

namespace dashboard {
// The wall art is a cropped background for the launch card. It is prepared
// once, on the cover loader, and never leaves the local session.
inline void prepareBackdrop(Game &g) {
  if (!g.pixels || g.width <= 0 || g.height <= 0)
    return;
  int w = 0, h = 0;
  std::vector<uint8_t> picture;
  const char *home = std::getenv("HOME");
  if (home && !g.id.empty() && g.id.find_first_not_of("0123456789") == std::string::npos) {
    for (const auto *root : {"/.local/share/Steam", "/.steam/steam", "/.var/app/com.valvesoftware.Steam/.local/share/Steam"}) {
      const std::filesystem::path path = std::string(home) + root + "/appcache/librarycache/" + g.id + "/library_hero.jpg";
      std::error_code ec;
      if (std::filesystem::is_regular_file(path, ec) && prefs::readWallpaperImage(path.string(), picture, w, h) && w > 0 && h > 0 &&
          picture.size() == size_t(w) * size_t(h) * 4)
        break;
      picture.clear();
    }
  }
  const auto &pixels = picture.empty() ? *g.pixels : picture;
  if (picture.empty())
    w = g.width, h = g.height;
  if (pixels.size() != size_t(w) * size_t(h) * 4)
    return;
  const int dx = std::min(w, h * 2), dy = std::min(h, std::max(1, w / 2));
  auto out = std::make_shared<std::vector<uint8_t>>(512 * 256 * 4);
  for (int j = 0; j < 256; ++j)
    for (int i = 0; i < 512; ++i) {
      const int x = (w - dx) / 2 + i * dx / 512, y = (h - dy) / 2 + j * dy / 256;
      const auto *src = &pixels[4 * (size_t(y) * w + x)];
      auto *dst = &(*out)[4 * (512 * j + i)];
      const float v = j / 255.f, u = i / 511.f;
      const float shade = (picture.empty() ? .54f : 1.f) * (.17f + .32f * (1.f - u) + .26f * std::pow(std::abs(2.f * v - 1.f), 2.f));
      for (int k = 0; k < 3; ++k)
        dst[k] = uint8_t(src[k] * shade);
      dst[3] = 255;
    }
  g.backdrop = std::move(out);
}
} // namespace dashboard
