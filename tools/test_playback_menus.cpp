// Link with vkui, idioma, video_previews and FreeType. No game or window system required.
#include "edge_menu.h"
#include "idioma.h"
#include "vkui.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

struct Bounds {
  float x = 0, y = 0, w = 0, h = 0;
  float right() const { return x + w; }
  float bottom() const { return y + h; }
};

static int language, width, height, scenario;
static void check(bool ok, const char *name) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s, language %d, %dx%d, case %d\n", name, language, width, height, scenario);
    std::exit(1);
  }
}

static Bounds fps(Hud &hud) {
  Bounds b;
  check(hud.fpsBoxBounds(&b.x, &b.y, &b.w, &b.h), "counter present");
  check(b.x >= 0 && b.y >= 0 && b.right() <= width + 1 && b.bottom() <= height, "counter fits");
  return b;
}

static void configure(Hud &hud, int style, bool video) {
  auto &s = hud.state();
  s = Hud::State{};
  s.overlayOn = false;
  s.pastilla2D = video;
  s.fpsModo = video ? 3 : 1;
  s.dlssLive = !video;
  s.crtAutoHz = style == 1 ? 75.0 : 0.0;
  s.fpsCuadro = s.engranaje = s.modoVisible = s.focoVisible = s.fgEdge = true;
  s.fpsEstilo = style;
  s.fpsJuego = 60;
  s.fpsCapa = 60;
  auto &g = s.fg;
  g.video = g.videoWeft = video;
  g.exe = video ? "" : "Example.exe";
  g.mako = g.generador = g.lsfg = g.medida = true;
  g.modelo = 2;
  g.videoModelo = 1;
  g.weftLive = g.weftJit = g.jit = g.propio = g.puesta = g.videoPuesta = true;
  g.multiplicador = g.videoMult = 2;
  g.reales = g.generados = g.weftReal = g.weftMade = 60;
  g.enPantalla = 120;
  g.weftShare = 0.5f;
  g.weftCost = 2.2f;
}

static void counterTransitions(Hud &hud, int style, bool video) {
  scenario = style + (video ? 5 : 0);
  configure(hud, style, video);
  auto &s = hud.state();
  hud.begin(width, height);
  const Bounds original = fps(hud);
  check(std::fabs(original.right() - width) < 1, "style anchored to edge");
  check(hud.hit(original.x + 5, original.y + 5) == Hud::HitNone, "passive corner");
  for (bool preview : {true, false}) {
    hud.showOverlay(preview ? Hud::PillEntry::Pointer : Hud::PillEntry::Direct);
    s.menuNormal = !preview;
    hud.begin(width, height);
    Bounds pill;
    check(hud.pillBounds(&pill.x, &pill.y, &pill.w, &pill.h), "pill present");
    const Bounds badge = fps(hud);
    check(badge.right() < width - hud.panelW() * hud.scale() && badge.h == 32 * hud.scale(), "beside the pill");
    if (s.crtAutoHz > 0) check(pill.x - badge.right() > 50 * hud.scale(), "separate CRT readout");
    check(hud.hit(badge.x + badge.w / 2, badge.y + badge.h / 2) == Hud::HitNone, "readout has no action");
    s.fg.screenTotal = 99;
    hud.begin(width, height);
    check(std::fabs(fps(hud).x - badge.x) < 0.1f, "stable width when crossing 100");
    s.fg.screenTotal = -1;
  }
  s.menuNormal = false;
  s.overlayOn = false;
  hud.begin(width, height);
  const auto restored = fps(hud);
  check(restored.w == original.w && restored.h == original.h && s.fpsEstilo == style, "style restored");
  s.fpsCuadro = false;
  hud.begin(width, height);
  Bounds box;
  check(!hud.fpsBoxBounds(&box.x, &box.y, &box.w, &box.h), "no stale box after disabling FPS");
}

// The same HUD is reused across refreshes. Removed rows must also leave
// the pointer map and the gamepad navigation list.
static void weftOnlyTargets(Hud &hud) {
  for (int context : {0, 1, 2}) {
    configure(hud, 0, context == 2);
    auto &s = hud.state();
    s.menuFg = true;
    auto &g = s.fg;
    g.scope = context == 1;
    const int model = context == 2 ? 1 : context == 1 ? 9 : 7;
    for (int flags : {7, 0, 1, 2, 4, 5, 3, 0, 7}) {
      scenario = context * 10 + flags;
      g.mako = flags & 1;
      g.generador = flags & 2;
      g.lsfg = flags & 4;
      const bool choose = g.video ? g.generador : g.mako && (g.generador || g.lsfg);
      g.modelo = choose ? 2 : 1;
      g.defModel = choose ? 0 : 3;
      g.videoModelo = choose ? 1 : 0;
      hud.begin(width, height);
      bool shown[16] = {};
      for (const auto &t : hud.padTargets()) {
        if (t.hit >= Hud::HitFgOpcion0 && t.hit <= Hud::HitFgOpcionFin)
          shown[(int(t.hit) - int(Hud::HitFgOpcion0)) / 8] = true;
      }
      check(shown[model] == choose, "model or location only with an alternative");
      if (!g.video) check(!shown[5] && !hud.fgOptionEnabled(5, 0), "no download action for external providers");
      if (!choose) {
        for (int row : {1, 7, 9}) {
          check(!shown[row], "no hidden picker target");
          for (int code = 0; code < 8; ++code)
            check(!hud.fgOptionEnabled(row, code), "no hidden picker action");
        }
        check(shown[2] && shown[6] && shown[g.video ? 5 : 3], "Weft power, presentation and pacing stay available");
        check(hud.fgOptionEnabled(2, 5), "Weft x6 remains usable");
      }
    }
  }
}

static void edgeTargets(Hud &hud, int example) {
  scenario = 10 + example;
  configure(hud, 0, example == 2);
  auto &s = hud.state();
  s.menuFg = true;
  if (example == 1) {
    s.fg.neuralExpanded = true;
    s.fg.neuralWidth = 5120;
    s.fg.neuralHeight = 1440;
  } else if (example == 3) {
    s.fg.modelo = 1;
    s.fg.enJuego = s.fg.generadorJuego = true;
    s.fg.automatico = "85 %";
  } else if (example >= 4) {
    auto &g = s.gpu;
    g.available = g.left = g.split = g.neural = g.gamePlugin = g.beam = g.wholeAllowed = true;
    g.shield = example == 5;
    g.output = g.viewerName = g.activeWeft = "GPU 1";
    g.other = g.gameName = "GPU 2";
    g.app = "Example";
  }
  hud.begin(width, height);
  Bounds menu;
  check(hud.menuFgBounds(&menu.x, &menu.y, &menu.w, &menu.h), "drawer present");
  check(menu.x >= -1 && menu.y >= 0 && menu.right() <= width + 1 && menu.bottom() <= height + 1, "drawer fits output");
  const auto readout = fps(hud);
  if (s.gpu.left) check(readout.x > menu.right(), "left menu keeps the corner counter");
  else check(readout.x >= menu.x && readout.right() <= menu.right() && readout.y >= menu.y &&
             readout.bottom() < menu.y + 56 * hud.scale(), "FPS in the frame-generation header");
  int targets = 0;
  for (const auto &t : hud.padTargets()) {
    if (t.hit < Hud::HitFgOpcion0 || t.hit > Hud::HitFgOpcionFin) continue;
    ++targets;
    const int code = int(t.hit) - int(Hud::HitFgOpcion0);
    const bool enabled = hud.fgOptionEnabled(code / 8, code % 8);
    if (s.gpu.shield) check(!enabled, "shield retains locks");
    const float x = (t.x + t.w / 2) * hud.scale(), y = (t.y + t.h / 2) * hud.scale();
    check(y > menu.y && y < menu.bottom() && hud.onFgMenu(x, y), "controller target inside drawer");
    check(hud.hit(x, y) == (enabled ? t.hit : Hud::HitFgFondo), "hit and enabled state agree");
  }
  check(s.gpu.left ? targets == 11 : targets >= 2, "expected controls");
  s.fpsCuadro = false;
  hud.begin(width, height);
  Bounds hidden;
  check(!hud.fpsBoxBounds(&hidden.x, &hidden.y, &hidden.w, &hidden.h), "drawer respects hidden FPS");
  s.fpsCuadro = true;
  hud.showOverlay(Hud::PillEntry::Direct);
  hud.begin(width, height);
  Bounds pill;
  check(hud.pillBounds(&pill.x, &pill.y, &pill.w, &pill.h), "pill with drawer");
  check(hud.menuFgBounds(&menu.x, &menu.y, &menu.w, &menu.h), "drawer stays open");
  check(menu.y >= pill.bottom() && menu.bottom() <= height + 1, "drawer clear of pill");
  check(fps(hud).bottom() <= pill.bottom(), "total beside pill with drawer");
  s.overlayOn = false;
  s.menuFg = false;
  hud.begin(width, height);
  check(std::fabs(fps(hud).right() - width) < 1, "corner counter returns on the first closed frame");
}

int main() {
  edgemenu::PillIdle idle;
  check(!idle.shouldHide(0, false, false) && !idle.shouldHide(20, true, false), "hidden time ignored");
  check(!idle.shouldHide(21.99, true, false) && idle.shouldHide(22, true, false), "two second delay");
  check(!idle.shouldHide(23, true, true) && !idle.shouldHide(32, true, true), "busy holds the pill");
  check(!idle.shouldHide(33, true, false) && idle.shouldHide(35, true, false), "idle after interaction");
  int transitions = 0, menus = 0;
  for (language = 0; language < idioma::kLenguas; ++language) {
    idioma::poner(language);
    Hud hud;
    std::string error;
    check(hud.buildAtlas(&error) && hud.hasText(), "text atlas");
    hud.animaciones(false);
    for (auto [w, h] : {std::pair{1280, 720}, {1366, 768}, {1920, 1080}, {2560, 1440}, {3840, 2160}}) {
      width = w;
      height = h;
      for (int i = 0; i < 5; ++i)
        for (bool video : {false, true}) {
          counterTransitions(hud, i, video);
          ++transitions;
        }
      weftOnlyTargets(hud);
      for (int i = 0; i < 6; ++i) {
        edgeTargets(hud, i);
        ++menus;
      }
    }
  }
  std::printf("PASS %d FPS transitions and %d edge layouts\n", transitions, menus);
}
