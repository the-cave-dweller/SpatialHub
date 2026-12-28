// Called after the former layer, its input grab and the panel PID are gone.
// Never change Plasma's login session, renderer, desktop or display layout.
static std::optional<steamstore::Request> consoleSteamRequest(padlauncher::Action action) {
  using A = padlauncher::Action;
  using steamstore::Request;
  switch (action) {
    case A::BigPicture: return Request::bigPicture();
    case A::SteamStore: return Request::home(steamstore::Surface::Controller);
    case A::SteamFriends: return Request::friends();
    default: return std::nullopt;
  }
}

static bool consoleSteamSend(const steamstore::Request &request) {
  if (steamstore::dispatch(request, stores::steamFlatpakInstalled())) return true;
  ajuste::pedirAviso(idioma::tr("No se pudo abrir Steam"), {}, 5);
  return false;
}

static bool consoleHandoff(DashboardVisit &visit) {
  using namespace consoleroute;
  if (visit.steam && desktopOccupied()) return false;
  if (visit.steam && !visit.steam->controller()) {
    // A desktop request never claims focus again after Steam takes over.
    consoleSteamSend(*visit.steam);
    return false;
  }
  const auto now = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
  WindowMonitor windows;
  const bool observing = windows.open();
  if (observing) windows.sincroniza();
  std::optional<steamstore::Route> steam;
  if (visit.steam) steam.emplace(*visit.steam, observing);
  const Target target = steam ? Target::Steam :
      stores::storeOf(visit.play) == stores::kGuesthouse ? Target::Guesthouse : Target::Game;
  const auto snapshot = [&] { return consoleWindows(windows, visit.play, target, steam && steam->fullscreen()); };
  const auto initial = observing ? snapshot() : std::vector<Window>{};
  Watch watch(target, now(), initial);
  if (steam) {
    const auto first = steam->next(steamFocused(initial), desktopOccupied());
    if (!first) return false;
    if (!consoleSteamSend(*first)) return true;
  } else if (!visit.started) {
    const auto library = prefs::allGames(false);
    const auto hidden = prefs::leer().juegosOcultos;
    if (visit.play.empty() || std::find(hidden.begin(), hidden.end(), visit.play) != hidden.end() ||
        std::none_of(library.begin(), library.end(), [&](const auto &g) { return g.installed && g.id == visit.play; }))
      return true;
    bool close = false;
    std::string message;
    if (!prefs::aplicar("juego:" + visit.play, 0, 0.f, true, library, &message, &close) || !close) {
      if (!message.empty()) ajuste::pedirAviso(message, {}, 5);
      return true;
    }
  }
  if (!observing) return false;
  desktopsession::Channel pending;
  if (!visit.scope.empty() && !pending.open(visit.scope + "-return")) return false;
  // A new panel can open during a game. Let it keep its PID and input.
  double next = 0;
  while (!g_cierraPanel && !g_wakePanel && !g_taskToggle) {
    if (windows.waitAndDispatch(200) < 0) break;
    using desktopsession::Request;
    using desktopsession::State;
    const auto request = pending.poll([](Request action) {
      if (action == Request::Status) return State::Waiting;
      if (action == Request::Desktop || action == Request::Supersede) return State::Desktop;
      return State::Busy;
    });
    if (request == Request::Desktop || request == Request::Supersede) return false;
    const double time = now();
    if (time < next) continue;
    next = time + .16;
    const auto visible = snapshot();
    const auto result = watch.step(time, visible);
    if (result == Result::Leave) break;
    if (steam && steam->pending() && steamFocused(visible)) {
      // Never navigate after timeout, cancellation, or a new gameplay session.
      const auto page = steam->next(true, desktopOccupied());
      if (!page || g_cierraPanel || g_wakePanel || g_taskToggle) return false;
      if (!consoleSteamSend(*page)) return false;
    }
    if (result == Result::Return) {
      if (!visit.play.empty()) visit.restoreGame = visit.play;
      return true;
    }
  }
  return false;
}
