// Link against the settings panel objects in place of panel_main.cpp. No monitor or input device required.
#include "ajuste.h"
#include "efectos.h"
#include "idioma.h"
#include "preferencias.h"
#include "parallax_axes.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

int main() {
  char home[] = "/tmp/spatialhub-axes-XXXXXX";
  if (!mkdtemp(home)) return 1;
  for (const char *name : {"HOME", "XDG_CONFIG_HOME", "XDG_STATE_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_RUNTIME_DIR"})
    setenv(name, home, 1);
  setenv("ODYSSEYVK_PANTALLAS_PRUEBA", "DP-4|SAM|Odyssey G90XF|3840x2160", 1);
  setenv("SPATIALHUB_NEURAL_VIEWER", "/dev/null", 1);
  setenv("ODYSSEYVK_STEAM_ABIERTO", "0", 1);
  auto check = [&](bool ok, const char *what) {
    if (!ok) {
      std::fprintf(stderr, "FAIL %s\n", what);
      std::filesystem::remove_all(home);
      std::exit(1);
    }
    std::printf("ok   %s\n", what);
  };
  idioma::poner(idioma::ES);
  Hud hud;
  std::string error;
  check(hud.buildAtlas(&error) && hud.hasText(), "font atlas");
  hud.animaciones(false);
  auto &s = hud.state();
  s.marco = s.panel = s.pad = s.vistaEfectos = s.vistaEnVivo = true;
  s.pestana = 5;
  s.panelOutput = "DP-4";
  std::vector<prefs::Juego> games(1);
  games[0].id = "123456789";
  games[0].nombre = "Demo";
  std::vector<std::string> ids;
  const std::string game = "efx:parallax:game", video = "efx:parallax:video";
  const std::string gameKey = "parallax_axes_game", videoKey = "parallax_axes_video";
  auto row = [&](const std::string &id) {
    const auto it = std::find(ids.begin(), ids.end(), id);
    return it == ids.end() ? -1 : (int)(it - ids.begin());
  };
  auto fill = [&](const std::string &profile, int tab = 0) {
    prefs::sobreVideo(profile == efectos::kVideos);
    prefs::juegoDelPanel(profile == games.front().id ? profile : "");
    prefs::efectosDe(profile);
    prefs::efectosSubTab(tab);
    s.pestana = 5;
    s.videoEffects = profile == efectos::kVideos;
    s.onDesktop = profile == efectos::kDesktop;
    prefs::llenar(s, prefs::leer(), games, ids);
  };
  auto apply = [&](const std::string &id, int sub) {
    bool close = false;
    return prefs::aplicar(id, sub, 0.0f, true, games, &error, &close) && !close;
  };
  const std::string steadyGame = "efx:steady:game", steadyVideo = "efx:steady:video";
  auto hidden = [&] {
    return row(game) < 0 && row(video) < 0 && row(steadyGame) < 0 && row(steadyVideo) < 0;
  };
  fill("*");
  check(row(game) >= 0 && s.items[row(game)].elegido == 1 && row(steadyGame) >= 0 && !s.items[row(steadyGame)].valor,
        "games default to horizontal with steady mode off");
  fill(efectos::kVideos);
  check(row(video) >= 0 && s.items[row(video)].elegido == 1 && row(steadyVideo) >= 0 && !s.items[row(steadyVideo)].valor,
        "video defaults to horizontal with steady mode off");
  check(ajuste::fijarEnServeConf({{gameKey, "both"}, {videoKey, "horizontal"}, {"fps_video", "si"}}, &error),
        "seed independent settings in the isolated profile");
  fill("*");
  check(s.pestana == 5 && !s.sin3D, "3D effects page");
  check(row(game) >= 0 && row(video) < 0, "shared games have the game selector only");
  check(s.items[row(game)].elegido == 2, "the shared game row reads both axes");
  ajuste::Lector reader;
  std::map<std::string, double> numbers;
  std::map<std::string, std::string> words;
  std::string model;
  auto exercise = [&](const std::string &profile, const std::string &id, int initial) {
    fill(profile);
    const bool isGame = id == game;
    const std::string key = isGame ? gameKey : videoKey;
    const std::string other = isGame ? videoKey : gameKey;
    const std::string steady = isGame ? steadyGame : steadyVideo;
    const std::string steadyKey = isGame ? "parallax_steady_game" : "parallax_steady_video";
    const std::string otherSteady = isGame ? "parallax_steady_video" : "parallax_steady_game";
    const auto before = ajuste::leerServeConf();
    const auto saved = before.at(other);
    const bool savedSteady = before.count(otherSteady) && before.at(otherSteady) == "yes";
    parallaxaxes::Settings live;
    live.update(before);
    const std::string expected[] = {"off", "horizontal", "both"};
    auto changedOnce = [&](int sub, bool enabled) {
      if (!reader.cambio(numbers, model, &words) || !ajuste::esPalabra(key) || !ajuste::esPalabra(steadyKey) ||
          words[key] != expected[sub] || words[steadyKey] != (enabled ? "yes" : "no") ||
          !numbers.empty() || !model.empty() || words.size() != 2) return false;
      live.update(words);
      const auto &current = isGame ? live.game : live.video;
      const auto &untouched = isGame ? live.video : live.game;
      return current.axes == sub && current.steady == enabled && saved == parallaxaxes::names[untouched.axes] &&
             untouched.steady == savedSteady && !reader.cambio(numbers, model, &words);
    };
    int target = row(id);
    check(target >= 0 && (size_t)target < s.items.size() && row(isGame ? video : game) < 0 &&
          std::count(ids.begin(), ids.end(), id) == 1, "exactly one selector in this profile");
    check(s.items[target].tipo == Hud::ItemPanel::Opciones && s.items[target].opciones.size() == 3 &&
          s.items[target].elegido == initial, "the selector has three choices and reflects serve.conf");
    check(target >= 2 && row("efx:tab") == target - 2 && s.items[target-1].tipo == Hud::ItemPanel::Seccion &&
          s.items[target-1].rotulo == "Rendimiento", "Performance follows the tabs and precedes the selector");
    check(row(steady) == target + 1 && row(isGame ? steadyVideo : steadyGame) < 0 &&
          s.items[row(steady)].tipo == Hud::ItemPanel::Interruptor && !s.items[row(steady)].valor, "one independent steady switch");
    hud.begin(1280,720);
    hud.padFocusRow(target);
    hud.begin(1280,720);
    for (const int sub : {0,1,2,1,0}) {
      Hud::PadTarget t;
      if (!hud.padCurrent(&t) || t.item != target) check(false, "focus on the real selector");
      if (t.sub != sub) hud.padMove(sub > t.sub ? 1 : -1, 0);
      int index = -1, option = -1;
      if (!hud.padCurrent(&t) || t.hit != Hud::HitPanelItem || t.item != target || t.sub != sub ||
          hud.hitDetalle((t.x + t.w/2)*hud.scale(), (t.y + t.h/2)*hud.scale(), &index, &option, nullptr) != Hud::HitPanelItem ||
          index != target || option != sub) check(false, "D-pad navigation and pointer targets agree");
    }
    std::puts("ok   D-pad reaches every choice both ways with matching hit boxes at 720p");
    Hud::PadTarget t;
    check(hud.padMove(0,1) && hud.padCurrent(&t) && t.item == row(steady) && t.sub == 0, "Down reaches the steady switch");
    check(!apply(isGame ? video : game, 0) && !apply(id, 3) && !apply(steady, 1) &&
          ajuste::leerServeConf() == before && !reader.cambio(numbers, model, &words),
          "invalid options and stale targets from another profile cannot edit settings");
    check(apply(steady, 0) && changedOnce(initial, true), "enabling steady mode reaches the live reader");
    fill(profile);
    check(row(steady) >= 0 && s.items[row(steady)].valor && ajuste::leerServeConf().at(steadyKey) == "yes",
          "the selected steady switch persists");
    for (const int sub : {0,1,2}) {
      if (!apply(id, sub)) check(false, "apply the selected axis");
      auto conf = ajuste::leerServeConf();
      if (conf[key] != expected[sub] || conf[steadyKey] != "yes" || conf[other] != saved || conf["fps_video"] != "si" ||
          conf.count(otherSteady) != before.count(otherSteady) || (conf.count(otherSteady) && conf.at(otherSteady) != before.at(otherSteady)))
        check(false, "persist only this profile");
      if (!changedOnce(sub, true)) check(false, "the viewer receives both words once");
      fill(profile);
      if (row(id) < 0 || s.items[row(id)].elegido != sub) check(false, "the refreshed row reflects the last edit");
      if (sub == 0 ? row(steady) >= 0 : (row(steady) < 0 || !s.items[row(steady)].valor)) check(false, "steady visibility follows axes");
      if (!sub && apply(steady, 0)) check(false, "a hidden steady switch cannot be toggled");
    }
    std::puts("ok   all modes persist, Off hides steady mode, and the live reader receives each word once");
    if (!isGame) {
      check(apply(steady, 0) && changedOnce(2, false), "disabling video steady mode reaches the live reader");
      auto conf = ajuste::leerServeConf();
      check(conf[steadyKey] == "no" && conf[otherSteady] == "yes", "video and game steady settings remain independent");
    }
  };
  exercise(games.front().id, game, 2);
  fill("*");
  check(row(game) >= 0 && s.items[row(game)].elegido == 2 && row(steadyGame) >= 0 && s.items[row(steadyGame)].valor, "a game and the shared game page agree");
  exercise(efectos::kVideos, video, 1);
  fill(efectos::kDesktop);
  check(hidden() && !apply(game, 0) && !apply(video, 0), "no selector or edits for the desktop");
  fill(games.front().id, 1);
  check(s.subPage == 1 && hidden(), "no selector on the game neural rendering tab");
  fill(efectos::kVideos, 1);
  check(s.subPage == 1 && hidden(), "no selector on the video neural rendering tab");
  setenv("ODYSSEYVK_PANTALLAS_PRUEBA", "HDMI-A-1|GSM|LG ULTRAGEAR|2560x1440", 1);
  s.modes = {{"HDMI-A-1", {2560, 1440}}};
  fill(games.front().id);
  check(s.sin3D && hidden(), "no selector on a flat display with a game");
  fill(efectos::kVideos);
  check(s.sin3D && hidden(), "no selector on a flat display with video");
  std::filesystem::remove_all(home);
}
