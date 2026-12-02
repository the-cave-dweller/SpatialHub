#pragma once
/* full3d_hint.h — (2.2) the one-time hint that invites to try Full 3D mode. Rodolfo: «first time you open the hub if you have
   not seen it show an arrow on your first 3d monitor tab to show user a message inviting to try full3d mode, once it is seen
   never show again».

   An arrow points at the first 3D monitor's chip in the hub's top bar (Hud::State::full3dHint), with a small card under it.
   It is not modal: a click on the card closes it, and pointing at the chip (which opens Full 3D's switch under it) does too.

   When: on opening the interface on the desktop (State::marco), with no session, no game in front and not in the debug view;
   only where Full 3D mode can be used (State::full3dCan: the chosen screen is the 3D one and this desktop can do it, entorno::full3d)
   and while it is off. One thing at a time: while the MAKO FG offer of the first opening is up (mako_offer.h), this waits, and
   comes out when that one closes.

   Once: the mark `full3d-aviso` in the state folder is written as soon as the arrow is painted, whatever is done with it.
   ODYSSEYVK_FULL3D_AVISO=1 brings it out whatever there is (the tests), =0 never. */
#include "util.h"

#include <cstdio>
#include <ctime>
#include <string>

namespace full3dhint {

inline std::string markPath() { return rutaEstadoOdyssey("full3d-aviso"); }

/* not shown yet (or forced) */
inline bool due() {
  if (const char *f = entornoOdyssey("ODYSSEYVK_FULL3D_AVISO"); f && *f) return f[0] != '0';
  return !fileExists(markPath());
}

/* forced on by the tests: then it also comes out over Full 3D mode already on */
inline bool forced() {
  const char *f = entornoOdyssey("ODYSSEYVK_FULL3D_AVISO");
  return f && f[0] == '1';
}

inline void markShown() {
  const std::string path = markPath();
  if (FILE *f = std::fopen(path.c_str(), "we")) {
    std::fprintf(f, "# the hint inviting to try Full 3D mode came out the first time the hub opened (full3d_hint.h): it is not shown again\nhora = %ld\n",
                 (long)std::time(nullptr));
    std::fclose(f);
  }
}

}  // namespace full3dhint
