// CPU-only panel test. Link with the spatialhub-panel objects in place of panel_main.cpp.
#include "ajuste.h"
#include "integraciones.h"
#include "neural_viewer_host.h"
#include "pad_profiles.h"
#include "panel_layout.h"
#include "preferencias.h"
#include "vkui.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

static void check(bool ok, const char *message) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

// Use the same hit rectangles as the pointer, including clipping and disabled controls.
static bool hasMouseHit(const Hud &hud, Hud::Hit wanted, int item, int sub) {
  for (int y = 0; y < 1080; y += 6) {
    for (int x = 0; x < 1920; x += 8) {
      int row = -1, option = -1;
      if (hud.hitDetalle(x, y, &row, &option, nullptr) == wanted &&
          (item < 0 || item == row) && (sub < 0 || sub == option)) return true;
    }
  }
  return false;
}

int main() {
  char home[] = "/tmp/spatialhub-gamepad-ui-XXXXXX";
  check(mkdtemp(home), "create disposable settings directory");
  for (const char *key : {"HOME", "XDG_CONFIG_HOME", "XDG_STATE_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_RUNTIME_DIR"})
    setenv(key, home, 1);
  setenv("XDG_CURRENT_DESKTOP", "KDE", 1);
  {
    namespace fs = std::filesystem;
    const auto reports = fs::path(home) / "odysseyvk/informes";
    const auto backups = fs::path(home) / ".config/spatialhub/backups";
    fs::create_directories(reports);
    fs::create_directories(backups);
    for (const auto &p : {reports / "informe-20260701-122010.md", reports / "capture-20260701-122010.txt",
                          reports / "informe-personal.md", backups / "before-import-1000000000000000000.tar.zst",
                          backups / "backup.tar.zst"}) {
      std::ofstream(p) << "old";
      fs::last_write_time(p, fs::file_time_type::clock::now() - std::chrono::hours(24 * 8));
    }
    for (int i = 1; i <= 6; ++i) {
      std::ofstream(reports / ("capture-20260702-12201" + std::to_string(i) + ".txt")) << "new";
      std::ofstream(backups / ("before-import-100000000000000000" + std::to_string(i) + ".tar.zst")) << "new";
    }
    prefs::cleanAutomaticReports();
    check(!fs::exists(reports / "informe-20260701-122010.md") && !fs::exists(reports / "capture-20260701-122010.txt") &&
          !fs::exists(backups / "before-import-1000000000000000000.tar.zst"), "expire automatic files after seven days");
    check(fs::exists(reports / "informe-personal.md") && fs::exists(backups / "backup.tar.zst"), "keep manual exports");
    check(!fs::exists(reports / "capture-20260702-122011.txt") && fs::exists(reports / "capture-20260702-122012.txt") &&
          !fs::exists(backups / "before-import-1000000000000000001.tar.zst") &&
          fs::exists(backups / "before-import-1000000000000000002.tar.zst"), "keep five of each automatic file type");
  }
  std::string error;
  check(ajuste::fijarEnServeConf({{"mando", "no"}, {"guia_a_steam", "si"}, {"mando_confirmar", "derecha"},
                                  {"mando_raton", "si"}, {"mando_columna", "no"}, {"cursor_3d", "mando"},
                                  {"teclado_mando", "si"}, {"teclado_lugar", "campo"}}, &error), "seed saved options");
  pad::Bindings game;
  game.bind(pad::X, pad::Y);
  check(padprofiles::save(padprofiles::Game, game, &error), "seed independent game mapping");
  {
    neuralviewer::Claim claim;
    claim.viewerPci = "0000:05:00.0";
    check(neuralviewer::parseClaim(neuralviewer::claimText(claim)).viewerPci == claim.viewerPci, "live viewer GPU round trip");
    integ::Estado e;
    e.todos = integ::deFabrica();
    const std::string app = "99887766";
    const char *keys[] = {"neural_forge", "mako", "odysseyvk", "mangohud", "vkbasalt", "vkdaedalus", "vkdaedalus_run", "efectos_juego"};
    for (auto key : keys) e.todos[key] = "1";
    e.todos["gamescope"] = "1";
    e.todos["tarjeta_render"] = claim.viewerPci;
    integ::fijar(e, app, integ::kEffectsViewerOnlyKey, "1");
    auto a = integ::paraLinea(e, app);
    for (auto key : keys) check(a[key] == "0", "shield blocks all managed game layers");
    check(a["gamescope"] == "1" && a["tarjeta_render"] == claim.viewerPci, "shield preserves the compositor and game's GPU");
    for (auto gen : {launchdecision::Generator::MakoFg, launchdecision::Generator::Lsfg, launchdecision::Generator::None}) {
      const auto input = integ::launchInput(a, app, gen);
      check(!input.makoInstalled && !input.neuralForge && !input.lsfgVk && !launchdecision::inGame(input.generator) &&
            !launchdecision::decide(input).makoLoaded, "stale or sleeping game generator cannot bypass shield");
    }
    check(integ::launchInput(a, app, launchdecision::Generator::Weft).generator == launchdecision::Generator::Weft, "viewer Weft stays available");
    integ::fijar(e, app, integ::kEffectsViewerOnlyKey, "0");
    auto unlocked = integ::efectivo(e, app);
    for (auto key : keys) check(unlocked[key] == "1", "disabling shield restores the profile");
    setenv("ODYSSEYVK_ANTICHEAT_PRUEBA", "99887766=VAC", 1);
    auto protectedGame = integ::paraLinea(e, app);
    for (auto key : keys) check(protectedGame[key] == "0", "detection takes priority over a legacy opt-out");
    unsetenv("ODYSSEYVK_ANTICHEAT_PRUEBA");
  }
  Hud hud;
  check(hud.buildAtlas(&error), "load CPU fonts");
  hud.animaciones(false);
  auto &st = hud.state();
  {
    st.ask = false;
    st.fgEdge = true;
    hud.begin(1920, 1080);
    check(!hud.onFgStrip(0, 540, true) && hud.onFgStrip(1919, 540), "single GPU keeps only the right edge");
    auto &gpu = st.gpu;
    gpu.available = gpu.left = gpu.neural = gpu.beam = gpu.gamePlugin = gpu.split = gpu.wholeAllowed = true;
    gpu.output = "RTX 5080", gpu.other = "RTX 4090", gpu.app = "123";
    st.menuFg = true;
    hud.begin(1920, 1080);
    check(hud.onFgStrip(0, 540, true) && !hud.onFgStrip(0, 540) && hud.onFgMenu(50, 540), "dual GPU menu on the left");
    for (int row = 12; row <= 15; ++row)
      for (int option = 0; option < (row == 15 ? 2 : 3); ++option)
        check(hasMouseHit(hud, Hud::Hit(Hud::HitFgOpcion0 + 8 * row + option), -1, -1), "GPU button hit area");
    gpu.shield = true;
    hud.begin(1920, 1080);
    for (int row = 12; row <= 15; ++row)
      for (int option = 0; option < (row == 15 ? 2 : 3); ++option)
        check(!hud.fgOptionEnabled(row, option), "viewer shield locks every distribution button");
    gpu.left = false;
    st.fg.exe = "fixture.exe";
    st.fg.mako = true;
    st.fg.modelo = 1;
    hud.begin(1920, 1080);
    // The old selector is gone. Weft is implicit, including when a prior
    // profile selected a generator which would need to enter the game.
    for (int pass = 0; pass < 2; ++pass) {
      if (pass) {
        gpu.shield = false;
        gpu.available = false;
        st.fg.outsideOnly = true;
        hud.begin(1920, 1080);
      }
      for (int row : {1, 5, 7, 8, 9, 10})
        for (int option = 0; option < 8; ++option)
          check(!hud.fgOptionEnabled(row, option), "no game-side controls under the shield");
      for (int option = 0; option <= 5; ++option)
        check(hud.fgOptionEnabled(2, option), "viewer shield keeps Weft power and x2 to x6");
    }
    gpu.available = true;
    st.fg = {};
    gpu.shield = false;
    gpu.left = true;
    gpu.gamePlugin = gpu.wholeAllowed = false;
    gpu.direct = true;
    hud.begin(1920, 1080);
    check(!hud.fgOptionEnabled(12, 2) && !hud.fgOptionEnabled(13, 1) && !hud.fgOptionEnabled(15, 1),
          "incompatible generation, missing game plugin and direct capture are disabled");
    gpu = {};
    st.menuFg = false;
    st.fgEdge = false;
    hud.begin(1920, 1080);
    check(!hud.onFgMenu(50, 540) && !hud.onFgStrip(0, 540, true), "no stale hits after closing the distributor");
  }
  {
    st.overlayOn = false;
    st.fpsCuadro = true;
    for (int style : {0, 1, 2, 3, 4}) {
      st.fpsEstilo = style;
      std::array<float, 4> first{}, next{};
      st.fpsModo = 1, st.fpsJuego = 165, st.fpsCapa = 105;
      hud.begin(1920, 1080);
      check(hud.fpsBoxBounds(&first[0], &first[1], &first[2], &first[3]), "FPS box visible with depth");
      st.fpsModo = 2, st.fpsJuego = 80, st.fpsCapa = 0;
      hud.begin(1920, 1080);
      check(hud.fpsBoxBounds(&next[0], &next[1], &next[2], &next[3]) && first == next,
            "losing the map source never changes FPS box bounds");
    }
    st.fpsCuadro = false;
    st.fpsModo = st.fpsEstilo = 0;
  }
  st.panel = true;
  st.ask = false;
  st.pestana = 3;
  st.padTabShown = true;   // a controller opened the panel
  std::vector<std::string> ids;
  auto fill = [&] {
    prefs::llenar(st, prefs::leer(), {}, ids);
    check(st.items.size() == ids.size(), "each row has a matching ID");
    hud.begin(1920, 1080);
  };
  auto index = [&](const char *id) {
    check(std::count(ids.begin(), ids.end(), id) == 1, id);
    return static_cast<int>(std::find(ids.begin(), ids.end(), id) - ids.begin());
  };
  auto absent = [&](const char *id) { return std::find(ids.begin(), ids.end(), id) == ids.end(); };
  for (bool framed : {false, true}) {
    st.marco = framed;
    fill();
    // Gamepad is one of Settings' tiles, not a tab that comes up by itself.
    const int tile = index("ajustes:tab:gamepad");
    bool reached = hasMouseHit(hud, Hud::HitPanelItem, tile, -1);
    if (!reached) {   // The last tile may sit under the fold of the compact panel.
      hud.correr(100000.0f);
      hud.begin(1920, 1080);
      reached = hasMouseHit(hud, Hud::HitPanelItem, tile, -1);
      st.corrida = 0.0f;
      hud.begin(1920, 1080);
    }
    check(reached, "mouse reaches Gamepad from Settings with mode off");
    // The old panel lists every page by name; the framed one shows the pinned row.
    check(!hud.tabInRow(panellayout::kGamepadTab) && (!framed || !hasMouseHit(hud, Hud::HitPanelPestana, -1, panellayout::kGamepadTab)),
          "Gamepad is not on the tab row until it is taken there");
    for (const char *id : {"mando", "mando_confirmar", "mando_raton", "mando_columna", "teclado_mando", "teclado_lugar", "cursor_3d", "guia_a_steam"})
      check(absent(id), "controller options do not reappear in Settings");
    check(std::none_of(st.teselas.begin(), st.teselas.end(), [](const auto &tile) { return tile.id == "mando"; }), "controller tile removed");
  }
  {
    prefs::settingsSection("interface");
    fill();
    const auto startup = [&] { return st.items[index("startup_mode")].elegido; };
    check(startup() == 0 && !ajuste::leerServeConf().count("startup_mode"), "desktop by default without writing");
    const int row = index("startup_mode");
    check(st.items[row].opciones.size() == 3 && st.items[row].ayudas.size() == 3, "three startup choices with help");
    for (int i = 0; i < 3; ++i)
      check(hasMouseHit(hud, Hud::HitPanelItem, row, i), "each startup choice has a live hit area");
    check(ajuste::fijarEnServeConf("startup_mode", "unknown", &error), "seed invalid startup mode");
    fill();
    check(startup() == 0, "unknown preferences fall back to desktop");
    bool leaving = false;
    for (int invalid : {-1, 3})
      check(!prefs::aplicar("startup_mode", invalid, 0, true, {}, &error, &leaving) &&
            ajuste::leerServeConf().at("startup_mode") == "unknown", "invalid selection leaves settings alone");
    // Provide a resolvable executable for the login entry even on an uninstalled build.
    const auto stub = std::filesystem::path(home) / "spatialhub";
    std::ofstream(stub) << "#!/bin/sh\nexit 1\n";
    std::filesystem::permissions(stub, std::filesystem::perms::owner_all);
    const std::string path = std::getenv("PATH") ? std::getenv("PATH") : "/usr/bin:/bin";
    setenv("PATH", (std::string(home) + ":" + path).c_str(), 1);
    const char *names[] = {"desktop", "console", "remember"};
    for (int i : {1, 2, 0}) {
      check(prefs::aplicar("startup_mode", i, 0, true, {}, &error, &leaving), "save startup mode");
      fill();
      check(!leaving && startup() == i && ajuste::leerServeConf().at("startup_mode") == names[i],
            "startup choice persists without closing the panel");
    }
    setenv("PATH", path.c_str(), 1);
    prefs::settingsSection("");
  }
  st.pestana = panellayout::kGamepadTab;
  st.corrida = 0.0f;
  st.gamepadBindings = padprofiles::load()[padprofiles::Game];
  st.gamepadProfile = padprofiles::Game;
  fill();
  check(!hud.backLabel().empty() && hasMouseHit(hud, Hud::HitPanelBack, -1, -1) == st.marco, "Gamepad leads back to Settings' tiles");
  const int mode = index("mando");
  check(st.items[mode].nota.empty(), "no Guide hint while controller mode is disabled");
  check(!st.items[mode].valor && hasMouseHit(hud, Hud::HitPanelItem, mode, -1), "mouse can enable the saved-off mode without a device");
  check(st.items[index("mando_confirmar")].elegido == 1 && st.items[index("cursor_3d")].elegido == 2 &&
        !st.items[index("mando_columna")].valor && st.items[index("teclado_lugar")].elegido == 1, "saved settings displayed");
  check(st.items[index("gamepad:profile")].elegido == padprofiles::Game && st.items[index("gamepad:reset")].valor, "offline profile can be edited");
  check(st.items[index("guia_a_steam")].valor && !st.items[index("gamepad:test")].valor && !st.items[index("gamepad:rumble")].valor,
        "hardware tests are disabled offline and the saved Steam preference remains accessible");
  bool close = false;
  check(prefs::aplicar(ids[mode], 0, 0, true, {}, &error, &close), "enable from the visible switch");
  fill();
  check(st.pestana == panellayout::kGamepadTab && st.items[index("mando")].valor && prefs::leer().guiaASteam, "enable preserves legacy Guide ownership");
  for (const bool expected : {false, true}) {
    check(prefs::aplicar("guia_a_steam", 0, 0, true, {}, &error, &close), "toggle Steam Guide ownership");
    fill();
    check(st.items[index("guia_a_steam")].valor == expected && prefs::leer().guiaASteam == expected, "Guide ownership persists");
    check(st.items[index("mando")].nota.empty() == expected, "Guide hint follows ownership on the desktop");
    st.onDesktop = false;
    fill();
    check(st.items[index("mando")].nota.empty(), "no Console shortcut advertised over games or video");
    st.onDesktop = true;
    fill();
  }
  check(prefs::aplicar("teclado_lugar", 0, 0, true, {}, &error, &close) && ajuste::leerServeConf().at("teclado_lugar") == "abajo",
        "new location row writes the existing keyboard setting");
  check(prefs::aplicar("mando_raton", 0, 0, true, {}, &error, &close) &&
        prefs::aplicar("teclado_mando", 0, 0, true, {}, &error, &close), "turn off the desktop mouse and keyboard");
  fill();
  check(absent("mando_columna") && absent("teclado_lugar") && !prefs::leer().mandoColumna && !prefs::leer().tecladoCampo,
        "dependent controls disappear and keep their saved values");
  check(padprofiles::load()[padprofiles::Game].input == game.input, "editing general options preserves the saved mapping");
  st.gamepadSnapshot.name = "Mock controller";
  st.gamepadSnapshot.rumble = true;
  fill();
  for (const char *id : {"gamepad:test", "gamepad:rumble"}) {
    const int row = index(id);
    check(st.items[row].valor && hasMouseHit(hud, Hud::HitPanelItem, row, -1), "mouse can start both hardware tests for a connected device");
  }
  // (3.2.28) The Guide owner chosen here is only written to Steam's file with Steam closed: while it waits, the row says so and
  // offers «Cerrar y aplicar». A fixture file and the test's own "Steam is open" flag; the button is never pressed here (it
  // would close the real Steam).
  {
    const std::string steamFile = std::string(home) + "/localconfig.vdf";
    auto steamHas = [&](const char *guide, const char *chord) {
      std::ofstream(steamFile) << "\"UserLocalConfigStore\"\n{\n\t\"Controller_CheckGuideButton\"\t\t\"" << guide
                               << "\"\n\t\"SteamController_Enable_Chord\"\t\t\"" << chord << "\"\n}\n";
    };
    auto waits = [&] {
      fill();
      const bool note = !st.items[index("guia_a_steam")].nota.empty();
      check(note == !absent("guia_a_steam:apply"), "the waiting note and the close-and-apply button come together");
      if (note) {
        check(st.items[index("mando")].nota.empty(), "no Guide hint before Steam has applied the change");
        const int apply = index("guia_a_steam:apply");
        check(apply == index("guia_a_steam") + 1 && st.items[apply].valor && hasMouseHit(hud, Hud::HitPanelItem, apply, -1),
              "the close-and-apply button sits under the Guide row and can be clicked");
      }
      return note;
    };
    setenv("ODYSSEYVK_STEAM_LOCALCONFIG", steamFile.c_str(), 1);
    setenv("ODYSSEYVK_STEAM_ABIERTO", "1", 1);
    steamHas("0", "1");   // the hub's Guide focus, Steam's chords: Rodolfo's file on 12 Dec
    check(prefs::leer().guiaASteam && waits(), "Guide given to Steam, the file still the hub's, Steam open: it waits");
    check(prefs::aplicar("guia_a_steam", 0, 0, true, {}, &error, &close) && !prefs::leer().guiaASteam && waits(),
          "Guide for the hub's wheel, Steam's chords still on, Steam open: it waits");
    steamHas("0", "0");
    check(!waits(), "the file already has the reservation: nothing waits");
    steamHas("0", "1");
    setenv("ODYSSEYVK_STEAM_ABIERTO", "0", 1);
    check(!waits(), "Steam closed: the service writes it, nothing to offer");
    setenv("ODYSSEYVK_STEAM_ABIERTO", "1", 1);
    check(waits(), "Steam open again with the file unchanged: it waits again");
    unsetenv("ODYSSEYVK_STEAM_LOCALCONFIG");
    unsetenv("ODYSSEYVK_STEAM_ABIERTO");
  }
  setenv("XDG_CURRENT_DESKTOP", "GNOME", 1);
  fill();
  check(absent("teclado_mando") && absent("teclado_lugar"), "KDE keyboard settings only appear on KDE");
  std::filesystem::remove_all(home);
  std::puts("Gamepad settings, pointer access, offline recovery and saved preferences passed.");
}
