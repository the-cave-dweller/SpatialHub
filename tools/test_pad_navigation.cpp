// Offscreen controller tests. Link with the HUD, language and video preview objects and FreeType.
#include "vkui.h"
#include "idioma.h"
#include <algorithm>
#include <cstdio>

static int failures;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) ++failures;
}

int main() {
  idioma::poner(idioma::ES);
  Hud hud;
  std::string error;
  if (!hud.buildAtlas(&error) || !hud.hasText()) return 1;
  auto &s = hud.state();
  s.marco = s.panel = s.pad = true;
  s.pestana = 3;
  s.pestanas = {"3D", "Games", "Integrations", "Settings"};
  using Item = Hud::ItemPanel;
  auto paint = [&] { hud.begin(1920, 1080); };
  auto focus = [&](Hud::Hit h, int sub = 0) {
    Hud::PadTarget t;
    return hud.padCurrent(&t) && t.hit == h && t.sub == sub;
  };
  Item sw;
  sw.tipo = Item::Interruptor;
  sw.rotulo = "Effect";
  sw.plegable = sw.pildora = true;
  s.items = {sw};
  paint();
  hud.padHome();
  check(focus(Hud::HitPanelItem, 1) && hud.padMove(1, 0) && focus(Hud::HitPanelItem) &&
        hud.padMove(-1, 0) && focus(Hud::HitPanelItem, 1), "disclosure and switch can be reached separately");
  s.items[0].apagado = true;
  paint();
  const auto disabled = hud.padTargets();
  check(focus(Hud::HitPanelItem, 1) && std::none_of(disabled.begin(), disabled.end(), [](const auto &x) {
    return x.hit == Hud::HitPanelItem && x.sub == 0;
  }), "a disabled switch still exposes its disclosure");
  s.makoOffer.on = true;
  paint();
  check(hud.padTargets().size() == 2 && focus(Hud::HitMakoSkip) && hud.padMove(-1, 0) && focus(Hud::HitMakoInstall),
        "offer traps focus and starts on skip");
  s.makoOffer.phase = Hud::State::MakoOffer::Downloading;
  paint();
  check(hud.padTargets().size() == 1 && focus(Hud::HitMakoSkip), "during download only close is available");
  s.makoOffer.phase = Hud::State::MakoOffer::Installed;
  paint();
  check(hud.padTargets().size() == 1 && focus(Hud::HitMakoInstall), "the installed screen has one acknowledgement");
  s.makoOffer = {};
  s.pestana = 1;
  s.marcoVentana = true;
  s.panelAncho = 1420;
  s.panelAlto = 480;
  Item cover;
  cover.tipo = Item::Juego;
  cover.rotulo = "Game";
  s.items.assign(48, cover);
  hud.animaciones(false);
  paint();
  hud.padHome();
  paint();
  auto first = hud.padTargets();
  int cols = 0;
  for (const auto &x : first)
    if (x.hit == Hud::HitPanelItem && x.item > 0) {
      const auto &a = *std::find_if(first.begin(), first.end(), [](const auto &o) { return o.hit == Hud::HitPanelItem; });
      if (x.x == a.x) { cols = x.item; break; }
    }
  if (!cols) cols = (int)std::count_if(first.begin(), first.end(), [](const auto &x) { return x.hit == Hud::HitPanelItem; });
  check(cols >= 4 && s.padItem == 0 && hud.padMove(1, 0) && s.padItem == 1, "select the second cover");
  for (bool animated : {false, true}) {
    s.corrida = 0;
    hud.animaciones(animated);
    hud.forgetAnimations();
    double time = 50;
    auto settle = [&] {
      for (int j = 0; j < (animated ? 45 : 2); ++j) {
        hud.relojDePrueba(time += 1.0 / 60.0);
        paint();
      }
    };
    settle();
    hud.padHome();
    hud.padMove(1, 0);
    bool kept = true;
    for (int row = 1; row <= 4; ++row) {
      hud.padMove(0, 1);
      settle();
      kept &= s.padItem == row * cols + 1 && focus(Hud::HitPanelItem);
    }
    for (int row = 3; row >= 0; --row) {
      hud.padMove(0, -1);
      settle();
      kept &= s.padItem == row * cols + 1 && focus(Hud::HitPanelItem);
    }
    check(kept, animated ? "animated scrolling keeps the column and focus" : "crossing the viewport keeps the column and focus");
  }
  hud.animaciones(false);
  s.items[2].gris = true;
  paint();
  hud.padFocusRow(1);
  paint();
  check(hud.padMove(1, 0) && s.padItem == 3, "skip a grey cover without selecting it");
  return failures != 0;
}
