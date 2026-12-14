/* dirent.h on Windows (the viewer's files only): what the common code takes from it is in posix_compat.h, which every one of
   them includes first (cmake/platform-windows.cmake, /FI). Calls with no Windows equivalent are not there: each has its own
   _WIN32 branch at its caller */
#pragma once
#include "../posix_compat.h"
