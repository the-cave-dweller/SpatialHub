// The panel owns the controller while the dashboard is visible. An inner
// settings page can unwind to the same tile without recursion or another PID.
struct DashboardVisit {
  pad::Family family = pad::Family::Xbox;
  int page = 0, focus = 0;
  bool storeView = false, listView = false, fromHome = false;
  std::string selection, filter;
  dashboard::Model::Parent parent;
  std::array<int, 5> last{};
  bool back = false, inDashboard = false;
  bool console = false, started = false, handoff = false;
  bool byController = false;  // Console was entered with the controller.
  bool toDesktop = false;     // The pointer left Console: the desktop library opens next.
  std::string play, output, restoreGame, scope;
  padlauncher::Action opened = padlauncher::Action::None;
  std::optional<steamstore::Request> steam;
};

static std::string dashboardFile(const padlauncher::State &s) {
  return rutaConfigOdyssey(s.game ? "dashboard-games" : s.media ? "dashboard-videos" : "dashboard-desktop");
}
static void dashboardPins(dashboard::Model &d, const padlauncher::State &s) {
  std::ifstream file(dashboardFile(s));
  for (int v; d.pins.size() < 3 && file >> v;) {
    const auto a = static_cast<dashboard::A>(v);
    if (dashboard::pinnable(a) && !d.pinned(a))
      d.pins.push_back(a);
  }
}
static std::string dashboardField(const std::map<std::string, std::string> &fields, const std::string &key) {
  const auto it = fields.find(key);
  return it == fields.end() ? std::string() : it->second;
}
static bool dashboardReadings(dashboard::Model &d, const std::map<std::string, std::string> &hub) {
  std::time_t now = std::time(nullptr);
  std::tm tm{};
  localtime_r(&now, &tm);
  char stamp[12];
  std::strftime(stamp, sizeof stamp, "%H:%M", &tm);
  std::string fps, rate;
  const auto pid = dashboardField(hub, "runtime_viewer_pid");
  if (!pid.empty()) {
    const auto status = ajuste::leerEstado();
    if (dashboardField(status, "viewer_pid") == pid && (d.output.empty() || dashboardField(status, "viewer_output") == d.output)) {
      auto number = [&](const char *key, const char *suffix) {
        const auto n = std::atof(dashboardField(status, key).c_str());
        return n > 0 && n < 5000 ? std::to_string(std::lround(n)) + suffix : std::string();
      };
      rate = number("hz_panel", " Hz");
      fps = number("fps", " FPS");
    }
  }
  if (d.clock == stamp && d.fps == fps && d.rate == rate)
    return false;
  d.clock = stamp;
  d.fps = fps;
  d.rate = rate;
  return true;
}
static std::vector<dashboard::Game> dashboardLibrary(const std::string &profile, bool inGame, const std::vector<std::string> &hidden) {
  std::vector<dashboard::Game> out;
  // Reserve the first slot even for an unknown or hidden game. Never pass
  // the last title played off as the current one.
  if (inGame) out.emplace_back();
  for (const auto &j : prefs::allGames(false)) {
    if (!j.installed || std::find(hidden.begin(), hidden.end(), j.id) != hidden.end()) continue;
    const bool current = inGame && !profile.empty() && profile != "*" && j.id == profile;
    if (inGame && !current && out.size() >= dashboard::Model::capacity) continue;
    dashboard::Game item{j.id, j.nombre, {}, 0, 0, j.ultimaVez > 0};
    if (j.store >= 0 && j.store < stores::kCount) item.store = stores::info(j.store).name;
    item.lastPlayed = j.ultimaVez;
    if (current) out.front() = std::move(item);
    else out.push_back(std::move(item));
  }
  return out;
}
static dashboard::Game dashboardArt(dashboard::Game g, bool hero, std::string heading) {
  auto pixels = std::make_shared<std::vector<uint8_t>>();
  if (!g.id.empty() && prefs::coverWhole(g.id, *pixels, g.width, g.height, g.name) && g.width >= 2 && g.height >= 2 &&
      pixels->size() == size_t(g.width) * size_t(g.height) * 4)
    g.pixels = std::move(pixels);
  else
    g.width = -1;
  if (hero)
    dashboard::prepareBackdrop(g);
  if (!heading.empty()) gameintro::preparePlayingPanel(g, heading);
  return g;
}
static int dashboardTab(dashboard::A action) {
  using A = dashboard::A;
  switch (action) {
  case A::Account:
  case A::Accounts:
  case A::Play:
  case A::Hub:
    return 1;
  case A::Integrations:
  case A::Upscaling:
    return 2;
  case A::Controller:
    return panellayout::kGamepadTab;
  case A::Background:
    return 6;
  case A::Neural:
    return pinnedtabs::kNeuralPage;
  case A::Display:
  case A::Smooth:
  case A::Offload:
  case A::Camera:
  case A::Interface:
  case A::Program:
  case A::Plugins:
  case A::Smoke:
    return 3;
  default:
    return -1;
  }
}
static const char *dashboardSection(dashboard::A a) {
  using A = dashboard::A;
  switch (a) {
  case A::Display:
    return "display";
  case A::Smooth:
    return "smoothness";
  case A::Camera:
    return "camera";
  case A::Offload:
    return "offload";
  case A::Interface:
    return "interface";
  case A::Program:
    return "program";
  case A::Plugins:
    return "plugins";
  case A::Smoke:
    return "smoke";
  default:
    return "";
  }
}
