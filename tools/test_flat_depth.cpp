// CPU regression for the desktop shortcut and ShaderHub's on-demand image estimator.
// Link against the converter-enabled viewer's depth, profjuego and util objects.
#include "depth.h"
#include "depth_preview.h"

#include <cstdio>
#include <cstdlib>

int main() {
  const auto require = [](bool condition, const char *message) {
    if (!condition) {
      std::fprintf(stderr, "FAIL: %s\n", message);
      std::exit(1);
    }
  };
  const std::vector<WindowMonitor::Salida> outputs{{"disabled", 0, 0, 0, 0}, {"desk", 0, 0, 800, 600},
                                                   {"flat", -640, 0, 640, 480}};
  require(depthPreviewOutput(outputs, "flat", "desk", "desk") == "flat", "secondary with focus on the 3D display");
  require(depthPreviewOutput(outputs, "gone", "flat", "desk") == "flat", "focused secondary after a stale output reply");
  require(depthPreviewOutput(outputs, "desk", "flat", "desk") == "desk", "primary desktop preview");
  require(depthPreviewOutput(outputs, "", "", "flat") == "flat", "configured output without focus");
  require(depthPreviewOutput(outputs, "", "", "") == "desk", "first enabled output");
  require(depthPreviewOutput({}, "flat", "", "").empty(), "all outputs disconnected");

  setenv("ODYSSEYVK_MAPA", "224", 1);
  setenv("ODYSSEYVK_SIN_RED", "imagen", 1);
  setenv("ODYSSEYVK_SIN_RED_MEZCLA", "0.35", 1);
  constexpr const char *missing = "/nonexistent/spatialhub-depth-test.onnx";
  DepthNet reference, flat;
  std::string error;
  require(reference.init(missing, &error), "3D image estimator without a model");
  reference.setPasoFijo(DepthNet::kPasoRef);
  unsetenv("ODYSSEYVK_SIN_RED");
  flat.setImageOnly(true);
  require(flat.init(missing, &error), "2D Performance without a model");
  flat.setUsarJuego(true);
  flat.setPermitirJuego(true);
  flat.setPasoFijo(DepthNet::kPasoRef);
  require(flat.sinRed() == 2 && !flat.gameDepthWanted(), "2D Performance takes depth from the image");

  const int n = flat.size();
  std::vector<uint8_t> frame(n * n * 4, 128), map, expected, plain;
  for (bool textured : {false, true}) {
    if (textured) {
      for (int y = n / 4; y < n * 3 / 4; ++y)
        for (int x = n / 4; x < n / 2; ++x) {
          const int i = 4 * (y * n + x);
          frame[i] = (x % 8 < 4) ? 230 : 50;
          frame[i + 1] = 70;
        }
    }
    require(flat.estimate(frame.data(), n, n, map, &error) && reference.estimate(frame.data(), n, n, expected, &error),
            "estimate the synthetic frame in both modes");
    require(map.size() == (size_t)n * n && map == expected, "2D and 3D must produce identical maps");
    if (!textured) plain = map;
  }
  size_t changed = 0;
  for (size_t i = 0; i < map.size(); ++i) changed += map[i] != plain[i];
  require(changed > map.size() / 20, "the same height with new image detail must change depth");
  flat.setImageOnly(false);
  require(!flat.ready() && !flat.init(missing, &error), "normal mode again requires its configured source");
  flat.setImageOnly(true);
  require(flat.init(missing, &error) && flat.estimate(frame.data(), n, n, map, &error), "recover without a model");
  // Full 3D follows the settings' mode, not a stale ODYSSEYVK_SIN_RED left from performance mode.
  setenv("ODYSSEYVK_SIN_RED", "imagen", 1);
  DepthNet desktop;
  desktop.setFollowNoNetworkEnv(false);
  require(!desktop.init(missing, &error) && desktop.sinRed() == 0, "Full 3D outside performance mode opens the network despite the variable");
  desktop.setImageOnly(true);
  require(desktop.init(missing, &error) && desktop.sinRed() == 2, "Full 3D in performance mode estimates from the image");
  unsetenv("ODYSSEYVK_SIN_RED");
  std::printf("PASS: six output routes, two identical %dx%d map pairs, %zu/%zu pixels changed with texture, live policy reset\n",
              n, n, changed, map.size());
}
