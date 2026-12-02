/* window_shots.h — (1.98) a picture of each window, as KWin gives it on its own (zkde_screencast): even the part another one covers. For the screen
   savers that move the windows' pictures (dodge.h) */
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct WindowShot {
  std::string id;
  int w = 0, h = 0;
  std::vector<uint8_t> rgba;
};
/* those it could take in `seconds` at most; without capture, none */
std::vector<WindowShot> takeShots(const std::vector<std::string> &ids, double seconds);
