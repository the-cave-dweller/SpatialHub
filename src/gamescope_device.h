#pragma once
/* gamescope_device.h — (3.5.2) the card a gamescope command line asks for with `--prefer-vk-device VENDOR:DEVICE`.

   integ::forgeUsesTwoCards keeps Neural Forge off when its route uses two GPUs. It knew the game's card from the hub's
   render card (`tarjeta_render`, which also writes gamescope's `--prefer-vk-device`) and from DXVK's, vkd3d-proton's and
   Mesa's device filters. A `--prefer-vk-device` typed by hand was not seen: in the hub's own gamescope options
   (`gs_otros`), or in a Steam line written without the hub. The game then draws on that card, and the guard took it for
   the monitor's.

   The parsing is pure; runningDevice reads /proc (or a root given for the test). tools/test_gamescope_device.cpp walks both. */
#include <cctype>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace gamescopedevice {

inline std::string lower(std::string s) {
  for (char &c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}

/* gamescope's own options, up to `--` (what follows is the game's command): the lower-case device, or empty */
inline std::string fromArgs(const std::vector<std::string> &args) {
  for (size_t i = 0; i < args.size(); ++i) {
    const std::string &a = args[i];
    if (a == "--") break;
    if (a == "--prefer-vk-device" && i + 1 < args.size() && args[i + 1] != "--") return lower(args[i + 1]);
    if (a.rfind("--prefer-vk-device=", 0) == 0) return lower(a.substr(19));
  }
  return {};
}

/* the same from a line of options, split at blanks (the hub's `gs_otros`; a device needs no quotes) */
inline std::string fromOptions(const std::string &text) {
  std::vector<std::string> words;
  std::string w;
  for (char c : text) {
    if (std::isspace((unsigned char)c)) {
      if (!w.empty()) words.push_back(w), w.clear();
    } else {
      w += c;
    }
  }
  if (!w.empty()) words.push_back(w);
  return fromArgs(words);
}

/* a process's argv[0] is gamescope itself (not gamescopereaper, which sits between gamescope and the game) */
inline bool isGamescope(const std::string &argv0) {
  const size_t slash = argv0.rfind('/');
  return (slash == std::string::npos ? argv0 : argv0.substr(slash + 1)) == "gamescope";
}

/* the device of the gamescope a process runs inside, walking up from `pid` (its parent, for the caller's own launch):
   `spatialhub game` is gamescope's grandchild (gamescope → gamescopereaper → env → spatialhub game), so a few parents up
   are enough. Empty when no gamescope is found or it names no device */
inline std::string runningDevice(int pid, const std::string &procRoot = "/proc") {
  for (int depth = 0; depth < 8 && pid > 1; ++depth) {
    const std::string dir = procRoot + "/" + std::to_string(pid);
    std::ifstream cmd(dir + "/cmdline", std::ios::binary);
    const std::string raw((std::istreambuf_iterator<char>(cmd)), std::istreambuf_iterator<char>());
    std::vector<std::string> args;
    for (size_t at = 0; at < raw.size();) {
      const size_t end = raw.find('\0', at);
      args.push_back(raw.substr(at, end == std::string::npos ? std::string::npos : end - at));
      if (end == std::string::npos) break;
      at = end + 1;
    }
    if (!args.empty() && isGamescope(args[0])) return fromArgs(args);
    std::ifstream stat(dir + "/stat");
    std::string line;
    std::getline(stat, line);
    const size_t close = line.rfind(')');
    if (close == std::string::npos) break;
    char state = 0;
    int parent = 0;
    if (std::sscanf(line.c_str() + close + 1, " %c %d", &state, &parent) != 2) break;
    pid = parent;
  }
  return {};
}

}  // namespace gamescopedevice
