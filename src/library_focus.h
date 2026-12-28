#pragma once
#include "util.h"
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <map>
#include <unistd.h>

namespace libraryfocus {
// A 2D game can be running while the viewer still reports full3d.
inline bool gameRunning(const std::map<std::string, std::string> &hub) {
  const auto activity = hub.find("runtime_activity"), window = hub.find("juego");
  return (activity != hub.end() && activity->second == "game") ||
         (window != hub.end() && !window->second.empty() && window->second != "-");
}
// Both panels run in separate processes. Keep just a selection, never a
// launch command. A later gaming session takes precedence over this hint.
inline std::string load(long long lastPlayed) {
  std::string data, id;
  long long saved = 0;
  if (!readSmallFile(rutaEstadoOdyssey("library-selection"), data)) return {};
  std::istringstream in(data);
  if (!(in >> saved >> std::quoted(id)) || saved < lastPlayed) return {};
  return id;
}
inline void save(const std::string &id) {
  if (id.empty()) return;
  const auto path = rutaEstadoOdyssey("library-selection");
  const auto temp = path + "." + std::to_string(::getpid());
  std::ofstream out(temp);
  out << std::time(nullptr) << ' ' << std::quoted(id) << '\n';
  out.close();
  if (!out || std::rename(temp.c_str(), path.c_str())) std::remove(temp.c_str());
}
} // namespace libraryfocus
