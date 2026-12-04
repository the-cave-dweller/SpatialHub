// Headless divider, overlay and settings-order regression.
// Link with the viewer's vkui, idioma, ajuste, util and plataforma objects and FreeType.
#include "ajuste.h"
#include "depth_preview.h"
#include "vkui.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

int main() {
  int count = 0;
  const auto check = [&](bool pass, const char *description) {
    if (!pass) {
      std::fprintf(stderr, "FAIL: %s\n", description);
      std::exit(1);
    }
    std::printf("ok   %s\n", description);
    ++count;
  };

  depthdiag::Divider divider;
  check(divider.position == 0.5f && !divider.cursor, "starts at the center with no controller cursor");
  divider.step(0.1f, 0.1f, 0.08f, 0.08f, 0.01f, 640, 480);
  check(divider == depthdiag::Divider{}, "stick and triggers have the same dead zones as Effects");
  divider.step(1, 0, 0, 0, 0.05f, 640, 480);
  check(divider.cursor && divider.x > 0.5f && divider.y == 0.5f && divider.position == 0.5f,
        "the left stick starts the cursor without moving the divider");
  divider.hold(true, 640);
  check(!divider.dragging, "A away from the divider leaves it alone");
  divider.step(-1, 0, 0, 0, 0.05f, 640, 480);
  divider.hold(true, 640);
  check(divider.dragging, "A next to the divider starts the drag");
  divider.step(-1, 0.1f, 0, 1, 0.05f, 640, 480);
  check(divider.position == divider.x && divider.position < 0.5f && divider.y > 0.5f,
        "the held divider follows the cursor even with a trigger pressed");
  divider.hold(false, 640);
  const float dragged = divider.position;
  divider.step(1, 0, 0, 0, 0.05f, 640, 480);
  check(!divider.dragging && divider.position == dragged, "releasing A leaves the divider in place");
  divider.step(0, 0, 0, 1, 0.05f, 640, 480);
  check(std::abs(divider.position - dragged - 0.0425f) < 1e-6f, "RT uses the Effects slider speed");
  divider.step(0, 0, 1, 0, 0.05f, 640, 480);
  check(std::abs(divider.position - dragged) < 1e-6f, "LT moves the same distance in the other direction");
  divider.set(depthdiag::kMax);
  divider.step(0, 0, 0, 1, 1, 640, 480);
  check(divider.position == depthdiag::kMax, "the divider cannot leave the right edge");
  divider.set(depthdiag::kMin);
  divider.step(0, 0, 1, 0, 1, 640, 480);
  check(divider.position == depthdiag::kMin, "the divider cannot leave the left edge");

  depthdiag::PointerDrag pointer;
  divider.set(0.5f);
  check(!pointer.press(divider, 300, 640), "a click outside the depth handle passes through");
  check(pointer.press(divider, 330, 640) && !divider.cursor, "the mouse takes the depth handle from the pad");
  pointer.move(divider, 490, 640);
  check(divider.position == 0.75f, "dragging preserves the initial pointer offset");
  pointer.move(divider, -50, 640);
  check(divider.position == depthdiag::kMin, "out-of-bounds mouse motion stays inside the comparison");
  pointer.active = false;
  pointer.move(divider, 500, 640);
  check(divider.position == depthdiag::kMin, "released mouse movement leaves the comparison alone");

  std::string error;
  check(ajuste::escribir({}, {}, {{"depth_comparison", "mando:flat"}, {"profundidad_compacta", "toggle"}}, &error),
        "writes the targeted Guide order and the legacy compact order");
  std::map<std::string, std::string> words;
  std::map<std::string, double> numbers;
  std::string model;
  check(ajuste::leer(numbers, model, &words) && depthdiag::requestedOutput(words.at("depth_comparison")) == "flat" &&
        words.at("profundidad_compacta") == "toggle", "both orders round trip independently");
  check(depthdiag::requestedOutput("mando").empty() && !depthdiag::fromController("toggle"),
        "the older untargeted command and a keyboard toggle keep their meanings");
  check(depthdiag::requestedOutput("panel:DP-7") == "DP-7" && !depthdiag::fromController("panel:DP-7"),
        "a settings click targets its monitor without taking the controller");

  Hud hud;
  check(hud.buildAtlas(&error), "opens the CPU HUD without a display");
  auto &state = hud.state();
  state.desktopDepthView = true;
  constexpr int width = 160, height = 120;
  hud.setDepthThumbnail({10, 20, 30, 40, 50, 60, 70, 80}, 4, 2, {});
  const auto color = [](int x, int y, int rowWidth, const auto &pixels, int channel) {
    return pixels[(y * rowWidth + x) * 4 + channel];
  };
  std::vector<float> pixels, tile;
  hud.begin(width, height);
  hud.pintarCpu(0, 0, width, height, pixels);
  check(color(10, 10, width, pixels, 3) == 0.0f && color(78, 10, width, pixels, 3) == 0.0f,
        "left side is transparent for the compositor's real image");
  check(color(80, 10, width, pixels, 0) == 1.0f && color(80, 10, width, pixels, 3) == 1.0f,
        "a white divider spans the comparison");
  check(color(95, 10, width, pixels, 0) == 30.0f / 255.0f && color(95, 10, width, pixels, 3) == 1.0f &&
        color(145, 95, width, pixels, 0) == 80.0f / 255.0f, "right side draws opaque depth at its original coordinates");
  state.depthDivider.set(0.25f);
  hud.begin(width, height);
  hud.pintarCpu(0, 0, width, height, pixels);
  check(color(20, 10, width, pixels, 3) == 0.0f && color(60, 10, width, pixels, 0) == 20.0f / 255.0f &&
        color(95, 10, width, pixels, 0) == 30.0f / 255.0f, "moving the divider reveals depth without rescaling or recomputing it");
  state.depthDivider.set(0.75f);
  hud.begin(width, height);
  hud.pintarCpu(0, 0, width, height, pixels);
  check(color(110, 10, width, pixels, 3) == 0.0f &&
        color(145, 95, width, pixels, 0) == 80.0f / 255.0f, "moving the other way clears stale overlay pixels");
  hud.pintarCpu(100, 3, 42, 12, tile);
  check(color(10, 7, 42, tile, 3) == 0.0f && color(34, 7, 42, tile, 0) == color(134, 10, width, pixels, 0),
        "a partial repaint uses the same registered image and depth coordinates");
  state.desktopDepthView = false;
  state.overlayOn = false;
  hud.begin(width, height);
  hud.pintarCpu(0, 0, width, height, pixels);
  check(color(145, 95, width, pixels, 3) == 0.0f && hud.vertices().empty(), "closing removes map and divider");
  constexpr int viewerWidth = 640, viewerHeight = 480;
  state.depthDiagnostic = true;
  state.depthDivider = {};
  hud.begin(viewerWidth, viewerHeight);
  hud.pintarCpu(0, 0, viewerWidth, viewerHeight, pixels);
  const auto comparison = pixels;
  state.headPosePreview.visible = state.headPosePreview.valid = true;
  state.headPosePreview.yaw = 15.0f;
  hud.begin(viewerWidth, viewerHeight);
  hud.pintarCpu(0, 0, viewerWidth, viewerHeight, pixels);
  size_t changed = 0, outsideCorner = 0;
  for (size_t i = 0; i < pixels.size(); i += 4) {
    if (std::equal(pixels.begin() + i, pixels.begin() + i + 4, comparison.begin() + i)) continue;
    ++changed;
    const size_t x = i / 4 % viewerWidth, y = i / 4 / viewerWidth;
    outsideCorner += x < 440 || x >= 620 || y < 20 || y >= 200;
  }
  check(changed > 1000 && outsideCorner == 0, "the tracking face changes only the upper right corner of the comparison");
  std::printf("%d depth diagnostic checks passed\n", count);
}
