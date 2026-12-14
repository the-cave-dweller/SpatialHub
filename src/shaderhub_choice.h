#pragma once
/* shaderhub_choice.h — (3.2.14) ShaderHub on displays without 3D, chosen per monitor.

   ShaderHub is the 2D viewer (effects and frame generation) the service starts over a full-screen window on a display
   without 3D. It used to start by itself on every such display; Noa3's PR #9 made it opt-in with one global switch. Rodolfo
   asked for this instead: the first time something goes full screen on a display without 3D, a card asks whether to use
   ShaderHub there, and the answer is kept for that monitor and shown as a switch in its chip's drop-down in the hub.

   The choice is kept by the monitor's key (pantallas::keyOf: EDID maker, product and serial, so it follows the monitor to
   another connector) in ~/.config/spatialhub/shaderhub-displays, one "KEY on|off" line each. No line = not chosen yet. */

#include <map>
#include <sstream>
#include <string>

namespace shaderhubchoice {

enum Choice { Ask = -1, Off = 0, On = 1 };

inline const char *fileName() { return "shaderhub-displays"; }

inline std::map<std::string, Choice> parse(const std::string &text) {
  std::map<std::string, Choice> all;
  std::istringstream lines(text);
  std::string line;
  while (std::getline(lines, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream words(line);
    std::string key, value;
    if (!(words >> key >> value)) continue;
    if (value == "on") all[key] = On;
    else if (value == "off") all[key] = Off;
  }
  return all;
}

inline std::string format(const std::map<std::string, Choice> &all) {
  std::string out = "# ShaderHub on each display without 3D (on | off), by monitor; no line = ask the first time\n";
  for (const auto &[key, choice] : all)
    if (choice != Ask) out += key + (choice == On ? " on\n" : " off\n");
  return out;
}

inline Choice of(const std::map<std::string, Choice> &all, const std::string &key) {
  const auto it = all.find(key);
  return it == all.end() ? Ask : it->second;
}

/* A monitor key goes in the file as one word. */
inline bool validKey(const std::string &key) { return !key.empty() && key.find_first_of(" \t\r\n#") == std::string::npos; }

/* What the service does with a full-screen window on a display without 3D. */
enum Action { Leave2D, Start, AskFirst };

/* shaderHubOn: `shaderhub = no` turns ShaderHub off everywhere. flatApp: the application is noted as flat 2D.
   explicitApp: the application has its own `auto = app:<mode>`, which counts as asking for it. forcedLens: a 3D monitor
   the user set to 2D mode, which is a choice of ShaderHub already. */
inline Action decide(Choice choice, bool shaderHubOn, bool flatApp, bool explicitApp, bool forcedLens) {
  if (!shaderHubOn || flatApp) return Leave2D;
  if (explicitApp || forcedLens) return Start;
  if (choice == On) return Start;
  if (choice == Off) return Leave2D;
  return AskFirst;
}

/* (3.5.4) Noa3's PR #7, with the rule agreed there: Full 3D steps aside for a game chosen for ANOTHER output only when
   that game needs the viewer there. A game on another 3D monitor gets a 3D session, and a game on a display without 3D
   gets one only through ShaderHub (asked first counts: the question can only come once Full 3D has stepped aside).
   With ShaderHub left out on that display, the game runs there as it is and Full 3D stays on its own monitor. */
inline bool fullDesktopYields(bool otherOutputIs3D, Action shaderHubThere) {
  return otherOutputIs3D || shaderHubThere != Leave2D;
}

}  // namespace shaderhubchoice
