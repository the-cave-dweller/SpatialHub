/* marca.h — (v1.18) the visible name: SpatialHub with 3D and ShaderHub without it.
   Rodolfo: «que la version no 3d se llame ShaderHUB y la 3D que sea SpatialHUB, la interfaz no 3d debe ser roja, haz todo
   el rebrand».
   The program is one (the command, the service and their folders are still called `odysseyvk`: changing them would leave
   whoever already has it without settings or calibration); what changes is how it presents itself. Texts are still written
   with «OdysseyVK» (in all languages) and the current name is put in when drawing them (Hud::text) and when notifying the
   desktop: so a single table serves both faces.
     SpatialHub  the chosen display does 3D (the Odyssey): everything as always;
     ShaderHub   a normal display: games, effects (shaders) and frame generation, in red. */
#pragma once

#include <array>
#include <cstdio>
#include <ctime>
#include <string>
#include <sys/stat.h>
#include <vector>

#include "pantallas.h"

namespace marca {

inline const char *nombre(bool sin3D) { return sin3D ? "ShaderHub" : "SpatialHub"; }

using Accent = std::array<float, 3>;
inline constexpr Accent kShaderHubAccent{0.90f, 0.27f, 0.30f};
inline constexpr Accent kOemAccent{0xA8 / 255.0f, 0x5C / 255.0f, 0xF6 / 255.0f};

// A flat ShaderHub surface is red. SpatialHub uses purple for OEM, amber for Performance,
// green for the DLSS feed, and blue for its other views.
inline constexpr Accent accent(bool shaderHub, bool performance = false, bool oem = false, bool dlss = false) {
  if (shaderHub) return kShaderHubAccent;
  if (oem) return kOemAccent;
  if (performance) return {0xDE / 255.0f, 0xAA / 255.0f, 0x7C / 255.0f};
  if (dlss) return {0x76 / 255.0f, 0xB9 / 255.0f, 0.0f};
  return {0.40f, 0.72f, 1.0f};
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

/* the text with the current name where it says «OdysseyVK» */
inline std::string pon(const std::string &s, bool sin3D) {
  static const std::string viejo = "OdysseyVK";
  size_t i = s.find(viejo);
  if (i == std::string::npos) return s;
  std::string r = s;
  const std::string nuevo = nombre(sin3D);
  while (i != std::string::npos) {
    r.replace(i, viejo.size(), nuevo);
    i = r.find(viejo, i + nuevo.size());
  }
  return r;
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
