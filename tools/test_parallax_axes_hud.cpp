// Link with vkui, idioma, video_previews and FreeType. No window system, KWin, Vulkan or real controller.
#include "idioma.h"
#include "relief_presets.h"
#include "vkui.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

// Explore from the menu button. In the viewer, left and right on sliders change the value without moving focus.
static std::vector<Hud::Hit> reachable(Hud &hud) {
  auto &s = hud.state();
  std::vector<Hud::Hit> found{s.rendimiento ? Hud::HitRendimientoMenu : Hud::HitFocoAuto};
  s.padItem = -1;
  s.padSub = 0;
  for (size_t i = 0; i < found.size(); ++i) {
    for (auto [dx, dy] : {std::pair<int, int>{0, 1}, {0, -1}, {-1, 0}, {1, 0}}) {
      Hud::PadTarget t{};
      s.padHit = found[i];
      if (!hud.padCurrent(&t) || (dx && t.slider) || !hud.padMove(dx, dy) || !hud.padCurrent(&t)) continue;
      if (t.group == 1 && std::find(found.begin(), found.end(), t.hit) == found.end()) found.push_back(t.hit);
    }
  }
  return found;
}

int main() {
  int count = 0;
  for (int language = 0; language < idioma::kLenguas; ++language) {
    idioma::poner(language);
    Hud hud;
    std::string error;
    if (!hud.buildAtlas(&error) || !hud.hasText()) {
      std::fprintf(stderr, "No HUD font atlas: %s\n", error.c_str());
      return 1;
    }
    hud.animaciones(false);
    auto &s = hud.state();
    s.pad = s.overlayOn = s.focoVisible = true;
    s.reachMargin = 15;
    s.reliefStrength = 100;
    for (auto [w, h] : {std::pair<int, int>{1280, 720}, {1920, 1080}, {3840, 2160}}) {
      for (int mode = 0; mode < 4; ++mode) {
        s.rendimiento = mode == 3;
        s.focoAuto = mode == 1 || mode == 2;
        s.modoVisible = s.recordarVisible = mode < 2;
        s.reliefWhose = mode == 2 ? relief::kGame : relief::kVideo;
        s.headParallaxMost = mode == 2 ? 200 : 100;
        s.headParallax = mode == 2 ? 150 : 60;
        for (int axes : {-1, 1, 0, 2}) {
          s.menuRendimiento = s.rendimiento;
          s.menuNormal = !s.rendimiento;
          s.parallaxAxes = axes;
          s.parallaxSteady = axes == 2;
          s.padHit = s.rendimiento ? Hud::HitRendimientoMenu : Hud::HitFocoAuto;
          hud.begin(w, h);
          auto require = [&](bool condition, const char *message, Hud::Hit hit) {
            if (condition) return;
            std::fprintf(stderr, "FAIL %s %dx%d mode=%d axes=%d hit=%d: %s\n",
                         idioma::codigo(language), w, h, mode, axes, (int)hit, message);
            std::exit(1);
          };
          const auto targets = hud.padTargets();
          const auto seen = reachable(hud);
          const float scale = hud.scale();
          for (const auto &t : targets) {
            if (t.group != 1) continue;
            require(t.x >= 0 && t.y >= 0 && (t.x + t.w) * scale <= w + 1 && (t.y + t.h) * scale <= h + 1,
                    "control outside viewport", t.hit);
          }
          const Hud::Hit slider = s.rendimiento ? Hud::HitRendParalaje : Hud::HitHeadParallax;
          for (auto hit : {Hud::HitParallaxOff, Hud::HitParallaxHorizontal, Hud::HitParallaxBoth, Hud::HitParallaxSteady, slider}) {
            const bool visible = hit == slider ? axes != 0 : hit == Hud::HitParallaxSteady ? axes > 0 : axes >= 0;
            auto t = std::find_if(targets.begin(), targets.end(), [hit](const auto &item) { return item.hit == hit; });
            require((t != targets.end()) == visible, "control visibility", hit);
            if (!visible) continue;
            require(t->group == 1 && t->slider == (hit == slider), "incorrect group or type", hit);
            require(std::find(seen.begin(), seen.end(), hit) != seen.end(), "not reachable with D-pad", hit);
            require(hud.hit((t->x + t->w / 2) * scale, (t->y + t->h / 2) * scale) == hit, "mouse and D-pad disagree", hit);
          }
          if (axes >= 0) {
            s.padHit = Hud::HitParallaxHorizontal;
            require(hud.padMove(-1, 0) && s.padHit == Hud::HitParallaxOff && hud.padMove(1, 0) &&
                    s.padHit == Hud::HitParallaxHorizontal && hud.padMove(1, 0) && s.padHit == Hud::HitParallaxBoth,
                    "D-pad traversal along the row", Hud::HitParallaxHorizontal);
          }
          s.menuRendimiento = s.menuNormal = false;
          hud.begin(w, h);
          for (const auto &t : hud.padTargets())
            require((t.hit < Hud::HitParallaxOff || t.hit > Hud::HitParallaxSteady) && t.hit != slider, "stale target after close", t.hit);
          ++count;
        }
      }
    }
  }
  std::printf("PASS %d pill layouts, mouse hit testing and D-pad navigation\n", count);
}
