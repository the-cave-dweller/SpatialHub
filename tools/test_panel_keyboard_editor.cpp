// Link against spatialhub-panel's objects instead of panel_main.cpp.
// Exercise the actual search field, editor, HUD and hit testing with a synthetic library.
#include "idioma.h"
#include "panel_keyboard.h"
#include "preferencias.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

static void check(bool ok, const char *label) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", label);
    std::exit(1);
  }
  std::printf("ok   %s\n", label);
}

int main() {
  char home[] = "/tmp/spatialhub-keyboard-XXXXXX";
  if (!mkdtemp(home)) return 1;
  for (const char *name : {"HOME", "XDG_CONFIG_HOME", "XDG_STATE_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_RUNTIME_DIR"})
    setenv(name, home, 1);
  idioma::poner(idioma::ES);
  Hud hud;
  std::string error;
  check(hud.buildAtlas(&error) && hud.hasText(), "font atlas");
  hud.animaciones(false);
  auto &s = hud.state();
  s.marco = s.panel = s.pad = true;
  s.pestana = 1;
  std::vector<prefs::Juego> games(1);
  games[0].id = "123456789";
  games[0].nombre = "Ángel";
  games[0].installed = false;
  std::vector<std::string> ids;
  const std::string search = "integ:games_search";
  auto field = [&]() -> const Hud::ItemPanel & {
    prefs::llenar(s, {}, games, ids);
    auto at = std::find(ids.begin(), ids.end(), search);
    if (at == ids.end() || size_t(at - ids.begin()) >= s.items.size()) std::exit(2);
    return s.items[(size_t)(at - ids.begin())];
  };
  padkb::PanelKeyboard keys;
  auto open = [&] {
    bool close = false;
    check(prefs::aplicar(search, 0, 0, true, games, &error, &close) && !close && prefs::idEditando() == search,
          "open the real search field");
    keys.open(false);
    field();
  };
  auto edit = [&](const padkb::PanelKeyboard::Edit &e) {
    if (!e.empty() && !prefs::teclaTexto(e.combo, e.text, games, &error)) std::exit(3);
  };
  auto button = [&](pad::Button b, double t = 1.0) { edit(keys.input({b, pad::Event::Press}, t)); };
  check(field().tipo == Hud::ItemPanel::Texto, "search is a text field");
  open();
  for (auto size : {std::pair<int, int>{1280, 720}, {3840, 2160}, {900, 620}, {640, 460}}) {
    const auto [w, h] = size;
    hud.begin(w, h);
    float x, y, width, height;
    if (!hud.panelBounds(&x, &y, &width, &height)) return 4;
    const float sc = hud.scale();
    keys.sync(s, x / sc, y / sc, width / sc, height / sc);
    hud.begin(w, h);
    check(hud.padTargets().empty() && !s.padKeys.empty(), "only the on-screen keys have focus");
    int item = -1;
    for (size_t i = 0; i < s.padKeys.size(); ++i) {
      const auto &k = s.padKeys[i];
      if (hud.hitDetalle((k.x + k.w / 2) * sc, (k.y + k.h / 2) * sc, &item, nullptr, nullptr) != Hud::HitPanelKey ||
          item != (int)i) return 5;
    }
    check(hud.hitDetalle((s.padKbHide[0] + 2) * sc, (s.padKbHide[1] + 2) * sc, &item, nullptr, nullptr) == Hud::HitPanelKey &&
          item == -1, "each key and the close button are hit in the correct coordinates");
    check(hud.hitDetalle(x + 2, y + 2, &item, nullptr, nullptr) == Hud::HitPanelKey && item == -2,
          "background click cannot activate a cover or save the field");
  }
  for (int i = 0; i < 4; ++i) button(pad::Left);
  button(pad::LB);
  button(pad::A);
  edit(keys.tick(1.5));
  edit(keys.input({pad::A, pad::Event::Release}, 1.6));
  check(field().valorTexto == "Á", "held uppercase vowel written exactly once");
  button(pad::Left);
  button(pad::A);
  check(field().valorTexto == "Áñ" && field().cursor == 4, "UTF-8 cursor after two multibyte letters");
  edit({"", "🕹"});
  button(pad::B);
  keys.releaseAll();
  edit(keys.tick(30));
  check(field().valorTexto == "Áñ", "delete a four-byte character, no repeats after disconnection");
  keys.sync(s, 0, 0, 1280, 720);
  for (size_t i = 0; i < s.padKeys.size(); ++i) {
    if (s.padKeys[i].icon == 4) edit(keys.click((int)i, 31));
  }
  button(pad::X);
  check(field().valorTexto == "Á ñ", "move left by code point and insert a space");
  button(pad::Menu);
  keys.close(s);
  check(!prefs::editandoTexto() && field().valorTexto == "Á ñ", "confirm retains the real search");
  open();
  check(field().seleccion && field().valorTexto == "Á ñ", "reopen with the existing search selected");
  edit({"", std::string(1001, 'x')});
  check(field().seleccion && field().valorTexto == "Á ñ", "oversized input preserves selected text");
  button(pad::A);
  check(field().valorTexto == "g", "replace the selection in a single press");
  button(pad::Y);
  keys.close(s);
  check(!prefs::editandoTexto() && field().valorTexto == "Á ñ", "cancel restores the previous search");
  hud.begin(1280, 720);
  check(!hud.padTargets().empty(), "panel controls available after cancel");
  std::filesystem::remove_all(home);
}
