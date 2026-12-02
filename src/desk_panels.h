/* desk_panels.h — (2.0) where Plasma's panels are, for what goes over the desktop */
#pragma once

#include "desk3d.h"

#include <vector>

namespace desk3d {
std::vector<Window> panelsOn(const Display &screen);
}
