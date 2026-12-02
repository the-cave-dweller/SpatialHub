/* full3d_kde.cpp — see full3d_kde.h. KDE's own tools write its files (kwriteconfig6, with --notify for the animation speed, which every
   program reads live), and the effect is loaded or unloaded in KWin over the bus, as its settings page does. */
#include "full3d_kde.h"

#include "bususuario.h"
#include "util.h"

#include <cstdio>
#include <fstream>
#include <map>
#include <string>
#include <unistd.h>

namespace full3dkde {
namespace {

constexpr const char *kAnimation = "1";   /* KDE's own speed: what Rodolfo chose */

std::string trimmed(std::string s) {
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
  return s;
}
/* "" when the key is not there (KDE's default) */
std::string readKey(const char *file, const char *group, const char *key) {
  std::string out;
  runCapture(std::string("kreadconfig6 --file ") + file + " --group " + group + " --key " + key + " 2>/dev/null", out);
  return trimmed(out);
}
/* "" deletes it */
void writeKey(const char *file, const char *group, const char *key, const std::string &value, bool notify) {
  std::string out;
  const std::string head = std::string("kwriteconfig6 ") + (notify ? "--notify " : "") + "--file " + file + " --group " + group + " --key " + key;
  runCapture(value.empty() ? head + " --delete 2>&1" : head + " '" + value + "' 2>&1", out);
}
void effect(bool load) {
#ifdef HAVE_SDBUS
  sd_bus *bus = nullptr;
  if (abrirBusUsuario(&bus) < 0) return;
  sd_bus_error e = SD_BUS_ERROR_NULL;
  sd_bus_message *reply = nullptr;
  sd_bus_call_method(bus, "org.kde.KWin", "/Effects", "org.kde.kwin.Effects", load ? "loadEffect" : "unloadEffect", &e, &reply, "s", "slideback");
  sd_bus_error_free(&e);
  sd_bus_message_unref(reply);
  sd_bus_flush_close_unref(bus);
#else
  (void)load;
#endif
}
std::string keptFile() { return rutaEstadoOdyssey("full3d-kde"); }

}  // namespace

void apply() {
  const std::string kept = keptFile();
  const std::string slide = readKey("kwinrc", "Plugins", "slidebackEnabled"), speed = readKey("kdeglobals", "KDE", "AnimationDurationFactor");
  if (!fileExists(kept)) {
    std::ofstream f(kept, std::ios::trunc);
    f << "slideback=" << slide << "\nanimation=" << speed << "\n";
  }
  const bool slideOn = slide == "true", speedOurs = speed.empty() || speed == kAnimation;
  if (!slideOn) writeKey("kwinrc", "Plugins", "slidebackEnabled", "true", false), effect(true);
  if (!speedOurs) writeKey("kdeglobals", "KDE", "AnimationDurationFactor", kAnimation, true);
  if (!slideOn || !speedOurs) {
    std::printf("[full3d] KDE: %s%s%s (what there was is given back when the mode is turned off)\n", slideOn ? "" : "«Slide back» on",
                !slideOn && !speedOurs ? ", " : "", speedOurs ? "" : "animations at KDE's own speed");
    std::fflush(stdout);
  }
}

void restore() {
  const std::string kept = keptFile();
  std::ifstream f(kept);
  if (!f) return;
  std::map<std::string, std::string> was;
  for (std::string line; std::getline(f, line);)
    if (const size_t eq = line.find('='); eq != std::string::npos) was[line.substr(0, eq)] = trimmed(line.substr(eq + 1));
  f.close();
  const std::string slide = was["slideback"], speed = was["animation"];
  if (slide != "true" && readKey("kwinrc", "Plugins", "slidebackEnabled") == "true") writeKey("kwinrc", "Plugins", "slidebackEnabled", slide, false), effect(false);
  if (readKey("kdeglobals", "KDE", "AnimationDurationFactor") != speed) writeKey("kdeglobals", "KDE", "AnimationDurationFactor", speed, true);
  ::unlink(kept.c_str());
  std::printf("[full3d] KDE: «Slide back» and the animation speed, as they were\n");
  std::fflush(stdout);
}

}  // namespace full3dkde
