/* shaderhub.h — (v1.18) ShaderHub's performance mode: without depth.
   Rodolfo: «la profundidad gasta mucho rendimiento en el modo no 3d?, si lo hace considera un modo rendimiento en
   shaderhub sin elka».
   MEASURED on 28 Nov with Cyberpunk at 3840x2160 in ShaderHub (that session's tools: three 22 s runs per phase):
     - with no effect reading it, the depth network did not run, but it was loaded on start-up anyway: some 650 MB of its
       card's memory and 0.7 s of the start-up;
     - with MXAO (it reads the depth): one map every 3 frames, a third of a core more in the viewer and the network busying
       its card (9 to 16 % of an RTX 5080; on the game's card, taken from the game);
     - and a bug: on removing the effect the network kept running until the session closed (efectos_vk.h, conProfundidad).
   What remains:
     - in ShaderHub the network is no longer loaded on start-up: it is loaded the first time an active effect reads depth;
     - `shaderhub_rendimiento = si` in serve.conf (the switch in Settings and the «Rendimiento» button of ShaderHub's pill):
       the effects that read depth do not run and the network is neither loaded nor run.
   It is read here, with no other dependencies, because both the viewer and the panel look at it. tools/prueba_shaderhub.cpp */
#pragma once

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

namespace shaderhub {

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
  const char *x = std::getenv("XDG_CONFIG_HOME"), *h = std::getenv("HOME");
  const std::string ruta = (x && *x ? std::string(x) : std::string(h ? h : "") + "/.config") + "/odysseyvk/serve.conf";
  std::ifstream f(ruta);
  std::stringstream t;
  t << f.rdbuf();
  return rendimientoEn(t.str());
}

}  // namespace shaderhub
