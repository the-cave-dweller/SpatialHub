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
  check(depthdiag::requestedState("show:DP-7") == std::optional<bool>(true) &&
        depthdiag::requestedState("hide:DP-7") == std::optional<bool>(false) &&
        depthdiag::fromPanel("show:DP-7") && depthdiag::requestedOutput("hide:DP-7") == "DP-7" &&
        !depthdiag::fromController("show:DP-7"), "the settings column names the state it wants on its monitor");
  check(!depthdiag::requestedState("panel:DP-7") && !depthdiag::requestedState("mando:DP-7") &&
        !depthdiag::requestedState("toggle"), "the wheel, the shortcut and older panels still toggle");

  // The palette weave.frag paints: grey depth, shaded orange relief and cyan on the screen plane.
  const auto near = [](float a, float b) { return std::abs(a - b) < 1e-5f; };
  const auto grey = depthdiag::shade(0.5f, depthdiag::Tone::Depth);
  const auto orange = depthdiag::shade(0.8f, depthdiag::Tone::Relief);
  const auto cyan = depthdiag::shade(0.78f, depthdiag::Tone::Plane);
  check(grey[0] == 0.5f && grey[1] == 0.5f && grey[2] == 0.5f, "depth alone stays grey");
  check(near(orange[0], 0.8f + (0.86f - 0.8f) * 0.85f) && near(orange[1], 0.8f + (0.45f * 0.86f - 0.8f) * 0.85f) &&
        near(orange[2], 0.8f + (0.05f * 0.86f - 0.8f) * 0.85f), "relief takes the shader's shaded orange");
  check(near(cyan[0], 0.078f) && near(cyan[1], 0.078f + 0.85f * 0.9f) && near(cyan[2], 0.078f + 0.9f),
        "the screen plane takes the shader's cyan");

  // Three windows on a 1000x500 desktop, bottom to top: one behind, one on the plane and the focused one ahead.
  WindowMonitor::Salida desktop;
  desktop.w = 1000, desktop.h = 500;
  const std::vector<desk3d::Window> stack{{"behind", 0, 0, 300, 250, false, false},
                                          {"plane", 350, 0, 300, 250, false, false},
                                          {"ahead", 700, 0, 300, 250, true, false}};
  const auto image = desktopDepthImage(stack, desktop, 100, 50);
  const auto texel = [&](int x, int y) { return image.data() + ((size_t)y * 100 + x) * 4; };
  check(image.size() == 100u * 50u * 4u && texel(15, 10)[3] == 255, "the desktop map is an opaque RGBA image");
  check(texel(15, 10)[0] == texel(15, 10)[1] && texel(15, 10)[1] == texel(15, 10)[2] &&
        texel(15, 10)[0] == (uint8_t)std::lround(255.0 * desk3d::kFirstBehind), "a window behind the plane stays grey");
  check(texel(50, 10)[2] > 200 && texel(50, 10)[0] < 40, "the window on the screen plane goes in cyan");
  check(texel(85, 10)[0] > 200 && texel(85, 10)[0] > texel(85, 10)[1] && texel(85, 10)[1] > texel(85, 10)[2],
        "the window ahead of the plane goes in orange");
  check(texel(15, 45)[0] == texel(15, 45)[2] && texel(15, 45)[0] > texel(15, 30)[0],
        "the bare desktop keeps Performance mode's grey height cue");
  const auto single = desktopDepthImage({{"only", 100, 100, 400, 300, true, false}}, desktop, 100, 50);
  check(single[((size_t)20 * 100 + 30) * 4 + 2] > 200 && single[((size_t)20 * 100 + 30) * 4] < 40,
        "a lone focused window rests on the screen plane");

  Hud hud;
  check(hud.buildAtlas(&error), "opens the CPU HUD without a display");
  auto &state = hud.state();
  state.desktopDepthView = true;
  check(state.depthImageBlend == depthdiag::kImageBlend, "the desktop shows through the map by half from the start");
  state.depthImageBlend = 0.0f;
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
  state.depthImageBlend = 0.5f;
  hud.begin(width, height);
  hud.pintarCpu(0, 0, width, height, pixels);
  check(near(color(145, 95, width, pixels, 3), 0.5f) && near(color(145, 95, width, pixels, 0), 0.5f * 80.0f / 255.0f) &&
        color(110, 10, width, pixels, 3) == 0.0f, "the image blend leaves the map half transparent, premultiplied");
  hud.setDepthImage({255, 115, 13, 255, 0, 217, 255, 255}, 2, 1);
  hud.begin(width, height);
  hud.pintarCpu(0, 0, width, height, pixels);
  check(near(color(150, 60, width, pixels, 1), 0.5f * 217.0f / 255.0f) && near(color(150, 60, width, pixels, 2), 0.5f) &&
        color(150, 60, width, pixels, 0) == 0.0f, "a coloured map keeps its palette under the blend");
  state.depthImageBlend = 0.0f;
  hud.setDepthThumbnail({10, 20, 30, 40, 50, 60, 70, 80}, 4, 2, {});
  hud.begin(width, height);
  hud.pintarCpu(0, 0, width, height, pixels);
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
