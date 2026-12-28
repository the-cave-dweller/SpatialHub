// Link like test_pad_navigation. Exercise the live HUD geometry without a display.
#include "pad_order.h"
#include "idioma.h"
#include <cstdio>
#include <cmath>

static int failures = 0;
static void check(bool condition, const char *name) {
  std::printf("%s %s\n", condition ? "ok  " : "FAIL", name);
  if (!condition) ++failures;
}

int main() {
  idioma::poner(idioma::ES);
  Hud hud;
  std::string error;
  if (!hud.buildAtlas(&error) || !hud.hasText()) return 2;
  auto &s = hud.state();
  s.panel = s.marco = s.onDesktop = s.pad = true;
  s.pestana = 5;
  s.pestanas = {"3D", "Games", "Integrations", "Settings", "", "Effects"};
  s.teselas = {{"tracking", "Tracking", "", true, 3}, {"fps", "FPS", "", true, 4}, {"language", "Language", "", false, 6}};
  for (int i = 0; i < 40; ++i) {
    Hud::ItemPanel row;
    row.tipo = Hud::ItemPanel::Interruptor;
    row.arrastrable = row.plegable = row.pildora = true;
    row.rotulo = "Effect " + std::to_string(i + 1);
    row.bloque = i;
    s.items.push_back(row);
  }
  double time = 100.0;
  padorder::Move move;
  Hud::PadTarget focus;
  for (const bool animate : {false, true}) for (int width : {1280, 1920, 3840}) {
    hud.animaciones(animate);
    hud.forgetAnimations();
    s.corrida = 0;
    s.padHit = Hud::HitPanelItem; s.padItem = 0; s.padSub = 1;
    auto paint = [&](int frames = 1) {
      while (frames--) {
        hud.relojDePrueba(time += 1./60.);
        hud.begin(width, width*9/16);
      }
    };
    paint(2);
    check(hud.padCurrent(&focus) && focus.item == 0 && move.arm(s, focus), "effect selected");
    move.start(s);
    bool ok = true;
    for (int k = 1; k < 40; ++k) {
      if (!move.step(s, 0, 1)) ok = false;
      hud.padOrderFocus(move.destination(s), 1);
      paint(3);
    }
    paint(42);
    check(ok && hud.padCurrent(&focus) && focus.item == 39 && move.change(s).sub == 239,
          "move past the viewport without losing the destination");
    move.cancel(s);
    paint(42);
    check(hud.padCurrent(&focus) && focus.item == 0 && focus.sub == 1 && s.corrida == 0, "cancel returns to original position");
    s.padHit = Hud::HitPanelTesela; s.padItem = -1; s.padSub = 0;
    paint(20);
    check(hud.padCurrent(&focus) && focus.hit == Hud::HitPanelTesela && move.arm(s, focus), "first title action selected");
    float oldX = focus.x;
    move.start(s);
    move.step(s, 1, 0);
    move.step(s, 1, 0);
    paint(30);
    check(hud.padCurrent(&focus) && focus.x > oldX && focus.sub == 0 && s.teselas[0].id == "tracking",
          "title action moves right without changing its identity");
    move.cancel(s);
    paint(30);
    check(hud.padCurrent(&focus) && std::fabs(focus.x-oldX) < 1 && focus.sub == 0, "title order restored on cancel");
  }
  return failures ? 1 : 0;
}
