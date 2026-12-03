#pragma once

#include <string_view>

#include "util.h"

namespace game_command {

// Saved launcher settings survive a package downgrade to builds that predate the English action.
inline constexpr char kSavedInvocation[] = "spatialhub juego";

inline bool isWrapper(std::string_view executable, std::string_view action) {
  return hubidentity::isMain(hubidentity::basename(executable)) && (action == "game" || action == "juego");
}

}  // namespace game_command
