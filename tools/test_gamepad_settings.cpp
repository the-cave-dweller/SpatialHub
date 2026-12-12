// CPU-only panel test. Link with the spatialhub-panel objects in place of panel_main.cpp.
#include "ajuste.h"
#include "pad_profiles.h"
#include "panel_layout.h"
#include "preferencias.h"
#include "vkui.h"

#include <algorithm>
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
  std::string error;
  check(ajuste::fijarEnServeConf({{"mando", "no"}, {"guia_a_steam", "si"}, {"mando_confirmar", "derecha"},
                                  {"mando_raton", "si"}, {"mando_columna", "no"}, {"cursor_3d", "mando"},
                                  {"teclado_mando", "si"}, {"teclado_lugar", "campo"}}, &error), "seed saved options");
  pad::Bindings game;
  game.bind(pad::X, pad::Y);
  check(padprofiles::save(padprofiles::Game, game, &error), "seed independent game mapping");
  Hud hud;
  check(hud.buildAtlas(&error), "load CPU fonts");
  hud.animaciones(false);
  auto &st = hud.state();
  st.panel = true;
  st.ask = false;
  st.pestana = 3;
  st.padTabShown = true;   // a controller opened the panel: since 0c95ee9 the Gamepad tab only shows then, and this test stopped there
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
    check(hasMouseHit(hud, Hud::HitPanelPestana, -1, panellayout::kGamepadTab), "mouse reaches Gamepad from Settings with mode off");
    for (const char *id : {"mando", "mando_confirmar", "mando_raton", "mando_columna", "teclado_mando", "teclado_lugar", "cursor_3d", "guia_a_steam"})
      check(absent(id), "controller options do not reappear in Settings");
    check(std::none_of(st.teselas.begin(), st.teselas.end(), [](const auto &tile) { return tile.id == "mando"; }), "controller tile removed");
  }
  st.pestana = panellayout::kGamepadTab;
  st.gamepadBindings = padprofiles::load()[padprofiles::Game];
  st.gamepadProfile = padprofiles::Game;
  fill();
  const int mode = index("mando");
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
