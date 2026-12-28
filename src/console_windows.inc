#include "guest_catalog.h"

// KWin-specific adapter. The state machine and selection do not depend on Qt,
// Wayland, Steam window titles or the user's language.
static std::vector<consoleroute::Window> consoleWindows(WindowMonitor &monitor, const std::string &gameID,
                                                       consoleroute::Target target, bool bigPicture) {
  std::vector<consoleroute::Window> result;
  const bool external = target == consoleroute::Target::Game && stores::isOther(gameID);
  for (const auto &w : monitor.windows()) {
    if (!w.mapped || w.uuid.empty()) continue;
    const std::string app = strLower(w.appId);
    const bool own = w.pid == (uint32_t)::getpid() || hubidentity::isAppId(app) || hubidentity::isViewerWindow(w.appId, w.title);
    const bool steam = steamstore::clientWindow(app);
    bool match = false, protectedFocus = false;
    if (!own && target == consoleroute::Target::Guesthouse) {
      // All App Windows can share a host PID. Match only the published ID,
      // including inactive siblings, without rescanning launchers or reading /proc.
      match = guestcatalog::matches(gameID, app);
      protectedFocus = !match && (steam || app == "steamwebhelper" || guestwin::kindOf(app) != guestwin::Kind::None);
    } else if (!own && target == consoleroute::Target::Steam) {
      match = steam && (!bigPicture || w.fullscreen());
    } else if (!own && !steam && w.active() && !w.minimized()) {
      match = (external ? stores::gameIdOfProcess(w.pid) : steamWheelGameId(w)) == gameID;
    }
    result.push_back({w.uuid, w.active(), w.mapped, w.minimized(), match, own, protectedFocus});
  }
  return result;
}
