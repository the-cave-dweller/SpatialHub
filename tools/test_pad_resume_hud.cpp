// Link like test_pad_navigation. No game launch, input device or window access.
#include "vkui.h"
#include "idioma.h"
#include "pad_resume.h"
#include <cstdio>

static int failures;
static void check(bool ok, const char *description) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", description);
  if (!ok) ++failures;
}

int main() {
  idioma::poner(idioma::ES);
  Hud hud;
  std::string error;
  if (!hud.buildAtlas(&error) || !hud.hasText()) return 2;
  Hud::State &s = hud.state();
  s.marco = s.panel = s.pad = s.onDesktop = true;
  s.pestana = 1;
  s.pestanas = {"3D", "Games", "Integrations", "Settings"};
  Hud::ItemPanel item;
  item.tipo = Hud::ItemPanel::Juego;
  item.rotulo = "Game";
  std::vector<std::string> ids;
  for (int i = 0; i < 100; ++i) ids.push_back("juego:" + std::to_string(i));
  const auto selection = padresume::capture(ids, 86, ids[86], false);
  ids.insert(ids.begin(), ids[86]);
  s.items.assign(ids.size(), item);
  for (const int width : {1280, 1920, 3840}) {
    s.marcoVentana = width == 1920;
    s.panelAncho = 900;
    s.panelAlto = 620;
    s.cardScale = width == 3840 ? 1.5f : 1.0f;
    for (bool animated : {false, true}) {
      hud.animaciones(animated);
      hud.forgetAnimations();
      auto paint = [&] { hud.begin(width, width * 9 / 16); };
      s.padReturnCover = -1;
      s.corrida = 0;
      paint();
      hud.padHome();
      s.padReturnCover = selection.row(ids);
      paint();
      Hud::PadTarget focus;
      const auto restored = [&] { return hud.padCurrent(&focus) && focus.hit == Hud::HitPanelItem && focus.item == 87; };
      check(restored() && s.padReturnCover == -1 && s.corrida > 0, "first layout shows the chosen game after a new recent copy");
      paint();
      check(restored(), "the selected cover survives the next frame");
      s.makoOffer.on = true;
      s.padReturnCover = 10;
      paint();
      check(hud.padCurrent(&focus) && focus.hit == Hud::HitMakoSkip, "a modal keeps focus during recovery");
      s.makoOffer = {};
    }
  }
  return failures != 0;
}
