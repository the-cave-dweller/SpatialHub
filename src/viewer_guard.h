// Session policy for the viewer. Keep this independent of the GPU menu:
// the menu need not exist (one GPU) and a previous game's layer may be alive.
#pragma once

#include <istream>
#include <string>

namespace viewerguard {
// The lightweight Windows launcher does not link the full viewer. Accept
// only an explicit per-title shield. A zero here never overrides a platform
// refusal, including an anti-cheat finding or a pending check.
inline bool requested(std::istream &settings, const std::string &game) {
  if (game.empty()) return false;
  auto trim = [](std::string value) {
    const auto first = value.find_first_not_of(" \t\r");
    if (first == std::string::npos) return std::string{};
    return value.substr(first, value.find_last_not_of(" \t\r") - first + 1);
  };
  bool selected = false, result = false;
  for (std::string line; std::getline(settings, line);) {
    line = trim(line);
    if (line.empty() || line.front() == '#') continue;
    if (line.front() == '[' && line.back() == ']') {
      selected = trim(line.substr(1, line.size() - 2)) == game;
      continue;
    }
    const auto eq = line.find('=');
    if (!selected || eq == std::string::npos || trim(line.substr(0, eq)) != "efectos_solo_visor") continue;
    const auto value = trim(line.substr(eq + 1));
    if (value == "0" || value == "1") result = value == "1";
  }
  return result;
}

inline bool outside(bool shield, bool guest, bool platformAllows) {
  return shield || guest || !platformAllows;
}

inline bool frameControl(int row, int value) {
  // Viewer power, neural scaling, multiplier, presentation and target only. In particular
  // exclude the install, profile handoff and "close and apply" actions.
  return value >= 0 && ((row == 0 && value <= 6) || (row == 2 && value <= 7) ||
                        (row == 3 && value <= 3) || (row == 6 && value <= 2));
}

template<class State>
void suppressGameDepth(State &ui) {
  auto &hud = ui.hud.state();
  if (hud.oemPill || hud.oemAsk || hud.depthSource || ui.oemOn) ui.inputChanged = true;
  hud.oemPill = hud.oemAsk = ui.oemOn = ui.layerPresent = false;
  hud.depthSource = ui.oemAsked = ui.oemAnswer = ui.depthSourceAsked = 0;
  ui.oemFromMemory = ui.alternarModelo = false;
}
}  // namespace viewerguard
