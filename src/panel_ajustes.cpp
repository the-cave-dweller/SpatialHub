/* panel_ajustes.cpp — the settings panel (`spatialhub settings`), apart from the rest (v1.16): that way `spatialhub-panel` can
   carry it too, an executable without the viewer's libraries (onnxruntime, OpenCV, mpv...), which the panel does not use
   and which took ~45 ms to load each time it opened (Rodolfo: «optimize the opening and closing of the layer to your best»;
   «Yes, do it»). */
#include "linux/kde_shortcuts.h"   /* (3.0.42) the wheel's KDE actions */
#include "attract.h"   /* (v1.72) the panel at rest */
#include "gamepad.h"   /* (1.98) the controller */
#include "pad_text_keyboard.h"   /* (3.1) a field opened with the controller brings the on-screen keyboard */
#include "pinned_tabs.h"   /* (3.1) the old 3D tab is «Pantalla y 3D» pinned */
#include "teclado.h"
#include "headshare.h"   /* (2.0) the head, from a viewer that has the camera */
#include "head_calibration.h"   /* (3.0.44) the posture and the calibration */
#include "headrecord.h"   /* (3.1.2) the head probe asks the tracker for a record */
#include "camera_hang.h"   /* (3.0.56) the monitor camera that hung */
#include "games_order.h"   /* (1.98) the carousel goes in the grid's order and by its letters */
#include "panel_ajustes.h"
#include "hub_visibility.h"
#include "marca.h"
#include "mako_offer.h"   /* (1.98) the offer of MAKO FG the first time */
#include "full3d_hint.h"  /* (2.2) and the hint inviting to try Full 3D mode */

#include "ircam.h"
#include "lens.h"
#include "calib.h"
#include "camera.h"
#include "track.h"
#include "atajos.h"
#include "rendimiento.h"
#include "panel.h"
#include "mpris.h"
#include "ajuste.h"
#include "barra.h"
#include "preferencias.h"
#include "plugin_updates.h"   /* (3.0.2) the plugin updates' look on opening */
#include "accounts.h"   /* (1.98) */
#include "panel_layout.h"
#include "pad_profiles.h"
#include "pad_guide.h"
#include "pantallas.h"
#include "hdr_eyes.h"
#include "handover.h"
#include "gamescope_mode.h"
#include "stores.h"
#include "steam_wheel.h"
#include "shaderhub.h"
#include "efectos.h"   /* (v1.18) the effects view */
#include "integraciones.h"
#include "bandeja.h"
#include "filasmonitor.h"
#include "idioma.h"
#include "neural_viewer_host.h"
#include "wm.h"
#include "task_toggle.h"   /* (3.1.2) the task bar entry hides and shows the hub */
#include "weft_migration.h"
#include "wheel_capture.h"   /* (3.1.2) the wheel out of every capture the viewer may show */
#ifdef HAVE_WAYLAND_WM
#include "kde_corners.h"
#endif
#include "overlay.h"
#include "panel_window.h"   /* (3.1) the hub in a window, and when */
#ifndef _WIN32
#include "capture.h"
#include "glimport.h"
#endif
#include "vkdev.h"
#include "vkprobe.h"
#include <cctype>
#include <climits>
#include <future>
#include <fcntl.h>
#ifndef _WIN32
#include <EGL/egl.h>
#include <EGL/eglext.h>
#endif
#include "notify.h"
#include "scaler.h"
#include "session.h"
#ifndef _WIN32
#include "testsrc.h"
#endif
#include "vkui.h"
#include "util.h"
#include "viewer.h"
#include "virtual_input.h"
#ifdef _WIN32
#include "plataforma.h"   /* (M8) the panel's requests between processes, through named events */
#endif
#include "depth.h"
#include "weave.h"
#include <GLFW/glfw3.h>
#include <linux/input-event-codes.h>   /* (Windows: src/windows/posix_include's evdev numbers, for VirtualInput) */
#ifndef _WIN32
#include <poll.h>
#endif
#include <cerrno>
#include <csignal>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <tuple>
#include <utility>
#include <sys/stat.h>
#include <sys/wait.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

/* (3.0.34) the scale KDE gives output `connector` (kwinoutputconfig.json, the first block that names it: the setup in use), 1 when it says none.
   ODYSSEYVK_MONITOR_SCALE overrides it (renders, tests). It decides how many plugin cards go in a row (panel_layout.h: cardColumns) */
static float kwinOutputScale(const std::string &connector) {
  if (const char *e = std::getenv("ODYSSEYVK_MONITOR_SCALE"); e && *e) return std::max(0.5f, (float)std::atof(e));
  const char *cfg = std::getenv("XDG_CONFIG_HOME");
  const char *home = std::getenv("HOME");
  const std::string path = (cfg && *cfg ? std::string(cfg) : std::string(home ? home : "") + "/.config") + "/kwinoutputconfig.json";
  std::string text;
  json::Value doc;
  if (!plugins::readText(path, &text) || !json::parse(text, doc) || !doc.isArray()) return 1.0f;
  for (const json::Value &block : doc.items) {
    if (block.text("name") != "outputs") continue;
    const json::Value *data = block.get("data");
    if (!data || !data->isArray()) continue;
    for (const json::Value &o : data->items)
      if (o.text("connectorName") == connector)
        if (const json::Value *sc = o.get("scale"); sc && sc->kind == json::Value::Number) return std::max(0.5f, (float)std::atof(sc->s.c_str()));
  }
  return 1.0f;
}


/* ---------------- ajustes: the floating panel (v0.84) ---------------------------------------- The everyday settings and
   the game library, in a translucent card with rounded corners that floats in the centre of the screen, on top of whatever
   there is: the desktop (opened with the system icon) or the 3D video (with the pill's gear; there it is drawn at double
   size because it is seen through the lens). It is the same overlay layer as the card at the edge. Opening it when it is
   already open closes it. `--games` opens it on that tab and `--dump F.png` leaves its drawing in a file. */
static volatile sig_atomic_t g_cierraPanel = 0;
static void alCerrarPanel(int) { g_cierraPanel = 1; }
static volatile sig_atomic_t g_wakePanel = 0;   /* (v1.72) the desktop's shortcut, with the panel already open */
static void onWakePanel(int) { g_wakePanel = 1; }
static volatile sig_atomic_t g_taskToggle = 0;   /* (3.1.2) the launcher again, with the panel open: hide it, or show it if hidden */
static void onTaskToggle(int) { g_taskToggle = 1; }
/* What another process asks of an open panel: close, wake (the desktop's shortcut) or toggle (the bare launcher again). Linux sends
   it SIGTERM, SIGUSR1 and SIGUSR2; Windows has no such signals, so the open panel listens on three named events of the session,
   one per request and process, and a thread sets the same flags (M8) */
#ifdef _WIN32
enum PanelAsk { kPanelClose = 1, kPanelWake = 2, kPanelToggle = 3 };
static std::string panelAskName(long pid, int ask) {
  return "spatialhub-panel-" + std::to_string(pid) + (ask == kPanelClose ? "-close" : ask == kPanelWake ? "-wake" : "-toggle");
}
static bool askPanel(long pid, int ask) { return plat::sendSignal(panelAskName(pid, ask)); }
static void listenPanelAsks() {
  static void *events[3] = {plat::listenSignal(panelAskName((long)::getpid(), kPanelClose)),
                            plat::listenSignal(panelAskName((long)::getpid(), kPanelWake)),
                            plat::listenSignal(panelAskName((long)::getpid(), kPanelToggle))};
  std::thread([] {
    for (;;) {
      const int which = plat::waitSignal(events, 3, -1);
      if (which == 0) alCerrarPanel(0);
      else if (which == 1) onWakePanel(0);
      else if (which == 2) onTaskToggle(0);
      else std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
  }).detach();
}
#else
enum PanelAsk { kPanelClose = SIGTERM, kPanelWake = SIGUSR1, kPanelToggle = SIGUSR2 };
static bool askPanel(long pid, int ask) { return ::kill((pid_t)pid, ask) == 0; }
#endif

namespace {
// Use this only for options stored in serve.conf. Row building also needs live game and depth state.
class PanelPreferenceCache {
public:
  const prefs::Valores &read() {
    const std::string path = ajuste::rutaServeConf();
    struct stat info {};
    const bool found = ::stat(path.c_str(), &info) == 0;
    const bool cacheable = found || errno == ENOENT || errno == ENOTDIR;
    const Stamp observed{found, info.st_dev, info.st_ino, info.st_size,
                         info.st_mtim.tv_sec, info.st_mtim.tv_nsec, info.st_ctim.tv_sec, info.st_ctim.tv_nsec};
    if (!cacheable || !valid_ || observed != stamp_) {
      values_ = prefs::leer();
      // Keep the metadata from before the read so a concurrent write is checked again on the next access.
      stamp_ = observed;
      valid_ = cacheable;
    }
    return values_;
  }

private:
  using Stamp = std::tuple<bool, dev_t, ino_t, off_t, time_t, long, time_t, long>;
  Stamp stamp_{};
  prefs::Valores values_;
  bool valid_ = false;
};
}  // namespace

static std::string activeDesktopApp(const WindowMonitor &windows) {
  for (const WindowInfo &w : windows.windows()) {
    if (!w.active() || !w.mapped || w.minimized() || w.pid == (uint32_t)::getpid() || (w.states & WindowInfo::ExcludeFromCapture)) continue;
    const std::string app = strLower(w.appId);
    if (!app.empty() && app.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-") == std::string::npos &&
        app != "plasmashell" && app != "org.kde.plasmashell" && app != "krunner" && app != "org.kde.krunner" &&
        !hubidentity::isAppId(app) &&
        app.rfind("odysseyvk", 0) != 0 && app.rfind("odyssey3d", 0) != 0) return app;
  }
  return {};
}

static std::string windowGameProfile(const WindowInfo &window) {
  const std::string app = strLower(window.appId);
  if (app.empty() || hubidentity::isAppId(app) || app == "steam" || app == "plasmashell" || app == "org.kde.plasmashell") return {};
  const std::string other = stores::gameIdOfProcess(window.pid);
  if (!other.empty()) return other;
  if (const std::string steam = handover::steamIdOf(app, window.pid, 0); !steam.empty()) return steam;
  if (app == "gamescope") {
    const std::string steam = gsmode::steamAppInside(window.pid);
    return steam.empty() ? "*" : steam;
  }
  return app.rfind("steam_app_", 0) == 0 ? "*" : "";
}

static std::string steamWheelGameId(const WindowInfo &window) {
  const std::string app = strLower(window.appId);
  if (app == "steam" || hubidentity::isAppId(app)) return {};
  const std::string id = handover::steamIdOf(app, window.pid, 0);
  return id.empty() && app == "gamescope" ? gsmode::steamAppInside(window.pid) : id;
}

static uint32_t steamWheelViewer(const std::map<std::string, std::string> &hub, const std::string &gameUuid) {
  const auto game = hub.find("ventana"), activity = hub.find("runtime_activity"), viewer = hub.find("runtime_viewer_pid");
  if (gameUuid.empty() || game == hub.end() || game->second != gameUuid || activity == hub.end() ||
      activity->second != "game" || viewer == hub.end()) return 0;
  char *end = nullptr;
  const long pid = std::strtol(viewer->second.c_str(), &end, 10);
  return *end == '\0' && pid > 1 && pid <= INT_MAX && hubidentity::ownsProcess(pid) ? (uint32_t)pid : 0;
}

void paintTrace(const char *fmt, ...);   /* (3.0.48) linux/overlay.cpp */
static padlauncher::Action runPadLauncher(Overlay &overlay, bool media, bool game, bool video3D, bool frameGen, bool fpsOn,
                                         bool placement, const std::string &guideWindow, bool &wheelVisible) {
  using padlauncher::Action;
  Hud::State &st = overlay.hud().state();
  const auto settings = prefs::leer();
  st.padConfirmEast = settings.mandoDerecha;
  overlay.hud().animaciones(settings.animaciones && !entornoOdyssey("ODYSSEYVK_SIN_ANIMACIONES"));
  WindowMonitor windows;
  WindowInfo steamWindow;
  std::string steamId;
  VirtualInput steamKeys;
  const bool watching = windows.open(nullptr);
  if (watching && (game || !media)) windows.sincroniza();
  const auto hubState = ajuste::leerEstadoHub();
  const uint32_t steamViewer = watching && game ? steamWheelViewer(hubState, guideWindow) : 0;
  if (watching && game) {
    const auto snapshot = windows.windows();
    for (const auto &window : snapshot) {
      if (guideWindow.empty() ? !window.active() : window.uuid != guideWindow) continue;
      const auto focus = steamwheel::focus(snapshot, window, steamViewer);
      if (focus == steamwheel::Focus::Missing || focus == steamwheel::Focus::Other) continue;
      if (steamId = steamWheelGameId(window); !steamId.empty()) {
        steamWindow = window;
        steamKeys.open(nullptr);
        break;
      }
    }
  }
  if (watching && !media) st.desktop3DApp = activeDesktopApp(windows);
  auto clock = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
  const double opened = clock();
  st.padLauncher = {true, media, steamKeys.isOpen(), Action::None};
  st.padLauncher.game = game;
  st.padLauncher.exclusionAvailable = !st.desktop3DApp.empty();
  st.padLauncher.excluded = prefs::excludedFrom3D(settings, st.desktop3DApp);
  st.padLauncher.videoFormatAvailable = video3D && !game;
  st.padLauncher.frameGenAvailable = frameGen;
  st.padLauncher.fpsOn = fpsOn;
  st.padLauncher.placementAvailable = placement && !game;
  /* (3.0.42) on KDE: its Overview, Spectacle and the media keys fill the empty slots */
  st.padLauncher.kdeShortcuts = std::getenv("KDE_FULL_SESSION") != nullptr || std::string(std::getenv("XDG_CURRENT_DESKTOP") ? std::getenv("XDG_CURRENT_DESKTOP") : "").find("KDE") != std::string::npos;
  // Where it was left on this monitor. The arrows that say it can be moved stay up for its first moments.
  std::string positionKey;
  padlauncher::Position position, savedPosition;
  const auto loadPosition = [&] {
    const std::string connector = overlay.connector();
    std::string key = pantallas::keyOf(connector);
    if (key.empty()) key = connector.empty() ? "default" : connector;
    if (key == positionKey) return;
    positionKey = key;
    position = {};
    launcherPosition(positionKey, &position);
    savedPosition = position = padlauncher::clampPosition(position);
    st.padLauncher.posX = position.x, st.padLauncher.posY = position.y;
  };
  loadPosition();
  st.padLauncher.moveHint = true;
  const auto pid = hubState.find("runtime_viewer_pid"), output3d = hubState.find("pantalla");
  const bool performance = settings.expSinRed == "si" || settings.expSinRed == "suelo" || settings.expSinRed == "imagen";
  st.controllerAccent = marca::accentForOutput(overlay.connector(), output3d == hubState.end() ? "" : output3d->second,
      performance, rutaEstadoOdyssey("acento-cursor"), pid == hubState.end() ? -1 : std::strtol(pid->second.c_str(), nullptr, 10));
  overlay.showAsk({}, {});
  wheelVisible = overlay.askVisible();
  /* (3.0.42) out of the desktop's capture while it is up: the Full 3D viewer showed a captured copy of it, late and with relief, as a
     second rim that trailed it when it was carried (Rodolfo's video, 7 Dec). Let back in when it goes, for the panel after it */
  const auto session = hubState.find("sesion");
  /* (3.1.2) in Full 3D, and over a game or a video too: their viewer falls back to the monitor stream when the window's stalls
     (wheel_capture.h) */
  const std::string sessionName = session == hubState.end() ? std::string() : session->second;
  const bool keepOut = wheelcapture::keepOutOfCapture(sessionName);
  paintTrace("session %s", sessionName.empty() ? "-" : sessionName.c_str());
  /* (3.0.48) asked again once the wheel's layer is mapped: KWin only makes its window after the first frame, and the first ask, right
     after showAsk, found nothing (MEASURED with a KWin script during a drag: the wheel's window had excludeFromCapture = false, and its
     captured copy trailed it in the Full 3D desktop) */
  bool uncaptured = wheelVisible && keepOut && WindowMonitor::excludeOwnFromCapture(true);
  int uncaptureAsks = uncaptured ? 1 : 0;
  if (uncaptured) paintTrace("uncaptured 1");
  if (!wheelVisible) {
    st.padLauncher = {};
    st.controllerAccent.reset();
    return Action::None;
  }
  loadPosition();   // the layer may have landed on another monitor than the one it was on before
  // The other surfaces on this screen are told what the launcher covers, so they fade while it is over them.
  padlauncher::Area told;
  const auto tellArea = [&] {
    padlauncher::Area area{overlay.connector(), 0.0f, 0.0f, 0.0f, (long)::getpid()};
    overlay.hud().padLauncherArea(&area.x, &area.y, &area.radius);
    if (area.radius <= 0.0f || (std::fabs(area.x - told.x) < 0.002f && std::fabs(area.y - told.y) < 0.002f && area.output == told.output)) return;
    setLauncherArea(&area);
    told = area;
  };
  tellArea();

  Gamepads pads;
  pads.leftStickArrows(false);
  pads.confirmEast(st.padConfirmEast);
  pads.grab(true);
  pad::GuideTap guide;
  Action action = Action::None, pressed = Action::None;
  bool centered = false, done = false;
  double tick = clock(), movedAt = -1.0;
  while (!g_cierraPanel && !g_wakePanel && !done && overlay.askVisible() && !overlay.conexionCaida()) {
    overlay.waitAndDispatch(12);
    std::vector<pad::Event> events;
    pads.poll(clock(), events);
    if (pads.count() == 0 && clock() - opened > 0.5) break;
    // The left stick aims; the right one carries the launcher around the screen (Rodolfo, 2.6.29: «izquierdo para
    // opciones, derecho para moverlo en la pantalla»).
    float x = 0.0f, y = 0.0f, moveX = 0.0f, moveY = 0.0f;
    pads.leftStick(&x, &y);
    pads.rightStick(&moveX, &moveY);
    const double now = clock();
    const float elapsed = (float)(now - tick);
    tick = now;
    if (padlauncher::moving(moveX, moveY)) {
      float travelW = 0.0f, travelH = 0.0f;
      overlay.hud().padLauncherTravel(&travelW, &travelH);
      const auto next = padlauncher::movePosition(position, moveX, moveY, elapsed, travelW, travelH);
      if (next.x != position.x || next.y != position.y) {
        paintTrace("stick %.3f %.3f pos %.4f %.4f", (double)moveX, (double)moveY, (double)next.x, (double)next.y);
        position = next;
        st.padLauncher.posX = position.x, st.padLauncher.posY = position.y;
        overlay.dirty();
      }
      movedAt = now;
    }
    tellArea();
    if (keepOut && uncaptureAsks < 3 && now - opened >= (uncaptureAsks <= 1 ? 0.25 : 1.0)) {
      const bool asked = WindowMonitor::excludeOwnFromCapture(true);
      uncaptured = asked || uncaptured, uncaptureAsks = std::max(uncaptureAsks, 1) + 1;
      if (asked) paintTrace("uncaptured %d", uncaptureAsks);
      if (uncaptureAsks == 2) std::printf("[mando] the wheel is kept out of the screen capture\n"), std::fflush(stdout);
    }
    /* (3.0.40) kept as soon as it rests after a move, not only when the wheel closes: a panel that is killed or loses its connection
       keeps the place too. One place per screen (by its EDID), for every mode */
    if (movedAt >= 0.0 && now - movedAt > 0.6 && (position.x != savedPosition.x || position.y != savedPosition.y))
      setLauncherPosition(positionKey, position), savedPosition = position;
    const bool hint = now - opened < 1.8 || (movedAt >= 0.0 && now - movedAt < 0.6);
    if (hint != st.padLauncher.moveHint) {
      st.padLauncher.moveHint = hint;
      overlay.dirty();
    }
    if (std::hypot(x, y) < 0.22f) centered = true;
    const Action next = centered ? st.padLauncher.aim(x, y) : Action::None;
    if (next != st.padLauncher.selected) {
      st.padLauncher.selected = next;
      overlay.dirty();
    }
    // The dot and the buttons' glow follow the stick itself, not only what it chooses.
    if (std::fabs(x - st.padLauncher.stickX) > 0.004f || std::fabs(y - st.padLauncher.stickY) > 0.004f) {
      st.padLauncher.stickX = x, st.padLauncher.stickY = y;
      overlay.dirty();
    }
    for (const auto &event : events) {
      if (guide.step(event) || (event.button == pad::B && event.kind == pad::Event::Release)) {
        done = true;
        break;
      }
      if (event.button != pad::A) continue;
      if (event.kind == pad::Event::Press) pressed = next;
      if (event.kind == pad::Event::Release && pressed != Action::None) {
        if (pressed == Action::Exclude3D) {
          std::string notice;
          if (prefs::toggleDesktop3D(st.desktop3DApp, &notice)) {
            st.padLauncher.excluded = prefs::excludedFrom3D(prefs::leer(), st.desktop3DApp);
            overlay.dirty();
          } else if (!notice.empty()) {
            ajuste::pedirAviso(notice, {}, 5);
          }
          pressed = Action::None;
          continue;
        }
        action = pressed;
        done = true;
        break;
      }
    }
  }
  if (action == Action::RecenterFace && overlay.askVisible() && !g_cierraPanel && !g_wakePanel) {
    setLauncherArea(nullptr);
    pads.grab(false);
    st.padLauncher.recenterDot = true;
    overlay.dirty();
    const double started = clock();
    const std::string ticket = "wheel-" + std::to_string(::getpid()) + "-" + std::to_string(started);
    bool requested = false;
    double until = started + 6.0;
    while (!g_cierraPanel && !g_wakePanel && overlay.askVisible() && !overlay.conexionCaida() && clock() < until) {
      overlay.waitAndDispatch(32);
      const double now = clock();
      if (!requested && now >= started + 0.7) {
        headcal::askRecenter(ticket);
        requested = true;
      }
      if (requested && !st.padLauncher.recenterDone) {
        std::string status;
        if (headcal::recenteredTicket(&status) == ticket && status == "ok") {
          st.padLauncher.recenterDone = true;
          until = now + 0.35;
          overlay.dirty();
        }
      }
    }
  }
  // Let the launcher fade out before its surface goes: a fixed short wait, so what was chosen is never held back for long.
  if (action != Action::RecenterFace && overlay.hud().conAnimaciones() && overlay.askVisible() && !overlay.conexionCaida() && !g_cierraPanel) {
    st.padLauncher.closing = true;
    overlay.dirty();
    const double closingSince = clock();
    do overlay.waitAndDispatch(12);
    while ((overlay.hud().animando() || clock() - closingSince < 0.03) && clock() - closingSince < 0.16 && overlay.askVisible() &&
           !overlay.conexionCaida());
  }
  overlay.hideAsk();
  overlay.dispatchPending();
  if (uncaptured) WindowMonitor::excludeOwnFromCapture(false);
  setLauncherArea(nullptr);
  if (position.x != savedPosition.x || position.y != savedPosition.y) setLauncherPosition(positionKey, position);
  st.padLauncher = {};
  st.controllerAccent.reset();
  if (!g_cierraPanel && action != Action::RecenterFace) {
    std::vector<pad::Event> tail;
    for (const double until = clock() + 0.45; !pads.idle() && clock() < until; ) {
      overlay.waitAndDispatch(10);
      pads.poll(clock(), tail);
      tail.clear();
    }
  }
  pads.grab(false);
  if (g_cierraPanel || g_wakePanel) return Action::None;
  if (action == Action::Overview || action == Action::Screenshot || action == Action::PlayPause) {
    /* (3.0.42) KDE's own shortcuts, run once the wheel is gone (so it is not in the screenshot) */
    const char *component = action == Action::Overview ? "kwin" : action == Action::Screenshot ? "org_kde_spectacle_desktop" : "mediacontrol";
    const char *name = action == Action::Overview ? "Overview" : action == Action::Screenshot ? "CurrentMonitorScreenShot" : "playpausemedia";
    std::string error;
    if (!kdeshortcut::invoke(component, name, &error)) std::fprintf(stderr, "[gamepad] %s/%s: %s\n", component, name, error.c_str());
    else std::printf("[gamepad] wheel: %s/%s\n", component, name), std::fflush(stdout);
  } else if (action == Action::Desktop) {
    std::string error;
    if (media && !ajuste::escribir({}, {}, {{"mando_escritorio", "si"}}, &error))
      std::fprintf(stderr, "[gamepad] could not leave the viewer: %s\n", error.c_str());
    windows.showDesktop();
  } else if (action == Action::Pill || action == Action::FrameGen || action == Action::Fps) {
    const char *request = action == Action::FrameGen ? "framegen" : action == Action::Fps ? "fps" : "si";
    std::string error;
    if (!ajuste::escribir({}, {}, {{"mando_pastilla", request}}, &error))
      std::fprintf(stderr, "[gamepad] could not send viewer action %s: %s\n", request, error.c_str());
  } else if (action == Action::VideoFormat) {
    std::string error;
    if (!ajuste::escribir({}, {}, {{"mando_formato_3d", "alternar"}}, &error))
      std::fprintf(stderr, "[gamepad] could not switch the video format: %s\n", error.c_str());
  } else if (action == Action::Steam && steamKeys.isOpen()) {
    using steamwheel::Focus;
    const auto live = [&] { return !g_cierraPanel && !g_wakePanel && !overlay.conexionCaida(); };
    const auto focus = [&] { return steamwheel::focus(windows.windows(), steamWindow, steamViewer); };
    const auto refresh = [&] {
      windows.sincroniza();
      return windows.dispatchPending() >= 0 && live();
    };
    const auto gameActive = [&] {
      if (!refresh() || focus() != Focus::Game) return false;
      WindowInfo current;
      if (!windows.find(steamWindow.uuid, current) || steamWheelGameId(current) != steamId) return false;
      return refresh() && focus() == Focus::Game;
    };
    const auto gameStillActive = [&] {
      // Drain focus events without a blocking compositor round trip while Shift is down.
      return live() && windows.dispatchPending() >= 0 && windows.waitAndDispatch(0) >= 0 &&
             live() && focus() == Focus::Game;
    };
    const auto toggleOverlay = [&] {
      return steamwheel::sendChord(gameActive, gameStillActive,
                                   [](int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); },
                                   [&](bool down) { steamKeys.key(KEY_LEFTSHIFT, down); },
                                   [&](bool down) { steamKeys.key(KEY_TAB, down); });
    };
    bool sent = false, askedViewer = false;
    if (refresh()) {
      for (const double until = clock() + 0.30; clock() < until && live(); ) {
        const Focus active = focus();
        if (active == Focus::Missing || active == Focus::Other) break;
        if (active == Focus::Game && clock() - opened >= 0.14) {
          sent = toggleOverlay();
          break;
        }
        if (active == Focus::Viewer && !askedViewer) {
          askedViewer = true;
          WindowInfo current;
          // Only hand focus back from the viewer that is still presenting this game.
          if (steamWheelViewer(ajuste::leerEstadoHub(), steamWindow.uuid) == steamViewer &&
              windows.find(steamWindow.uuid, current) && steamWheelGameId(current) == steamId && refresh() && focus() == Focus::Viewer)
            windows.setState(steamWindow.uuid, WindowInfo::Active, true);
        }
        if (windows.waitAndDispatch(20) < 0) break;
      }
    }
    // The same button opens and closes Steam's overlay. A mark left when it is opened tells the two apart: with the mark for
    // this game window, this press closes it.
    const std::string overlayMark = rutaEstadoOdyssey("steam-overlay-open");
    std::string markedWindow;
    readSmallFile(overlayMark, markedWindow);
    const bool closes = sent && !steamWindow.uuid.empty() && markedWindow == steamWindow.uuid;
    double noticeUntil = -1.0;
    if (sent && closes) {
      ::unlink(overlayMark.c_str());
    } else if (sent) {
      if (FILE *f = std::fopen(overlayMark.c_str(), "we")) {
        std::fputs(steamWindow.uuid.c_str(), f);
        std::fclose(f);
      }
      // Say how to leave it, in the middle of the screen, for a few seconds.
      st.passiveNotice = idioma::tr("Para cerrar la superposición de Steam, pulsa el botón central y elige otra vez Superposición de Steam");
      st.passiveNoticeCentered = true, st.passiveNoticeLeaving = false;
      overlay.showAsk({}, {});
      if (overlay.askVisible()) noticeUntil = clock() + 4.0;
    }
    const auto noticeStep = [&](double now) {
      if (noticeUntil < 0.0) return;
      if (now >= noticeUntil + 0.45) {
        overlay.hideAsk();
        st.passiveNotice.clear();
        st.passiveNoticeCentered = st.passiveNoticeLeaving = false;
        noticeUntil = -1.0;
      } else if (now >= noticeUntil && !st.passiveNoticeLeaving) {
        st.passiveNoticeLeaving = true;
        overlay.dirty();
      }
      overlay.waitAndDispatch(0);
    };
    if (sent) {
      // Keep the panel PID while Steam uses the controller. B is the physical east button even when the wheel swaps A/B.
      const bool hubGuide = settings.mando && !settings.guiaASteam && integ::guiaDeSteam() == 0;
      pads.confirmEast(false);
      pads.settle();
      pad::GuideTap dismiss;
      double lostFocusAt = -1.0;
      while (live()) {
        if (windows.waitAndDispatch(16) < 0) break;
        const Focus active = focus();
        if (active == Focus::Missing) break;
        const double now = clock();
        noticeStep(now);
        if (active == Focus::Game) lostFocusAt = -1.0;
        else if (lostFocusAt < 0.0) lostFocusAt = now;
        if (lostFocusAt >= 0.0 && now - lostFocusAt > 1.0) break;
        std::vector<pad::Event> events;
        pads.poll(now, events);
        if (!pads.count() || !live()) break;
        if (active != Focus::Game) {
          dismiss = {};
          continue;
        }
        for (const auto &event : events) {
          const auto exit = padlauncher::steamExit(dismiss, event, hubGuide);
          if (exit == padlauncher::SteamExit::Wait) continue;
          if (exit == padlauncher::SteamExit::Toggle && toggleOverlay()) ::unlink(overlayMark.c_str());
          return action;
        }
      }
    }
  }
  return action;
}

int cmdAjustes(int argc, char **argv) {
  const std::string rutaPid = ajuste::rutaPanel();
  /* (3.0.56) --crash ID [--crash-yes]: the service, after the user answered Smoke's question about a game that died. It opens the
     report's page on that crash even when a panel is open (that one closes; this one goes on) */
  std::string crashId;
  bool crashYes = false;
  for (int i = 0; i < argc; i++) {
    if (std::strcmp(argv[i], "--crash") == 0 && i + 1 < argc) crashId = argv[i + 1];
    if (std::strcmp(argv[i], "--crash-yes") == 0) crashYes = true;
  }
  {
    /* one is already open: it is asked to close (the gear and the icon act as a switch) */
    FILE *f = std::fopen(rutaPid.c_str(), "re");
    long viejo = 0;
    if (f) {
      if (std::fscanf(f, "%ld", &viejo) != 1) viejo = 0;
      std::fclose(f);
    }
    const bool other = viejo > 1 && viejo != (long)::getpid() && hubidentity::ownsProcess(viejo);
    const bool otherHidden = other && ajuste::panelHidden(viejo);
    bool showOnly = false;
    for (int i = 0; i < argc; i++) showOnly = showOnly || std::strcmp(argv[i], "--show") == 0;
    /* (3.1.2) only the user's bare launcher (the task bar's, the menu's or the tray's entry, nothing asked) toggles: the open one hides, or
       shows again if hidden, keeping its place, page and state (task_toggle.h). Rodolfo: «si toco el ícono en la barra de tareas se oculte» */
    if (argc == 0 && other && askPanel(viejo, kPanelToggle)) return 0;
    /* (3.1.2) `--show` (the service and other callers that mean «open it»): a shown one is left as it is, a hidden one comes back; never
       hidden by this */
    if (showOnly && other) {
      if (otherHidden) askPanel(viejo, kPanelToggle);
      return 0;
    }
    /* (3.1.2) a hidden one, and this launch asks for something (a page, the controller, a game's effects): it goes, and this one opens */
    if (otherHidden && askPanel(viejo, kPanelClose)) {
      for (int k = 0; k < 40 && ::kill((pid_t)viejo, 0) == 0; k++) ::usleep(50000);
    } else if (other && askPanel(viejo, kPanelClose)) {   /* (v1.25) unless it is this same process, started again to move to another screen */
      if (crashId.empty()) return 0;
      for (int k = 0; k < 40 && ::kill((pid_t)viejo, 0) == 0; k++) ::usleep(50000);   /* it closes; this one opens on the crash */
    }
  }
  bool enJuegos = false, forzarGrande = false, desdePastilla = false, fromPad = false;
  bool videoEffectsPage = false, gameEffectsPage = false;
  bool padWheel = false, wheelMedia = false, wheelGame = false, wheelVideo3D = false, debugDirect = false, desktopEffectsAsked = false;
  bool wheelFrameGen = false, wheelFpsOn = false, wheelPlacement = false;
  std::string effectsProfile;
  int pestanaPedida = -1;   /* (v1.25) --tab N: the one that was open when the panel moved to another screen */
  int pageFromAsked = -1;   /* (2.2) --from N: with a page (Efectos, Fondos), where its way back leads */
  bool fromChipAsked = false;   /* (3.1.2) --from-chip: that page was opened by its chip (it docks to the tab row's edge) */
  std::string volcado, pista, guideWindow;
  bool videoGuide = false;
  bool headProbe = false;   /* (3.0.56) --head-probe */
  bool headProbeEyes = false;   /* (3.1.2) --head-probe --eyes: the record keeps the camera's frames and the eye strips */
  for (int i = 0; i < argc; i++) {
    const std::string a = argv[i];
    if (a == "--games") enJuegos = true;
    else if (a == "--large") forzarGrande = true;   /* to try the 3D's size without a video */
    else if (a == "--from-pill") desdePastilla = true;   /* (v1.16) opened by the gear of the viewer's pill */
    else if (a == "--pad") fromPad = true;   /* (1.98) opened from the controller: it has it from the start */
    else if (a == "--guide-window" && i + 1 < argc) guideWindow = argv[++i];
    else if (a == "--guide-video") videoGuide = true;
    else if (a == "--head-probe") headProbe = true, pestanaPedida = 3;   /* (3.0.56) the guided test of where the head points, then the panel
                                                                           closes; under it Ajustes' tiles, not Juegos' moving covers */
    else if (a == "--eyes") headProbeEyes = true;   /* (3.1.2) only with --head-probe */
    else if (a == "--pad-wheel") padWheel = fromPad = true;
    else if (a == "--circular-multimedia") wheelMedia = true;
    else if (a == "--circular-game") wheelGame = true;
    else if (a == "--circular-video-3d") wheelVideo3D = true;
    else if (a == "--circular-framegen") wheelFrameGen = true;
    else if (a == "--circular-fps-on") wheelFpsOn = true;
    else if (a == "--circular-window-placement") wheelPlacement = true;
    else if (a == "--video-effects") videoEffectsPage = true;
    else if (a == "--desktop-effects") desktopEffectsAsked = true;
    else if (a == "--effects-profile" && i + 1 < argc) effectsProfile = argv[++i];
    else if (a == "--game-effects" && i + 1 < argc) {
      gameEffectsPage = true;
      effectsProfile = argv[++i];
    }
    else if (a == "--dump" && i + 1 < argc) volcado = argv[++i];
    else if (a == "--output" && i + 1 < argc) pista = argv[++i];
    else if (a == "--tab" && i + 1 < argc) pestanaPedida = std::clamp(std::atoi(argv[++i]), 0, 127);   /* (3.1) a pinned section is 64 + its number */
    else if (a == "--from" && i + 1 < argc) pageFromAsked = std::atoi(argv[++i]);   /* (2.2) and the tab that page was opened from */
    else if (a == "--from-chip") fromChipAsked = true;
    else if (a == "--show") {}   /* (3.1.2) read above: with none open, it just opens */
  }
  if (effectsProfile.find('/') != std::string::npos) effectsProfile.clear();
  std::signal(SIGTERM, alCerrarPanel);
  std::signal(SIGINT, alCerrarPanel);
#ifdef _WIN32
  listenPanelAsks();
#else
  std::signal(SIGUSR1, onWakePanel);
  std::signal(SIGUSR2, onTaskToggle);
#endif
  /* (v1.16) what it takes to open, step by step, in the log (Rodolfo: «optimize the opening and closing of the
     layer»): since the process started (its start in /proc, in hundredths) and from here */
  auto relojA = [] {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
  };
  const double tA0 = relojA();
  double msArranque = -1.0;
#ifndef _WIN32   /* (Windows: no /proc to read the process's start from; the steps below are timed from here) */
  {
    std::string st;
    struct timespec tb{};
    if (readSmallFile("/proc/self/stat", st) && clock_gettime(CLOCK_BOOTTIME, &tb) == 0) {
      const size_t p = st.rfind(')');
      std::istringstream in(p == std::string::npos ? std::string() : st.substr(p + 2));
      std::string campo;
      for (int k = 3; k <= 22 && (in >> campo); k++)
        if (k == 22) msArranque = ((double)tb.tv_sec + 1e-9 * (double)tb.tv_nsec - std::atof(campo.c_str()) / (double)sysconf(_SC_CLK_TCK)) * 1000.0;
    }
  }
#endif
  std::vector<std::pair<const char *, double>> pasos;
  auto paso = [&](const char *que) { pasos.push_back({que, relojA()}); };
  Overlay ov;
  if (!pista.empty()) {
    prefs::pantallaDeAhora(pista);   // An explicit viewer launch also selects its display's settings.
  } else {
    auto conf = ajuste::leerServeConf();
    auto hub = ajuste::leerEstadoHub();
    const std::string &session = hub["sesion"];
    const std::string &pid = hub["runtime_viewer_pid"];
    const bool live = !session.empty() && session != "ninguna" &&
                      (pid.empty() || hubidentity::ownsProcess(std::strtol(pid.c_str(), nullptr, 10)));
    std::string runtimeOutput, viewerOutput, serviceOutput;
    if (live) {
      runtimeOutput = hub["runtime_output"];
      if (!pid.empty()) {
        auto viewer = ajuste::leerEstado();
        if (viewer["viewer_pid"] == pid) viewerOutput = viewer["viewer_output"];
      }
      if (hub["pantalla"] != "(la del panel)") serviceOutput = hub["pantalla"];
    }
    // Use the compositor's output first. The viewer and service can name it before KWin maps the window.
    pista = pantallas::resolveHubDisplay(conf["pantalla"], conf["pantalla_hub"], conf["game_display_identity"],
                                       pantallas::lista(), {runtimeOutput, viewerOutput, serviceOutput});
  }
  if (!pista.empty()) ov.setPantalla(pista);
  std::string err;
  if (!ov.open(&err)) {
    std::fprintf(stderr, "[ajustes] no se pudo abrir la capa superpuesta: %s\n", err.c_str());
    /* (v1.62) opened from its icon, on GNOME nothing was seen at all */
    if (volcado.empty() && err.find("wlr-layer-shell") != std::string::npos) {
      const bool sin = marca::equipoSin3D();
      const std::string title = idioma::trf("{} no puede abrir sus ajustes en este escritorio", {marca::nombre(sin)});
      const char *body = idioma::tr("Este escritorio no deja poner nada encima de las ventanas, y el panel va así (en GNOME, por ejemplo). «spatialhub environment» dice qué funciona.");
#ifdef _WIN32
      (void)title, (void)body;   /* (M8) Windows always lets a window go on top: this is Wayland's */
      const pid_t p = -1;
#else
      const pid_t p = ::fork();
      if (p == 0) {
        ::execlp("notify-send", "notify-send", "-a", marca::nombre(sin), "-i", hubidentity::kAppId, title.c_str(), body, (char *)nullptr);
        ::_exit(127);
      }
#endif
      if (p > 0) ::waitpid(p, nullptr, 0);
    }
    return 1;
  }
  paso("capa");
  if (FILE *f = std::fopen(rutaPid.c_str(), "we")) {
    std::fprintf(f, "%ld\n", (long)::getpid());
    std::fclose(f);
  }
  if (padWheel) {
    using padlauncher::Action;
    bool wheelVisible = false;
    const Action action = runPadLauncher(ov, wheelMedia, wheelGame, wheelVideo3D,
                                         wheelFrameGen, wheelFpsOn, wheelPlacement, guideWindow, wheelVisible);
    if (action != Action::Hub && action != Action::Effects && action != Action::Debug) {
      ::unlink(rutaPid.c_str());
      if (action == Action::WindowPlacement) return padlauncher::kWindowPlacementExit;
      return wheelVisible || g_cierraPanel ? 0 : 1;
    }
    if (g_cierraPanel || g_wakePanel) {
      ::unlink(rutaPid.c_str());
      return 0;
    }
    if (action == Action::Debug && !wheelMedia) {
      std::string error;
      const bool sent = ajuste::escribir({}, {}, {{"depth_comparison", "mando:" + ov.connector()}}, &error);
      if (!sent) std::fprintf(stderr, "[depth preview] could not open diagnostics: %s\n", error.c_str());
      ::unlink(rutaPid.c_str());
      return sent ? 0 : 1;
    }
    desdePastilla = false;
    if (action == Action::Hub) {
      enJuegos = wheelGame;
      pestanaPedida = wheelGame ? 1 : 0;
    }
    if (action == Action::Effects || action == Action::Debug) {
      debugDirect = action == Action::Debug;
      if (wheelGame) gameEffectsPage = true;
      else if (wheelMedia) videoEffectsPage = true;
      else desktopEffectsAsked = true;
    }
  }
  if (desktopEffectsAsked) {
    pestanaPedida = 5;
    effectsProfile = efectos::kDesktop;
  } else if (videoEffectsPage) effectsProfile = efectos::kVideos;
  const bool effectsPage = videoEffectsPage || gameEffectsPage;
  bool controllerEffects = fromPad && (effectsPage || desktopEffectsAsked || pestanaPedida == 5);
  /* with a 3D video underneath the panel is seen through the lens: at double size, like the pill */
  const auto hub = ajuste::leerEstadoHub();
  const auto ses = hub.find("sesion");
  const bool haySesion = ses != hub.end() && !ses->second.empty() && ses->second != "ninguna" && ses->second != "full3d";   /* (2.0) Full 3D mode is the desktop */
  /* (v1.16) with vkDaedalus's frame, on the desktop too: at the same scale as over a game (Rodolfo: «desktop app size does
     not match the overlay, adjust»). MEASURED on the G90XF: on the desktop it drew at 1.50 (the monitor's scale) and over
     the game at 2.00, so it came out 25 % smaller. It is decided below, when it is known whether there is a frame */
  bool grande = haySesion || forzarGrande;
  PanelPreferenceCache panelPreferences;
  std::vector<std::string> ids;
  std::vector<std::string> menuClaves;   /* (v1.17) what each option of the box tile's menu does */
  monitor::Muestreo previewReadings;     /* (v1.38) for the box's preview next to that menu */
  long previewSeen = -1;
  Hud::State &st = ov.hud().state();
  prefs::fuentesSolas(true);   /* (v1.18) the effects tab looks at the public sources by itself every 12 h */
  /* (v1.18) on the desktop, the pin's tab (by default, Juegos); with an open session, as always: the 3D one */
  st.pestanaInicio = pestanaInicio();
  st.padTabShown = fromPad || pestanaPedida == panellayout::kGamepadTab;   /* the Gamepad tab: only with a controller (or asked for by number) */
  /* (v1.79) the interface as wide as it was left; (v1.80) on this monitor */
  std::string widthOn, widthKey;
  auto widthHere = [&] {
    const std::string on = ov.connector();
    if (on == widthOn || st.resizingWidth) return;
    const auto displays = pantallas::lista();
    widthOn = on, widthKey = pantallas::keyOf(on, displays);
    st.contentW = panelWidth(widthKey);
    st.cardScale = kwinOutputScale(on);   /* (3.0.34) how many cards go in a row */
    st.monitorKey = widthKey;   /* (v1.89) and whether it is a wide screen, until the painting says it */
    for (const pantallas::Pantalla &p : displays)
      if (p.conector == on) st.ultrawide = panellayout::ultrawide((float)p.ancho, (float)p.alto);
  };
  widthHere();
  /* (v1.23) where each preview's line was left */
  {
    std::string t;
    float r[4] = {0.5f, 0.5f, 0.5f, 0.5f};   /* (v1.25) and ShaderBeam's (the earlier file brings three) */
    if (readSmallFile(rutaAjusteOdyssey("panel-raya"), t) && std::sscanf(t.c_str(), "%f %f %f %f", &r[0], &r[1], &r[2], &r[3]) >= 3)
      for (int k = 0; k < 4; k++) st.vistaRaya[k] = std::max(0.02f, std::min(0.98f, r[k]));
  }
  /* (2.2) a pin left on Efectos or Fondos, from when they were tabs, is not followed: they are pages now */
  st.pestana = effectsPage ? 5 : pestanaPedida >= 0 ? pestanaPedida : enJuegos ? 1 : (haySesion || Hud::isPage(st.pestanaInicio) ? 0 : st.pestanaInicio);
  paso("layout");
  // Include covers on the first scan if the initial rows will need them.
  bool conCaratulas = enJuegos || st.pestana == 1 || st.ultrawide;
  std::vector<prefs::Juego> juegos = prefs::allGames(conCaratulas);
  paso("juegos");
  auto ponCaratulas = [&] {
    if (conCaratulas) return;
    juegos = prefs::allGames(true);
    conCaratulas = true;
  };
  st.effectsFromViewer = effectsPage;
  st.pageFrom = pestanaPedida >= 0 && Hud::isPage(pestanaPedida) ? pageFromAsked : -1;
  st.chipPage = fromChipAsked && Hud::isPage(st.pestana) ? st.pestana : -1;
  st.version = std::string("SpatialHub ") + ODYSSEYVK_VERSION;
  st.desdePastilla = desdePastilla || entornoOdyssey("ODYSSEYVK_DESDE_PASTILLA");   /* (v1.16) the back arrow */
  /* (v1.16) vkDaedalus style, full screen; ODYSSEYVK_PANEL_VIEJO=1 leaves the earlier floating panel */
  st.marco = effectsPage || !(entornoOdyssey("ODYSSEYVK_PANEL_VIEJO") && entornoOdyssey("ODYSSEYVK_PANEL_VIEJO")[0] == '1');
  /* (v1.18) the appearance is made by the compositor if it can (Overlay::aparicion): the panel is painted once, already
     whole, and it is the compositor that brings it down and fades it. Otherwise, the earlier way: `aparicion` from 0 to 1
     and repainting on each frame */
  const bool apareceSola = st.marco && ov.puedeAparecerSola();
  st.apareceSola = apareceSola;
  float aparA = apareceSola ? 0.0f : 1.0f;
  st.aparicion = st.marco && !apareceSola ? 0.0f : 1.0f;
  if (apareceSola) ov.aparicion(0.0f);   /* before the first canvas: it is born invisible */
  if (st.marco) grande = true;
  /* (v1.18) the animations (vkui.h): this loop repaints while something is on its way (the layer marks it, at the screen's
     pace). ODYSSEYVK_SIN_ANIMACIONES=1 removes them without touching the setting (the tests that compare dumps) */
  ov.hud().animaciones(panelPreferences.read().animaciones && !entornoOdyssey("ODYSSEYVK_SIN_ANIMACIONES"));
  /* (v1.18) and the blur of what is behind (the compositor does it: overlay.cpp); `desenfoque = no` in serve.conf removes
     it */
  ov.desenfoque(false);   /* decided below, when it is known whether there is a game or a 3D session underneath */
  /* (v1.16) opened with the viewer's debug view already on (Ctrl+Shift+9, or the panel was closed with it): in the left
     column and without a veil until it is removed. The checkbox reflects the viewer's */
  if (st.marco && haySesion) {
    const auto e = ajuste::leerEstado();
    const auto vp = e.find("ver_profundidad");
    st.depuracion = vp != e.end() && vp->second == "si";
  }
  /* The desktop's own depth view, flat or Full 3D, takes the same column: its switch at the top is the way back to the
     menu. The panel in a window (ODYSSEYVK_PANEL_VENTANA) already leaves the desktop in sight */
  const bool desktopDebugColumn = st.marco && !haySesion && !effectsPage && !entornoOdyssey("ODYSSEYVK_PANEL_VENTANA");
  double desktopDebugAt = -10.0, desktopDebugLooked = 0.0;   // when its switch was clicked here, and when its state was last read
  /* (3.1) the desktop flat or in Full 3D (no video or game open): the debug view is the desktop's depth view then, as filasDeLaRed says */
  auto desktopSessionNow = [] {
    const auto hubNow = ajuste::leerEstadoHub();
    const auto ses = hubNow.find("sesion");
    return ses == hubNow.end() || ses->second.empty() || ses->second == "ninguna" || ses->second == "full3d";
  };
  if (desktopDebugColumn && prefs::desktopDepthVisible(hub, ov.connector())) {
    st.depuracion = true;
    st.pestana = 0;
  }
  /* (v1.16) inside a game (or with a 3D session) the tabs are seen, but Integraciones goes grey and in Juegos only the
     current game comes out in colour (Rodolfo: «si muestra el boton de juegos e integraciones, pero integraciones en gris,
     que juegos deje entrar pero solo se vea de color el juego actual»). Before, with a 3D session, Juegos did not come out.
     The other covers, grey and still (another game is not started from inside one), and none with the gear that leads to
     Integraciones. `juegoActual` is its appid («» = none: a video) */
  bool sinIntegraciones = haySesion;
  std::string juegoActual;
  bool sobreVideoPanel = false;   /* (v1.18) a session without a game underneath: a video (tab 2 is its upscaling) */
  bool wideFilled = false;   /* (v1.89) the rows were put for a wide screen */
  bool waitForTestRelease = false;
  auto gamepadProfiles = padprofiles::load();
  auto rellenar = [&] {
    if (st.pestana == panellayout::kGamepadTab) st.gamepadBindings = gamepadProfiles[st.gamepadProfile];
    else if (st.gamepadTesting) {
      st.gamepadTesting = false;
      waitForTestRelease = true;
    }
    /* (v1.16) the open drop-down is looked for again by the head of its id («lista:red»): when remaking, the rows may
       change place (and its options, order: a downloaded network) */
    std::string cabezaDesp;
    if (st.desplegado >= 0 && (size_t)st.desplegado < ids.size())
      cabezaDesp = ids[(size_t)st.desplegado].substr(0, ids[(size_t)st.desplegado].find('\x1f'));
    /* (v1.18) the covers, whenever Juegos is going to be painted and not only when clicking its tab one way. Rodolfo:
       «parece ser que no tengo imagenes en juegos». MEASURED on 29 Nov in a separate KWin: with the real click on the tab
       (which arrives by another side than the script's hit) and on coming back from a bug report, Juegos came out with
       plain cards */
    st.onDesktop = !sinIntegraciones;   /* (v1.89) */
    st.modes = ov.modes();   /* (v1.92) */
    st.panelOutput = ov.connector();
    wideFilled = st.ultrawide;
    if (st.pestana == 1 || st.ultrawide) ponCaratulas();
    const prefs::Valores settings = prefs::leer();
    prefs::llenar(st, settings, juegos, ids);
    ov.hud().animaciones(settings.animaciones && !entornoOdyssey("ODYSSEYVK_SIN_ANIMACIONES"));
    st.desplegado = -1;
    if (!cabezaDesp.empty())
      for (size_t k = 0; k < ids.size(); k++)
        if (ids[k].substr(0, ids[k].find('\x1f')) == cabezaDesp) st.desplegado = (int)k;
    st.pestanaGris.assign(st.pestanas.size(), false);
    if (sinIntegraciones) {
      /* (v1.18) over a video that tab is the videos' upscaling, which is valid there */
      if (st.pestanaGris.size() > 2) st.pestanaGris[2] = !sobreVideoPanel;
      if (st.pestana == 2 && !sobreVideoPanel) st.pestana = 0;
      /* (v1.16) without a game in sight (a 3D video) not Juegos either (Rodolfo: «si no se esta viendo un juego que la
         pestaña juegos tambien sea gris, por ejemplo en un video») */
      if (juegoActual.empty() && st.pestanaGris.size() > 1) st.pestanaGris[1] = true;
      if (juegoActual.empty() && st.pestana == 1) st.pestana = 0;
      st.pieParametro.clear(), st.pieInterruptor = false;   /* (v1.16) the ODYSSEYVK checkbox belongs to Integraciones: on the desktop */
      st.pieEsperaOn = false;
      for (size_t k = 0; k < st.items.size() && k < ids.size(); k++)
        if (st.items[k].tipo == Hud::ItemPanel::Juego) {
          st.items[k].gris = ids[k] != "juego:" + juegoActual || juegoActual.empty();
          /* (v1.18) without a gear (Integraciones, on the desktop), but that game's own one with its effects icon: they are
             adjusted with the game in front */
          if (st.items[k].gris || st.items[k].ayudas.size() < 2) st.items[k].ayudas.clear();
          else st.items[k].ayudas[0].clear(), st.items[k].ayudas.resize(2);   /* (v1.74) nor is it hidden from inside a game */
        }
    } else {
      /* (v1.21) on the desktop (neither a game in front nor a session), the covers,
         without the icon that leads to that game's effects: they are adjusted with the game in front. (2.7.5) Efectos no longer:
         the desktop has its own (the Full 3D viewer runs them), and with it grey its page buttons and «Escritorio · Efectos» in
         Full 3D led nowhere, only the controller's wheel opened it (Rodolfo: «no es accesible en el menú principal») */
      /* (3.0.56) no FG tab to grey: frame generation is Ajustes › Fluidez */
      for (std::vector<Hud::ItemPanel> *list : {&st.items, &st.games})
        for (Hud::ItemPanel &it : *list)
          if (it.tipo == Hud::ItemPanel::Juego && it.ayudas.size() > 1) it.ayudas[1].clear();   /* (v1.74) the eye stays */
    }
  };
  /* (3.0.30) Ajustes' list: back to its tiles (the fixed button by the title, B, Esc, its tab) */
  auto settingsHome = [&] {
    std::string notice;
    bool close = false;
    prefs::aplicar("ajustes:inicio", 0, 0.0f, true, juegos, &notice, &close);
    st.corrida = 0.0f;
    st.desplegado = -1;
    st.padHit = (int)Hud::HitNone, st.padItem = -1, st.padSub = 0;
    rellenar();
    std::printf("[ajustes] section: home\n");
    std::fflush(stdout);
  };
  /* (3.0.56) the bug report's page (also Smoke's crash on it): back to Ajustes as it was, its list at the section that was in sight, or
     its tiles */
  auto reportBack = [&] {
    std::string notice;
    bool close = false;
    prefs::aplicar("informe:volver", 0, 0.0f, true, juegos, &notice, &close);
    (void)prefs::tomarPestana();
    if (!st.settingsSection.empty() && !st.settingsHere.empty()) prefs::settingsSection(st.settingsHere);
    st.corrida = 0.0f;
    st.desplegado = -1;
    st.padHit = (int)Hud::HitNone, st.padItem = -1, st.padSub = 0;
    rellenar();
    std::printf("[ajustes] report: back to %s\n", st.settingsSection.empty() ? "home" : st.settingsSection.c_str());
    std::fflush(stdout);
  };
  /* on opening, one look at GitHub (v0.99): that way the Programa tab and the button next to the cross are up to date
     without waiting for the service's look. It is a separate curl; if there is no network connection, nothing happens. */
  if (panelPreferences.read().avisarActualizaciones) prefs::comprobarActualizacion(nullptr);
  /* (3.0.2) and one for the plugins (plugin_updates.h), apart: GitHub at most once an hour from here */
  pluginupdates::startLook(rutaProgramaPrincipal(), 3600);
  paso("github");
  /* the games' cursor (experimental branch): if the active window is a game, the panel takes the mouse from it while it is
     open (the veil) and on closing gives it back, making it the active window again. KWin only leaves the cursor locked in
     the game while the game is the active one: the panel's keyboard (exclusive) takes it away. */
  WindowMonitor wmPanel;
  std::string juegoUuid, juegoApp;
  WindowInfo source;
  const auto captured = hub.find("ventana");
  const std::string sourceUuid = !guideWindow.empty() ? guideWindow :
      haySesion && captured != hub.end() && captured->second != "-" ? captured->second : std::string();
  if (wmPanel.open(nullptr)) {
    /* (v1.16) one round trip with the compositor instead of settle(60, 10): each window's data arrive in that round.
       MEASURED on Rodolfo's desktop: the same 8 windows, with their app and the active one, in 0.2 ms instead of 60 */
    wmPanel.sincroniza();
    if (!haySesion) st.desktop3DApp = activeDesktopApp(wmPanel);
    if (!sourceUuid.empty()) wmPanel.find(sourceUuid, source);
    else {
      for (const WindowInfo &w : wmPanel.windows()) {
        if (!w.active() || !w.mapped || w.minimized() || w.pid == (uint32_t)::getpid()) continue;
        source = w;
        break;
      }
    }
  }
  std::string detected;
  if (!source.uuid.empty() && (sourceUuid.empty() || effectsProfile.empty() || effectsProfile == "*")) {
    detected = windowGameProfile(source);
    if (const char *forced = entornoOdyssey("ODYSSEYVK_JUEGO"); detected.empty() && forced && forced[0] == '1') detected = "*";
    if ((effectsProfile.empty() || effectsProfile == "*") && !detected.empty()) effectsProfile = detected;
  }
  if (effectsProfile.empty()) {
    const auto activity = hub.find("runtime_activity");
    if (gameEffectsPage || (haySesion && activity != hub.end() && activity->second == "game")) effectsProfile = "*";
    else if (haySesion) effectsProfile = ses->second == "escritorio" ? efectos::kDesktop : efectos::kVideos;
  }
  sobreVideoPanel = effectsProfile == efectos::kVideos;
  const bool gameProfile = !effectsProfile.empty() && !sobreVideoPanel && effectsProfile != efectos::kDesktop;
  const auto padView = sobreVideoPanel ? padprofiles::Video : gameProfile ? padprofiles::Game : padprofiles::Desktop;
  st.gamepadProfile = padView;
  if (gameProfile) {
    if (effectsProfile != "*") juegoActual = effectsProfile;
    if (source.mapped && !source.minimized() && (!sourceUuid.empty() || detected == effectsProfile))
      juegoUuid = source.uuid, juegoApp = source.appId;
  }
  prefs::juegoDelPanel(juegoActual);
  prefs::efectosDe(effectsProfile.empty() ? std::string(efectos::kDesktop) : effectsProfile);   /* (2.7.5) nothing in front: the desktop's */
  prefs::sobreVideo(sobreVideoPanel);
  st.videoEffects = sobreVideoPanel;
  const bool viewerUnderPanel = haySesion || (effectsPage && (!padWheel || wheelMedia));
  st.vistaEnVivo = viewerUnderPanel;
  sinIntegraciones = haySesion || gameProfile || effectsPage;
  rellenar();
  paso("filas");
  /* (v1.18) if the pin's tab does not exist here (one this version does not have, or hidden), the first one */
  if (st.pestana < 0 || (size_t)st.pestana >= st.pestanas.size() || (st.pestana > 0 && st.pestanas[(size_t)st.pestana].empty())) {
    st.pestana = 0;
    rellenar();
  }
  /* (3.0.56) opened on a game Smoke saw die: the report's page with it, and its draft when the user already said yes */
  if (!crashId.empty()) {
    std::string aviso;
    bool cerrarP = false;
    prefs::aplicar("informe:abrir", 0, 0.0f, false, juegos, &aviso, &cerrarP);
    prefs::aplicar(std::string("informe:crash:") + (crashYes ? "yes:" : "show:") + crashId, 0, 0.0f, false, juegos, &aviso, &cerrarP);
    if (const int p = prefs::tomarPestana(); p >= 0) st.pestana = p, st.corrida = 0.0f;
    st.pie = aviso;
    std::printf("[ajustes] opened on the crash %s%s\n", crashId.c_str(), crashYes ? " (report prepared)" : "");
    std::fflush(stdout);
    rellenar();
  }
  if (st.pestana == 0 && st.sin3D) {
    st.pestana = sobreVideoPanel ? 2 : 3;
    rellenar();
  }
  /* the pin (experimental branch): pinned on top, without a veil and with the keyboard on demand */
  st.fijado = st.marco ? false : panelFijado();   /* (v1.16) full screen there is no pin */
  const bool keepWindowFocus = fromPad || effectsPage || gameProfile;
  auto panelKeyboardMode = [&] {
    const bool editing = !prefs::capturando().empty() || prefs::editandoTexto();
    if (keepWindowFocus) return editing ? 1 : 0;
    if (!(st.fijado || ov.hud().enColumna())) return 1;
    return editing && !ov.tecladoAPedido() ? 1 : 2;
  };
  /* (v1.16) full screen on the desktop too (Rodolfo: «make the desktop version fullscreen again by
     default»); ODYSSEYVK_PANEL_VENTANA=1 leaves it in the window that moves by its bar */
  /* (3.1) and as the user chose in the title bar's pill, over the desktop, a game or a video alike; never with the controller (Rodolfo:
     «pero no cuando se use con el mando»): opened by it, or once it takes over, the full card (panel_window.h) */
  (void)haySesion;
  /* (3.1) the mode is this monitor's (Rodolfo: per monitor, as the window's place and size); the key as the overlay keeps the window by */
  const std::string modeKey = [&] {
    const std::string on = ov.connector(), key = pantallas::keyOf(on);
    return key.empty() ? (on.empty() ? std::string("default") : on) : key;
  }();
  panelwindow::Mode winMode{st.marco && !effectsPage, entornoOdyssey("ODYSSEYVK_PANEL_VENTANA") != nullptr || panelInWindow(modeKey), false, fromPad};
  st.windowCan = winMode.allowed;
  st.marcoVentana = panelwindow::inWindow(winMode);
  /* and the panel's accent, KDE's highlight colour */
  colorResaltadoKde(st.acentoPanel);
  const bool quiereVelo = !juegoUuid.empty() || entornoOdyssey("ODYSSEYVK_VELO") != nullptr;
  /* ODYSSEYVK_VELO=1 sets it without a game: to test it in a separate KWin */
  paso("ventanas");
  /* (v1.18) the blur of what is behind (the compositor does it: overlay.cpp), only on the desktop. Over a game KWin has to
     redo it on each of the game's frames (MEASURED in Cyberpunk: 4 % of its frames with the panel open), and over the 3D
     what is behind is the weave, which blurred is nothing. `desenfoque = siempre` in serve.conf leaves it there too;
     `desenfoque = no` removes it altogether */
  /* (2.0) and not over Full 3D mode: «hub flickers on full 3d mode». Under the panel is the 3D viewer, which captures the screen with the
     panel on it: the blur took the viewer's frame and the viewer took the blur, a loop that changed every frame. Without blur that loop is not
     there (not yet seen on the lens) */
  const bool overFull3d = ses != hub.end() && ses->second == "full3d";
  const prefs::Valores &blurSettings = panelPreferences.read();
  ov.desenfoque(blurSettings.desenfoque && !overFull3d && ((juegoUuid.empty() && !haySesion) || blurSettings.desenfoqueSiempre));
  /* (1.98) the first time the interface opens, the offer of MAKO FG (mako_offer.h): on the desktop, with nothing in front */
  /* (2.8.2) the very first start: the plugin picker (prefs::pickerStart) goes first; the MAKO FG offer waits for another opening */
  const bool pickerShown = st.marco && !haySesion && juegoUuid.empty() && !st.depuracion && prefs::pickerDue();
  if (pickerShown) prefs::pickerStart(st);
  double pickerLooked = 0.0;
  const bool makoOffered = !pickerShown && st.marco && !haySesion && juegoUuid.empty() && !st.depuracion && makooffer::due();
  if (makoOffered) makooffer::start(st.makoOffer);
  /* (2.2) the hint inviting to try Full 3D mode (full3d_hint.h), on the desktop too: it waits for the MAKO FG offer, if that one is up */
  bool full3dHintDue = st.marco && !haySesion && juegoUuid.empty() && !st.depuracion && full3dhint::due();
  bool full3dHintMarked = false;
  long makoAsked = 0;        /* when its button started the installation */
  double sessionLooked = -10.0;   /* (2.0) when the session was last looked at, and whether one wants the camera (Full 3D mode too) */
  bool viewerComing = false;
  double makoLooked = 0.0;   /* and when its progress was last read */
  /* (2.2) opened on Efectos or Fondos (pinned, or moved from another screen): in their column from the first frame, without the veil */
  const bool firstInColumn = st.marco && !st.marcoVentana && (st.pestana == 5 || st.pestana == 6);
  if (firstInColumn) {
    st.vistaEfectos = st.vistaEfectos || st.pestana == 5, st.vistaFondos = st.pestana == 6;
    if (debugDirect && st.pestana == 5 && st.vistaEnVivo && shaderhub::kDepthConverter) {
      st.vistaProfundidad = true;
      ajuste::escribir({}, {}, {{"ver_profundidad", "1"}}, nullptr);
    }
    rellenar();
  }
  hubvisibility::Presence hubPresence;
  ov.showPanel(grande, quiereVelo && !st.fijado && !st.depuracion && !firstInColumn);
  paso("puesto");
#ifdef HAVE_WAYLAND_WM
  /* (2.2) KDE's screen corners do nothing while the hub is open (kde_corners.h), in any of its views. Over a game it is the game's window
     that is active, and full screen KWin already keeps the edges still: there KWin is not made to read its settings again */
  if (volcado.empty() && juegoUuid.empty()) {
    std::string e;
    if (!kdecorners::hold(&e)) std::printf("[corners] KDE's screen edges not held: %s\n", e.c_str()), std::fflush(stdout);
  }
#endif
  {
    std::string t;
    double antes = tA0;
    for (const auto &[que, cuando] : pasos) {
      char b[48];
      std::snprintf(b, sizeof b, "%s%s %.0f", t.empty() ? "" : " · ", que, (cuando - antes) * 1000.0);
      t += b;
      antes = cuando;
    }
    std::printf("[ajustes] abierto en %.0f ms desde aqui%s: %s\n", (relojA() - tA0) * 1000.0,
                msArranque >= 0.0 ? (std::string(" (") + std::to_string((int)msArranque) + " desde que arranco el proceso)").c_str() : "",
                t.c_str());
    std::fflush(stdout);
  }
  if (!ov.askVisible()) {
    std::fprintf(stderr, "[ajustes] el compositor no puso el panel: %s\n", ov.lastError().c_str());
    ::unlink(rutaPid.c_str());
    return 1;
  }
  hubPresence.moveTo(ov.connector());
  std::unique_ptr<Overlay> destinationNotice;
  std::string noticeOutput;
  double retryNoticeAt = 0.0;
  auto updateDestinationNotice = [&] {
    if (!volcado.empty()) return;
    const std::string output = hubvisibility::gameDestinationNotice(
        ov.askVisible() && !g_cierraPanel && !ov.conexionCaida() && !ov.entradaCerrada(),
        ov.connector(), prefs::conectorDePantalla(st.pantalla));
    if (noticeOutput != output) {
      destinationNotice.reset();
      noticeOutput = output;
      retryNoticeAt = 0.0;
    }
    if (noticeOutput.empty()) return;
    if (destinationNotice) {
      if (destinationNotice->waitAndDispatch(0) >= 0 && destinationNotice->askVisible() &&
          destinationNotice->connector() == noticeOutput) return;
      destinationNotice.reset();
    }
    const double now = relojA();
    if (now < retryNoticeAt) return;
    retryNoticeAt = now + 1.0;
    auto notice = std::make_unique<Overlay>();
    notice->setPantalla(noticeOutput);
    if (!notice->open()) return;
    notice->hud().state().passiveNotice = idioma::tr("Monitor destino para juegos");
    notice->showAsk({}, {});
    if (notice->askVisible()) destinationNotice = std::move(notice);
  };
  if (pickerShown) {   /* (2.8.2) the same: in sight, so it is not shown again */
    prefs::pickerMarkShown();
    std::printf("[plugins] first-run picker shown; noted in %s\n", prefs::pickerMarkPath().c_str());
    std::fflush(stdout);
  }
  if (makoOffered) {   /* it is in sight: whatever is answered, it is not shown again */
    makooffer::markShown();
    std::printf("[ajustes] MAKO FG offer shown (MAKO's layer %s); noted in %s\n", st.makoOffer.layer ? "installed" : "missing", makooffer::markPath().c_str());
    std::fflush(stdout);
  }
  /* the whole keyboard for the panel while it is open (v1.09): the game or the video underneath gets no keys, Esc closes it
     and the shortcuts are captured here */
  /* (v1.18) Over a game, no: the keyboard stays in the game (Rodolfo: «no puedo usar las settings mientras el juego anda,
     el juego se pausa y quita foco, hace muchas versiones se podia»; it was like that until v1.09). With the layer's
     exclusive keyboard the game is no longer the active window: it pauses, and in exclusive full screen it minimises
     (MEASURED on 28 Nov with Cyberpunk). The veil has the mouse; the keyboard is only taken while waiting for a shortcut or
     typing in a field. It closes with the cross or with a click outside (Esc belongs to the game) */
  ov.modoTeclado(panelKeyboardMode());
  if (fromPad) std::printf("[mando] the settings panel leaves keyboard focus with the active window\n");
  if (!juegoUuid.empty() && !st.fijado) {
    /* measured, not assumed: the log says whether the game stopped being the active window */
    for (int i = 0; i < 6; i++) {
      ov.waitAndDispatch(30);
      wmPanel.waitAndDispatch(30);
    }
    WindowInfo j{};
    const bool sigue = wmPanel.find(juegoUuid, j) && j.active();
    std::printf("[ajustes] sobre el juego %s: %s\n", juegoApp.c_str(),
                sigue ? "sigue siendo la ventana activa (no se pausa): el raton es del velo y el teclado, del juego"
                      : "no es la ventana activa");
    std::fflush(stdout);
  }
  /* the entry in the task bar while the panel is open (v1.04), if it was not turned off */
  /* (v1.18) Over a game, no: that entry is a normal window and KWin, when it appears, makes it the active one. MEASURED on
     28 Nov with Cyberpunk (09:49:58): with the keyboard already in the game, the game stopped being the active one in the
     very second the panel opened, it minimised and the 3D closed after 6 s */
  if (!keepWindowFocus && panelPreferences.read().enBarraTareas) ov.ponEntradaBarra(idioma::trf("{} — Ajustes", {marca::nombre(st.sin3D)}));
  std::printf("[ajustes] panel puesto en %s (%s) · %d juegos de Steam\n", ov.outputName().c_str(),
              haySesion ? "al doble: hay una sesion 3D" : grande ? "al doble: el marco, como sobre un juego" : "tamano de escritorio", (int)juegos.size());
  std::fflush(stdout);
  if (!volcado.empty()) {
    ov.waitAndDispatch(150);
    std::printf("[ajustes] volcado a %s: %s\n", volcado.c_str(), ov.dumpPng(volcado, &err) ? "hecho" : err.c_str());
  }
  auto reloj = [] {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
  };
  double cerrarEn = -1.0, miradaHub = 0.0, miradaRend = 0.0;
  double displayModesCheckedAt = 0.0;
  double copiadoHasta = -1.0;   /* (v1.14) until when the footer's Copiar button says «Copiado» */
  /* (v1.15) ODYSSEYVK_PANEL_GUION, to test in a separate KWin (without mouse or keyboard): steps «SECONDS ACTION ARG»
     separated by «;». `golpe ID [SUB]` clicks the row of that id; `pestana N`; `escribe TEXT` and `tecla COMBO` are key
     presses; `volcado PATH.png`; `fin` closes the panel; (3.1) `ventana 1|0` the window or the full card, as the pill */
  struct PasoGuion {
    double t;
    std::string accion, arg;
  };
  std::vector<PasoGuion> guion;
  if (const char *gu = entornoOdyssey("ODYSSEYVK_PANEL_GUION")) {
    std::string todo = gu;
    size_t a = 0;
    while (a < todo.size()) {
      size_t b = todo.find(';', a);
      if (b == std::string::npos) b = todo.size();
      const std::string paso = strTrim(todo.substr(a, b - a));
      a = b + 1;
      const size_t e1 = paso.find(' ');
      if (e1 == std::string::npos) continue;
      const size_t e2 = paso.find(' ', e1 + 1);
      PasoGuion p{std::atof(paso.substr(0, e1).c_str()), paso.substr(e1 + 1, e2 == std::string::npos ? std::string::npos : e2 - e1 - 1),
                  e2 == std::string::npos ? std::string() : paso.substr(e2 + 1)};
      guion.push_back(p);
    }
  }
  std::deque<Overlay::Golpe> golpesGuion;
  /* (3.1) the controller's on-screen keyboard for the text fields: its own link (not the service's), what was asked of it, the field it was
     asked for, and whether the click being handled came from the controller */
  KeyboardLink padKb(true);
  padtextkb::Route padKbRoute;
  std::string padKbField;
  bool golpeDelMando = false, padKbClosed = false;
  /* (1.98) the controller (gamepad.h). Its central button gives it to the panel (or the viewer does, opening it from the controller):
     the focus ring comes out and the game does not get it while the panel is open. A again Guide closes it, and the pill with it when
     it came from there; B goes back (a list, the game's page, the pill) and closes. Launching a game gives it to the game at once.
     With the mouse or the keyboard the ring hides; the next press of the controller brings it back */
  std::unique_ptr<Gamepads> pads;
  const char *padOverride = entornoOdyssey("ODYSSEYVK_MANDO");
  const bool allowController = !(padOverride && padOverride[0] == '0');
  auto configureReader = [&](const prefs::Valores &settings) {
    if (!pads) {
      pads = std::make_unique<Gamepads>();
      pads->leftStickArrows(false);
    }
    st.padConfirmEast = settings.mandoDerecha;
    pads->confirmEast(settings.mandoDerecha);
  };
  const prefs::Valores &initialController = panelPreferences.read();
  if (allowController && initialController.mando) configureReader(initialController);
  bool panelUncaptured = false;   /* (3.0.42) its surfaces out of the Full 3D desktop's capture */
  double uncaptureTried = -10.0;
  const double panelOpenedAt = reloj();
  bool padHere = false, padPointer = false, padGiveIdle = false, padPointerDown = false;   /* padPointerDown: A held on the pointer (a drag) */   /* padGiveIdle: a game was launched, it gets it once A is let go */   /* padPointer: the left stick moved the mouse pointer last (A clicks under it) */
  const auto guideMode = !guideWindow.empty() ? (videoGuide ? padguide::Mode::Video : padguide::Mode::Game) :
      padView == padprofiles::Video ? padguide::Mode::Video : padView == padprofiles::Game ? padguide::Mode::Game : padguide::Mode::Desktop;
  if (guideWindow.empty()) {
    if (guideMode == padguide::Mode::Game) guideWindow = juegoUuid;
    if (guideMode == padguide::Mode::Video) {
      if (const auto source = hub.find("ventana"); source != hub.end()) guideWindow = source->second;
    }
  }
  const std::string guidePath = padguide::marker(guideMode, guideWindow);
  auto foldGuide = [&] {
    if (st.padGuideCollapsed) return;
    st.padGuideCollapsed = true;
    padguide::remember(guidePath, true);
  };
  double testBackAt = -1.0;
  double padTouched = 0.0, padLooked = 0.0, padFaceAt = -1.0, padStickAt = -1.0, padPullAt = -1.0;
  bool previewMoved = false;
  auto savePreviewSplit = [&] {
    if (FILE *file = std::fopen(rutaConfigOdyssey("panel-raya").c_str(), "we")) {
      std::fprintf(file, "%.3f %.3f %.3f %.3f\n", st.vistaRaya[0], st.vistaRaya[1], st.vistaRaya[2], st.vistaRaya[3]);
      std::fclose(file);
    }
    previewMoved = false;
  };
  bool backToContent = false;
  auto backToPlayback = [&] {
    backToContent = true;
    g_cierraPanel = 1;
  };
  attract::Head padFace;   /* (1.98) on the 3D monitor, the cover with the focus tilts towards the face */
  bool padSeen = false, padSample = false;
  bool headShared = false;   /* (2.0) the head comes from a viewer that has the camera (headshare.h) */
  double padCm[3] = {0.0, 0.0, 60.0};   /* the face's latest sample */
  pad::GuideTap guideTap;
  /* (1.98) Juegos as a carousel with the controller (Rodolfo: «que una vez en la lista de espera se pueda scrolear entre esas portadas con los
     gatillos y elegir un juego con a [...] que ese sea el comportamiento default de la seccion de juegos en la version de mando», «que el cambio
     de vista en esa seccion sea con y», «que el carrusel quepa en el area, no que se lleve toda la pantalla», «tambien con stick de lado a lado»):
     the covers at rest inside the list's box, turned by the d-pad, the left stick (one by one), the triggers and the right stick (spinning);
     up and down go to the next letter, A plays the one in front, Y goes to the grid and back. The ring has `carN` places (24 at most) over the
     whole library: the one going round at the back, out of sight, takes the next game's cover. Not over a running game: there Juegos shows
     only that one («el menu de juegos no abre otros») */
  bool carWant = true;
  std::vector<prefs::Juego> carLib;
  double carLine = 0.0, carShown = 0.0, carAt = -1.0;
  bool carStarted = false, carSpinning = false;
  int carN = 0;
  long carLabelAt = -1000000;
  std::vector<long> carSlot, carLoading;
  std::vector<std::future<Overlay::RestCover>> carLoads;
  std::future<std::vector<Overlay::RestCover>> carFirst;
  auto carIndex = [&](long line) { const long n = (long)carLib.size(); return (int)(((line % n) + n) % n); };
  auto carLoad = [](const std::string &id, const std::string &name) {
    Overlay::RestCover c;
    if (prefs::coverWhole(id, c.rgba, c.w, c.h) && c.w >= 16 && c.h >= 16) {
      /* at half size (four pixels into one): what turning uploads to the card while it turns is a quarter, and in a box it is enough. MEASURED
         with 600x900 ones: 120 late frames in 30 s while spinning, up to 45 ms */
      while (c.w >= 520) {
        const int w2 = c.w / 2, h2 = c.h / 2;
        std::vector<uint8_t> half((size_t)w2 * h2 * 4u);
        for (int y = 0; y < h2; y++)
          for (int x = 0; x < w2; x++)
            for (int q = 0; q < 4; q++) {
              const uint8_t *a = c.rgba.data() + ((size_t)(2 * y) * c.w + 2 * x) * 4u + q, *b = a + (size_t)c.w * 4u;
              half[((size_t)y * w2 + x) * 4u + q] = (uint8_t)((a[0] + a[4] + b[0] + b[4] + 2) / 4);
            }
        c.rgba.swap(half), c.w = w2, c.h = h2;
      }
      return c;
    }
    /* without a cover in Steam's cache: a tile of a colour of its own with its name, as the grid does (every place needs a picture) */
    c.w = 300, c.h = 450;
    c.rgba.assign((size_t)c.w * c.h * 4u, 255);
    uint32_t hsh = 2166136261u;
    for (char ch : name) hsh = (hsh ^ (uint8_t)ch) * 16777619u;
    const float base[3] = {0.20f + 0.25f * (float)(hsh & 255) / 255.0f, 0.22f + 0.20f * (float)((hsh >> 8) & 255) / 255.0f, 0.45f + 0.35f * (float)((hsh >> 16) & 255) / 255.0f};
    for (int y = 0; y < c.h; y++)
      for (int x = 0; x < c.w; x++) {
        uint8_t *p = c.rgba.data() + ((size_t)y * c.w + x) * 4u;
        const float k = 1.0f - 0.45f * (float)y / (float)c.h;
        for (int q = 0; q < 3; q++) p[q] = (uint8_t)std::lround(255.0f * base[q] * k);
      }
    TextLine t;
    t.text = name, t.px = 34.0f, t.bold = true, t.most = 4;
    std::vector<uint8_t> txt;
    int tw = 0, th = 0;
    if (textImage({t}, 260.0f, txt, &tw, &th))
      for (int y = 0; y < th && y < c.h; y++)
        for (int x = 0; x < tw && x < c.w; x++) {
          const uint8_t *s = txt.data() + ((size_t)y * tw + x) * 4u;
          uint8_t *p = c.rgba.data() + ((size_t)(y + (c.h - th) / 2) * c.w + (size_t)(x + (c.w - tw) / 2)) * 4u;
          for (int q = 0; q < 3; q++) p[q] = (uint8_t)std::min(255, s[q] + p[q] * (255 - s[3]) / 255);   /* premultiplied over the tile */
        }
    return c;
  };
  auto carLetter = [](const std::string &n) { return games::letterOf(n); };   /* the grid's letter, so that both say the same */
  auto padEngage = [&](bool on, const char *why) {
    if (!pads || padHere == on) return;
    if (on) {
      if (padguide::folded(guidePath)) st.padGuideCollapsed = true;
    } else {
      foldGuide();
    }
    padHere = on;
    st.pad = on, st.padHead = false;
    st.padConfirmEast = panelPreferences.read().mandoDerecha;
    if (on) ov.hud().padHome(), ov.touch(), padTouched = ov.lastTouch();
    ov.cursorHidden(on);   /* (Rodolfo: «en el segundo monitor seguia mostrando el cursor normal aparte del de gamepad») */
    pads->grab(on);
    std::printf("[mando] %s: %s\n", why, on ? "the panel has the controller" : "the controller goes back to the game");
    std::fflush(stdout);
  };
  if (fromPad) padEngage(true, "opened from the controller");
  /* (3.0.44) «Calibrar la cabeza» over the whole screen (head_calibration.h): a least squares fit per axis of where the head points,
     saved for this monitor and camera. It reads the head the tracker shares (headshare.h), never a camera. (3.0.56) One flow that
     centres first (Rodolfo: «debe autocentrarse primero, no en 2 pasos»):
     - the centre dot alone, and no cross until the tracker answers that its new neutral is complete (head-recentered). Before, the
       panel drew the point from the old neutral, or the head's place while the new one was gathered, and the white cross sat to one
       side while he looked at the middle. «noangles» from the tracker: the face is not seen well, and the panel says so;
     - the centre counts wherever the head rests, still, for a second: from then on the cross counts from it;
     - then ONE target at a time, in a fixed order, each only after the one before turned green. A target counts after the cross
       stays on it and still for 1.5 s (headcal::Hold: the ring fills, and empties if the cross leaves or wanders), and what is kept
       is the median of that window. Rodolfo: «se mueve de forma imprecisa por todos los puntos […] se ponen verde mal calibrados» */
  auto oneDecimal = [](double v) {   /* «1,2» or «1.2», as the language writes it */
    char b[32];
    std::snprintf(b, sizeof b, "%.1f", v);
    std::string t = b;
    for (char &ch : t)
      if (ch == '.') ch = idioma::decimal();
    return t;
  };
  struct HeadCalRun {
    int mode = 0;
    size_t step = 0;
    double stepAt = 0.0, greenAt = -1.0, recenterAt = -1.0, markedAt = -10.0, waitFrom = -1.0, openingSince = -1.0;
    double panel[2] = {0.0, 0.0};
    std::vector<headcal::Sample> samples;
    std::vector<const char *> sampleNames;
    std::vector<std::array<float, 2>> targets;
    std::vector<const char *> names;
    std::string key, model, camera;
    /* the recentre asked for, the tracker's answer, and the centre measured (raw centimetres) */
    std::string ticket, answer;
    headcal::TrackerWatch watch;   /* (3.1.2) the tracker the request went to */
    bool centred = false;
    double centre[2] = {0.0, 0.0};
    headcal::Hold hold;
    /* (3.0.56) per axis, whether the face model's axis came out turned over (learned from the first target on it, which counts
       either way) and whether that is known yet: the cross is drawn and judged turned back */
    double flip[2] = {1.0, 1.0};
    bool known[2] = {false, false};
    /* the judged point kept at each edge: [axis][0 negative side (left, top), 1 positive], and whether it is there */
    double edgeAt[2][2] = {{0.0, 0.0}, {0.0, 0.0}};
    bool edgeDone[2][2] = {{false, false}, {false, false}};
  } cal;
  auto calStart = [&](int mode) {
    cal = HeadCalRun{};
    cal.mode = 2;
    (void)mode;   /* «Centrar la postura» (1) is the first step of this flow now */
    cal.targets = {{0.5f, 0.5f}, {0.04f, 0.5f}, {0.96f, 0.5f}, {0.5f, 0.06f}, {0.5f, 0.94f},
                   {0.04f, 0.06f}, {0.96f, 0.06f}, {0.96f, 0.94f}, {0.04f, 0.94f}};
    cal.names = {"Centro", "Borde izquierdo", "Borde derecho", "Borde de arriba", "Borde de abajo",
                 "Esquina de arriba a la izquierda", "Esquina de arriba a la derecha", "Esquina de abajo a la derecha",
                 "Esquina de abajo a la izquierda"};
    cal.hold.anywhere = true, cal.hold.seconds = 1.0;
    prefs::headCalibrationTarget(&cal.key, &cal.model, &cal.camera);
    cal.stepAt = reloj();
    st.headCal = {};
    st.headCal.on = true;
    st.headPosePreview.valid = false;
    std::printf("[head] calibrating on %s (%s): centre first, then one target at a time\n", cal.key.c_str(), cal.camera.c_str());
    std::fflush(stdout);
  };
  /* (3.0.56) `spatialhub-panel --head-probe`: a guided test of which way the head goes, for Rodolfo's live analysis («que las
     instrucciones salgan en la pantalla»). Big text in the middle and a dot where to look, a countdown per phase: the centre, the
     top edge, the bottom one, the left, the right and the centre again. Ten times a second it logs the face model's raw yaw and
     pitch, its neutral, the point before and after the calibration's mapping and where the cross is drawn, to
     ~/.local/state/odysseyvk/headprobe.log and the journal. It only reads what the tracker shares (headshare.h): no camera, no
     recentre, no calibrating; the panel closes by itself at the end (or with B / Esc) */
  struct ProbePhase {
    const char *line;
    float x, y;
    double seconds;
    const char *tag;
  };
  static const ProbePhase kProbe[] = {{"Prepárate: sigue los puntos con la cabeza", 0.5f, 0.5f, 3.0, "ready"},
                                      {"Mira al centro", 0.5f, 0.5f, 4.0, "centre"},
                                      {"Mira al borde de arriba", 0.5f, 0.06f, 4.0, "top"},
                                      {"Mira al borde de abajo", 0.5f, 0.94f, 4.0, "bottom"},
                                      {"Mira al borde izquierdo", 0.04f, 0.5f, 4.0, "left"},
                                      {"Mira al borde derecho", 0.96f, 0.5f, 4.0, "right"},
                                      {"Mira al centro otra vez", 0.5f, 0.5f, 4.0, "centre-again"}};
  struct ProbeRun {
    size_t phase = 0;
    double phaseAt = 0.0, loggedAt = -10.0;
    FILE *log = nullptr;
    std::vector<double> yaw, pitch, rawX, rawY;
    double recordAskedAt = -1.0;   /* (3.1.2) */
  } probe;
  auto probeSay = [&](const char *fmt, auto... args) {
    char line[512];
    std::snprintf(line, sizeof line, fmt, args...);
    timespec ts{};
    clock_gettime(CLOCK_REALTIME, &ts);
    tm local{};
    localtime_r(&ts.tv_sec, &local);
    char stamp[32];
    std::snprintf(stamp, sizeof stamp, "%02d:%02d:%02d.%03ld", local.tm_hour, local.tm_min, local.tm_sec, ts.tv_nsec / 1000000);
    if (probe.log) std::fprintf(probe.log, "%s %s\n", stamp, line), std::fflush(probe.log);
    std::printf("[headprobe] %s %s\n", stamp, line);
    std::fflush(stdout);
  };
  auto probeSummary = [&]() {
    auto mid = [](std::vector<double> v) {
      if (v.empty()) return 0.0;
      std::nth_element(v.begin(), v.begin() + (long)v.size() / 2, v.end());
      return v[v.size() / 2];
    };
    probeSay("phase %s done: %zu samples · median yaw %+.1f pitch %+.1f · median point before the mapping %+.1f %+.1f cm (x right, y up)",
             kProbe[probe.phase].tag, probe.yaw.size(), mid(probe.yaw), mid(probe.pitch), mid(probe.rawX), mid(probe.rawY));
    probe.yaw.clear(), probe.pitch.clear(), probe.rawX.clear(), probe.rawY.clear();
  };
  auto calStop = [&](const char *why) {
    if (cal.mode == 3) {   /* the probe: its log closes, and so does the panel */
      if (probe.log) std::fclose(probe.log), probe.log = nullptr;
      headrecord::stop();   /* (3.1.2) */
      cal.mode = 0;
      st.headCal = {};
      if (why) std::printf("[headprobe] %s\n", why), std::fflush(stdout);
      g_cierraPanel = 1;
      return;
    }
    if (cal.mode) headcal::markCalibrating(false);
    cal.mode = 0;
    st.headCal = {};
    st.headPosePreview.valid = false;
    if (why) std::printf("[head] %s\n", why), std::fflush(stdout);
  };
  auto probeStart = [&]() {
    cal = HeadCalRun{};
    cal.mode = 3;
    probe = ProbeRun{};
    probe.phaseAt = reloj();
    probe.log = std::fopen(headcal::statePath("headprobe.log").c_str(), "we");
    st.headCal = {};
    st.headCal.on = true, st.headCal.big = true;
    st.headPosePreview.valid = false;
    probeSay("head probe: it only reads the shared head pose; phases of %.0f s with a dot where to look", 4.0);
    if (headProbeEyes)
      probeSay("head probe: the tracker also keeps the camera's frames and the eye strips (pictures of the face) in %s",
               headrecord::statePath("headrecord-eyes").c_str());
  };
  auto probeTick = [&]() {
    const double now = reloj();
    Hud::State::HeadCalibration &c = st.headCal;
    if (now - probe.phaseAt >= kProbe[probe.phase].seconds) {
      if (probe.phase > 0) probeSummary();
      probe.phase++, probe.phaseAt = now;
      if (probe.phase >= sizeof kProbe / sizeof kProbe[0]) {
        probeSay("head probe: done");
        calStop("done");
        return true;
      }
      probeSay("phase %s: «%s» (dot at %.2f %.2f of the screen)", kProbe[probe.phase].tag, kProbe[probe.phase].line, kProbe[probe.phase].x, kProbe[probe.phase].y);
    }
    const ProbePhase &ph = kProbe[probe.phase];
    /* (3.1.2) the tracker records every frame meanwhile, labelled with the phase (headrecord.h): why a pose had no angles, the
       landmarks, the pupils. Pictures only with --eyes: the camera's JPEG of both views and the eye strip of every frame, to replay
       the probe through another face model away from the camera */
    if (now - probe.recordAskedAt >= 0.5) probe.recordAskedAt = now, headrecord::ask(ph.tag, headProbeEyes);
    c.target[0] = ph.x, c.target[1] = ph.y;
    c.line = idioma::tr(ph.line);
    c.sub = idioma::trf("{} s", {std::to_string((int)std::ceil(ph.seconds - (now - probe.phaseAt)))});
    c.step = (int)probe.phase, c.steps = 0, c.hold = (float)std::min(1.0, (now - probe.phaseAt) / ph.seconds);
    headshare::Pose pose;
    headshare::Angles angles;
    const bool live = headshare::read(pose, 0.5) && pose.seen && pose.lookKind != 0 && pose.panelCm[0] > 1.0 && pose.panelCm[1] > 1.0;
    const bool haveAngles = headshare::readAngles(angles, 0.5);
    if (live) c.look[0] = (float)(0.5 + pose.look[0] / pose.panelCm[0]), c.look[1] = (float)(0.5 - pose.look[1] / pose.panelCm[1]);
    else c.look[0] = c.look[1] = -1.0f;
    if (now - probe.loggedAt >= 0.1) {
      probe.loggedAt = now;
      if (!live) {
        probeSay("phase %s: no head pose shared (camera closed or no face)", ph.tag);
      } else {
        probeSay("phase %s · %.1f s · yaw %+.1f pitch %+.1f valid %d · neutral %+.1f %+.1f (%s) · before mapping %+.1f %+.1f · shared %+.1f %+.1f cm · kind %d · cross %.3f %.3f",
                 ph.tag, now - probe.phaseAt, haveAngles ? angles.yaw : 0.0, haveAngles ? angles.pitch : 0.0, haveAngles && angles.valid ? 1 : 0,
                 haveAngles ? angles.neutralYaw : 0.0, haveAngles ? angles.neutralPitch : 0.0, haveAngles && angles.neutralReady ? "ready" : "gathering",
                 haveAngles ? angles.raw[0] : 0.0, haveAngles ? angles.raw[1] : 0.0, pose.look[0], pose.look[1], pose.lookKind, c.look[0], c.look[1]);
        if (probe.phase > 0 && haveAngles && angles.valid && now - probe.phaseAt >= 1.0) {   /* the first second: the eyes travel */
          probe.yaw.push_back(angles.yaw), probe.pitch.push_back(angles.pitch), probe.rawX.push_back(angles.raw[0]), probe.rawY.push_back(angles.raw[1]);
        }
      }
    }
    return true;
  };
  /* one tick: the pose, the step's state, and what to draw. True while it runs */
  auto calTick = [&]() {
    if (!cal.mode) return false;
    if (cal.mode == 3) return probeTick();
    const double now = reloj();
    Hud::State::HeadCalibration &c = st.headCal;
    c.steps = (int)cal.targets.size(), c.step = (int)std::min(cal.step + 1, cal.targets.size());
    if (c.result) return true;   /* the result is up: it waits for A or B */
    if (now - cal.markedAt >= 1.0) cal.markedAt = now, headcal::markCalibrating(true);
    /* the neutral asked for anew at once, in the same tick as «calibrating» (the trackers look at both together) */
    if (cal.recenterAt < 0.0) {
      cal.recenterAt = cal.waitFrom = now;
      cal.ticket = std::to_string((long)::getpid()) + "-" + std::to_string((long long)(now * 1000.0));
      headcal::askRecenter(cal.ticket);
      cal.watch.seed(headcal::cameraPid());
    } else if (!cal.centred && cal.watch.changed(headcal::cameraPid())) {
      /* (3.1.2) a new tracker (the viewer restarted after the request): the request is made again with a fresh ticket, and the wait
         starts over, with «Abriendo la cámara…» while that tracker opens its camera */
      cal.recenterAt = cal.waitFrom = now, cal.openingSince = -1.0, cal.answer.clear();
      cal.ticket = std::to_string((long)::getpid()) + "-" + std::to_string((long long)(now * 1000.0));
      headcal::askRecenter(cal.ticket);
      std::printf("[head] a new tracker (PID %ld) took over: the recentre is asked again\n", cal.watch.pid);
      std::fflush(stdout);
    }
    c.target[0] = cal.targets[cal.step][0], c.target[1] = cal.targets[cal.step][1];
    headshare::Pose pose;
    const bool live = headshare::read(pose, 0.5) && pose.seen && pose.lookKind != 0 && pose.panelCm[0] > 1.0 && pose.panelCm[1] > 1.0;
    if (!live) {
      c.look[0] = c.look[1] = -1.0f, c.hold = 0.0f, cal.hold.reset();
      /* (3.0.56) the tracker still opening its camera (a hung monitor camera kept it 25 s): said, and the wait for its answer starts
         only once the camera is ready */
      const std::string camera = headcal::cameraState();
      cal.waitFrom = now;
      if (camhang::hungNow()) {   /* (3.0.56) a lens monitor's camera that hung: no webcam takes its place */
        c.line = idioma::tr("La cámara del monitor no responde: apágalo y enciéndelo para recuperarla");
        c.sub = idioma::tr("B para salir");
        st.headPosePreview.valid = false;
        return true;
      }
      if (camera == "searching") {   /* (3.0.56) a lens monitor's camera, looked for until it comes */
        c.line = idioma::tr("Buscando la cámara del monitor…");
        c.sub = idioma::tr("B para salir");
        st.headPosePreview.valid = false;
        return true;
      }
      if (camera == "opening") {
        if (cal.openingSince < 0.0) cal.openingSince = now;
        c.line = idioma::tr("Abriendo la cámara…");
        c.sub = idioma::trf("{} s · B para salir", {std::to_string((int)(now - cal.openingSince))});
        st.headPosePreview.valid = false;
        return true;
      }
      const bool cameraFailed = camera == "failed";
      c.line = idioma::tr(headshare::read(pose, 0.5) ? "No se ve tu cara: ponte frente al monitor"
                          : cameraFailed             ? "La cámara no se pudo abrir: mira que esté conectada y que nada más la use"
                                                     : "La cámara no está abierta: abre un vídeo, un juego o el escritorio Full 3D");
      c.sub = idioma::tr("B para salir");
      st.headPosePreview.valid = false;
      return true;
    }
    cal.panel[0] = pose.panelCm[0], cal.panel[1] = pose.panelCm[1];
    /* until the tracker has its new neutral, the centre alone and no cross: what it shares still counts from the old one */
    if (!cal.centred) {
      std::string state;
      const bool answered = headcal::recenteredTicket(&state) == cal.ticket;
      if (answered && state != cal.answer) {
        cal.answer = state;
        std::printf("[head] the tracker answered the recentre after %.1f s: %s\n", now - cal.recenterAt, state.c_str());
        std::fflush(stdout);
      }
      if (!answered || state != "ok") {
        c.look[0] = c.look[1] = -1.0f, c.hold = 0.0f, cal.hold.reset();
        c.line = idioma::tr("Mira al punto del centro");
        /* no answer: a tracker started before an update runs the old program (its /proc/PID/exe is «… (deleted)»), which does not
           know the answer; said at once, not after waiting */
        char exe[4096] = "";
        const ssize_t n = ::readlink(("/proc/" + std::to_string(pose.pid) + "/exe").c_str(), exe, sizeof exe - 1);
        const bool replaced = !answered && n > 0 && std::string(exe, (size_t)n).find(" (deleted)") != std::string::npos;
        const bool old = replaced || (!answered && now - cal.waitFrom > 8.0);
        c.sub = idioma::tr(answered   ? "No veo bien tu cara: mira de frente a la pantalla, con luz en la cara"
                           : replaced ? "La sesión 3D sigue con la versión anterior: ciérrala y vuelve a abrirla, o reinicia el servicio de SpatialHub"
                           : old      ? "El seguimiento no responde: cierra y vuelve a abrir el vídeo, el juego o la sesión 3D"
                                      : "tomando la referencia…");
        if (old && cal.answer != "none") cal.answer = "none", std::printf("[head] the tracker did not answer the recentre%s\n", replaced ? ": it runs a program replaced by an update" : " (a session older than this panel?)"), std::fflush(stdout);
        st.headPosePreview.valid = false;
        return true;
      }
    }
    /* after the centre, everything counts from it: the cross sits on the middle while the head points where it did then */
    const double rel[2] = {cal.flip[0] * (pose.look[0] - cal.centre[0]), cal.flip[1] * (pose.look[1] - cal.centre[1])};
    const float fx = (float)(0.5 + rel[0] / pose.panelCm[0]), fy = (float)(0.5 - rel[1] / pose.panelCm[1]);
    c.look[0] = fx, c.look[1] = fy;
    /* the face turned as the head: from where it is to where it points */
    st.headPosePreview.valid = true;
    st.headPosePreview.yaw = (float)(std::atan2(pose.look[0] - pose.cm[0], std::max(20.0, pose.cm[2])) * 57.2958);
    st.headPosePreview.pitch = (float)(std::atan2(pose.cm[1] - pose.look[1], std::max(20.0, pose.cm[2])) * 57.2958);
    st.headPosePreview.roll = 0.0f;
    const bool centre = cal.step == 0;
    {   /* (3.0.56) once a second, where the head points from the centre (as drawn, after any turned-over axis), to compare with
           where the user says they looked */
      static double loggedAt = -10.0;
      if (now - loggedAt >= 1.0) {
        loggedAt = now;
        std::printf("[head] %s: the head points %+.1f %+.1f cm from the centre (x right, y up)\n", cal.names[cal.step], rel[0], rel[1]);
        std::fflush(stdout);
      }
    }
    if (c.green) {   /* the pulse, then the next target or the result */
      c.greenFor = (float)(now - cal.greenAt);
      if (now - cal.greenAt < 0.6) return true;
      c.green = false, c.hold = 0.0f, c.greenFor = 0.0f;
      cal.step++, cal.stepAt = now;
      cal.hold = headcal::Hold{};
      if (cal.step < cal.targets.size()) return true;
      cal.step = cal.targets.size() - 1;
      std::vector<double> residuals;
      const headcal::Mapping m = headcal::fit(cal.samples, &residuals);
      headcal::markCalibrating(false);
      c.result = true;
      c.lines.clear();
      /* the Full 3D desktop's own centre, now: the result is read in the middle of the screen. Asked for with the centre dot, it
         was gathered a second later, while the user already looked at the left edge (13:52:50, yaw -23.4: «x pinned to one side») */
      {
        std::string notice;
        bool close = false;
        prefs::aplicar("full3d_recenter", 0, 0.0f, true, juegos, &notice, &close);
      }
      for (size_t k = 0; k < residuals.size() && k < cal.sampleNames.size(); k++)
        c.lines.push_back(std::string(idioma::tr(cal.sampleNames[k])) + ": " + idioma::trf("{} cm", {oneDecimal(residuals[k])}));
      static const char *const kGrade[] = {"Muy buena", "Buena", "Regular", "Mala"};
      if (m.valid && headcal::save(cal.key, cal.camera, m)) {
        c.line = idioma::trf("Calibración {} · error {} cm", {idioma::tr(kGrade[headcal::grade(m, cal.panel[0])]), oneDecimal(m.rms)});
        std::printf("[head] calibrated %s %s: centre %+.1f %+.1f cm · x gains %.2f / %.2f · y gains %.2f / %.2f · height per x %.3f / %.3f · error %.2f cm\n",
                    cal.key.c_str(), cal.camera.c_str(), m.centre[0], m.centre[1], m.gainX[0], m.gainX[1], m.gainY[0], m.gainY[1], m.slopeY[0], m.slopeY[1], m.rms);
      } else {
        c.line = idioma::tr("No se pudo calibrar: la cabeza no siguió a los puntos");
        std::printf("[head] calibration failed: no usable fit\n");
      }
      std::fflush(stdout);
      c.sub = idioma::tr("A para repetir · B para cerrar");
      return true;
    }
    /* a moment for the eyes to find the new target before it is judged */
    if (now - cal.stepAt < (centre ? 0.0 : 0.5)) {
      c.hold = 0.0f;
    } else {
      const double w = pose.panelCm[0];
      const double judged[2] = {rel[0] / w, -rel[1] / w};
      const double target[2] = {c.target[0] - 0.5, (c.target[1] - 0.5) * pose.panelCm[1] / w};
      for (int a = 0; a < 2; a++) {
        cal.hold.sign[a] = cal.known[a] ? 1 : 0;
        /* the moves count from the centre for the first edge of an axis, from the opposite edge for the second, and from the
           middle of both for the corners */
        const bool positive = target[a] > 0.0;
        const bool cornerish = std::fabs(target[1 - a]) > 0.05;
        cal.hold.from[a] = cal.edgeDone[a][0] && cal.edgeDone[a][1] ? 0.5 * (cal.edgeAt[a][0] + cal.edgeAt[a][1])
                           : !cornerish && cal.edgeDone[a][positive ? 0 : 1] ? cal.edgeAt[a][positive ? 0 : 1]
                                                                            : 0.0;
      }
      c.hold = (float)cal.hold.step(now, judged, pose.look, target);
    }
    c.line = idioma::tr(centre ? "Mira al punto y quédate quieto" : "Mira al punto del borde y quédate quieto");
    c.sub = idioma::tr(cal.names[cal.step]);
    if (cal.hold.done()) {
      const double *mid = cal.hold.median();
      headcal::Sample smp;
      smp.target[0] = (c.target[0] - 0.5) * pose.panelCm[0], smp.target[1] = (0.5 - c.target[1]) * pose.panelCm[1];
      smp.measured[0] = mid[0], smp.measured[1] = mid[1];
      smp.axis[0] = centre || std::fabs(c.target[0] - 0.5f) > 0.1f, smp.axis[1] = centre || std::fabs(c.target[1] - 0.5f) > 0.1f;
      cal.samples.push_back(smp), cal.sampleNames.push_back(cal.names[cal.step]);
      c.green = true, cal.greenAt = now, c.greenFor = 0.0f, c.hold = 1.0f;
      std::printf("[head] %s: %+.1f %+.1f cm\n", cal.names[cal.step], mid[0], mid[1]);
      std::fflush(stdout);
      if (centre) cal.centred = true, cal.centre[0] = mid[0], cal.centre[1] = mid[1];   /* the targets and the cross count from here */
      /* an edge's point, for the moves of the targets after it */
      for (int a = 0; a < 2 && !centre; a++) {
        const double t = a == 0 ? c.target[0] - 0.5 : c.target[1] - 0.5, other = a == 0 ? c.target[1] - 0.5 : c.target[0] - 0.5;
        if (std::fabs(t) >= 0.1 && std::fabs(other) < 0.1) cal.edgeAt[a][t > 0 ? 1 : 0] = cal.hold.medianJudged()[a], cal.edgeDone[a][t > 0 ? 1 : 0] = true;
      }
      /* the first target on an axis: which way the point went there is that axis's way (screen's y down in `judged`) */
      for (int a = 0; a < 2 && !centre; a++) {
        const double t = a == 0 ? c.target[0] - 0.5 : c.target[1] - 0.5;
        if (cal.known[a] || std::fabs(t) < 0.1) continue;
        cal.known[a] = true;
        if (cal.hold.medianJudged()[a] * t < 0.0) {
          cal.flip[a] = -cal.flip[a], cal.edgeAt[a][0] = -cal.edgeAt[a][0], cal.edgeAt[a][1] = -cal.edgeAt[a][1];
          std::printf("[head] the %s axis came out turned over: the cross and the mapping turn it back\n", a == 0 ? "horizontal" : "vertical");
          std::fflush(stdout);
        }
      }
    }
    return true;
  };
  if (headProbe) probeStart();   /* (3.0.56) */
  std::deque<std::pair<std::string, std::string>> teclasGuion;
  std::string volcadoGuion;
  const double t0Guion = reloj();
  int idiomaDelAtlas = idioma::actual();
  /* (v1.72) the panel at rest: the covers, whole, are read on another thread a moment before they are needed */
  std::future<std::pair<std::vector<Overlay::RestCover>, Overlay::RestCover>> restJob;
  std::vector<std::string> restIds, restHidden;
  std::vector<Overlay::RestCover> restCovers;
  Overlay::RestCover restCaption;   /* (v1.81) inside a game: what is being played */
  bool restRead = false;
  double restWait = 0.0, restLooked = -10.0;
  float gamesAt = 0.0f;   /* (v1.77) where Juegos' list was on leaving it by a cover's button */
  /* (2.2) Efectos (5) and Fondos (6) open in the column on the left, with their preview in the rest of the screen: in the full-screen panel */
  auto columnPage = [&](int tab) { return st.marco && !st.windowLayout() && st.pestana == tab; };
  /* (2.2) where a page's way back goes when the tab that opened it is not known (or is in its own half): the tab that was open before it, if
     it is there; otherwise the first one in the tabs' order */
  int tabBeforeColumn = -1;
  auto hubTab = [&](int wanted) {
    auto usable = [&](int i) {
      if (i < 0 || (size_t)i >= st.pestanas.size() || i == 5 || i == 6) return false;
      if ((size_t)i < st.pestanaGris.size() && st.pestanaGris[(size_t)i]) return false;
      return i == 0 ? !st.sin3D : !st.pestanas[(size_t)i].empty();
    };
    if (usable(wanted)) return wanted;
    for (int i : panellayout::tabOrder(tabsOrder()))
      if (usable(i)) return i;
    return 3;   /* Ajustes, always there */
  };
  /* going to a tab that a button asks for: at the top, except Juegos, which comes back to where it was */
  auto openTab = [&](int p) {
    if (p == 1 && st.halves) return;   /* (v1.89) it is already in sight */
    st.pestana = p;
    st.chipPage = -1;   /* (3.1.2) not opened by its chip: the classic left column */
    st.corrida = p == 1 ? gamesAt : 0.0f;
    /* (v1.18) outside Efectos (the Back of those of a game opened from Juegos) there is no preview */
    if (p != 5 && st.vistaProfundidad) {   /* (v1.18) and the depth one */
      st.vistaProfundidad = false;
      std::string e2;
      ajuste::escribir(std::map<std::string, double>(), std::string(), {{"ver_profundidad", "0"}}, &e2);
    }
    if (p != 2) st.vistaReescalado = false;   /* (v1.18) the upscaling's belongs to its tab */
    if (p != 5 && !(p == 2 && st.vistaReescalado) && st.vistaEfectos) {
      st.vistaEfectos = false;
      if (quiereVelo && !st.fijado) {
        rellenar();   /* showPanel lays the panel out at once, and with the previous tab's rows it would cut `corrida` to their height */
        ov.showPanel(grande, true);
      }
    }
  };
  /* the head of whoever looks, while the covers are out and only with «Seguir la cabeza» on: it is measured by `spatialhub headstream` (OpenCV
     and the camera, which this light panel does not carry), which says it through a pipe and lets go of the camera as soon as it is told.
     With a session open the camera is the viewer's. On a screen without 3D, only if asked for, and with whichever camera there is (Rodolfo: «que en
     monitor no 3d si no sigan la cabeza, solo que se vean bien», and then: «ofrece el tint with head en shaderhub igual pero con una camara
     regular») */
  pid_t headPid = -1;
  int headFd = -1;
  std::string headLine;
  double headAt = -1.0;
  auto headStop = [&] {
    if (headPid > 0) {
      ::kill(headPid, SIGTERM);
      int how = 0;
      for (int k = 0; k < 40 && ::waitpid(headPid, &how, WNOHANG) == 0; k++) ::usleep(5000);
    }
    if (headFd >= 0) ::close(headFd);
    headPid = -1, headFd = -1, headAt = -1.0;
    headLine.clear();
  };
  auto headStart = [&] {
#ifdef _WIN32
    return;   /* (M8) `spatialhub headstream` (the tracker's pose for the probe) is not in the Windows program yet */
#else
    const std::string program = rutaProgramaPrincipal();
    int p[2];
    if (::pipe2(p, O_CLOEXEC | O_NONBLOCK) != 0) return;
    const bool fake = entornoOdyssey("ODYSSEYVK_CABEZA_FALSA") != nullptr;   /* (tests: without the camera) */
    headPid = ::fork();
    if (headPid == 0) {
      ::dup2(p[1], 1);
      const int null = ::open("/dev/null", O_RDWR);
      if (null >= 0) ::dup2(null, 0), ::dup2(null, 2);
      ::execlp(program.c_str(), program.c_str(), "headstream", fake ? "--fake" : st.sin3D ? "--webcam" : "--live", (char *)nullptr);
      ::_exit(127);
    }
    ::close(p[1]);
    if (headPid < 0) ::close(p[0]);
    else headFd = p[0];
#endif
  };
  /* Run the HDR test in its own process group while the panel shows the question. */
  pid_t hdrPid = -1;
  double hdrAsked = -1.0;
  auto hdrStop = [&] {   /* as Ctrl+C in its terminal: the viewer gives the monitor back, which takes it a moment; nobody waits for it here */
    if (hdrPid > 0 && hdrAsked < 0.0) ::kill(-hdrPid, SIGINT), hdrAsked = reloj();
  };
  auto hdrLeave = [&](const std::string &foot) {
    st.hdrTest = false;
    st.corrida = 0.0f, st.pie = foot;
    rellenar();
    if (quiereVelo && !st.fijado) ov.showPanel(grande, true);
  };
  auto hdrStart = [&]() -> bool {
    if (hdrPid > 0) return false;
#ifdef _WIN32
    return false;   /* (M8) `spatialhub screentest hdr` is not in the Windows program yet */
#else
    const std::string program = rutaProgramaPrincipal();
    const std::string outputArg = "output=" + prefs::conectorDePantalla(st.pantalla);
    const char *fake = entornoOdyssey("ODYSSEYVK_HDR_TEST_FALSA");   /* (tests: another program in its place) */
    hdrPid = ::fork();
    if (hdrPid == 0) {
      ::setpgid(0, 0);
      const int null = ::open("/dev/null", O_RDWR);
      if (null >= 0) ::dup2(null, 0);
      if (fake) ::execl("/bin/sh", "sh", "-c", fake, (char *)nullptr);
      else ::execlp(program.c_str(), program.c_str(), "screentest", "hdr", outputArg.c_str(), (char *)nullptr);
      ::_exit(127);
    }
    if (hdrPid > 0) ::setpgid(hdrPid, hdrPid);
    return hdrPid > 0;
#endif
  };
  /* (v1.16) the appearance: the interface comes out of the pill and becomes opaque (see below) */
  double t0Aparicion = reloj();
  tasktoggle::Watch taskWatch;   /* (3.1.2) */
  bool taskHidden = false, taskAsked = false;
  /* (3.1) A held on a tab or a tile (when, and what), and the one being carried with the D-pad (the pointer it moves, and where it began) */
  struct {
    double at = -1.0;
    Hud::PadTarget t;
  } padHold;
  struct {
    bool on = false;
    float x = 0.0f, y = 0.0f;
  } padCarry;
  /* what it lasts (0.16 s); ODYSSEYVK_APARICION_SEG stretches it, to see it half way in a test */
  const double durAparicion = entornoOdyssey("ODYSSEYVK_APARICION_SEG") ? std::max(0.01, std::atof(entornoOdyssey("ODYSSEYVK_APARICION_SEG"))) : 0.16;
  while (!g_cierraPanel && !ov.conexionCaida() && !ov.entradaCerrada()) {
    /* (v1.18) and while a grouped drop-down scrolls by itself, at ~60 frames per second */
    const int panelWait = aparA < 1.0f ? 5 : st.aparicion < 1.0f ? 8
        : (ov.hud().autodesplazando() || headFd >= 0 || headShared || padHere ? 16 : (guion.empty() ? 100 : 20));
    ov.waitAndDispatch(std::min(panelWait, ov.hud().videoPreviewWaitMillis()));
    Overlay::Golpe g;
    bool repintar = false;
    if (hdrPid > 0) {   /* (v1.82) the test ended by itself: its time, or it could not open */
      int how = 0;
      if (::waitpid(hdrPid, &how, WNOHANG) == hdrPid) {
        hdrPid = -1, hdrAsked = -1.0;
        const int code = WIFEXITED(how) ? WEXITSTATUS(how) : -1;
        std::printf("[ajustes] hdr test: ended by itself (%d)\n", code);
        std::fflush(stdout);
        if (st.hdrTest) {
          hdrLeave(code == 3 ? idioma::tr("enciende el HDR de la pantalla en el sistema y vuelve a probar")
                   : code == 0 ? idioma::tr("la prueba terminó sin respuesta")
                               : idioma::tr("la prueba no se pudo abrir: cierra el 3D y lo que use la cámara"));
          repintar = true;
        }
      } else if (hdrAsked >= 0.0 && reloj() - hdrAsked > 6.0) {
        ::kill(-hdrPid, SIGTERM), hdrAsked = reloj();
      }
    }
    hubPresence.moveTo(ov.askVisible() ? ov.connector() : std::string{});
    widthHere();   /* (v1.80) the compositor may have put it on another monitor */
    bool wakeHidden = false;   /* (3.1.2) the shortcut with the hub hidden: it comes back */
    if (g_wakePanel && taskHidden) g_wakePanel = 0, wakeHidden = true;
    if (g_wakePanel) {
      g_wakePanel = 0;
      /* with the covers out it brings the settings back; with them in sight it puts them away (Rodolfo: «que un segundo ctrl shift space esconda
         el hub») */
      if (ov.restShown()) ov.restWake();
      else g_cierraPanel = 1;
      std::printf("[ajustes] %s by the shortcut\n", g_cierraPanel ? "closed" : "brought to the front"), std::fflush(stdout);
    }
    /* (3.1.2) the task bar entry hides and shows the hub (task_toggle.h): its entry minimised or back, as KDE's window protocol lists it, or
       the launcher started again. Hidden, the process stays with everything as it was (page, scroll, window), and nothing is drawn */
    {
      std::string ownUuid;
      bool listed = false, minimized = false, active = false;
      if (wmPanel.available()) {
        wmPanel.waitAndDispatch(0);
        for (const WindowInfo &w : wmPanel.windows())
          if (w.pid == (uint32_t)::getpid() && hubidentity::isAppId(w.appId)) {
            listed = true, minimized = w.minimized(), active = w.active(), ownUuid = w.uuid;
            break;
          }
      }
      tasktoggle::Do todo = tasktoggle::step(taskWatch, listed, minimized, taskHidden);
      const bool fromLauncher = g_taskToggle != 0;
      if (fromLauncher) g_taskToggle = 0, todo = tasktoggle::relaunch(taskHidden);
      if (wakeHidden) todo = tasktoggle::Do::Show;
      if (todo == tasktoggle::Do::Hide) {
        /* our own fade, the compositor's alpha (KWin's minimise animation is not for a layer surface) */
        const double t0 = reloj(), fadeFor = 0.14;
        if (ov.puedeAparecerSola())
          for (double t = 0.0; t < fadeFor; t = reloj() - t0) {
            if (!ov.aparicion(tasktoggle::fade(t, fadeFor))) break;
            ov.waitAndDispatch(8);
          }
        if (pads && pads->grabbed()) pads->grab(false);   /* the controller back to what is under it */
        efectos::soltarVista();
        prefs::saverPreview(false);
        prefs::neuralPreviewLine(false, 0.5f);
        ov.tomarTeclado(false);
        ov.hideAsk();
        hubPresence.moveTo({});
#ifdef HAVE_WAYLAND_WM
        kdecorners::release();
#endif
        if (!ownUuid.empty() && !minimized) wmPanel.setState(ownUuid, WindowInfo::Minimized, true);   /* the task bar says it too */
        taskHidden = true;
        if (FILE *hf = std::fopen(ajuste::panelHiddenPath().c_str(), "we")) std::fprintf(hf, "%ld\n", (long)::getpid()), std::fclose(hf);
        std::printf("[ajustes] hidden by the %s\n", fromLauncher ? "launcher" : "task bar entry"), std::fflush(stdout);
      } else if (todo == tasktoggle::Do::Show) {
        taskHidden = false;
        ::unlink(ajuste::panelHiddenPath().c_str());
#ifdef HAVE_WAYLAND_WM
        if (juegoUuid.empty()) {
          std::string e;
          kdecorners::hold(&e);
        }
#endif
        ov.showPanel(grande, quiereVelo && !st.fijado && !ov.hud().enColumna());
        if (!ownUuid.empty() && minimized) wmPanel.setState(ownUuid, WindowInfo::Minimized, false);
        t0Aparicion = reloj();
        if (ov.puedeAparecerSola()) aparA = 0.0f, ov.aparicion(0.0f);
        else st.aparicion = 0.0f;
        rellenar();
        repintar = true;
        std::printf("[ajustes] shown again by the %s\n", fromLauncher ? "launcher" : wakeHidden ? "shortcut" : "task bar entry"), std::fflush(stdout);
      } else if (!taskHidden && listed && !active && !taskAsked && juegoUuid.empty() && aparA >= 1.0f) {
        /* once shown on the desktop (and after each show), its entry is made the active window, so a click on the task minimises it (an
           inactive task is only activated by a click). Once: if the user then activates another window, the first click on the task
           activates it again and the second hides the hub */
        taskAsked = true;
        wmPanel.setState(ownUuid, WindowInfo::Active, true);
      }
      if (todo == tasktoggle::Do::Show) taskAsked = false;   /* asked again once it has appeared and is unminimised */
    }
    if (taskHidden) {
      if (wmPanel.available()) wmPanel.waitAndDispatch(100);
      else ::usleep(100000);
      continue;
    }
    /* (v1.72) attract.h. Not with something half done, nor with a preview, in which the image underneath is being looked at */
    {
      const double now = reloj();
      if (now - restLooked >= 2.0) {
        restLooked = now;
        const prefs::Valores &v = panelPreferences.read();
        restWait = v.animaciones && !entornoOdyssey("ODYSSEYVK_SIN_ANIMACIONES") ? attract::waitFor((double)v.caratulasReposo, true) : 0.0;   /* (v1.89) with the mouse on Juegos' half, its time */
        if (const char *e = entornoOdyssey("ODYSSEYVK_REPOSO_SEG")) restWait = std::atof(e);   /* (tests) */
      }
      const bool gamesPage = st.pestana == 1 || ov.hud().overGames();   /* (3.1) the covers only come over Juegos */
      const bool free = gamesPage && st.marco && st.aparicion >= 1.0f && aparA >= 1.0f && !ov.hud().enColumna() && !st.fijado && st.desplegado < 0 && st.teselaMenu < 0 && st.chipMenu < 0 && !st.makoOffer.on && !st.picker.on &&
                        !st.menuIdioma && st.arrastrando < 0 && st.moviendoFila < 0 && !prefs::editandoTexto() && prefs::capturando().empty() &&
                        !prefs::descargaEnMarcha() && cerrarEn < 0.0 && volcado.empty();
      const double quiet = now - ov.lastTouch();
      /* (1.98) and with the controller in Juegos on the 3D monitor (Rodolfo: «en el modo 3d del mando aprovecha la cara para inclinar las
         portadas si no usas raton, si usas no me hagas caso»): the cover with the focus turns towards the face */
      /* (2.0) a viewer (a 3D session, Full 3D mode) has the camera: the head comes from what it shares, and headstream, which could not
         open it, is not started (Rodolfo: «si estoy en modo 3d y entro al hub, la vista previa de juegos en espera pierde la cámara, ¿no
         puedes compartir la cámara entre todos tus servicios?», «recuerda que somos un runtime») */
      headshare::Pose shared;
      const bool restShown = ov.restShown();
      const bool padMayTrack = padHere && st.pad && !st.sin3D && st.pestana == 1;
      const bool headIsActive = headPid > 0 || headAt >= 0.0;
      /* (2.7.13) not the panel's own headstream, which now writes the headshare too: that one is read through its pipe */
      const bool viewerHead = (restShown || padMayTrack || headIsActive) && headshare::read(shared) && shared.pid != (int)headPid;
      /* (2.0) a session or Full 3D mode that starts while the covers are out wants the camera: headstream gives it back at once, the
         viewer takes it (it asks again every second when it finds it busy, trackfeed.cpp) and the covers then read what it shares.
         The session is looked at again every second: what was read when the panel opened says nothing of one started since. Rodolfo:
         «revisa que entre videos, 3d mode y las caratulas del panel se compartan la info de la camara» */
      if (now - sessionLooked >= 1.0) {
        sessionLooked = now;
        const auto h = ajuste::leerEstadoHub();
        const auto s = h.find("sesion");
        viewerComing = s != h.end() && !s->second.empty() && s->second != "ninguna";
      }
      const bool headForPad = padMayTrack && (!haySesion || viewerHead);
      const bool headWanted = restShown || headForPad;
      const bool wantHead = headWanted && (st.sin3D ? panelPreferences.read().caratulasCamara : panelPreferences.read().rastreo);
      if (wantHead && !viewerHead && headPid < 0 && headAt < 0.0 && !haySesion && !viewerComing) headAt = now, headStart();
      if ((!headWanted || viewerHead || viewerComing) && (headPid > 0 || headAt >= 0.0)) {
        headStop();
        if (!viewerHead) st.padHead = false;
      }
      headShared = wantHead && viewerHead;
      if (headShared) {
        ov.restHead(shared.seen, shared.cm[0], shared.cm[1], shared.cm[2]);
        padSeen = shared.seen, padCm[0] = shared.cm[0], padCm[1] = shared.cm[1], padCm[2] = shared.cm[2], padSample = true;
      }
      if (headFd >= 0) {
        char buf[512];
        for (ssize_t got; (got = ::read(headFd, buf, sizeof buf)) > 0;) headLine.append(buf, (size_t)got);
        for (size_t nl; (nl = headLine.find('\n')) != std::string::npos; headLine.erase(0, nl + 1)) {
          double x = 0.0, y = 0.0, z = 60.0;
          int seen = 0;
          if (std::sscanf(headLine.c_str(), "%d %lf %lf %lf", &seen, &x, &y, &z) == 4) {
            ov.restHead(seen != 0, x, y, z);
            padSeen = seen != 0, padCm[0] = x, padCm[1] = y, padCm[2] = z, padSample = true;
          }
        }
        if (headLine.size() > 4096) headLine.clear();
      }
      /* (1.98) the cover with the focus follows the face once per turn, with the time really gone by, and is only repainted when it has
         moved: applying each line as it came (none in one turn, two in the next) made it go in jerks (Rodolfo: «aun tiembla la caratula») */
      if (headForPad && padSample) {
        padFace.follow(padSeen, padCm[0], padCm[1], padCm[2], padFaceAt >= 0.0 ? std::min(0.1, now - padFaceAt) : 0.0);
        padFaceAt = now;
        const float hx = (float)padFace.x, hy = (float)padFace.y;
        if (padSeen != st.padHead || std::fabs(hx - st.padHeadX) > 0.004f || std::fabs(hy - st.padHeadY) > 0.004f) {
          st.padHead = padSeen, st.padHeadX = hx, st.padHeadY = hy;
          ov.dirty();   /* painted at the screen's pace, the cover gliding to it (not now, out of step with it: it shook) */
        }
      } else if (!headForPad) {
        padFaceAt = -1.0;
      }
      if (free && restWait > 0.0 && !ov.restShown() && !padHere) {   /* (1.98) with the controller, the carousel is Y's (Rodolfo: «que aqui entonces no haya espera de carrusel») */
        if (!restRead && !restJob.valid() && quiet >= std::max(0.0, restWait - 3.0)) {
          restIds.clear();
          restHidden = panelPreferences.read().juegosOcultos;
          /* (v1.81) inside a game, its own alone and its name */
          const bool playing = !juegoUuid.empty() || !juegoActual.empty();
          std::string name;
          if (playing) {
            if (!juegoActual.empty()) restIds.push_back(juegoActual);
            for (const prefs::Juego &j : juegos)
              if (j.id == juegoActual) name = j.nombre;
            WindowInfo at{};
            if (name.empty() && !juegoUuid.empty() && wmPanel.find(juegoUuid, at)) name = at.title;
          }
          for (const prefs::Juego &j : juegos)
            if (!playing && (int)restIds.size() < attract::kMost && std::find(restHidden.begin(), restHidden.end(), j.id) == restHidden.end()) restIds.push_back(j.id);
          const std::vector<std::string> idsNow = restIds;
          int cw = 0, ch = 0;
          ov.canvas(&cw, &ch);
          const std::string heading = idioma::tr("Jugando ahora");
          restJob = std::async(std::launch::async, [idsNow, playing, name, heading, cw, ch] {
            std::vector<Overlay::RestCover> out;
            Overlay::RestCover caption;
            for (const std::string &id : idsNow) {
              Overlay::RestCover c;
              prefs::coverWhole(id, c.rgba, c.w, c.h);
              out.push_back(std::move(c));
            }
            if (playing && ch > 0) {
              float glow[3] = {0.28f, 0.46f, 1.0f};
              if (!out.empty() && !out[0].rgba.empty()) attract::coverGlow(out[0].rgba.data(), out[0].w, out[0].h, glow);
              TextLine top, title;
              top.text = heading, top.px = 0.026f * (float)ch, top.after = 0.012f * (float)ch;
              for (int k = 0; k < 3; k++) top.color[k] = 0.35f + 0.65f * glow[k];
              title.text = name, title.px = 0.060f * (float)ch, title.bold = true, title.most = 4;
              textImage({top, title}, (float)attract::playingTextRoom(cw, ch), caption.rgba, &caption.w, &caption.h);
            }
            return std::make_pair(std::move(out), std::move(caption));
          });
        }
        if (restJob.valid() && restJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) std::tie(restCovers, restCaption) = restJob.get(), restRead = true;
        if (restRead && panelPreferences.read().juegosOcultos != restHidden) restRead = false;   /* (v1.74) one has been hidden, or is back */
        if (restRead && quiet >= restWait) {
          std::vector<Overlay::RestCover> put;
          for (size_t k = 0; k < restCovers.size(); k++) {
            Overlay::RestCover c = restCovers[k];
            if (c.rgba.empty()) continue;
            const std::vector<std::string> &shown = st.halves ? st.gamesIds : ids;
            if (st.pestana == 1 || st.halves)
              for (size_t i = 0; i < shown.size(); i++)
                if (shown[i] == "juego:" + restIds[k] && !c.inGrid) c.inGrid = ov.hud().coverBox((int)i, &c.x, &c.y, &c.gw, &c.gh);
            put.push_back(std::move(c));
          }
          std::string e;
          const bool playing = restCaption.w > 0;
          const bool ok = playing ? ov.restShow(put, &e, &restCaption) : (int)put.size() >= attract::kLeast && ov.restShow(put, &e);
          std::printf("[rest] %s: %zu covers, %.0f s without touching the panel%s%s\n", !ok ? "nothing to put" : playing ? "what is being played" : "the covers come to the front", put.size(), quiet,
                      e.empty() ? "" : ": ", e.c_str());
          std::fflush(stdout);
          if (!ok) restWait = 0.0, restLooked = now + 3600.0;   /* it is not tried over and over */
        }
      } else if (!free && ov.restShown()) {
        ov.restWake();
      }
    }
    /* (v1.18) the mouse over a scroll button of the grouped drop-down: it scrolls by itself, by the time that has passed */
    {
      static double tAuto = -1.0;
      if (ov.hud().autodesplazando()) {
        const double ahora = reloj();
        if (tAuto > 0.0 && ov.hud().autodesplazar((float)(ahora - tAuto))) repintar = true;
        tAuto = ahora;
      } else {
        tAuto = -1.0;
      }
    }
    if (aparA < 1.0f) {
      /* (v1.18) the same curve, but without repainting: the compositor is only told where it goes and how much is seen. The
         clock does not run until the compositor has the canvas (the first one is painted as soon as it confirms the layer) */
      if (!ov.lienzoPuesto()) t0Aparicion = reloj();
      const double t = std::min(1.0, (reloj() - t0Aparicion) / durAparicion);
      aparA = (float)(1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t));
      if (!ov.aparicion(aparA)) aparA = 1.0f;
      if (aparA >= 1.0f) st.apareceSola = false;   /* from here on, another tab's content makes its entrance */
    }
    if (st.aparicion < 1.0f) {
      /* (v1.16) in 0.16 s and coming out fast (1 - (1 - t)^3): it is seen almost whole right away */
      const double t = std::min(1.0, (reloj() - t0Aparicion) / durAparicion);
      st.aparicion = (float)(1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t));
      repintar = true;
    }
    while (!guion.empty() && reloj() - t0Guion >= guion.front().t) {
      const PasoGuion p = guion.front();
      guion.erase(guion.begin());
      std::printf("[ajustes] guion: %s %s\n", p.accion.c_str(), p.arg.c_str());
      std::fflush(stdout);
      if (p.accion == "reposo") {   /* (v1.72) what is seen at rest, to a PNG; without a path, it is woken */
        std::string e;
        if (p.arg.empty() || p.arg == "-") ov.restWake();
        else std::printf("[ajustes] guion: reposo a %s: %s\n", p.arg.c_str(), ov.restPng(p.arg, &e) ? "hecho" : e.c_str());
        std::fflush(stdout);
      }
      if (p.accion == "golpe") {
        const size_t sp = p.arg.find(' ');
        const std::string id = p.arg.substr(0, sp);
        Overlay::Golpe gg;
        gg.tipo = (int)Hud::HitPanelItem;
        gg.sub = sp == std::string::npos ? 0 : std::atoi(p.arg.c_str() + sp + 1);
        for (size_t k = 0; k < ids.size(); k++)
          if (ids[k] == id || ids[k].rfind(id + '\x1f', 0) == 0) gg.item = (int)k;   /* (v1.16) a drop-down, by its head */
        for (size_t k = 0; k < st.gamesIds.size() && gg.item < 0; k++)
          if (st.gamesIds[k] == id) gg.item = Hud::kGamesRow + (int)k;   /* (v1.89) in Juegos' half */
        const bool makoButton = id == "mako:install" || id == "mako:skip" || id == "full3d:hint";   /* (1.98) the MAKO FG offer's buttons; (2.2) the Full 3D hint */
        if (makoButton) gg.tipo = (int)(id == "full3d:hint" ? Hud::HitFull3dHint : id == "mako:install" ? Hud::HitMakoInstall : Hud::HitMakoSkip);
        if (gg.item < 0 && !makoButton) std::printf("[ajustes] guion: there is no row «%s»\n", id.c_str());
        else golpesGuion.push_back(gg);
      } else if (p.accion == "ventana") {   /* (3.1) the title bar's pill: `ventana 1` the window, `ventana 0` the full card */
        Overlay::Golpe gg;
        gg.tipo = (int)Hud::HitPanelWindowMode, gg.sub = std::atoi(p.arg.c_str()) ? 0 : 1;
        golpesGuion.push_back(gg);
      } else if (p.accion == "pestana") {
        Overlay::Golpe gg;
        gg.tipo = (int)Hud::HitPanelPestana, gg.sub = std::atoi(p.arg.c_str());
        golpesGuion.push_back(gg);
      } else if (p.accion == "clic") {   /* (v1.16) a click at x y of the canvas, like the mouse's (it goes through the layer) */
        float cx = 0.0f, cy = 0.0f;
        if (std::sscanf(p.arg.c_str(), "%f %f", &cx, &cy) == 2) ov.clicPrueba(cx, cy);
      } else if (p.accion == "corre") {   /* (v1.16) the list scrolled N points, as with the wheel */
        st.corrida = (float)std::atof(p.arg.c_str());
        repintar = true;
      } else if (p.accion == "aprieta" || p.accion == "mueve" || p.accion == "suelta") {   /* (v1.16) dragging, by hand */
        float cx = 0.0f, cy = 0.0f;
        std::sscanf(p.arg.c_str(), "%f %f", &cx, &cy);
        ov.ratonPrueba(p.accion == "aprieta" ? 1 : (p.accion == "mueve" ? 0 : -1), cx, cy);
      } else if (p.accion == "tesela") {   /* (v1.16) a small tile: its number (0..5) */
        Overlay::Golpe gg;
        gg.tipo = (int)Hud::HitPanelTesela, gg.sub = std::atoi(p.arg.c_str());
        golpesGuion.push_back(gg);
      } else if (p.accion == "escribe") {
        teclasGuion.push_back({"", p.arg});
      } else if (p.accion == "tecla") {
        teclasGuion.push_back({p.arg, ""});
      } else if (p.accion == "volcado") {
        volcadoGuion = p.arg;
        repintar = true;
      } else if (p.accion == "fin") {
        g_cierraPanel = 1;
      }
    }
    /* (3.0.42) over the Full 3D desktop the panel's own surfaces stay out of its capture, as the wheel's: the viewer would show a copy
       of them, a moment late and with relief, under the real ones */
    if (!panelUncaptured && reloj() - panelOpenedAt > 0.3 && reloj() - uncaptureTried > 0.7) {
      uncaptureTried = reloj();
      const auto hub = ajuste::leerEstadoHub();
      const auto ses = hub.find("sesion");
      /* (3.0.48) asked three times, until its window is surely there (KWin makes it after the first frame) */
      static int asks = 0;
      if (ses != hub.end() && ses->second == "full3d") WindowMonitor::excludeOwnFromCapture(true), panelUncaptured = ++asks >= 3;
      else panelUncaptured = true;   /* not Full 3D: nothing to do (and screenshots of the hub keep working) */
    }
    /* (1.98) the controller: what it does goes in as the golpes a click would give */
    if (allowController && reloj() - padLooked >= 2.0) {
      padLooked = reloj();
      const prefs::Valores &settings = panelPreferences.read();
      if (settings.mando) {
        configureReader(settings);
        gamepadProfiles = padprofiles::load();
      } else if (pads) {
        padEngage(false, "the controller mode was turned off");
        if (padPointerDown) ov.ratonPrueba(-1, st.padPointerX, st.padPointerY);
        padPointerDown = padPointer = padGiveIdle = st.padPointer = false;
        pads.reset();
        st.gamepadSnapshot = {};
        st.gamepadTesting = waitForTestRelease = false;
        testBackAt = -1.0;
        guideTap = {};
        rellenar();
        repintar = true;
      }
    }
    if (pads) {
      std::vector<pad::Event> evs;
      const double now = reloj();
      const bool gamepadPage = st.pestana == panellayout::kGamepadTab;
      pads->setBindings(gamepadPage ? pad::Bindings() : gamepadProfiles[padView]);
      if (st.padGuideBindings.input != pads->bindings().input) {
        st.padGuideBindings = pads->bindings();
        repintar = true;
      }
      pads->poll(now, evs);
      /* (3.0.42) the hub opened on the desktop (a click, a shortcut, the tray): the first press of a controller button gives it the
         controller, with its ring. Before, only the Guide button over a game or a 3D session, or opening it from the controller, did,
         and on the desktop the controller kept driving the desktop's mouse (Rodolfo: «launching the hub at desktop does not take
         gamepad movements, I need to move it on desktop first»). Over a game the controller stays the game's until Guide */
      if (!padHere && !padGiveIdle && juegoUuid.empty() && !(haySesion && !st.sin3D) && st.pestana != panellayout::kGamepadTab)
        for (const pad::Event &e : evs)
          if (e.kind == pad::Event::Press && e.button != pad::Guide) {
            padEngage(true, "controller input on the desktop");
            repintar = true;
            break;
          }
      const bool testing = st.gamepadTesting || waitForTestRelease;
      if (gamepadPage) {
        const pad::Snapshot sample = pads->snapshot();
        if (!(sample == st.gamepadSnapshot)) {
          const bool deviceChanged = st.gamepadSnapshot.name != sample.name || st.gamepadSnapshot.rumble != sample.rumble ||
              st.gamepadSnapshot.grabbed != sample.grabbed;
          st.gamepadSnapshot = sample;
          if (deviceChanged) rellenar();
          repintar = true;
        }
        if (st.gamepadTesting) {
          if (!sample.pressure[pad::B]) testBackAt = -1.0;
          else if (testBackAt < 0.0) testBackAt = now;
          if (!sample.grabbed || (testBackAt >= 0.0 && now - testBackAt >= 0.75)) {
            st.gamepadTesting = false;
            waitForTestRelease = true;
            testBackAt = -1.0;
            rellenar();
            repintar = true;
          }
        }
      }
      if (testing) {
        evs.clear();
        if (waitForTestRelease && pads->idle()) {
          if (!padHere) pads->grab(false);
          waitForTestRelease = false;
        }
      }
      /* the controller is in use: its tab appears from now on, and stays even if the mouse takes over again */
      if (padHere && (st.pad || st.padPointer) && !st.padTabShown) {
        st.padTabShown = true;
        rellenar();
        repintar = true;
      }
      /* the mouse or the keyboard were used: the ring (and the stick's pointer) step aside until the controller is touched again */
      if (padHere && (st.pad || st.padPointer) && ov.lastTouch() > padTouched + 0.001) {
        foldGuide();
        st.pad = st.padPointer = false, st.padHead = false, padPointer = false, repintar = true, ov.cursorHidden(false);
      }
      if (padGiveIdle && pads->idle()) padGiveIdle = false, padEngage(false, "a game starts");
      /* (3.1) the controller takes over a panel in its window: the full card, coming in as on opening; with the mouse back it stays the
         full card for this opening (panel_window.h says why), the pill back in sight to choose the window again */
      if (padHold.at >= 0.0 && reloj() - padHold.at >= 0.45) {   /* (3.1) A held long enough: picked up */
        const Hud::PadTarget &t = padHold.t;
        padHold.at = -1.0;
        padCarry.on = true;
        padCarry.x = t.x + 0.5f * t.w, padCarry.y = t.y + 0.5f * t.h;
        ov.ratonPrueba(1, padCarry.x, padCarry.y);
        ov.hud().carryStep(0, 0, &padCarry.x, &padCarry.y);   /* a nudge past the drag's threshold, staying where it is */
        ov.ratonPrueba(0, padCarry.x, padCarry.y);
        std::printf("[mando] A held: picked up to carry with the D-pad\n");
        std::fflush(stdout);
        repintar = true;
      }
      winMode = panelwindow::withController(winMode, padHere && (st.pad || st.padPointer));
      if (panelwindow::inWindow(winMode) != st.marcoVentana) {
        st.marcoVentana = panelwindow::inWindow(winMode);
        ov.dirty();
        rellenar();
        t0Aparicion = reloj();
        if (ov.puedeAparecerSola()) aparA = 0.0f, ov.aparicion(0.0f);
        else st.aparicion = 0.0f;
        std::printf("[ajustes] panel %s (the controller)\n", st.marcoVentana ? "in a window" : "as the full card");
        std::fflush(stdout);
        repintar = true;
      }
      /* the carousel: up while the controller drives Juegos and it is the chosen view */
      const bool playing = !juegoUuid.empty() || !juegoActual.empty();
      st.padCarouselOk = !playing && (int)juegos.size() >= attract::kLeast;
      const bool carOn = padHere && !padGiveIdle && st.pad && carWant && st.padCarouselOk && st.pestana == 1 && !st.halves && st.desplegado < 0 &&
                         st.teselaMenu < 0 && st.chipMenu < 0 && !st.menuIdioma && st.aparicion >= 1.0f && aparA >= 1.0f;
      if (!carOn && (ov.carouselShown() || st.padCarousel)) ov.carouselOff(), st.padCarousel = false, repintar = true;
      if (carOn && !ov.carouselShown()) {
        if (!carFirst.valid()) {
          /* the library in order of name, without the hidden ones; the first time, in front, the one played last */
          const std::vector<std::string> &hidden = panelPreferences.read().juegosOcultos;
          carLib.clear();
          /* (1.98) only what can be played: the games of an account not installed yet stay in the grid's «No instalados» */
          for (const prefs::Juego &j : juegos)
            if (j.installed && std::find(hidden.begin(), hidden.end(), j.id) == hidden.end()) carLib.push_back(j);
          std::stable_sort(carLib.begin(), carLib.end(), [](const prefs::Juego &a, const prefs::Juego &b) { return games::before(a.nombre, b.nombre); });
          if ((int)carLib.size() >= attract::kLeast) {
            if (!carStarted) {
              long last = 0;
              long long when = -1;
              for (size_t i = 0; i < carLib.size(); i++)
                if (carLib[i].ultimaVez > when) when = carLib[i].ultimaVez, last = (long)i;
              carLine = carShown = (double)last, carStarted = true;
            }
            carN = std::min((int)carLib.size(), attract::kMost);
            carSlot.assign((size_t)carN, 0), carLoading.assign((size_t)carN, LONG_MIN);
            carLoads.clear(), carLoads.resize((size_t)carN);
            std::vector<std::pair<std::string, std::string>> want;
            for (int k = 0; k < carN; k++) {
              const long line = k + (long)carN * std::lround((carShown - k) / carN);
              carSlot[(size_t)k] = line;
              const prefs::Juego &g = carLib[(size_t)carIndex(line)];
              want.push_back({g.id, g.nombre});
            }
            carFirst = std::async(std::launch::async, [want, carLoad] {
              std::vector<Overlay::RestCover> out;
              for (const auto &w : want) out.push_back(carLoad(w.first, w.second));
              return out;
            });
          } else {
            st.padCarouselOk = false;
          }
        } else if (carFirst.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
          const std::vector<Overlay::RestCover> covers = carFirst.get();
          float bx = 0.0f, by = 0.0f, bw = 0.0f, bh = 0.0f;
          std::string e = "no box for it";
          if (ov.hud().padCarouselBox(&bx, &by, &bw, &bh) && ov.carouselShow(covers, bx, by, bw, bh, carShown, &e)) {
            st.padCarousel = true, carLabelAt = -1000000, carAt = -1.0, repintar = true;
            std::printf("[mando] Juegos: the carousel, %zu games in %d places\n", carLib.size(), carN);
          } else {
            carWant = false;
            std::printf("[mando] Juegos: no carousel (%s): the grid\n", e.c_str());
          }
          std::fflush(stdout);
        }
      }
      if (ov.carouselShown()) {
        const double tNow = reloj(), dt = carAt >= 0.0 ? std::min(0.05, tNow - carAt) : 0.0;
        carAt = tNow;
        /* the triggers and the right stick spin it, faster the more; let go, it stops on the nearest one */
        float lt = 0.0f, rt = 0.0f, rx = 0.0f, ry = 0.0f;
        pads->triggers(&lt, &rt);
        pads->rightStick(&rx, &ry);
        float spin = (rt > 0.08f ? rt : 0.0f) - (lt > 0.08f ? lt : 0.0f);
        if (std::fabs(rx) > 0.25f) spin += (rx > 0.0f ? 1.0f : -1.0f) * (std::fabs(rx) - 0.25f) / 0.75f;
        spin = std::max(-1.0f, std::min(1.0f, spin));
        if (spin != 0.0f && dt > 0.0) carLine += (spin > 0.0f ? 1.0 : -1.0) * (1.5 + 14.0 * std::pow(std::fabs(spin), 1.6)) * dt, carSpinning = true;
        else if (carSpinning) carLine = std::round(carLine), carSpinning = false;
        carShown += (carLine - carShown) * (1.0 - std::exp(-dt / 0.10));
        if (std::fabs(carLine - carShown) < 0.0005) carShown = carLine;
        ov.carouselTurn(carShown);
        /* the places going round at the back take the next games' covers: one upload per turn at most, so as not to stop the ring */
        bool uploaded = false;
        for (int k = 0; k < carN; k++) {
          const long want = k + (long)carN * std::lround((carShown - k) / carN);
          if (carLoading[(size_t)k] != LONG_MIN) {
            if (!uploaded && carLoads[(size_t)k].valid() && carLoads[(size_t)k].wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
              uploaded = true;
              const Overlay::RestCover c = carLoads[(size_t)k].get();
              ov.carouselCover(k, c);
              carSlot[(size_t)k] = carLoading[(size_t)k], carLoading[(size_t)k] = LONG_MIN;
            }
          } else if (want != carSlot[(size_t)k]) {
            const prefs::Juego &g = carLib[(size_t)carIndex(want)];
            carLoading[(size_t)k] = want;
            carLoads[(size_t)k] = std::async(std::launch::async, [carLoad, id = g.id, name = g.nombre] { return carLoad(id, name); });
          }
        }
        /* the name of the one in front, and its letter and place */
        const long front = std::lround(carLine);
        if (front != carLabelAt) {
          carLabelAt = front;
          const prefs::Juego &g = carLib[(size_t)carIndex(front)];
          float bx = 0.0f, by = 0.0f, bw = 0.0f, bh = 0.0f;
          ov.hud().padCarouselBox(&bx, &by, &bw, &bh);
          const float k = ov.hud().scale(), hpx = std::max(200.0f, bh * k);
          TextLine name, where;
          name.text = g.nombre, name.px = 0.050f * hpx, name.bold = true, name.most = 2, name.after = 0.010f * hpx;
          where.text = carLetter(g.nombre) + "  ·  " + std::to_string(carIndex(front) + 1) + " / " + std::to_string(carLib.size());
          st.padCarouselLetter = carLetter(g.nombre), repintar = true;
          where.px = 0.026f * hpx;
          for (float &c : where.color) c = 0.62f;
          Overlay::RestCover img;
          if (textImage({name, where}, 0.8f * bw * k, img.rgba, &img.w, &img.h)) ov.carouselLabel(img);
        }
      }
      if (padHere && !testing && !padGiveIdle && (st.pad || st.padPointer) && !ov.carouselShown()) {
        float lt = 0.0f, rt = 0.0f;
        pads->triggers(&lt, &rt);
        const double tPull = reloj(), dtPull = padPullAt >= 0.0 ? std::min(0.05, tPull - padPullAt) : 0.0;
        padPullAt = tPull;
        const float pull = (rt > 0.08f ? rt : 0.0f) - (lt > 0.08f ? lt : 0.0f);
        const bool compareEffects = st.pestana == 5 && ov.hud().vistaClase() >= 0;
        if (compareEffects && pull != 0.0f && dtPull > 0.0) {
          if (ov.hud().movePreviewSplit(pull * (float)dtPull * 0.85f)) {
            previewMoved = true;
            ov.touch(), padTouched = ov.lastTouch();
            repintar = true;
          }
        } else if (previewMoved && (pull == 0.0f || !compareEffects)) {
          savePreviewSplit();
        }
        float rx = 0.0f, ry = 0.0f;
        pads->rightStick(&rx, &ry);
        if (std::fabs(ry) > 0.18f && dtPull > 0.0) {
          const float travel = (std::fabs(ry) - 0.18f) / 0.82f;
          const float speed = std::copysign(120.0f + 2200.0f * std::pow(travel, 1.6f), ry);
          ov.hud().padScroll(speed * (float)dtPull);
          if (st.padPointer) ov.ratonPrueba(0, st.padPointerX, st.padPointerY);   /* what comes under the pointer lights up */
          ov.touch(), padTouched = ov.lastTouch();
          ov.dirty();
        }
      } else {
        padPullAt = -1.0;
      }
      if (padHere && !testing && !padGiveIdle && !ov.carouselShown()) {
        float rx = 0.0f, ry = 0.0f;
        pads->leftStick(&rx, &ry);
        const double tStick = reloj(), dt = padStickAt >= 0.0 ? std::min(0.05, tStick - padStickAt) : 0.0;
        padStickAt = tStick;
        const float m = std::sqrt(rx * rx + ry * ry);
        if (m > 0.18f && dt > 0.0) {
          /* the panel's own pointer, and not the system's: that one may be on another monitor or hidden (MEASURED on Rodolfo's KWin: it
             has pointer-warp, but only for a pointer already on the panel, and there was none) */
          int cw = 0, chh = 0;
          ov.canvas(&cw, &chh);
          const float sc = std::max(0.25f, ov.hud().scale()), vw = (float)cw / sc, vh = (float)chh / sc;
          if (!st.padPointer) {   /* it starts where the ring was, or in the middle */
            Hud::PadTarget t;
            const bool has = st.pad && ov.hud().padCurrent(&t);
            st.padPointerX = has ? t.x + t.w * 0.5f : vw * 0.5f, st.padPointerY = has ? t.y + t.h * 0.5f : vh * 0.5f;
            std::printf("[mando] left stick: the panel's pointer, A clicks under it\n");
            std::fflush(stdout);
          }
          const double speed = 1300.0 * std::pow((m - 0.18) / 0.82, 2.0) + 60.0;   /* canvas points per second */
          st.padPointerX = std::max(0.0f, std::min(vw - 1.0f, st.padPointerX + (float)(rx / m * speed * dt)));
          st.padPointerY = std::max(0.0f, std::min(vh - 1.0f, st.padPointerY + (float)(ry / m * speed * dt)));
          st.padPointer = true, st.pad = false, st.padHead = false, padPointer = true;
          ov.cursorHidden(true);   /* only the panel's own pointer: not the system's next to it */
          ov.ratonPrueba(0, st.padPointerX, st.padPointerY);   /* what is under it lights up, as under the mouse */
          padTouched = ov.lastTouch();
          repintar = true;
        }
      }
      if (cal.mode) {   /* (3.0.44) over the posture's screen only A (repeat, at the end) and B (leave) */
        for (const pad::Event &e : evs) {
          if (e.kind == pad::Event::Press && e.button == pad::B) calStop("left with B"), repintar = true;
          else if (e.kind == pad::Event::Press && e.button == pad::A && st.headCal.result) calStart(2), repintar = true;
        }
      }
      if (cal.mode) evs.clear();
      /* (3.1) the keyboard is up for the field being typed in: the buttons are its own (Guide and Effects stay the panel's) */
      padKb.step(reloj());
      if (padKbRoute.state(padKb.shown(), prefs::editandoTexto())) padKbClosed = true;
      if (padKbRoute.forwards(reloj(), prefs::editandoTexto())) {
        std::vector<pad::Event> mine;
        for (const pad::Event &e : evs) {
          if (const char *name = padtextkb::buttonName(e.button)) padKb.pad(name, padtextkb::kindLetter(e.kind));
          else mine.push_back(e);
        }
        evs = std::move(mine);
      }
      for (const pad::Event &e : evs) {
        const bool tap = guideTap.step(e);
        if (e.button == pad::Guide) {
          if (!tap) continue;
          if (!padHere && ((!st.sin3D && haySesion) || !juegoUuid.empty()) && !effectsPage) {
            padEngage(true, "central button");
            repintar = true;
            continue;
          }
          /* the whole hub closes: the pill too, when the panel came from it */
          std::string err;
          if (desdePastilla && !ajuste::escribir(std::map<std::string, double>(), std::string(), {{"capa", "ocultar"}}, &err))
            std::fprintf(stderr, "[mando] hiding the pill: %s\n", err.c_str());
          std::printf("[mando] central button: the panel closes%s\n", desdePastilla ? " and the pill with it" : "");
          std::fflush(stdout);
          g_cierraPanel = 1;   /* the controller goes back to the game on leaving, once nothing is held */
          break;
        }
        if (e.button == pad::Effects && e.kind == pad::Event::Release && !padGiveIdle) {
          const bool desktop = !gameProfile && !sobreVideoPanel;
          if (st.pestana != 5 && (desktop || (size_t)5 >= st.pestanaGris.size() || !st.pestanaGris[5])) {
            if (!padHere) padEngage(true, "Effects button");
            if (desktop) desktopEffectsAsked = true, effectsProfile = efectos::kDesktop;
            controllerEffects = true;
            prefs::efectosDe(effectsProfile);
            st.pageFrom = st.pestana;
            openTab(5);
            rellenar();
            repintar = true;
          }
          continue;
        }
        /* A let go with the stick's pointer: the mouse button goes up where the pointer is now (a drag ends there) */
        if (padPointerDown && e.button == pad::A && e.kind == pad::Event::Release) {
          ov.ratonPrueba(-1, st.padPointerX, st.padPointerY);
          padPointerDown = false, padTouched = ov.lastTouch(), repintar = true;
          continue;
        }
        if (!padHere && effectsPage && e.kind == pad::Event::Press)
          padEngage(true, "effects editor input");
        if (!padGiveIdle && st.pestana == 5 && e.button == pad::B && e.kind == pad::Event::Press &&
            (controllerEffects || padHere || effectsPage)) {
          if (prefs::closeNeuralPassPage()) {   /* (3.1) a pass's page first: back to the neural tab */
            rellenar();
            repintar = true;
            break;
          }
          backToPlayback();
          break;
        }
        /* (3.1) the tab row with the controller, which cannot drag: A held on a tab or a category's tile picks it up (as the mouse would
           press it), the D-pad carries it (along the row, out of it, onto it), A lets it go there and B puts it back. A let go soon is the
           usual click */
        if (padHere && e.button == pad::A && e.kind == pad::Event::Release && padHold.at >= 0.0) {
          padHold.at = -1.0;
          Overlay::Golpe gg;
          gg.tipo = (int)padHold.t.hit, gg.item = padHold.t.item, gg.sub = padHold.t.sub;
          golpesGuion.push_back(gg);
          repintar = true;
          continue;
        }
        if (!padHere || padGiveIdle || e.kind == pad::Event::Release) continue;
        if (padCarry.on && e.kind == pad::Event::Press) {
          ov.touch(), padTouched = ov.lastTouch();
          if (e.button == pad::A || e.button == pad::B) {
            ov.ratonPrueba(e.button == pad::B ? -2 : -1, padCarry.x, padCarry.y);
            padCarry.on = false;
            std::printf("[mando] %s\n", e.button == pad::A ? "carried tab or tile let go" : "carrying cancelled");
            std::fflush(stdout);
          } else if (pad::isDirection(e.button)) {
            const int dx = e.button == pad::Left ? -1 : e.button == pad::Right ? 1 : 0, dy = e.button == pad::Up ? -1 : e.button == pad::Down ? 1 : 0;
            ov.hud().carryStep(dx, dy, &padCarry.x, &padCarry.y);
            ov.ratonPrueba(0, padCarry.x, padCarry.y);
          }
          repintar = true;
          continue;
        }
        ov.touch(), padTouched = ov.lastTouch();
        if (ov.restShown() && !ov.carouselShown()) {   /* the covers at rest go back to their place, like with the mouse */
          ov.restWake();
          continue;
        }
        repintar = true;
        if (e.button == pad::View) {
          if (e.kind == pad::Event::Press) {
            st.padGuideCollapsed = !st.padGuideCollapsed;
            padguide::remember(guidePath, st.padGuideCollapsed);
          }
          continue;
        }
        if (!st.pad) {
          if (padPointer && e.button == pad::A) {   /* the pointer moved with the left stick: A is its button, held while A is (it drags) */
            std::printf("[mando] A: the button down under the pointer at %.0f,%.0f\n", (double)st.padPointerX, (double)st.padPointerY);
            std::fflush(stdout);
            if (padPointerDown) ov.ratonPrueba(-1, st.padPointerX, st.padPointerY);
            ov.ratonPrueba(1, st.padPointerX, st.padPointerY);
            padPointerDown = true, padTouched = ov.lastTouch();
            continue;
          }
          if (e.button != pad::B) {   /* the ring comes back where it was, without moving yet */
            if (padPointerDown) ov.ratonPrueba(-1, st.padPointerX, st.padPointerY), padPointerDown = false;
            st.pad = true, st.padPointer = false, padPointer = false;
            ov.cursorHidden(true);
            /* (3.1) but LB and RB act at once: the first press woke the ring and did nothing, so a tab took two (Rodolfo: «de
               Integraciones, RB necesita dos pulsaciones») */
            if (!pad::isDirection(e.button) && e.button != pad::LB && e.button != pad::RB) continue;
          }
        }
        const bool again = e.kind == pad::Event::Repeat;
        Hud &h = ov.hud();
        /* the carousel's buttons: left and right one by one, up and down to the other letter, A plays, Y goes to the grid */
        if (ov.carouselShown() && st.padCarousel && !carLib.empty()) {
          const int cur = carIndex(std::lround(carLine)), n = (int)carLib.size();
          bool used = true;
          if (e.button == pad::Left || e.button == pad::Right) {
            carLine = std::round(carLine) + (e.button == pad::Right ? 1.0 : -1.0);
          } else if (e.button == pad::Down || e.button == pad::Up) {
            const std::string at = carLetter(carLib[(size_t)cur].nombre);
            int to = cur;
            if (e.button == pad::Down) {
              while (to + 1 < n && carLetter(carLib[(size_t)to + 1].nombre) == at) to++;
              to = to + 1 < n ? to + 1 : 0;   /* the first of the next letter (after the last, the first) */
            } else {
              while (to > 0 && carLetter(carLib[(size_t)to - 1].nombre) == at) to--;
              if (to == cur) {   /* already the first of its letter: the first of the one before */
                to = cur > 0 ? cur - 1 : n - 1;
                const std::string before = carLetter(carLib[(size_t)to].nombre);
                while (to > 0 && carLetter(carLib[(size_t)to - 1].nombre) == before) to--;
              }
            }
            carLine = std::round(carLine) + (double)(to - cur);
          } else if (e.button == pad::A && !again) {
            const prefs::Juego &g = carLib[(size_t)cur];
            int row = -1;
            for (size_t i = 0; i < ids.size() && row < 0; i++)
              if (ids[i] == "juego:" + g.id) row = (int)i;
            std::printf("[mando] carousel: A plays %s (%s)\n", g.nombre.c_str(), g.id.c_str());
            std::fflush(stdout);
            if (row >= 0) {
              Overlay::Golpe gg;
              gg.tipo = (int)Hud::HitPanelItem, gg.item = row, gg.sub = 0;
              golpesGuion.push_back(gg);
            } else {
              std::string err;
              prefs::lanzarJuego(g.id, &err);
            }
            padGiveIdle = true, st.pad = false;   /* the controller is the game's once A is let go */
          } else if (e.button == pad::Y && !again) {
            carWant = false;
            ov.carouselOff(), st.padCarousel = false;
            for (size_t i = 0; i < ids.size(); i++)   /* the grid, on the game that was in front */
              if (ids[i] == "juego:" + carLib[(size_t)cur].id) {
                h.padFocusRow((int)i);
                break;
              }
          } else {
            used = false;
          }
          if (used) {
            repintar = true;
            continue;
          }
        }
        if (e.button == pad::Y && !again && st.pestana == 1 && st.padCarouselOk) {   /* back to the carousel */
          carWant = true;
          continue;
        }
        Hud::PadTarget t;
        const bool has = h.padCurrent(&t);
        Overlay::Golpe gg;
        switch (e.button) {
          case pad::Up:
          case pad::Down:
          case pad::Left:
          case pad::Right: {
            const int dx = e.button == pad::Left ? -1 : e.button == pad::Right ? 1 : 0, dy = e.button == pad::Up ? -1 : e.button == pad::Down ? 1 : 0;
            float frac = 0.0f;
            if (dx != 0 && has && t.hit == Hud::HitPanelEspera) {   /* (3.1) the covers' wait: a step that way */
              gg.tipo = (int)Hud::HitPanelEspera, gg.sub = dx > 0 ? 1 : 0, golpesGuion.push_back(gg);
            } else if (dx != 0 && has && t.slider) {   /* a slider: its click a step that way */
              if (h.padSlide(dx, &frac)) gg.tipo = (int)Hud::HitPanelItem, gg.item = t.item, gg.sub = 0, gg.frac = frac, golpesGuion.push_back(gg);
            } else {
              h.padMove(dx, dy);
            }
            break;
          }
          case pad::X:
            /* (2.7.3) Efectos over a game with both neural renderers loaded: X alternates the one that acts (its row says so) */
            if (!again && st.pestana == 5) {
              std::string notice;
              if (prefs::neuralToggle(&notice)) {
                if (!notice.empty()) st.pie = notice;
                std::printf("[mando] X: neural renderer switched\n");
                std::fflush(stdout);
                rellenar();
              }
            }
            break;
          case pad::A:
            if (again || !has || t.slider) break;
            if (ov.hud().carriable(t)) {   /* (3.1) held, it is picked up; let go soon, the click (above) */
              padHold.at = reloj(), padHold.t = t;
              break;
            }
            /* a cover starts its game: the controller is the game's from now on (not one still to install: that one installs) */
            if (t.hit == Hud::HitPanelItem && t.sub == 0 && t.item >= 0 && (size_t)t.item < st.items.size() && st.items[(size_t)t.item].tipo == Hud::ItemPanel::Juego &&
                !st.items[(size_t)t.item].notInstalled)
              padGiveIdle = true, st.pad = false;
            gg.tipo = (int)t.hit, gg.item = t.item, gg.sub = t.sub;
            golpesGuion.push_back(gg);
            break;
          case pad::B: {
            if (again) break;
            if (st.picker.on) {   /* (2.8.2) the plugin picker: B is «Ahora no» (or «Cerrar») */
              gg.tipo = (int)Hud::HitPickerSkip, golpesGuion.push_back(gg);
              break;
            }
            if (st.desplegado >= 0 || st.menuIdioma || st.teselaMenu >= 0 || st.chipMenu >= 0) {   /* an open list closes */
              st.desplegado = -1, st.menuIdioma = false, st.teselaMenu = -1, st.chipMenu = -1;
              break;
            }
            if (st.pestana == 5 && prefs::closeNeuralPassPage()) {   /* (3.1) a pass's page: back to the neural tab */
              rellenar();
              break;
            }
            if (debugDirect) {
              backToPlayback();
              break;
            }
            bool back = false;
            for (const Hud::PadTarget &x : h.padTargets()) back = back || x.hit == Hud::HitPanelBack;
            if (back) gg.tipo = (int)Hud::HitPanelBack, golpesGuion.push_back(gg);   /* a game's page: back to Juegos */
            else if (desdePastilla) gg.tipo = (int)Hud::HitPanelVolver, golpesGuion.push_back(gg);   /* back to the pill, which has it again */
            else g_cierraPanel = 1;   /* the controller goes back to the game on leaving, once nothing is held */
            break;
          }
          case pad::LB:
          case pad::RB: {
            /* (2.6.17) inside Fondos, its own tabs (Fondo, Salvapantallas, Bloqueo), going round: before, LB and RB left the page, and its
               three parts were a list to open. The hub's tabs are one B away, as from any page */
            /* (2.7.0) and inside Efectos, its two: the shader effects and neural rendering */
            const bool effectsTabs = st.pestana == 5 && !ids.empty() && ids[0] == "efx:tab";
            if ((st.pestana == 6 && !ids.empty() && ids[0] == "wall:page") || effectsTabs) {
              if (!again) {
                std::string notice;
                bool close = false;
                prefs::aplicar(effectsTabs ? "efx:tab_step" : "wall:page_step", e.button == pad::RB ? 1 : -1, 0.0f, true, juegos, &notice, &close);
                st.desplegado = -1;
                rellenar();
                /* the ring goes with the tab that is now set, and the rows start from the top */
                st.padHit = (int)Hud::HitPanelItem, st.padItem = 0, st.padSub = st.items.empty() ? 0 : std::max(0, st.items[0].elegido);
                st.corrida = 0.0f;
                std::printf("[mando] %s: tab %d\n", effectsTabs ? "effects" : "wallpapers", st.padSub);
                std::fflush(stdout);
                repintar = true;
              }
              break;
            }
            /* (3.0.30) in Ajustes, the bumpers walk its sections; the hub's tabs are one B away. (3.0.56) In its one list, to the top of the
               one before or after, as its index does */
            if (st.pestana == 3 && h.settingsStep(e.button == pad::RB ? 1 : -1)) {
              std::printf("[mando] ajustes: section %s\n", st.settingsHere.c_str());
              std::fflush(stdout);
              repintar = true;
              break;
            }
            const int tab = again ? -1 : h.padTab(e.button == pad::RB ? 1 : -1);
            if (tab >= 0) gg.tipo = (int)Hud::HitPanelPestana, gg.sub = tab, golpesGuion.push_back(gg);
            break;
          }
          default:
            break;
        }
      }
    }
    auto tomaGolpe = [&](Overlay::Golpe &gg) {
      if (golpesGuion.empty()) {
        const bool taken = ov.takeGolpe(gg);
        if (taken) golpeDelMando = false;
        return taken;
      }
      gg = golpesGuion.front();
      golpesGuion.pop_front();
      golpeDelMando = true;
      return true;
    };
    /* ODYSSEYVK_PIN_TRAS=S (to test in a separate KWin, where there is no mouse): after S seconds the pin is clicked */
    {
      static const char *pinTras = entornoOdyssey("ODYSSEYVK_PIN_TRAS");
      static const double t0 = reloj();
      static bool hecho = false;
      if (pinTras && !hecho && reloj() - t0 >= std::atof(pinTras)) {
        hecho = true;
        Overlay::Golpe gp;
        gp.tipo = (int)Hud::HitPanelFijar;
        g = gp;
        std::printf("[ajustes] prueba: se pica el pin\n");
      }
    }
    for (bool primero = true; (primero && g.tipo == (int)Hud::HitPanelFijar) || tomaGolpe(g); primero = false) {
      /* (3.1) «Vista de depuración», the first row of «Pantalla y 3D» (the old 3D page's): the debug view, on the desktop its depth view */
      if (g.tipo == (int)Hud::HitPanelItem && g.item >= 0 && (size_t)g.item < ids.size() && ids[(size_t)g.item] == "debug_view") {
        if (!g.soltado) continue;
        g.tipo = (int)Hud::HitPanelDebugView;
      }
      /* a click on the veil, outside the panel: the panel closes and the game gets control back */
      if (g.tipo == Overlay::kClicFuera) {
        std::printf("[ajustes] clic fuera del panel: se cierra y el juego recupera el control\n");
        std::fflush(stdout);
        g_cierraPanel = 1;
        break;
      }
      /* (1.98) the MAKO FG offer's buttons (mako_offer.h); while it is up, nothing else is clicked (Hud::hitDetalle) */
      /* (2.8.2) the first-run plugin picker: its rows and buttons; while it is up, nothing else is clicked (Hud::hitDetalle) */
      if (g.tipo == (int)Hud::HitPickerRow || g.tipo == (int)Hud::HitPickerMain || g.tipo == (int)Hud::HitPickerSkip) {
        std::string told;
        if (prefs::pickerAnswer(st, g.tipo, g.sub, &told)) rellenar();
        pickerLooked = 0.0;
        repintar = true;
        continue;
      }
      if (g.tipo == (int)Hud::HitMakoInstall || g.tipo == (int)Hud::HitMakoSkip) {
        if (st.makoOffer.on && makooffer::answer(st.makoOffer, g.tipo == (int)Hud::HitMakoInstall, &makoAsked)) makoLooked = 0.0, rellenar();
        repintar = true;
        continue;
      }
      if (g.tipo == (int)Hud::HitFull3dHint) {   /* (2.2) a click on the Full 3D hint's card closes it */
        if (st.full3dHint) std::printf("[ajustes] Full 3D hint: closed\n"), std::fflush(stdout);
        st.full3dHint = false;
        repintar = true;
        continue;
      }
      /* (v1.15) typing in an Integraciones field: a click on something else saves what was typed */
      if (prefs::editandoTexto() && g.tipo != (int)Hud::HitPanelTitulo) {
        const bool mismo = g.tipo == (int)Hud::HitPanelItem && g.item >= 0 && (size_t)g.item < ids.size() &&
                           ids[(size_t)g.item] == prefs::idEditando();
        if (mismo) continue;
        /* saving may remove or add rows (the field of other gamescope options, emptied): the click is looked for again by
           its id in the new list */
        const std::string idClic = g.tipo == (int)Hud::HitPanelItem && g.item >= 0 && (size_t)g.item < ids.size() ? ids[(size_t)g.item] : "";
        std::string aviso;
        prefs::terminarTexto(juegos, &aviso);
        if (!aviso.empty()) st.pie = aviso;
        rellenar();
        repintar = true;
        if (g.tipo == (int)Hud::HitPanel) continue;
        if (!idClic.empty()) {
          g.item = -1;
          for (size_t k = 0; k < ids.size(); k++)
            if (ids[k] == idClic) g.item = (int)k;
          if (g.item < 0) continue;
        }
      }
      /* waiting for a shortcut: a click on something other than a shortcut's key stops waiting */
      if (!prefs::capturando().empty() && g.tipo != (int)Hud::HitPanel && g.tipo != (int)Hud::HitPanelTitulo) {
        const bool enAtajo = g.tipo == (int)Hud::HitPanelItem && g.item >= 0 && (size_t)g.item < ids.size() &&
                             ids[(size_t)g.item].rfind("atajo:", 0) == 0;
        if (!enAtajo) {
          prefs::cancelarCaptura();
          st.pie = idioma::tr("sin cambios");
          rellenar();
          repintar = true;
        }
      }
      /* (v1.16) a small tile of the vkDaedalus-style panel: the language one and the version one do what their earlier
         buttons did; the others are switches, applied like their row */
      /* (v1.17) the FPS box tile's menu: its arrow opens or closes it; an option is ticked or unticked and the menu stays
         open; any other click closes it */
      auto llenaMenu = [&] {
        st.menuGrises.clear();
        prefs::opcionesMonitor(st.menuOpciones, st.menuMarcadas, menuClaves);
        st.menuRedondas.clear();
        for (const std::string &c : menuClaves) st.menuRedondas.push_back(c.find(':') != std::string::npos);
      };
      if (g.tipo == (int)Hud::HitPanelTesela && g.sub >= 2000) {
        const size_t k = (size_t)(g.sub - 2000);
        if (k < menuClaves.size()) {
          std::string aviso;
          if (prefs::alternarMonitor(menuClaves[k], &aviso)) llenaMenu();
          st.pie = aviso;
          std::printf("[settings] monitor %s · %s\n", menuClaves[k].c_str(), aviso.c_str());
          std::fflush(stdout);
          rellenar();
        }
        repintar = true;
        continue;
      }
      if (g.tipo == (int)Hud::HitPanelTesela && g.sub >= 1000) {
        const int k = g.sub - 1000;
        if (st.teselaMenu == k) {
          st.teselaMenu = -1;
        } else {
          llenaMenu();
          st.teselaMenu = k;
        }
        std::printf("[ajustes] menu del cuadrito %s (%zu opciones)\n", st.teselaMenu >= 0 ? "abierto" : "cerrado", menuClaves.size());
        std::fflush(stdout);
        repintar = true;
        continue;
      }
      if (st.teselaMenu >= 0) {
        st.teselaMenu = -1;
        repintar = true;
      }
      /* (3.2.4) a monitor chip's drop-down: its two switches and the chips themselves keep it (a chip toggles it below); anything else closes it */
      if (st.chipMenu >= 0 && g.tipo != (int)Hud::HitPanelFull3d && g.tipo != (int)Hud::HitPanel2D && g.tipo != (int)Hud::HitPanelShaderHub &&
          g.tipo != (int)Hud::HitPanelPantalla) {
        st.chipMenu = -1;
        repintar = true;
      }
      std::string idTesela;
      if (g.tipo == (int)Hud::HitPanelTesela && g.sub >= 0 && (size_t)g.sub < st.teselas.size()) {
        idTesela = st.teselas[(size_t)g.sub].id;
        if (idTesela == "menu_idioma") g.tipo = (int)Hud::HitPanelIdioma;
        else if (idTesela == "buscar_actualizacion") g.tipo = (int)Hud::HitPanelActualizar;
      }
      /* the language list closes with any click that is not on it or on its button */
      const bool clicIdioma = g.tipo == (int)Hud::HitPanelIdioma || g.tipo == (int)Hud::HitPanelIdiomaOpcion;
      if (st.menuIdioma && !clicIdioma) {
        st.menuIdioma = false;
        repintar = true;
      }
      /* (v1.16) and the networks' drop-down, with any that is not on its box or on its options */
      if (st.desplegado >= 0 && !(g.tipo == (int)Hud::HitPanelItem && g.item == st.desplegado)) {
        st.desplegado = -1;
        repintar = true;
      }
      if (g.tipo == (int)Hud::HitPanelCerrar) {
        g_cierraPanel = 1;
      } else if (g.tipo == (int)Hud::HitPanelVolver) {
        /* (v1.16) back to the pill: the panel closes and the viewer puts it up again (what `ctl pill show` does) */
        std::string e;
        if (!ajuste::escribir(std::map<std::string, double>(), std::string(), {{"capa", "mostrar"}}, &e))
          std::fprintf(stderr, "[ajustes] volver a la pastilla: %s\n", e.c_str());
        std::printf("[ajustes] volver a la pastilla\n");
        std::fflush(stdout);
        g_cierraPanel = 1;
      } else if (g.tipo == (int)Hud::HitPanelTesela && !idTesela.empty()) {
        std::string aviso;
        bool cerrar = false;
        if (prefs::aplicar(idTesela, 0, 0.0f, true, juegos, &aviso, &cerrar)) {
          std::printf("[ajustes] tesela %s%s%s\n", idTesela.c_str(), aviso.empty() ? "" : " · ", aviso.c_str());
          std::fflush(stdout);
          rellenar();
        }
        if (!aviso.empty()) st.pie = aviso;
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelModoRed) {
        /* the header's AI | Rendimiento switch: normal video with the network or without it */
        std::string aviso;
        bool cerrar = false;
        if ((g.sub == 1) != st.sinRedPanel && prefs::aplicar("exp_sin_red", g.sub, 0.0f, true, juegos, &aviso, &cerrar)) {
          st.pie = aviso;
          rellenar();
          std::printf("[ajustes] %s\n", g.sub == 1 ? "modo rendimiento (sin red)" : "AI (con la red)");
          std::fflush(stdout);
        }
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelPuerto3D) {
        /* (v1.18) «Portar el 3D de este monitor»: the first click arms it and says what it will do; the second gathers the
           monitor's data and opens GitHub with the request written (preferencias.cpp, puerto3d.h) */
        std::string aviso;
        bool cerrarP = false;
        prefs::aplicar("puerto3d", 0, 0.0f, true, juegos, &aviso, &cerrarP);
        rellenar();
        st.pie = aviso;
        std::printf("[ajustes] portar el 3D: %s\n", aviso.c_str());
        std::fflush(stdout);
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanel2D) {   /* (3.1) the lens monitor to 2D (ShaderHub) and back */
        std::string notice;
        bool closeIt = false;
        prefs::aplicar("sin_3d", 0, 0.0f, true, juegos, &notice, &closeIt);
        rellenar();
        st.pie = notice;
        std::printf("[ajustes] 2D mode: %s\n", notice.c_str());
        std::fflush(stdout);
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelShaderHub) {   /* (3.2.14) ShaderHub on this monitor without 3D, kept per monitor */
        std::string notice;
        bool closeIt = false;
        prefs::aplicar("shaderhub_display", 0, 0.0f, true, juegos, &notice, &closeIt);
        rellenar();
        st.pie = notice;
        std::printf("[ajustes] ShaderHub on this display: %s\n", notice.c_str());
        std::fflush(stdout);
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelFull3d) {   /* (2.0) the service turns it on and off; what there is to choose comes out in the 3D tab */
        std::string notice;
        bool closeIt = false;
        prefs::aplicar("full3d", 0, 0.0f, true, juegos, &notice, &closeIt);
        rellenar();
        st.pie = notice;
        std::printf("[ajustes] full 3D mode: %s\n", notice.c_str());
        std::fflush(stdout);
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelPantalla && g.sub >= 0 && (size_t)g.sub < st.pantallas.size()) {
        /* (v1.18) another screen of the top bar: what the panel offers becomes that one's */
        const std::string requestedDisplay = prefs::keyOfScreen(g.sub);
        /* (3.2.4) a click on a chip (or its chevron) toggles its drop-down when the monitor has a lens: the one already open closes,
           another monitor's (or none) opens for this one */
        const int clicked = g.sub;
        const bool hadMenu = st.chipMenu == clicked;
        st.chipMenu = -1;
        prefs::elegirPantalla(g.sub);
        st.corrida = 0.0f;
        rellenar();
        repintar = true;
        // Rediscovery may reorder the buttons or disconnect the requested monitor.
        if (st.pantalla < 0 || prefs::keyOfScreen(st.pantalla) != requestedDisplay) continue;
        const auto &display = st.pantallas[(size_t)st.pantalla];
        st.chipMenu = !hadMenu && clicked == st.pantalla ? clicked : -1;   /* (3.2.14) every monitor has one now */
        st.pie = prefs::notaDePantalla(display.clase, !haySesion);
        std::printf("[ajustes] pantalla %s: %s\n", display.rotulo.c_str(), st.sin3D ? "sin 3D" : "con 3D");
        std::fflush(stdout);
        /* (v1.25) on the desktop, the panel goes to that screen at once (Rodolfo: «que el dar click de uno a otro monitor
           mueva la interfaz al mismo en el modo desktop, y que se ejecute todo en el monitor seleccionado, añade el texto
           para indicarlo»). The layer opens tied to an output, so the panel starts again on the other one, with the same
           tab; with an open session it stays where it is, over the viewer. What is launched from here goes to that screen:
           prefs::lanzarJuego notes it and the service sends the game's window there */
        {
          const std::string conector = prefs::conectorDePantalla(st.pantalla);
          char exe[512] = {0};
          /* (v1.26) `outputName` is «DP-4 (model) 3840x2160»: its beginning is compared, otherwise clicking the screen the
             panel is already on started it again */
          const std::string donde = ov.outputName();
          const bool yaEsta = donde == conector || donde.rfind(conector + " ", 0) == 0;
          /* (v1.55) and with a game open, the game goes there too (handover.h): the service moves it and the panel leaves (over a
             session, when that one closes) */
          const auto hubNow = ajuste::leerEstadoHub();
          const auto gameAt = hubNow.find("juego_en");
          const bool moves = volcado.empty() && !conector.empty() && gameAt != hubNow.end() && gameAt->second != conector;
          if (moves && handover::order(conector)) {
            st.pie = idioma::tr("El juego pasa a esta pantalla; si no se deja, se avisa, se cierra y se abre en ella");
            std::printf("[ajustes] the game (on %s) goes to %s\n", gameAt->second.c_str(), conector.c_str());
            std::fflush(stdout);
            if (!haySesion) cerrarEn = reloj() + 1.5;
          } else if (!haySesion && volcado.empty() && !conector.empty() && !yaEsta &&
              ::readlink("/proc/self/exe", exe, sizeof exe - 1) > 0) {
            std::printf("[ajustes] el panel pasa a %s (estaba en %s)\n", conector.c_str(), ov.outputName().c_str());
            std::fflush(stdout);
            const std::string pest = std::to_string(st.pestana), from = std::to_string(st.pageFrom);
            /* (1.98) with the controller, the new one takes it again (Rodolfo: «al cambiar monitor pierdes foco»), once the A that chose the
               screen is let go: the descriptors close on exec, and that A's release reached the game */
            std::vector<char *> av = {exe, (char *)"--output", (char *)conector.c_str(), (char *)"--tab", (char *)pest.c_str(), (char *)"--from", (char *)from.c_str()};
            if (padHere) av.push_back((char *)"--pad");
            if (desktopEffectsAsked && st.pestana == 5) av.push_back((char *)"--desktop-effects");
            if (st.chipPage >= 0 && st.chipPage == st.pestana) av.push_back((char *)"--from-chip");   /* (3.1.2) docked as it was */
            if (!effectsProfile.empty()) av.insert(av.end(), {(char *)"--effects-profile", effectsProfile.data()});
            if (!guideWindow.empty()) av.insert(av.end(), {(char *)"--guide-window", guideWindow.data()});
            if (videoGuide) av.push_back((char *)"--guide-video");
            av.push_back(nullptr);
            if (pads && pads->grabbed()) {
              std::vector<pad::Event> last;
              for (const double until = reloj() + 1.0; !pads->idle() && reloj() < until; ::usleep(5000)) pads->poll(reloj(), last);
            }
            prefs::panelClosed();
            destinationNotice.reset();
            ::execv(exe, av.data());
            std::fprintf(stderr, "[ajustes] no se pudo volver a arrancar el panel en %s: %s\n", conector.c_str(), std::strerror(errno));
          }
        }
      } else if (g.tipo == (int)Hud::HitPanelPage && g.sub >= 0 && (size_t)g.sub < st.pageButtons.size()) {
        /* (2.2) a page's button beside a tab's title: Efectos or Fondos opens, and its way back leads to that tab */
        const Hud::State::PageButton b = st.pageButtons[(size_t)g.sub];
        if ((size_t)b.page < st.pestanaGris.size() && st.pestanaGris[(size_t)b.page]) {
          st.pie = idioma::tr("Los efectos se ajustan con un juego o un vídeo delante");
        } else {
          if (b.page == 5) prefs::efectosDe(effectsProfile.empty() ? std::string(efectos::kDesktop) : effectsProfile);
          st.pageFrom = b.tab;
          openTab(b.page);
          st.desplegado = -1;
          st.pie.clear();
          rellenar();
          std::printf("[ajustes] page %d opened from tab %d\n", b.page, b.tab);
          std::fflush(stdout);
        }
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelBack && effectsPage && st.pestana == 5 && st.pageFrom < 0) {
        backToPlayback();
      } else if (g.tipo == (int)Hud::HitPanelBack && st.pestana == 3 && st.reportPage) {   /* (3.0.56) the report's page: back to Ajustes */
        reportBack();
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelBack && st.pestana == 3 && !st.settingsSection.empty()) {   /* (3.0.30) back to the tiles */
        settingsHome();
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelBack && st.backTo.empty()) {
        /* (2.2) the way back of Efectos and Fondos («‹ Juegos», «‹ 3D», «‹ Ajustes»): to the tab whose button opened them (Rodolfo: «after
           pressing back go back to the games section if you pressed effects, and to the 3d one or settings if you pressed wallpapers»); not
           known (the panel was opened on them), the one open before. openTab puts their preview away and the panel comes back whole. With
           Juegos in its own half, it is already in sight: the other half's tab */
        const int to = st.pageFrom == 1 && st.halves ? hubTab(tabBeforeColumn) : hubTab(st.pageFrom >= 0 ? st.pageFrom : tabBeforeColumn);
        st.pageFrom = -1;
        openTab(to);
        st.desplegado = -1;
        st.pie.clear();
        rellenar();
        std::printf("[ajustes] back to the hub (tab %d)\n", to);
        std::fflush(stdout);
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelBack) {   /* (v1.77) and where the list was */
        prefs::backToGames();
        openTab(1);
        st.desplegado = -1;
        st.pie.clear();
        rellenar();
        std::printf("[ajustes] back to the games\n");
        std::fflush(stdout);
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelWidth) {   /* (v1.79) an edge of the interface was let go */
        setPanelWidth(widthKey, st.contentW);
        st.pie = st.contentW > 0.0f ? idioma::trf("ancho en este monitor: {}", {std::to_string((int)std::lround(st.contentW))}) : std::string(idioma::tr("ancho en este monitor: el inicial"));
        std::printf("[ajustes] interface width on %s: %.0f\n", widthOn.c_str(), (double)st.contentW);
        std::fflush(stdout);
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelTabMoved) {   /* (v1.86) a tab was let go in another place; (3.1) the pinned row's order */
        const std::vector<int> &seen = ov.hud().tabsSeen();
        st.movingTab = -1;
        if (g.sub >= 0 && g.sub < (int)seen.size() && seen[(size_t)g.sub] != g.item) {
          prefs::movePinnedTab(g.item, seen[(size_t)g.sub]);
          rellenar();
          st.pie = idioma::tr("el orden de las pestañas queda así");
          std::printf("[ajustes] tab %d: to where %d was\n", g.item, seen[(size_t)g.sub]);
          std::fflush(stdout);
        }
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelTabBand) {
        st.movingTab = -1;
        if (prefs::moveTabToBand(g.item, (int)g.frac, g.sub)) {
          rellenar();
          st.pie = idioma::tr("el orden de las pestañas queda así");
        }
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelWindowMode) {   /* (3.1) the panel in a window, or over the whole screen */
        const bool window = g.sub == 0;
        winMode = panelwindow::choose(winMode, window);
        if (st.windowCan && window != panelInWindow(modeKey)) setPanelInWindow(modeKey, window);   /* the mouse's choice; the controller never writes it */
        if (panelwindow::inWindow(winMode) != st.marcoVentana) {
          st.marcoVentana = panelwindow::inWindow(winMode);
          ov.dirty();
          rellenar();
          std::printf("[ajustes] panel %s\n", st.marcoVentana ? "in a window" : "as the full card");
          std::fflush(stdout);
        }
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelTileDrop) {   /* (3.1) a category's tile let go on the tab row: pinned there */
        std::string notice;
        if (g.sub == -2) {
          notice = idioma::tr("No caben más pestañas: quita una antes");
        } else if (g.item >= 0 && (size_t)g.item < st.items.size() && prefs::pinTabAt(st.items[(size_t)g.item].pinKey, g.sub, &notice, (int)g.frac)) {
          std::printf("[ajustes] %s pinned as a tab\n", st.items[(size_t)g.item].pinKey.c_str());
          std::fflush(stdout);
          rellenar();
        }
        st.pie = notice;
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelTabsSide) {   /* (3.1) the tab row taken to another edge of the panel */
        setTabsSide(g.sub);
        st.tabsSide = tabsSide();
        rellenar();
        st.pie = idioma::tr("las pestañas quedan en ese borde");
        std::printf("[ajustes] tab row to side %d\n", st.tabsSide);
        std::fflush(stdout);
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelUnpin) {   /* (3.1) a pinned tab dragged out of the row: out of it, still in Ajustes */
        std::string notice;
        prefs::unpinTab(g.sub, &notice);
        if (st.pestana == g.sub) st.pestana = 3, prefs::settingsSection("");
        rellenar();
        st.pie = notice;
        std::printf("[ajustes] tab %d unpinned\n", g.sub);
        std::fflush(stdout);
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelTileMoved) {   /* (v1.79) an option was let go in another place */
        std::vector<std::string> seen;
        for (const Hud::State::Tesela &t : st.teselas) seen.push_back(t.id);
        st.movingTile = -1;
        if (g.item >= 0 && g.item < (int)seen.size() && g.sub >= 0 && g.sub < (int)seen.size() && g.item != g.sub) {
          setOptionsOrder(panellayout::moved(panellayout::ordered(prefs::allOptions(), optionsOrder()), seen, g.item, g.sub));
          rellenar();
          st.pie = idioma::tr("el orden de las opciones queda así");
          std::printf("[ajustes] option %s: from %d to %d\n", seen[(size_t)g.item].c_str(), g.item, g.sub);
          std::fflush(stdout);
        }
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelStore) {   /* (1.98) a store's icon next to Juegos' title */
        std::string aviso;
        bool cerrarP = false;
        prefs::aplicar("stores:view", g.sub, 0.0f, true, juegos, &aviso, &cerrarP);
        st.pie = aviso, st.corrida = 0.0f;
        rellenar();
        std::printf("[ajustes] Juegos: %s\n", aviso.c_str());
        std::fflush(stdout);
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelEdge) {   /* (v1.76) */
        std::string e;
        if (ajuste::fijarEnServeConf("correr_borde", st.edgeScroll ? "no" : "si", &e)) st.edgeScroll = !st.edgeScroll;
        st.pie = e.empty() ? std::string(idioma::tr(st.edgeScroll ? "la lista corre al acercar el puntero a su borde" : "la lista corre solo con la rueda")) : idioma::trf("no se pudo guardar: {}", {e});
        std::printf("[ajustes] scrolling by the edges: %s\n", st.edgeScroll ? "on" : "off");
        std::fflush(stdout);
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelError) {
        /* (v1.18) «Informar de un error»: the report's page, in Ajustes */
        std::string aviso;
        bool cerrarP = false;
        prefs::aplicar("informe:abrir", 0, 0.0f, true, juegos, &aviso, &cerrarP);
        if (const int p = prefs::tomarPestana(); p >= 0) st.pestana = p, st.corrida = 0.0f;
        st.pie = aviso;
        std::printf("[ajustes] informe de un error: abierto\n");
        std::fflush(stdout);
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelRaya) {
        /* (v1.23) a preview's line was released: where it was left is remembered */
        savePreviewSplit();
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelPinPestana) {
        /* (v1.18) a tab's pin: that is the one that opens at first */
        if (g.sub >= 0 && (size_t)g.sub < st.pestanas.size()) {
          st.pestanaInicio = g.sub;
          fijarPestanaInicio(g.sub);
          st.pie = idioma::tr("El panel se abrirá en esta pestaña");
          std::printf("[ajustes] la pestana %d se abre de entrada\n", g.sub);
          std::fflush(stdout);
        }
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelFijar) {
        /* the pin: pinned, the veil goes away and the keyboard goes on demand (a click on the game takes it and the panel
           stays); loose, the veil comes back (over the game) and the exclusive keyboard too */
        st.fijado = !st.fijado;
        fijarPanel(st.fijado);
        if (st.fijado) ov.quitarVelo();
        else if (quiereVelo) ov.showPanel(grande, true);
        std::printf("[ajustes] panel %s\n", st.fijado ? "fijado encima: un clic en el juego ya no lo cierra"
                                                      : "suelto: un clic fuera lo cierra");
        std::fflush(stdout);
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelIdioma) {
        st.menuIdioma = !st.menuIdioma;
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelIdiomaOpcion) {
        st.menuIdioma = false;
        std::string aviso;
        bool cerrar = false;
        if (prefs::aplicar("idioma", g.sub, 0.0f, true, juegos, &aviso, &cerrar)) st.pie = aviso;
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelEspera) {
        /* (3.1) Juegos' footer: the wait before the covers come to the front, a step down (0) or up (1) */
        std::string aviso;
        bool cerrarAqui = false;
        if (prefs::aplicar("caratulas_reposo", g.sub == 1 ? 1 : 0, 0.0f, true, juegos, &aviso, &cerrarAqui)) st.pie = aviso;
        std::printf("[ajustes] the covers' wait: %s\n", aviso.empty() ? "unchanged" : aviso.c_str());
        std::fflush(stdout);
        restLooked = -10.0;   /* read again at once */
        rellenar();
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelCopiar && st.pieInterruptor) {
        /* (v1.16) the checkbox at the foot of Juegos: ODYSSEYVK=1 for all (each game's own stays) */
        std::string aviso;
        prefs::alternarOdysseyTodos(juegos, &aviso);
        std::printf("[ajustes] ODYSSEYVK=1 en todos los juegos: %s · %s\n", st.pieValor ? "se quita" : "se pone", aviso.c_str());
        std::fflush(stdout);
        st.pie = aviso;
        rellenar();
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelCopiar) {
        /* (v1.14) the Steam parameter to the clipboard: the button says «Copiado» for a moment; if it cannot be done, the
           footer */
        std::string e;
        if (prefs::copiarParametroSteam(&e)) {
          st.pieCopiado = true;
          copiadoHasta = reloj() + 2.5;
        } else {
          st.pie = idioma::trf("no se pudo copiar ({}): escríbelo a mano", {e});
        }
        std::printf("[ajustes] copiar el parametro de Steam: %s\n", e.empty() ? "copiado" : e.c_str());   /* (v1.16) */
        std::fflush(stdout);
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelActualizar) {
        /* the button next to the cross (v0.95): with a new version, it is installed; otherwise, it is looked at again */
        std::string e;
        if (!st.actualizacion.empty()) {
          if (!prefs::lanzarActualizacion(&e)) st.pie = e;
          else if (isNativePackage()) st.pie = idioma::tr("Se descarga el paquete de tu distribución y se instala con su gestor de paquetes.");
          else st.pie = idioma::trf("actualizando a SpatialHub {}: se compila, se pide tu clave y el servicio se reinicia", {st.actualizacion});
          if (e.empty()) cerrarEn = reloj() + 2.5;
        } else {
          st.pie = prefs::comprobarActualizacion(&e) ? std::string(idioma::tr("mirando la versión de GitHub…")) : e;
        }
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelPestana && (size_t)std::max(0, g.sub) < st.pestanaGris.size() && st.pestanaGris[(size_t)g.sub]) {
        std::printf("[ajustes] la pestana %d esta en gris: no se abre\n", g.sub);   /* (v1.16) Integraciones inside a game */
        std::fflush(stdout);
      } else if (g.tipo == (int)Hud::HitPanelPestana) {
        /* (3.0.30) Ajustes' tab while its list is open: back to its tiles */
        if (g.sub == 3 && st.pestana == 3 && !st.settingsSection.empty()) prefs::settingsSection("");
        st.pestana = (g.sub >= 0 && (size_t)g.sub < st.pestanas.size()) ? g.sub : 0;   /* (v1.18) before <= 3: FG (number 4) opened the 3D one */
        /* (3.1.2) Fondos and Efectos out of the row: this is their chip at the end of it, and the page docks to the row's edge. (3.2.10) Pinned
           as tabs, they open as any tab */
        const bool pinnedPage = std::find(st.ordenPestanas.begin(), st.ordenPestanas.end(), st.pestana) != st.ordenPestanas.end();
        st.chipPage = Hud::isPage(st.pestana) && !pinnedPage ? st.pestana : -1;
        if (st.pestana == 5) prefs::efectosSubTab(0);   /* (3.2.10) Efectos itself; neural rendering has its own tab */
        if (st.chipPage >= 0) std::printf("[ajustes] page %d opened from its chip, docked to side %d\n", st.pestana, st.tabsSide);
        if (st.pestana == 1) ponCaratulas();   /* (v1.16) the first time it is entered */
        if (st.pestana == 2) prefs::integracionesDe("");   /* (v1.15) the lozenge: that of all the games */
        st.corrida = 0.0f;
        st.pie.clear();
        rellenar();
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelItem && g.item >= 0 && (size_t)g.item < ids.size() && ids[(size_t)g.item].rfind("hdr_test", 0) == 0) {
        /* (v1.82) the HDR test: opened from its row, and its answers in the column */
        const std::string id = ids[(size_t)g.item];
        if (id == "hdr_test") {
          if (haySesion) {
            st.pie = idioma::tr("la prueba no se pudo abrir: cierra el 3D y lo que use la cámara");
          } else if (hdrStart()) {
            st.hdrTest = true, st.desplegado = -1, st.corrida = 0.0f;
            st.pie = idioma::tr("prueba del HDR: se cierra sola en dos minutos");
            ov.quitarVelo();
            rellenar();
          }
        } else {
          const std::string answer = id.substr(9), key = prefs::keyOfScreen(st.pantalla);
          hdrStop();
          std::string foot = idioma::tr("la prueba terminó sin respuesta"), e;
          if (answer != "salir" && !hdreyes::tell(key, answer == "si")) foot = idioma::trf("no se pudo guardar: {}", {"hdr-ojos"});
          else if (answer == "si") foot = ajuste::fijarEnServeConf("hdr_sin_mezcla", "si", &e) ? std::string(idioma::tr("«HDR sin mezclar los ojos» queda encendido: se aplica desde el siguiente vídeo")) : idioma::trf("no se pudo guardar: {}", {e});
          else if (answer == "no") foot = idioma::tr("este monitor no lo necesita: no se vuelve a ofrecer");
          std::printf("[ajustes] hdr test: %s on %s\n", answer.c_str(), key.c_str());
          std::fflush(stdout);
          hdrLeave(foot);
        }
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelItem && g.item >= 0 && (size_t)g.item < ids.size() && ids[(size_t)g.item] == "vista_reescalado") {
        /* (v1.18) the upscaling preview: the panel in its column and the video in sight, split by a line */
        if (st.vistaEfectos || st.vistaEnVivo) {
          const bool poner = !st.vistaReescalado;
          st.vistaReescalado = poner, st.vistaEfectos = poner;
          st.desplegado = -1;
          st.corrida = 0.0f;
          if (poner) ov.quitarVelo();
          else if (quiereVelo && !st.fijado) ov.showPanel(grande, true);
          st.pie = idioma::tr(poner ? "vista previa: a la izquierda el vídeo como llega, a la derecha reescalado" : "vista previa quitada");
          std::printf("[ajustes] vista previa del reescalado %s\n", poner ? "puesta" : "quitada");
          std::fflush(stdout);
          rellenar();
          repintar = true;
        }
      } else if (g.tipo == (int)Hud::HitPanelItem && g.item >= 0 && (size_t)g.item < ids.size() && ids[(size_t)g.item] == "vista_profundidad") {
        /* (v1.18) Efectos' depth view (ShaderHub): the panel in its column, as with the preview, and the viewer shows its
           depth map (the order `ver_profundidad`) instead of the game with its effects */
        if (!st.vistaProfundidad && !shaderhub::kDepthConverter) {
          st.pie = idioma::tr("Esta compilación no incluye el conversor de profundidad.");
          repintar = true;
        } else if (st.vistaEfectos || st.vistaEnVivo) {
          const bool poner = !st.vistaProfundidad;
          const bool habiaColumna = st.vistaEfectos;
          const bool columna = columnPage(5);   /* (2.2) Efectos lives in the column: only the view changes */
          st.vistaProfundidad = poner;
          if (!columna) st.vistaEfectos = poner;
          st.desplegado = -1;
          st.corrida = 0.0f;
          std::string e;
          if (!ajuste::escribir(std::map<std::string, double>(), std::string(), {{"ver_profundidad", poner ? "1" : "0"}}, &e))
            std::fprintf(stderr, "[ajustes] vista de profundidad: %s\n", e.c_str());
          if (poner && !habiaColumna) ov.quitarVelo();
          else if (!poner && !columna && quiereVelo && !st.fijado) ov.showPanel(grande, true);
          st.pie = idioma::tr(poner ? "vista de profundidad: el mapa que leen los efectos, a pantalla completa" : "vista de profundidad quitada");
          std::printf("[ajustes] vista de profundidad (efectos) %s\n", poner ? "puesta" : "quitada");
          std::fflush(stdout);
          rellenar();
          repintar = true;
        }
      } else if ((g.tipo == (int)Hud::HitPanelDebugView && desktopSessionNow()) ||
                 (g.tipo == (int)Hud::HitPanelItem && g.item >= 0 && (size_t)g.item < ids.size() && ids[(size_t)g.item] == "desktop-depth-preview")) {
        /* (3.1) also the 3D page's «Vista de depuración», on the desktop (flat or Full 3D) */
        if (!g.soltado) continue;
        const bool fromRow = g.tipo == (int)Hud::HitPanelItem;
        /* The desktop's depth view is drawn beneath this layer, by the service or by the Full 3D viewer. The panel steps
           aside into its column on the left, as with a video's, and unticking brings the whole menu back. (Closing the
           panel here left the view with no way back to the menu.) The order names the state, not a toggle: the hub
           file and the viewer's state take up to a second to follow */
        const bool show = desktopDebugColumn ? !st.depuracion : fromRow ? !st.items[(size_t)g.item].valor : !prefs::desktopDepthVisible(ajuste::leerEstadoHub(), ov.connector());
        /* A service or a viewer still running from before this version (a package updated without restarting them) only
           knows the toggle: they are told apart by the image blend, which only the new ones publish */
        const auto hubNow = ajuste::leerEstadoHub();
        const auto session = hubNow.find("sesion");
        const auto viewerOutput = hubNow.find("runtime_output");
        const bool viewerDraws = session != hubNow.end() && session->second == "full3d" &&
                                 viewerOutput != hubNow.end() && viewerOutput->second == ov.connector();
        const bool namesState = viewerDraws ? ajuste::leerEstado().count("depth_blend") != 0
                                            : hubNow.count("desktop_depth_blend") != 0;
        std::string error;
        if (ajuste::escribir({}, {}, {{"depth_comparison", (!namesState ? "panel:" : show ? "show:" : "hide:") + ov.connector()}}, &error)) {
          desktopDebugAt = reloj();
          if (fromRow) st.items[(size_t)g.item].valor = show;
          if (desktopDebugColumn) {
            st.depuracion = show;
            st.desplegado = -1;
            st.corrida = 0.0f;
            if (show) ov.quitarVelo();
            else if (quiereVelo && !st.fijado) ov.showPanel(grande, true);
          }
          st.pie = idioma::tr(show ? "vista de depuración: imagen a la izquierda, mapa a la derecha"
                                   : "vista de depuración quitada");
          std::printf("[settings] desktop depth view %s on %s\n", show ? "shown" : "hidden", ov.connector().c_str());
          std::fflush(stdout);
          miradaRend = reloj();
          rellenar();
        } else {
          st.pie = idioma::trf("no se pudo guardar: {}", {error});
        }
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelDebugView ||
                 (g.tipo == (int)Hud::HitPanelItem && g.item >= 0 && (size_t)g.item < ids.size() && ids[(size_t)g.item] == "depuracion")) {
        /* (v1.16) the debug view: the viewer shows its depth map (the order `ver_profundidad`, what Ctrl+Shift+9 does) and
           the panel leaves only the two network lists in a column on the left, without a veil and with the keyboard on
           demand, to try them with the video in sight. Removed, everything comes back */
        st.depuracion = !st.depuracion;
        st.desplegado = -1;
        st.corrida = 0.0f;
        std::string e;
        if (!ajuste::escribir(std::map<std::string, double>(), std::string(), {{"ver_profundidad", st.depuracion ? "1" : "0"}}, &e))
          std::fprintf(stderr, "[ajustes] vista de depuracion: %s\n", e.c_str());
        if (st.depuracion) ov.quitarVelo();
        else if (quiereVelo && !st.fijado) ov.showPanel(grande, true);
        st.pie = idioma::tr(st.depuracion ? "vista de depuración: prueba las redes con el vídeo a la vista" : "vista de depuración quitada");
        std::printf("[ajustes] vista de depuracion %s\n", st.depuracion ? "puesta" : "quitada");
        std::fflush(stdout);
        miradaRend = reloj();
        rellenar();
        repintar = true;
      } else if (g.tipo == (int)Hud::HitPanelItem && g.item >= 0 && ((size_t)g.item < ids.size() || (g.item >= Hud::kGamesRow && (size_t)(g.item - Hud::kGamesRow) < st.gamesIds.size()))) {
        std::string aviso;
        bool cerrar = false;
        std::string id = g.item >= Hud::kGamesRow ? st.gamesIds[(size_t)(g.item - Hud::kGamesRow)] : ids[(size_t)g.item];   /* (v1.89) */
        int subA = g.sub;
        /* (v1.16) a networks' drop-down: its box opens or closes it; an option (sub 100 + k) does what its checkbox does,
           whose order goes behind the id's head (the k-th one, separated by \x1f). The one already set, nothing */
        bool seguir = true;
        if (id.rfind("lista:", 0) == 0) {
          repintar = true;
          if (g.sub >= 50 && g.sub < 100 && g.sub != 51) {
            seguir = false;   /* (v1.18) the background or a scroll button of the grouped drop-down: nothing (51, its cross, closes it) */
          } else if (g.sub < 100) {
            st.desplegado = st.desplegado == g.item ? -1 : g.item;
            st.despCorrida[0] = st.despCorrida[1] = 0.0f;   /* (v1.18) by groups: it opens from the top */
            std::printf("[ajustes] %s %s\n", id.substr(0, id.find('\x1f')).c_str(), st.desplegado >= 0 ? "abierto" : "cerrado");
            std::fflush(stdout);
            seguir = false;
          } else {
            const int k = g.sub - 100;
            st.desplegado = -1;
            std::vector<std::string> partes;
            for (size_t a = 0; a <= id.size();) {
              size_t b = id.find('\x1f', a);
              if (b == std::string::npos) b = id.size();
              partes.push_back(id.substr(a, b - a));
              a = b + 1;
            }
            if (k == st.items[(size_t)g.item].elegido || k < 0 || (size_t)k + 1 >= partes.size()) seguir = false;
            else id = partes[(size_t)k + 1], subA = 0;
          }
        } else if (g.item < Hud::kGamesRow && (size_t)g.item < st.items.size() && st.items[(size_t)g.item].tipo == Hud::ItemPanel::Desplegable) {
          /* (2.0) the other drop-downs (Fondos' videos, its other scenes and the originals, and the lists of its preview's column): the box
             opens or closes it, and option k is the row's own choice k, as a row of options gives it. Before, only the networks' ones opened:
             a click on these went to the row as if its first option had been picked */
          const Hud::ItemPanel &it = st.items[(size_t)g.item];
          repintar = true;
          if (g.sub < 100) {
            st.desplegado = st.desplegado == g.item ? -1 : g.item;
            st.despCorrida[0] = st.despCorrida[1] = 0.0f;
            seguir = false;
          } else {
            const int k = g.sub - 100;
            st.desplegado = -1;
            const bool grey = k >= 0 && (size_t)k < it.estadosOpc.size() && it.estadosOpc[(size_t)k] == 2;
            if (k < 0 || (size_t)k >= it.opciones.size() || k == it.elegido || grey) seguir = false;
            else subA = k;
          }
        }
        if (seguir && id.rfind("gamepad:", 0) == 0) {
          const auto &buttons = padprofiles::kRemappable;
          if (id == "gamepad:profile" && subA >= 0 && subA < padprofiles::kViews) {
            st.gamepadProfile = subA;
          } else if (id == "gamepad:action" && subA >= 0 && (size_t)subA < buttons.size()) {
            st.gamepadAction = buttons[subA];
          } else if (id == "gamepad:test" && pads) {
            if (st.gamepadTesting) {
              st.gamepadTesting = false;
              waitForTestRelease = true;
            } else {
              // A mouse-opened panel takes input only for the explicit test.
              pads->grab(true);
              if (pads->snapshot().grabbed) {
                pads->settle();
                st.gamepadTesting = true;
                waitForTestRelease = false;
              } else {
                if (!padHere) pads->grab(false);
                st.pie = idioma::tr("El hub está esperando el control del mando");
              }
            }
            testBackAt = -1.0;
            guideTap = {};
            if (padPointerDown) {
              ov.ratonPrueba(-1, st.padPointerX, st.padPointerY);
              padPointerDown = false;
            }
          } else if (id == "gamepad:rumble" && pads) {
            st.pie = pads->testRumble() ? idioma::tr("Vibración enviada") : idioma::tr("No se pudo iniciar la vibración");
          } else if (id == "gamepad:reset" || (id == "gamepad:binding" && subA >= 0 && (size_t)subA < buttons.size())) {
            const auto profile = static_cast<padprofiles::View>(st.gamepadProfile);
            pad::Bindings mapping;
            if (id == "gamepad:binding") {
              mapping = gamepadProfiles[profile];
              mapping.bind(static_cast<pad::Button>(st.gamepadAction), buttons[subA]);
            }
            std::string error;
            if (padprofiles::save(profile, mapping, &error)) {
              gamepadProfiles[profile] = mapping;
              st.pie = idioma::tr("Perfil guardado");
            } else {
              st.pie = idioma::trf("no se pudo guardar: {}", {error});
            }
          }
          rellenar();
          repintar = true;
        } else if (seguir && id == "wall:monitor") {
          /* (2.2) Fondos' «Monitor» row, in its column, where the top bar is not in sight: what clicking that screen there does */
          Overlay::Golpe gg = g;
          gg.tipo = (int)Hud::HitPanelPantalla, gg.item = -1, gg.sub = subA;
          golpesGuion.push_back(gg);
        } else if (seguir) {
        const bool cambio = prefs::aplicar(id, subA, g.frac, g.soltado, juegos, &aviso, &cerrar);
        /* (v1.15) the gear of a cover or a game in Integraciones' list: to that tab, at the top */
        if (st.pestana == 1) gamesAt = st.corrida;
        if (const int k = prefs::takeHeadCalibration(); k > 0) calStart(k);   /* (3.0.44) */
        if (const int p = prefs::tomarPestana(); p >= 0 && !(p == 2 && sinIntegraciones && !sobreVideoPanel)) {
          if (Hud::isPage(p) && !Hud::isPage(st.pestana)) st.pageFrom = st.pestana;   /* (2.2) a cover's effects: back to Juegos */
          openTab(p);
        }
        if (!aviso.empty()) st.pie = aviso;
        if (cambio) {
          if (id == "wall:page" || id == "efx:tab") st.corrida = 0.0f;   /* (2.7.0) Efectos' two tabs too: each from its top */
          if (id.rfind("ajustes:", 0) == 0) st.corrida = 0.0f, st.padHit = (int)Hud::HitNone, st.padItem = -1;   /* (3.0.30) a section opens at its top */
          if (id == "mando" || id == "mando_confirmar") padLooked = -2.0;
          std::printf("[ajustes] %s%s%s\n", id.c_str(), aviso.empty() ? "" : " · ", aviso.c_str());
          std::fflush(stdout);
          rellenar();
        }
        if (cambio || !aviso.empty()) repintar = true;
        if (cerrar) cerrarEn = reloj() + 1.2;   /* to give time to read «arrancando ...» */
        }
      }
    }
    /* The panel can read the controller while the active window keeps the keyboard. */
    ov.modoTeclado(panelKeyboardMode());
    /* the keyboard: with a shortcut waiting, the combination goes to it; otherwise, Esc closes the panel (and the other
       keys stay here: the game underneath does not get them) */
    {
      std::string combo, texto;
      auto tomaTecla = [&] {
        if (teclasGuion.empty()) return ov.takeTecla(combo, texto);
        combo = teclasGuion.front().first, texto = teclasGuion.front().second;
        teclasGuion.pop_front();
        return true;
      };
      while (tomaTecla()) {
        /* (v1.15) typing in an Integraciones field, the keys go to it (Esc stops typing, it does not close) */
        if (prefs::editandoTexto()) {
          std::string aviso;
          if (prefs::teclaTexto(combo, texto, juegos, &aviso)) {
            if (!aviso.empty()) st.pie = aviso;
            rellenar();
            repintar = true;
          }
          continue;
        }
        /* those only good for typing (a letter with an accent, Backspace, Return, Tab) are not shortcuts */
        if (combo.empty() || combo == "Backspace" || combo == "Return" || combo == "Tab") continue;
        if (!prefs::capturando().empty()) {
          std::string aviso;
          if (prefs::teclaCapturada(combo, &aviso)) {
            if (!aviso.empty()) st.pie = aviso;
            std::printf("[ajustes] atajo: %s · %s\n", combo.c_str(), aviso.c_str());
            std::fflush(stdout);
            rellenar();
            repintar = true;
          }
        } else if (combo == "F9" && st.pestana == 5) {
          /* (2.7.3) Efectos over a game that has Neural Forge and SpatialHub's renderer both loaded: F9 alternates the one that acts */
          std::string notice;
          if (prefs::neuralToggle(&notice)) {
            if (!notice.empty()) st.pie = notice;
            rellenar();
            repintar = true;
          }
        } else if (combo == "Escape" && cal.mode) {   /* (3.0.44) */
          calStop("left with Esc");
          repintar = true;
        } else if (combo == "Return" && cal.mode && st.headCal.result) {
          calStart(2);
          repintar = true;
        } else if (combo == "Escape") {
          if (st.picker.on) {   /* (2.8.2) the plugin picker, as «Ahora no»: the panel stays */
            prefs::pickerAnswer(st, (int)Hud::HitPickerSkip, -1, nullptr);
            repintar = true;
          } else if (st.makoOffer.on) {   /* (1.98) the MAKO FG offer's card, as its second button: the panel stays */
            makooffer::answer(st.makoOffer, false, &makoAsked);
            repintar = true;
          } else if (st.menuIdioma || st.desplegado >= 0 || st.teselaMenu >= 0 || st.chipMenu >= 0) {
            st.menuIdioma = false;
            st.desplegado = -1;
            st.teselaMenu = -1;
            st.chipMenu = -1;
            repintar = true;
          } else if (st.pestana == 3 && st.reportPage) {   /* (3.0.56) the report's page: back to Ajustes */
            reportBack();
            repintar = true;
          } else if (st.pestana == 5 && prefs::closeNeuralPassPage()) {   /* (3.1) a pass's page: back to the neural tab */
            rellenar();
            repintar = true;
          } else if (st.pestana == 3 && !st.settingsSection.empty()) {   /* (3.0.30) Ajustes' list: back to its tiles */
            settingsHome();
            repintar = true;
          } else {
            g_cierraPanel = 1;
          }
        }
      }
    }
    /* the language changed (through the globe or through Programa's row): the letter atlas is remade with the new
       language's (Chinese and Japanese bring their own) and the rows are written again */
    if (idioma::actual() != idiomaDelAtlas) {
      idiomaDelAtlas = idioma::actual();
      std::string e;
      if (!ov.hud().buildAtlas(&e)) std::fprintf(stderr, "[ajustes] atlas: %s\n", e.c_str());
      if (!keepWindowFocus && panelPreferences.read().enBarraTareas) ov.ponEntradaBarra(idioma::trf("{} — Ajustes", {marca::nombre(st.sin3D)}));
      std::printf("[ajustes] idioma: %s\n", idioma::codigo(idiomaDelAtlas));
      std::fflush(stdout);
      rellenar();
      repintar = true;
    }
    /* (v1.38) the FPS box's preview: its menu is open. What is watched, read once per second */
    {
      const bool open = st.teselaMenu >= 0 && (size_t)st.teselaMenu < st.teselas.size() && st.teselas[(size_t)st.teselaMenu].id == "fps_juego";
      previewReadings.pedir(open);
      if (st.previewFps != open) st.previewFps = open, previewSeen = -1, repintar = true;
      if (open && (repintar || previewReadings.vuelta() != previewSeen)) {
        previewSeen = previewReadings.vuelta();
        std::set<std::string> chosen;
        static const char *const kStyles[] = {"completo", "pastilla", "cuadrado", "compacto", "basico"};
        for (size_t k = 0; k < menuClaves.size() && k < st.menuMarcadas.size(); k++) {
          if (!st.menuMarcadas[k]) continue;
          if (menuClaves[k].rfind("estilo:", 0) != 0) {
            chosen.insert(menuClaves[k]);
            continue;
          }
          for (int s = 0; s < 5; s++)
            if (menuClaves[k].substr(7) == kStyles[s]) st.previewStyle = s;
        }
        const auto keys = atajos::combos();
        st.mouseKey = keys.count("raton") ? keys.at("raton") : std::string();
        /* (v1.40) with a session open, the viewer's own figures (`cuadro_fps` in `estado`), and over a video its box */
        Hud::State::FpsLive live;
        live.mode = sobreVideoPanel ? 3 : 2;
        if (haySesion) {
          const auto viewer = ajuste::leerEstado();
          int mode = 0, measured = 0, inGame = 0, on = 0, mult = 0, adaptive = 0, pill2D = 0;
          float game = 0.0f, layer = 0.0f, real = 0.0f, generated = 0.0f, screen = 0.0f, scale = 0.0f;
          const auto it = viewer.find("cuadro_fps");
          if (it != viewer.end() &&
              std::sscanf(it->second.c_str(), "%d %f %f %d %f %f %d %d %d %d %f %d %f", &mode, &game, &layer, &measured, &real,
                          &generated, &inGame, &on, &mult, &adaptive, &screen, &pill2D, &scale) == 13) {
            live.scale = scale;
            const auto confirmed = viewer.find("fps_screen_confirmed");
            if (confirmed != viewer.end() && confirmed->second == "1") {
              live.fg.screenTotal = screen;
              const auto classified = viewer.find("fps_screen_classified");
              live.fg.screenConfirmed = classified == viewer.end() || classified->second == "1";
            }
            const auto simulation = viewer.find("game_simulation_fps");
            if (simulation != viewer.end())
              std::sscanf(simulation->second.c_str(), "%f", &live.fg.gameSimulationFps);
            const auto gameOutput = viewer.find("game_output_fps");
            if (gameOutput != viewer.end())
              std::sscanf(gameOutput->second.c_str(), "%f", &live.fg.gameOutputFps);
            const auto gameGenerated = viewer.find("game_generated_fps");
            if (gameGenerated != viewer.end())
              std::sscanf(gameGenerated->second.c_str(), "%f", &live.fg.gameGeneratedFps);
            const auto latency = viewer.find("viewer_latency_ms");
            if (live.fg.screenConfirmed && latency != viewer.end())
              std::sscanf(latency->second.c_str(), "%f", &live.fg.viewerLatencyMs);
            if (mode > 0 || measured || real > 0.5f) {
              live.on = true, live.mode = mode, live.game = game, live.layer = layer, live.pill2D = pill2D != 0;
              live.fg.medida = measured != 0, live.fg.reales = real, live.fg.generados = generated, live.fg.enJuego = inGame != 0;
              live.fg.puesta = on != 0, live.fg.multiplicador = mult, live.fg.adaptativa = adaptive != 0, live.fg.enPantalla = screen;
            }
          }
        }
        st.previewLive = live;
        st.previewRows = filasMonitor(previewReadings.ultima(), chosen, !live.on ? 60.0f : live.mode != 0 ? live.game : 0.0f);
        repintar = true;
      }
    }
    /* (2.2) the Full 3D hint: it comes out once nothing else is up (the MAKO FG offer goes first), where Full 3D can be used and while it is
       off. Seen = painted: then it is noted and not shown again. Pointing at the chip (Full 3D's switch comes out under it, which is what
       the hint asks for) or turning Full 3D on puts it away */
    if (full3dHintDue && !st.makoOffer.on && st.full3dCan && (!st.full3dOn || full3dhint::forced())) {
      full3dHintDue = false;
      st.full3dHint = true;
      repintar = true;
    }
    if (st.full3dHint && !full3dHintMarked && ov.hud().full3dHintShown()) {
      full3dHintMarked = true;
      full3dhint::markShown();
      std::printf("[ajustes] Full 3D hint shown; noted in %s\n", full3dhint::markPath().c_str());
      std::fflush(stdout);
    }
    if (st.full3dHint && (ov.hud().full3dDropShown() || (st.full3dOn && !full3dhint::forced()))) {
      st.full3dHint = false;
      repintar = true;
      std::printf("[ajustes] Full 3D hint: put away (%s)\n", st.full3dOn ? "Full 3D mode is on" : "its switch is out under the chip");
      std::fflush(stdout);
    }
    /* (2.8.2) the plugin picker, four times per second: its downloads' bars and ends, and a model that waited for the neural plugin.
       It goes on after the card closes, while something waits */
    if (reloj() - pickerLooked >= 0.25) {
      pickerLooked = reloj();
      if (prefs::pickerTick(st)) repintar = true;
    }
    /* (1.98) the MAKO FG offer while its installation runs: its bar and how it ended, four times per second */
    if (st.makoOffer.on && st.makoOffer.phase == Hud::State::MakoOffer::Downloading && reloj() - makoLooked >= 0.25) {
      makoLooked = reloj();
      if (makooffer::follow(st.makoOffer, mako::leerInstalacion(), makoAsked, (long)::time(nullptr))) {
        repintar = true;
        if (st.makoOffer.phase != Hud::State::MakoOffer::Downloading) {
          std::printf("[ajustes] MAKO FG offer: the installation ended: %s\n",
                      st.makoOffer.phase == Hud::State::MakoOffer::Installed ? "installed" : st.makoOffer.error.c_str());
          std::fflush(stdout);
          rellenar();
        }
      }
    }
    /* the performance tab refreshes itself, once per second */
    /* (3.0.44) Ajustes: every second only where figures change (the cards in Pantalla y 3D and Offload); its tiles every 5 s */
    /* (3.0.56) in its list, while those sections are in sight */
    const bool liveSettings = st.pestana != 3 || (!st.settingsSection.empty() && (st.settingsHere == "display" || st.settingsHere == "offload"));
    /* (3.0.56) answers asked apart came (Complementos' package manager, the cards' figures): in with them */
    if (prefs::answersCame() && st.pestana == 3 && !st.settingsSection.empty()) {
      rellenar();
      repintar = true;
    }
    if ((st.pestana == 3 || st.pestana == 6 || st.depuracion) && reloj() - miradaRend >= (liveSettings ? 1.0 : 5.0)) {   /* Programa carries the performance; (v1.16) the debug view, the network's part */
      miradaRend = reloj();
      rellenar();
      repintar = true;
    }
    /* The desktop's depth view also opens and closes outside the panel (B on the controller, Ctrl+Shift+9, a game taking
       the screen): the column follows it. After a click here the published state needs a moment to catch up */
    if (st.onDesktop && (st.pestana == 3 || st.depuracion) && reloj() - desktopDebugLooked >= 0.5 &&
        reloj() - desktopDebugAt >= 2.5) {
      desktopDebugLooked = reloj();
      const auto row = std::find(ids.begin(), ids.end(), "desktop-depth-preview");
      if (row != ids.end()) {
        const auto hub = ajuste::leerEstadoHub();
        const bool visible = prefs::desktopDepthVisible(hub, ov.connector());
        if (desktopDebugColumn && visible != st.depuracion) {
          st.depuracion = visible;
          st.desplegado = -1;
          st.corrida = 0.0f;
          if (visible) ov.quitarVelo();
          else if (quiereVelo && !st.fijado) ov.showPanel(grande, true);
          st.pie = idioma::tr(visible ? "vista de depuración: imagen a la izquierda, mapa a la derecha"
                                      : "vista de depuración quitada");
          std::printf("[settings] desktop depth view %s outside the panel\n", visible ? "shown" : "hidden");
          std::fflush(stdout);
          rellenar();
          repintar = true;
        } else if (auto &item = st.items[static_cast<size_t>(row - ids.begin())]; item.valor != visible) {
          item.valor = visible;
          repintar = true;
        }
      }
    }
    /* (2.7.5) the desktop's page with Full 3D mode on this screen: the Full 3D viewer is underneath and paints the preview
       with its line, as a game's viewer does (Rodolfo: «que haya un menú de efectos con preview ya funcionando en el
       escritorio, por lo mismo de que ya corre el neural»). Its left side is the desktop as it is captured and its right
       side has the neural pass; the triggers and the mouse move the line. The hub file is read once a second */
    {
      static double full3dLooked = -10.0;
      static bool full3dHere = false;
      if (reloj() - full3dLooked >= 1.0) {
        full3dLooked = reloj();
        const auto hubNow = ajuste::leerEstadoHub();
        const auto session = hubNow.find("sesion");
        const auto output = hubNow.find("runtime_output");
        full3dHere = session != hubNow.end() && session->second == "full3d" && output != hubNow.end() && output->second == ov.connector();
      }
      const bool live = viewerUnderPanel || (prefs::desktopEffectsPage() && full3dHere);
      if (live != st.vistaEnVivo) {
        st.vistaEnVivo = live;
        std::printf("[settings] desktop effects preview %s\n", live ? "on the Full 3D viewer" : "off");
        std::fflush(stdout);
        rellenar();
        repintar = true;
      }
    }
    /* (v1.25) ShaderBeam's debug view, from the panel (Rodolfo: «dentro del menu la que abre tampoco es muy funcional»: the
       whole panel covered it, and with the effects preview it was not seen either, as that one does not carry the beam). In
       «Otros efectos», with ShaderBeam and its debug view on and a session underneath, the panel goes to its column (only
       with ShaderBeam's part) and the rest is the viewer as it is, with the line dragged from here. On removing it, on
       changing page or tab, the whole panel comes back. (v1.69) over a video, where it is only in this column, removing it stays in
       the column */
    {
      const bool quiere = st.pestana == 5 && st.marco && st.vistaEnVivo && prefs::hazALaVista();
      if (quiere != st.vistaHaz) {
        st.vistaHaz = quiere;
        st.desplegado = -1;
        st.corrida = 0.0f;
        if (quiere) {
          if (st.vistaProfundidad) {   /* the depth one was on: it moves to this one */
            st.vistaProfundidad = false;
            std::string e;
            ajuste::escribir(std::map<std::string, double>(), std::string(), {{"ver_profundidad", "0"}}, &e);
          }
          st.vistaEfectos = true;
          ov.quitarVelo();
          st.pie = idioma::tr("vista de depuración: a la izquierda de la raya sin ShaderBeam, a la derecha con él");
        } else if (st.vistaEfectos && !columnPage(5) && !(st.pestana == 5 && prefs::debugOnlyInColumn())) {
          st.vistaEfectos = false;
          if (quiereVelo && !st.fijado) ov.showPanel(grande, true);
        }
        std::printf("[ajustes] vista de depuracion de ShaderBeam %s\n", quiere ? "a la vista" : "quitada de la vista");
        std::fflush(stdout);
        rellenar();
        repintar = true;
      }
    }
    /* (2.7.5) above the preview line's signs, what it costs now (Rodolfo: «que se vean los FPS en la vista previa»): the frames per second
       the viewer takes from the game or the video (its `cuadro_fps` in `estado`) and, when the viewer's neural pass acts on them, its time
       on the card. Twice a second, only while the line is up */
    {
      static double looked = -10.0;
      const bool lineUp = st.vistaEfectos && st.vistaEnVivo && !st.vistaHaz;
      if (!lineUp && !st.vistaMedida.empty()) st.vistaMedida.clear(), repintar = true;
      if (lineUp && reloj() - looked >= 0.5) {
        looked = reloj();
        std::string said;
        const auto viewer = ajuste::leerEstado();
        int mode = 0, measured = 0;
        float game = 0.0f, layer = 0.0f, real = 0.0f;
        if (const auto it = viewer.find("cuadro_fps");
            it != viewer.end() && std::sscanf(it->second.c_str(), "%d %f %f %d %f", &mode, &game, &layer, &measured, &real) == 5) {
          const float fps = mode > 0 && game > 0.5f ? game : real;
          if (fps > 0.5f) said = idioma::trf("{} cuadros/s", {std::to_string((int)std::lround(fps))});
        }
        const neuralviewer::Status nv = neuralviewer::statusNow();
        if (nv.found && nv.enabled && nv.network == "ready" && nv.networkMs > 0.0 && nv.lastRan >= 0.0 && nv.lastRan < 2.0) {
          char ms[32];
          std::snprintf(ms, sizeof ms, "%.1f", nv.networkMs);
          for (char &c : ms)
            if (c == '.') c = idioma::decimal();
          said += (said.empty() ? "" : " · ") + idioma::trf("modelo {} ms", {std::string(ms)});
        } else if (nv.found && nv.enabled && (nv.network == "failed" || nv.network == "unavailable")) {
          said += (said.empty() ? "" : " · ") + std::string(idioma::tr("Renderizado neuronal apagado"));
        }
        if (said != st.vistaMedida) st.vistaMedida = said, repintar = true;
      }
    }
    /* (v1.18) the effects preview: what the last drawing left (where the game goes and the line), to the viewer, on
       changing and every second; unticked, it is released and the viewer runs nothing for it */
    {
      static std::string publicado;
      static double cuando = -10.0;
      float x = 0, y = 0, w = 0, h = 0, c = 0;
      /* (v1.18) with the depth one, the screen is the map's; and the upscaling's, in its tab */
      /* (v1.23) and the depth one too, with its line: on the left the image (the viewer copies it) and on the right the
         map, which is what the weave paints */
      const bool hay = (st.pestana == 5 || (st.pestana == 2 && st.vistaReescalado)) && st.vistaEfectos && ov.hud().vistaPantalla(&x, &y, &w, &h, &c);
      /* (v1.25) ShaderBeam's (modo 2): nothing is copied; what the column leaves visible goes, and the line */
      /* (3.0.32) two models on the neural line (their names on its signs): the effects on both sides (mode 3), only the model differs */
      int modoV = 0;
      if (hay && st.vistaHaz) modoV = 2;
      else if (hay && st.vistaProfundidad) modoV = 1;
      else if (hay && st.pestana == 5) modoV = st.vistaIzq.empty() ? efectos::kEffectsPanelWipe : 3;
      if (modoV == 2) {
        const float orilla = std::max(0.0f, std::min(0.9f, ov.hud().vistaOrilla()));
        x = orilla, w = 1.0f - orilla;
      }
      char b[128] = "";
      if (hay) std::snprintf(b, sizeof b, "%.4f %.4f %.4f %.4f %.4f %d", x, y, w, h, c, modoV);
      if (b != publicado || (hay && reloj() - cuando >= 1.0)) {
        if (hay) efectos::pedirVista(x, y, w, h, c, modoV);
        else if (!publicado.empty()) efectos::soltarVista();
        publicado = b, cuando = reloj();
      }
      /* (2.7.0) and the same line to the neural rendering inside the game (prefs::neuralPreviewLine): where it is in the game's
         picture, which the viewer paints over that whole rectangle (a game as wide as its screen) */
      prefs::neuralPreviewLine(hay && (modoV == efectos::kEffectsPanelWipe || modoV == 3) && st.pestana == 5 && w > 0.0f, w > 0.0f ? std::clamp((c - x) / w, 0.0f, 1.0f) : 0.5f);
    }
    /* (2.2) Efectos and Fondos live in the column on the left, with their preview always on in the rest of the screen (Rodolfo: «find a way for
       the preview to be on by default there and integrated to the other options, like the options being moved to the left side and a back
       buttonn for the general hub same as effects, actually restructure both to be like that, no more preview button, all in a left panel»).
       Before, each had a «Vista previa» checkbox that took the panel there. Here, on going in (a tab, the controller's LB/RB, the panel opened
       on them) the column comes out, and on going to another tab it goes away and the panel comes back whole. Fondos' screen saver runs under
       the column while it is on and ready (prefs::saverPreview); without it the desktop is seen, with its wallpaper */
    if (st.pestana != 5 && st.pestana != 6) tabBeforeColumn = st.pestana, st.chipPage = -1;
    if (columnPage(5) && !st.vistaEfectos) {
      st.vistaEfectos = true, st.desplegado = -1, st.corrida = 0.0f;
      ov.quitarVelo();
      std::printf("[ajustes] effects in the column, with their preview\n");
      std::fflush(stdout);
      rellenar();
      repintar = true;
    } else if (st.vistaEfectos && st.pestana != 5 && !(st.pestana == 2 && st.vistaReescalado)) {   /* a tab changed without openTab */
      st.vistaEfectos = false;
      if (st.vistaProfundidad) {
        st.vistaProfundidad = false;
        std::string e;
        ajuste::escribir(std::map<std::string, double>(), std::string(), {{"ver_profundidad", "0"}}, &e);
      }
      if (quiereVelo && !st.fijado) ov.showPanel(grande, true);
      rellenar();
      repintar = true;
    }
    if (columnPage(6) != st.vistaFondos) {
      st.vistaFondos = columnPage(6), st.desplegado = -1, st.corrida = 0.0f;
      if (st.vistaFondos) ov.quitarVelo();
      else if (quiereVelo && !st.fijado) ov.showPanel(grande, true);
      std::printf("[ajustes] wallpapers %s\n", st.vistaFondos ? "in the column, with the screen saver's preview" : "left");
      std::fflush(stdout);
      rellenar();
      repintar = true;
    }
    prefs::saverPreview(st.vistaFondos);
    /* (2.7.3) the hand-over between Neural Forge and SpatialHub's renderer ended (it runs on a thread of its own): its result, and the rows again */
    {
      std::string handed;
      if (prefs::takeNeuralNotice(&handed)) {
        st.pie = handed;
        rellenar();
        repintar = true;
      }
    }
    /* (2.7.5) the neural models program: an import, a download or a removal that ended, and the list read while «MODELOS» is open */
    {
      std::string told;
      if (prefs::neuralModelsTick(st.pestana == 5, &told)) {
        if (!told.empty()) st.pie = told;
        rellenar();
        repintar = true;
      }
    }
    /* (v1.18) Efectos, every second: that of the public sources being checked or downloaded apart */
    if (st.pestana == 5 && reloj() - miradaRend >= 1.0) {
      static std::string firmaEfx;
      miradaRend = reloj();
      std::string f = prefs::firmaEfectos() + prefs::hazAutoFirma(st);
      if (f != firmaEfx) {
        firmaEfx = std::move(f);
        rellenar();
        repintar = true;
      }
    }
    /* (1.98) Juegos, every two seconds: a store's session or library that changed (accounts.h: the refresh runs in a process of its
       own and leaves its files); the games are read again with their covers */
    {
      static double lookedStores = 0.0;
      static std::string storesSeen = accounts::signature();
      /* (1.98) an install's progress: only the rows (its bar), without reading the covers again, every second */
      static double lookedProgress = 0.0;
      static std::string progressSeen;
      if ((st.pestana == 1 || st.halves) && reloj() - lookedProgress >= 1.0) {
        lookedProgress = reloj();
        std::string f = accounts::progressSignature();
        if (f != progressSeen) {
          progressSeen = std::move(f);
          rellenar();
          repintar = true;
        }
      }
      if ((st.pestana == 1 || st.halves) && reloj() - lookedStores >= 2.0) {
        lookedStores = reloj();
        std::string f = accounts::signature();
        if (f != storesSeen) {
          storesSeen = std::move(f);
          juegos = prefs::allGames(conCaratulas);
          rellenar();
          repintar = true;
        }
      }
    }
    /* (3.1) a field started or ended being typed in: the keyboard of the controller is asked for or let go, and if it was closed with its own
       buttons the typing ends there (the field keeps the focus ring) */
    {
      const std::string editing = prefs::editandoTexto() ? prefs::idEditando() : std::string();
      if (!pads && editing.empty() && padKbField.empty()) {
        /* nothing to do: the controller mode is off and no field was open */
      } else {
        const bool closed = padKbRoute.state(padKb.shown(), !editing.empty()) || padKbClosed;
        padKbClosed = false;
        if (closed && !editing.empty()) {
          std::string notice;
          prefs::terminarTexto(juegos, &notice);
          if (!notice.empty()) st.pie = notice;
          std::printf("[teclado] the keyboard was closed: what was typed in the field is kept\n");
          std::fflush(stdout);
          rellenar();
          repintar = true;
        } else if (editing != padKbField) {
          if (!padKbField.empty()) {
            if (padKbRoute.ended() == padtextkb::Ask::Hide) padKb.hide();
          }
          if (!editing.empty()) {
            const padtextkb::Ask ask = padKbRoute.begun(golpeDelMando ? padtextkb::Origin::Pad : padtextkb::Origin::Pointer, padKb.linked(), reloj());
            if (ask == padtextkb::Ask::Show) padKb.show();
            else if (ask == padtextkb::Ask::ShowIfLead) padKb.showIfLead();
            std::printf("[teclado] field %s opened with %s: %s\n", editing.c_str(), golpeDelMando ? "the controller" : "the mouse",
                        ask == padtextkb::Ask::Show ? "the keyboard is asked for" : ask == padtextkb::Ask::ShowIfLead ? "it comes if the controller leads"
                                                                                                                          : "no keyboard linked");
            std::fflush(stdout);
          }
          padKbField = editing;
        }
      }
    }
    /* (v1.15) Integraciones, every two seconds: whether Steam was opened or closed, what is left to write, the «Copiado».
       It is only remade if something changed (integ::firma: some file dates and steam.pid); remaking it whole is reading
       and parsing Steam's localconfig.vdf */
    if (st.pestana == 2 && reloj() - miradaRend >= 2.0) {
      static std::string firmaInteg;
      miradaRend = reloj();
      std::string f = prefs::firmaIntegraciones();
      if (f != firmaInteg) {
        firmaInteg = std::move(f);
        rellenar();
        repintar = true;
      }
    }
    /* (3.2.28) Gamepad, every two seconds: whether the Guide row's change still waits for Steam to close (Steam was closed or
       opened, the service wrote it). Remade only when that answer changes */
    if (st.pestana == panellayout::kGamepadTab && reloj() - miradaRend >= 2.0) {
      static int guideWaited = -1;
      miradaRend = reloj();
      const int waits = prefs::guideWaitsForSteam() ? 1 : 0;
      if (waits != guideWaited) {
        const bool first = guideWaited < 0;
        guideWaited = waits;
        if (!first) rellenar(), repintar = true;
      }
    }
    /* the version check (v0.95): when it ends it repaints with what GitHub said */
    if (prefs::comprobacionEnMarcha() && prefs::vigilarComprobacion()) {
      const prefs::Actualizacion a = prefs::estadoActualizacion();
      st.pie = a.remota.empty() ? std::string(idioma::tr("no se pudo mirar GitHub (¿hay conexión?)"))
                                : idioma::trf(a.pendiente ? "hay una versión nueva: SpatialHub {}" : "estás al día (SpatialHub {})", {a.remota});
      rellenar();
      repintar = true;
    }
    /* the open network's download (v0.92): its progress is shown as it arrives */
    if (prefs::descargaEnMarcha() && prefs::vigilarDescarga()) {
      rellenar();
      repintar = true;
      if (!prefs::descargaEnMarcha()) {
        std::printf("[ajustes] red abierta: %s\n", prefs::textoDescarga().c_str());
        std::fflush(stdout);
        const std::string bajada = prefs::recogerRedBajada();
        if (!bajada.empty()) {
          /* (v1.16) downloaded and whole: it is left set (its checkbox was ticked for that). Without any network before,
             the viewer that is open loads it now (order `cargar_red`), the service sees it on its next look and this panel,
             which was opened for that, closes by itself (v0.94); with another already set, it is changed to this one and
             the panel stays */
          std::string e, aviso;
          if (esRedDeVideo(bajada)) {   /* (v1.16) the video one: it is left set for videos, and nothing else */
            prefs::ponerRedVideo(bajada, &aviso);
            st.pie = aviso;
          } else {
            prefs::ponerRed(bajada, &aviso);
            if (!prefs::descargaHabiaRed()) {
              ajuste::escribir(std::map<std::string, double>(), bajada, {{"cargar_red", "si"}}, &e);
              st.pie = idioma::tr("red descargada: el 3D de vídeo normal ya puede calcular la profundidad");
              cerrarEn = reloj() + 2.5;
            } else {
              st.pie = aviso;
            }
          }
          rellenar();
        } else {
          st.pie = prefs::textoDescarga();
        }
      }
    }
    if (copiadoHasta > 0.0 && reloj() >= copiadoHasta) {
      copiadoHasta = -1.0;
      if (st.pieCopiado) {
        st.pieCopiado = false;
        repintar = true;
      }
    }
    const double displayCheck = reloj();
    if (prefs::updateRecenterNotice(st.pie, displayCheck)) repintar = true;
    if (prefs::conflictNotice(st.pie)) repintar = true;   /* (3.0.6) once, for a file with options that break each other */
    /* (3.0.12) once, after every game was moved to Weft (weft_migration.h) */
    if (weftmigration::notice()) st.pie = idioma::tr("Todos los juegos usan ahora Weft para generar cuadros"), repintar = true;
    if (displayCheck - displayModesCheckedAt >= 0.5) {
      displayModesCheckedAt = displayCheck;
      if (ov.modes() != st.modes) rellenar(), repintar = true;
    }
    if (calTick()) repintar = true;   /* (3.0.44) the posture and the calibration redraw while they run */
    if (repintar || ov.hud().videoPreviewsChanged()) ov.repaint();
    if (!volcadoGuion.empty()) {
      std::string e;
      std::printf("[ajustes] guion: volcado a %s: %s · pie: %s\n", volcadoGuion.c_str(), ov.dumpPng(volcadoGuion, &e) ? "hecho" : e.c_str(),
                  st.pie.c_str());
      std::fflush(stdout);
      volcadoGuion.clear();
    }
    if (st.ultrawide != wideFilled) rellenar(), ov.repaint();   /* (v1.89) the canvas is wide, or no longer is */
    if (prefs::takeBrowser()) cerrarEn = reloj() + 0.1;   /* (v1.88) at once: the browser is under it */
    if (cerrarEn > 0.0 && reloj() >= cerrarEn) break;
    /* opened over a 3D video: when that video ends, the panel goes with it (otherwise, it stayed at double size in the
       middle of the desktop) */
    if (haySesion && reloj() - miradaHub >= 1.0) {
      miradaHub = reloj();
      const auto h2 = ajuste::leerEstadoHub();
      const auto s2 = h2.find("sesion");
      if (s2 == h2.end() || s2->second.empty() || s2->second == "ninguna" || s2->second == "full3d") break;
    }
    updateDestinationNotice();
  }
  /* (v1.16) on closing, at once (Rodolfo: «closing is still slow from a video»). There was an animation of 0.10 s, the
     reverse of the opening one: MEASURED on 4K, each frame of the whole screen costs ~50 ms on the CPU, so it was 150-165
     ms with 3 stumbling frames. Now the layer is removed as soon as asked */
  const double t0Cierre = reloj();
  if (padHere) foldGuide();
  if (previewMoved) savePreviewSplit();
  prefs::neuralPreviewLine(false, 0.5f);   /* (2.7.0) what the preview's line put in the game goes with the panel */
  if (backToContent || st.vistaProfundidad) {
    std::map<std::string, std::string> orders;
    if (backToContent) orders["capa"] = "ocultar";
    if (st.vistaProfundidad || (backToContent && debugDirect)) orders["ver_profundidad"] = "0";
    std::string error;
    if (!ajuste::escribir({}, {}, orders, &error))
      std::fprintf(stderr, "[settings] could not restore the content view: %s\n", error.c_str());
  }
  /* (1.98) the controller goes back to the game once nothing is held: the release of the B that closed the panel is not the game's
     (MEASURED with Rodolfo's controller: given back at once, the B's release reached a reader such as the game) */
  if (pads && pads->grabbed()) {
    std::vector<pad::Event> last;
    for (const double until = reloj() + 1.0; !pads->idle() && reloj() < until; ::usleep(5000)) pads->poll(reloj(), last);
    pads->grab(false);
  }
  headStop();   /* (v1.72) the camera is let go */
  hdrStop();    /* (v1.82) and the HDR test */
  const int cuadrosCierre = 0;
  const double tFinAnim = reloj();
  if (padKbRoute.ended() == padtextkb::Ask::Hide) padKb.hide();   /* (3.1) the keyboard we brought goes with the panel */
  /* (v1.15) it closes half way through typing in an Integraciones field: what was typed is saved */
  if (prefs::editandoTexto()) {
    std::string aviso;
    prefs::terminarTexto(juegos, &aviso);
    std::printf("[ajustes] integraciones: %s\n", aviso.c_str());
    std::fflush(stdout);
  }
  ov.tomarTeclado(false);
  ov.hideAsk();
  hubPresence.moveTo({});
  destinationNotice.reset();
  /* The mouse-driven panel returns to the game. A controller-driven panel leaves the current window active. */
  if (!fromPad && !juegoUuid.empty()) {
    WindowInfo j{};
    wmPanel.waitAndDispatch(0);
    std::string e;
    const auto windows = wmPanel.windows();
    const bool otherActive = std::any_of(windows.begin(), windows.end(), [&](const WindowInfo &w) {
      return w.active() && w.mapped && !w.minimized() && w.uuid != juegoUuid &&
             w.pid != (uint32_t)::getpid() && !hubidentity::isViewerWindow(w.appId, w.title);
    });
    const bool ok = !otherActive && wmPanel.find(juegoUuid, j) && j.mapped && !j.minimized() &&
                    (j.active() || wmPanel.setState(juegoUuid, WindowInfo::Active, true, &e));
    wmPanel.flush();
    std::printf("[ajustes] panel cerrado: %s\n", ok ? ("el control vuelve a " + juegoApp).c_str()
                                                     : ("no se pudo devolver el control al juego: " + e).c_str());
    std::fflush(stdout);
  }
#ifdef HAVE_WAYLAND_WM
  kdecorners::release();   /* (2.2) KDE's screen corners, back as they were */
#endif
  /* (v1.16) what it takes to close, like the opening one */
  efectos::soltarVista();   /* (v1.18) the viewer stops painting the effects view */
  ::unlink(rutaPid.c_str());
  if (ajuste::panelHidden((long)::getpid())) ::unlink(ajuste::panelHiddenPath().c_str());   /* (3.1.2) closed while hidden */
  std::printf("[ajustes] cerrado en %.0f ms: animacion %.0f ms (%d cuadros), lo demas %.0f ms\n", (reloj() - t0Cierre) * 1000.0,
              (tFinAnim - t0Cierre) * 1000.0, cuadrosCierre, (reloj() - tFinAnim) * 1000.0);
  std::fflush(stdout);
  return 0;
}
