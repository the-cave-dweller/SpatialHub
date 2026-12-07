#pragma once
/* bug_tab_hint.h — (3.0.14) the one-time line that says where «Informar de un error» went. Rodolfo: «si no se ve el pill pon algo
   para que la primera vez se sepa que está».

   When the interface is wide enough to reach the bottom-left corner, the bug report button tucks into a tab on the frame's bottom
   edge (vkui.cpp). The first time that happens, the pill slides down into the tab and, for a few seconds, a line beside it says
   «Informar de un error está aquí abajo» (with a controller, how to get there too).

   Once per user: the mark `bug-tab-hint` in the state folder is written as soon as the line is painted, like the Full 3D hint
   (full3d_hint.h). ODYSSEYVK_BUG_TAB_HINT=1 brings it out whatever there is (the tests), =0 never. */
#include "util.h"

#include <cstdio>
#include <ctime>
#include <string>

namespace bugtabhint {

inline std::string markPath() { return rutaEstadoOdyssey("bug-tab-hint"); }

inline bool due() {
  if (const char *f = entornoOdyssey("ODYSSEYVK_BUG_TAB_HINT"); f && *f) return f[0] != '0';
  return !fileExists(markPath());
}

inline void markShown() {
  if (FILE *f = std::fopen(markPath().c_str(), "we")) {
    std::fprintf(f, "# the line saying where the tucked bug report button went came out once (bug_tab_hint.h): it is not shown again\nhora = %ld\n",
                 (long)std::time(nullptr));
    std::fclose(f);
  }
}

}  // namespace bugtabhint
