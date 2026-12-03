/* ShaderHub computes depth on demand for effects and previews. Performance mode uses the 3D converter's
   image estimator. Its input is the captured frame and it needs no model file or inference session. */
#pragma once

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

#include "config_dir.h"

namespace shaderhub {

#if defined(HAVE_ORT) || defined(SPATIALHUB_DEPTH_CONVERTER)
inline constexpr bool kDepthConverter = true;
#else
inline constexpr bool kDepthConverter = false;
#endif

/* what a serve.conf's text says: the last `shaderhub_rendimiento = ...` line rules; without it, no */
inline bool rendimientoEn(const std::string &texto) {
  std::istringstream f(texto);
  std::string l;
  bool si = false;
  static const std::string clave = "shaderhub_rendimiento";
  while (std::getline(f, l)) {
    const size_t a = l.find_first_not_of(" \t");
    if (a == std::string::npos || l.compare(a, clave.size(), clave) != 0) continue;
    size_t ig = l.find_first_not_of(" \t", a + clave.size());
    if (ig == std::string::npos || l[ig] != '=') continue;   /* another key that starts the same */
    std::string v = l.substr(ig + 1);
    v = v.substr(0, v.find('#'));
    for (char &c : v) c = (char)std::tolower((unsigned char)c);
    si = v.find("si") != std::string::npos || v.find('1') != std::string::npos || v.find("on") != std::string::npos;
  }
  return si;
}

/* performance mode is on. ODYSSEYVK_SHADERHUB_RENDIMIENTO=1|0 fixes it for the tests */
inline bool rendimiento() {
  if (const char *e = std::getenv("ODYSSEYVK_SHADERHUB_RENDIMIENTO")) return e[0] == '1';
  std::ifstream f(confdir::ofXdg() + "/serve.conf");
  std::stringstream t;
  t << f.rdbuf();
  return rendimientoEn(t.str());
}

}  // namespace shaderhub
