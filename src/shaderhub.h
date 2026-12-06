/* ShaderHub computes depth on demand for effects and previews. Performance mode uses the 3D converter's
   image estimator. Its input is the captured frame and it needs no model file or inference session. */
#pragma once

#include <cstdlib>
#include <string>

#include "config_dir.h"

namespace shaderhub {

#if defined(HAVE_ORT) || defined(SPATIALHUB_DEPTH_CONVERTER)
inline constexpr bool kDepthConverter = true;
#else
inline constexpr bool kDepthConverter = false;
#endif

/* what a serve.conf's text says: the last `shaderhub_rendimiento = ...` line rules; without it, no */
inline bool rendimientoEn(const std::string &texto) { return confdir::switchIn(texto, "shaderhub_rendimiento"); }

/* performance mode is on. ODYSSEYVK_SHADERHUB_RENDIMIENTO=1|0 fixes it for the tests */
inline bool rendimiento() {
  if (const char *e = std::getenv("ODYSSEYVK_SHADERHUB_RENDIMIENTO")) return e[0] == '1';
  return rendimientoEn(confdir::serveConfText());
}

}  // namespace shaderhub
