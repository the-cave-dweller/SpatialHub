/* The visible name follows the display: SpatialHub in 3D and ShaderHub in 2D.
   Both modes use the same application ID and command. */
#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>
#include <sys/stat.h>
#include <vector>

#include "pantallas.h"
#include "util.h"

namespace marca {

inline const char *nombre(bool sin3D) { return sin3D ? "ShaderHub" : hubidentity::kProductName; }

using Accent = std::array<float, 3>;
enum class Palette { SpatialHub, ShaderHub, Performance, Oem, Dlss };

inline constexpr Accent kSpatialHubAccent{0.40f, 0.72f, 1.0f};
inline constexpr Accent kShaderHubAccent{0.90f, 0.27f, 0.30f};
inline constexpr Accent kPerformanceAccent{0xDE / 255.0f, 0xAA / 255.0f, 0x7C / 255.0f};
inline constexpr Accent kOemAccent{0xA8 / 255.0f, 0x5C / 255.0f, 0xF6 / 255.0f};
inline constexpr Accent kDlssAccent{0x76 / 255.0f, 0xB9 / 255.0f, 0.0f};

inline constexpr std::array<Accent, 5> kAccents{
    kSpatialHubAccent, kShaderHubAccent, kPerformanceAccent, kOemAccent, kDlssAccent};

// A flat ShaderHub surface is red. SpatialHub uses purple for OEM, amber for Performance,
// green for the DLSS feed, and blue for its other views.
inline constexpr Palette palette(bool shaderHub, bool performance, bool oem, bool dlss) {
  if (shaderHub) return Palette::ShaderHub;
  if (oem) return Palette::Oem;
  if (performance) return Palette::Performance;
  if (dlss) return Palette::Dlss;
  return Palette::SpatialHub;
}

inline constexpr Accent accent(bool shaderHub, bool performance = false, bool oem = false, bool dlss = false) {
  return kAccents[static_cast<std::size_t>(palette(shaderHub, performance, oem, dlss))];
}

inline constexpr uint32_t accentRgb(const Accent &color) {
  return (static_cast<uint32_t>(color[0] * 255.0f + 0.5f) << 16) |
         (static_cast<uint32_t>(color[1] * 255.0f + 0.5f) << 8) |
         static_cast<uint32_t>(color[2] * 255.0f + 0.5f);
}

// Separate overlays receive the same accent through an RGB8 runtime record.
inline constexpr Palette palette(const Accent &color) {
  const uint32_t rgb = accentRgb(color);
  for (std::size_t i = 0; i < kAccents.size(); ++i)
    if (rgb == accentRgb(kAccents[i])) return static_cast<Palette>(i);
  return Palette::SpatialHub;
}

inline const float *rojo() { return kShaderHubAccent.data(); }

inline Accent accentForOutput(const std::string &output, const std::string &fallback3d, bool performance,
                              const std::string &accentPath, long viewerPid) {
  if (viewerPid > 0 && !output.empty()) {
    struct stat info{};
    if (::stat(accentPath.c_str(), &info) == 0 && std::time(nullptr) - info.st_mtime < 5) {
      if (FILE *file = std::fopen(accentPath.c_str(), "r")) {
        unsigned r = 0, g = 0, b = 0;
        char connector[128]{};
        long pid = -1;
        const int fields = std::fscanf(file, "%02x%02x%02x %127s %ld", &r, &g, &b, connector, &pid);
        std::fclose(file);
        if (fields == 5 && output == connector && pid == viewerPid)
          return {(float)r / 255.0f, (float)g / 255.0f, (float)b / 255.0f};
      }
    }
  }
  bool shaderHub = !output.empty() && !fallback3d.empty() && output != fallback3d;
  const auto known = pantallas::lista();
  for (const auto &display : known) {
    if (display.conector == output) return accent(display.clase != pantallas::Con3D, performance);
  }
  if (output.empty() && !known.empty()) shaderHub = !pantallas::hay3D(known);
  return accent(shaderHub, performance);
}

// Use the active mode's brand for both current and older text and retain the public CLI name in either mode.
inline std::string pon(std::string text, bool sin3D) {
  const auto replace = [&](std::string_view from, std::string_view to) {
    for (auto pos = text.find(from); pos != text.npos; pos = text.find(from, pos + to.size()))
      text.replace(pos, from.size(), to);
  };
  const std::string_view brand = nombre(sin3D);
  if (sin3D) replace(hubidentity::kProductName, brand);
  replace(hubidentity::kLegacyProductName, brand);
  replace("odysseyvk ", "spatialhub ");
  return text;
}

/* The machine's face, for what has no panel in front (desktop notifications, the tray): ShaderHub if some connected
   display is known and none does 3D. It is looked at once per process */
inline bool equipoSin3D() {
  static const bool sin = [] {
    const std::vector<pantallas::Pantalla> v = pantallas::lista();
    return !v.empty() && !pantallas::hay3D(v);
  }();
  return sin;
}

}  // namespace marca
