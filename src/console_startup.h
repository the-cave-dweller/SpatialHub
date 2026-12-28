#pragma once

#include <string>

namespace consolestart {

enum class Mode { Desktop, Console, Remember };

inline Mode parse(const std::string &value) {
  if (value == "console") return Mode::Console;
  if (value == "remember") return Mode::Remember;
  return Mode::Desktop;
}

inline const char *name(Mode mode) {
  if (mode == Mode::Console) return "console";
  if (mode == Mode::Remember) return "remember";
  return "desktop";
}

inline bool wantsConsole(Mode mode, Mode last) {
  return mode == Mode::Console || (mode == Mode::Remember && last == Mode::Console);
}

} // namespace consolestart
