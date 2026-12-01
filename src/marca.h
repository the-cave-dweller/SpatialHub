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

#include <string>
#include <vector>

#include "pantallas.h"

namespace marca {

inline const char *nombre(bool sin3D) { return sin3D ? "ShaderHub" : "SpatialHub"; }

/* ShaderHub's red (its interface's accent) */
inline const float *rojo() {
  static const float c[3] = {0.90f, 0.27f, 0.30f};
  return c;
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
