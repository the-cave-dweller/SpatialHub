// Link with vkui, idioma, video_previews and FreeType. No display or game is needed.
#include "depth_memory.h"
#include "idioma.h"
#include "marca.h"
#include "vkui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>

static void check(bool ok, const char *what) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", what);
    std::exit(1);
  }
}

static bool near(float a, float b) { return std::fabs(a - b) < 0.1f; }

static void verifyRow(Hud &hud, int w, int h, bool shader, bool extra, bool performance, bool oem) {
  auto &s = hud.state();
  s.pad = false;
  s.pastilla2D = shader;
  s.rendimiento = performance;
  s.depthSource = oem ? depthmem::kOem : 0;
  s.oemBase = 3;
  s.oemPill = oem;
  s.modoVisible = s.engranaje = true;
  s.effectsButton = extra;
  s.peliVisible = extra && !shader;
  s.peliHz = 120;
  s.weaveOn = !extra;
  hud.showOverlay(Hud::PillEntry::Pointer);
  hud.begin(w, h);
  float x, y, width, height;
  const float scale = hud.scale();
  check(hud.pillBounds(&x, &y, &width, &height) && near(height, 40 * scale) && near(x + width, w), "preview anchor");
  check(hud.padTargets().empty(), "hidden controls do not take focus");
  for (float pos : {0.04f, 0.5f, 0.8f, 0.96f})
    check(hud.hit(x + pos * width, y + height / 2) == Hud::HitExpandPill, "one safe click anywhere in preview");
  check(hud.hit(x - 2, y + height / 2) == Hud::HitNone, "old controls are inactive");
  hud.showOverlay();
  hud.begin(w, h);
  check(s.weaveOn == !extra && s.rendimiento == performance && !s.menuNormal, "expansion has no other action");
  check(hud.pillBounds(&x, &y, &width, &height) && near(height, 44 * scale) && near(x + width, w), "full row anchor");
  std::set<Hud::Hit> expected{Hud::HitEngranaje};
  if (shader) {
    expected.insert({Hud::HitP2dCerrar, Hud::HitP2dEfectos, Hud::HitP2dRend});
  } else {
    expected.insert({Hud::Hit3D, Hud::HitModoRed, Hud::HitModoNormal, Hud::HitModoDividido,
                     performance ? Hud::HitRendimientoMenu : Hud::HitFocoAuto});
    if (oem) expected.insert(Hud::HitOemPill);
    if (extra) expected.insert(Hud::HitPeli);
  }
  if (extra) expected.insert({Hud::HitEffectsEditor, Hud::HitFpsToggle});
  auto row = hud.padTargets();
  std::sort(row.begin(), row.end(), [](const auto &a, const auto &b) { return a.x < b.x; });
  float end = x / scale;
  for (const auto &t : row) {
    check(expected.erase(t.hit) == 1, "visible controls only");
    check(t.x >= end - 0.1f && t.x + t.w <= w / scale && t.y >= 0 && t.y + t.h <= 44, "separate targets inside row");
    end = t.x + t.w;
    check(hud.hit((t.x + t.w / 2) * scale, (t.y + t.h / 2) * scale) == t.hit, "mouse and controller agree");
  }
  check(expected.empty(), "all enabled controls reachable");
  hud.toggleOverlay();
  hud.begin(w, h);
  check(hud.huecoDeLaPastilla(&x, &y, &width, &height) && near(width, 170 * scale) && near(height, 6 * scale) &&
        near(x + width, w), "original activation strip");
  hud.showOverlay(Hud::PillEntry::Startup);
  hud.begin(w, h);
  check(hud.previewingPill(), "passive reveal returns to preview");
  s.pad = true;
  hud.begin(w, h);
  check(!hud.previewingPill() && hud.padTargets().size() == row.size(), "pad bypasses preview");
  hud.padHome();
  Hud::PadTarget target{};
  check(hud.padCurrent(&target), "controller has initial focus");
}

static void verifyLights(Hud &hud) {
  auto &s = hud.state();
  s = Hud::State{};
  // Leave the previous 4K pill hidden while moving onto a 720p output.
  s.overlayOn = false;
  s.fgEdge = s.gpu.available = true;
  hud.setScale(1);
  hud.animaciones(true);
  const int w = 1280, h = 720;
  auto sample = [&](double age, bool game, bool repeat) {
    hud.setOpeningHints(age, game, repeat);
    hud.begin(w, h);
    std::vector<float> buffer;
    hud.pintarCpu(0, 0, w, h, buffer);
    return buffer;
  };
  auto alpha = [&](const auto &pixels, int x, int y) { return pixels[(y * w + x) * 4 + 3]; };
  const auto first = sample(0.7, false, true);
  const auto base = sample(1.4, false, true);
  const auto second = sample(2.1, false, true);
  for (const auto &[x, y] : {std::pair{0, 360}, {w - 1, 360}, {w - 85, 0}}) {
    const float a = alpha(base, x, y), b = alpha(first, x, y);
    check(a > 0.35f && b > a + 0.05f && near(b, alpha(second, x, y)), "two peaks above a visible base");
  }
  float x, y, width, height;
  check(hud.fgStripBounds(&x, &y, &width, &height), "side strip enabled");
  for (int side : {0, w - 1}) {
    check(alpha(first, side, y - 1) == 0 && alpha(first, side, y + height) == 0, "side limits");
    check(alpha(first, side, y + 30) > 0.4f && alpha(first, side, y + height - 30) > 0.4f, "full usable height");
  }
  check(alpha(first, w - 171, 0) == 0 && alpha(first, w - 85, 62) < 0.1f && alpha(first, w - 85, 88) == 0, "only the top activation area");
  check(!hud.interactive() && hud.hit(w - 1, 360) == Hud::HitNone, "light captures no clicks");
  // Inspect the rendered color, including the dimmest phase. Premultiplied RGB must
  // follow the existing mode palette even when the halo changes opacity or width.
  for (auto mode : {marca::Palette::SpatialHub, marca::Palette::ShaderHub, marca::Palette::VirtualHub,
                    marca::Palette::Dlss, marca::Palette::Performance, marca::Palette::Oem}) {
    s.pastilla2D = mode == marca::Palette::ShaderHub;
    s.virtualSurface = mode == marca::Palette::VirtualHub;
    s.dlssLive = mode == marca::Palette::Dlss;
    s.rendimiento = mode == marca::Palette::Performance;
    s.depthSource = mode == marca::Palette::Oem ? depthmem::kOem : 0;
    const auto &rgb = marca::kAccents[(size_t)mode];
    for (double t : {0.7, 1.4}) {
      auto frame = sample(t, false, true);
      for (const auto &[px, py] : {std::pair{0, 360}, {w - 1, 360}, {w - 85, 0}}) {
        int pos = 4 * (py * w + px);
        for (int k = 0; k < 3; ++k)
          check(std::fabs(frame[pos + k] - frame[pos + 3] * rgb[k]) < 0.005f, "edge matches the active mode");
      }
    }
  }
  s.depthSource = 0;
  s.gpu.available = false;
  const auto single = sample(0.7, false, true);
  check(alpha(single, 0, 360) == 0 && alpha(single, w - 1, 360) > 0.35f, "single GPU");
  hud.animaciones(false);
  const auto still = sample(0.7, false, true);
  check(still == sample(1.4, false, true), "no pulses when animations are disabled");
  check(s.edgeLightsOnly && !s.centerHint, "repeat video has lights alone");
  sample(3.5, false, true);
  check(!s.edgeHint && !hud.vertexCount(), "repeat video returns to idle");
  sample(3.5, false, false);
  check(!s.edgeLightsOnly && s.edgeHint == 1 && !s.centerHint, "first video includes instructions");
  sample(3.5, true, false);
  check(s.centerHint == 1 && s.edgeHint == 1, "game retains the center prompt");
  sample(5.35, true, false);
  check(!s.edgeHint && !s.centerHint && !hud.setOpeningHints(6.0, true, false), "game hints stop updating");
}

int main() {
  int count = 0;
  for (int language = 0; language < idioma::kLenguas; ++language) {
    idioma::poner(language);
    Hud hud;
    std::string error;
    check(hud.buildAtlas(&error) && hud.hasText(), "HUD atlas");
    for (const auto &[w, h] : {std::pair{1280, 720}, {1920, 1080}, {2560, 1440}, {3840, 2160}}) {
      for (int mode = 0; mode < 4; ++mode) {
        for (bool extra : {false, true}) {
          verifyRow(hud, w, h, mode == 1, extra, mode == 2, mode == 3);
          ++count;
        }
      }
    }
    if (language == idioma::ES) verifyLights(hud);
  }
  std::printf("PASS: %d layouts and opening lights\n", count);
}
