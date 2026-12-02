/* full3d_kde.cpp — see full3d_kde.h. KDE's own tools write its files (kwriteconfig6, with --notify for the animation speed, which every
   program reads live), and the effect is loaded or unloaded in KWin over the bus, as its settings page does. */
#include "full3d_kde.h"

#include "bususuario.h"
#include "util.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <unistd.h>

namespace full3dkde {
namespace {

struct Setting {
  const char *id, *file, *group, *key, *standard;
  bool notify;
};
constexpr Setting settings[] = {{"slideback", "kwinrc", "Plugins", "slidebackEnabled", "true", false},
    {"animation", "kdeglobals", "KDE", "AnimationDurationFactor", "2", true}};
using Values = std::map<std::string, std::string>;

std::string trimmed(std::string s) {
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
  return s;
}
bool valid(const Setting &setting, const std::string &value) {
  if (value.empty()) return true;
  if (!setting.notify) return value == "true" || value == "false" || value == "1" || value == "0";
  if (value.find_first_not_of("0123456789.eE+-") != std::string::npos) return false;
  char *end = nullptr;
  const double duration = std::strtod(value.c_str(), &end);
  return end == value.c_str() + value.size() && std::isfinite(duration) && duration >= 0.0;
}

bool readCurrent(Values &values) {
  for (const Setting &setting : settings) {
    std::string out;
    const std::string what = std::string("kreadconfig6 --file ") + setting.file + " --group " + setting.group + " --key " + setting.key;
    if (runCapture(what + " 2>/dev/null", out) != 0) return false;
    const std::string value = trimmed(out);
    if (!valid(setting, value)) return false;
    values[setting.id] = value;
  }
  return true;
}
/* "" deletes it */
bool writeKey(const Setting &setting, const std::string &value) {
  if (!valid(setting, value)) return false;
  std::string out;
  const std::string head = std::string("kwriteconfig6 ") + (setting.notify ? "--notify " : "") +
      "--file " + setting.file + " --group " + setting.group + " --key " + setting.key;
  return runCapture(value.empty() ? head + " --delete 2>&1" : head + " '" + value + "' 2>&1", out) == 0;
}
bool slideBackCall(const char *method, bool readResult, bool shortTimeout) {
#ifdef HAVE_SDBUS
  sd_bus *bus = nullptr;
  if (abrirBusUsuario(&bus) < 0) return false;
  if (shortTimeout) sd_bus_set_method_call_timeout(bus, 250000);
  sd_bus_error e = SD_BUS_ERROR_NULL;
  sd_bus_message *reply = nullptr;
  bool ok = sd_bus_call_method(bus, "org.kde.KWin", "/Effects", "org.kde.kwin.Effects", method, &e, &reply, "s", "slideback") >= 0;
  int result = 0;
  if (ok && readResult) ok = sd_bus_message_read(reply, "b", &result) > 0 && result;
  sd_bus_error_free(&e);
  sd_bus_message_unref(reply);
  sd_bus_flush_close_unref(bus);
  return ok;
#else
  (void)method;
  (void)readResult;
  (void)shortTimeout;
  return false;
#endif
}
bool effect(bool load, bool shortTimeout = false) {
  return slideBackCall(load ? "loadEffect" : "unloadEffect", load, shortTimeout);
}
std::string keptFile() { return rutaEstadoOdyssey("full3d-kde"); }
std::string preferencesFile() { return rutaConfigOdyssey("full3d-kde"); }

Values readFile(const std::string &path) {
  std::ifstream f(path);
  Values values;
  for (std::string line; std::getline(f, line);)
    if (const size_t eq = line.find('='); eq != std::string::npos) values[line.substr(0, eq)] = trimmed(line.substr(eq + 1));
  return values;
}

bool writeFile(const std::string &path, const Values &values) {
  std::error_code error;
  std::filesystem::create_directories(std::filesystem::path(path).parent_path(), error);
  if (error) return false;
  const std::string temporary = path + ".part";
  {
    std::ofstream f(temporary, std::ios::trunc);
    for (const auto &[key, value] : values) f << key << '=' << value << '\n';
    if (!f.flush()) return false;
  }
  return std::rename(temporary.c_str(), path.c_str()) == 0;
}

bool enabled(const std::string &slide) { return slide == "true" || slide == "1"; }

bool rememberEdits(const Values &previous, const Values &current) {
  Values wanted = readFile(preferencesFile());
  bool changed = false;
  for (const Setting &setting : settings) {
    const auto before = previous.find(std::string("applied.") + setting.id);
    if (before == previous.end() || before->second == current.at(setting.id)) continue;
    wanted[setting.id] = current.at(setting.id);
    changed = true;
  }
  return !changed || writeFile(preferencesFile(), wanted);
}

// The previous version kept only the desktop values. These were the values it wrote in Full 3D.
void adoptLegacy(Values &saved) {
  if (saved.count("applied.animation")) return;
  saved["applied.slideback"] = "true";
  saved["applied.animation"] = saved["animation"].empty() ? "" : "1";
}

}  // namespace

bool pauseSlideBack() {
  const std::string kept = keptFile();
  Values saved = readFile(kept);
  if (saved.count("paused.slideback")) return true;
  if (!saved.count("applied.slideback") || !slideBackCall("isEffectLoaded", true, true)) return false;
  saved["paused.slideback"] = "1";
  if (!writeFile(kept, saved)) return false;
  if (effect(false, true)) {
    std::printf("[full3d] KDE: Slide Back paused for video stacking\n");
    std::fflush(stdout);
    return true;
  }
  resumeSlideBack();
  return false;
}

bool resumeSlideBack() {
  const std::string kept = keptFile();
  Values saved = readFile(kept);
  if (!saved.erase("paused.slideback")) return true;
  Values current;
  if (!readCurrent(current)) return false;
  if (enabled(current.at("slideback")) && !slideBackCall("isEffectLoaded", true, true) && !effect(true, true)) return false;
  if (!writeFile(kept, saved)) return false;
  std::printf("[full3d] KDE: Slide Back restored after video stacking\n");
  std::fflush(stdout);
  return true;
}

void apply() {
  const std::string kept = keptFile();
  Values saved = readFile(kept);
  if (saved.count("restoring")) {
    restore();
    if (fileExists(kept)) return;
    saved.clear();
  }
  if (saved.count("applied.animation")) {
    resumeSlideBack();
    return;
  }
  Values current;
  if (!readCurrent(current)) return;
  if (!saved.count("slideback") || !saved.count("animation")) saved = current;
  else {
    adoptLegacy(saved);
    if (!rememberEdits(saved, current)) return;
  }
  const Values preferred = readFile(preferencesFile());
  for (const Setting &setting : settings) {
    const auto user = preferred.find(setting.id);
    saved[std::string("applied.") + setting.id] = user != preferred.end() && valid(setting, user->second) ? user->second : setting.standard;
  }
  if (!writeFile(kept, saved)) return;
  for (const Setting &setting : settings) {
    auto &target = saved[std::string("applied.") + setting.id];
    if (current.at(setting.id) != target && !writeKey(setting, target)) target = current.at(setting.id);
  }
  writeFile(kept, saved);
  effect(enabled(saved["applied.slideback"]));
  std::printf("[full3d] KDE: Slide Back %s, animation duration factor %s\n", enabled(saved["applied.slideback"]) ? "on" : "off",
              saved["applied.animation"].empty() ? "default" : saved["applied.animation"].c_str());
  std::fflush(stdout);
}

void restore() {
  const std::string kept = keptFile();
  Values saved = readFile(kept);
  if (!saved.count("slideback") || !saved.count("animation")) return;
  Values current;
  if (!readCurrent(current)) return;
  if (!saved.count("restoring")) {
    adoptLegacy(saved);
    if (!rememberEdits(saved, current)) return;
    saved["restoring"] = "1";
    if (!writeFile(kept, saved)) return;
  }
  for (const Setting &setting : settings)
    if (current.at(setting.id) != saved.at(setting.id) && !writeKey(setting, saved.at(setting.id))) return;
  effect(enabled(saved["slideback"]));
  ::unlink(kept.c_str());
  std::printf("[full3d] KDE: restored the desktop's Slide Back and animation settings\n");
  std::fflush(stdout);
}

}  // namespace full3dkde
