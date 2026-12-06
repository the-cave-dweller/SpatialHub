/* viewer_stages.h — (2.8.0) the Vulkan viewer's stages, in the order a frame goes through them, with what provides each one: the
   built-in pieces and the plugins' viewer modules (include/spatialhub/plugin.h: `viewer` and `stage` in plugin.conf).

       source     where the frame comes from: PipeWire capture of a window or the screen, the test pattern (vkview.cpp, «this
                  frame's source»)
       scene      what is drawn with the frame on the desktop: the screen savers' scenes and the wallpaper video (VkWeave::setSaver,
                  setWall; the backgrounds)
       frame      passes on the finished 2D frame, before generation and the weave: the neural pass (NeuralStage, the neural
                  plugin's viewer.so: src/neural_viewer.h, SHV ABI 1), then the ReShade effects (efectos_vk)
       generate   frame generation: Weft or MAKO FG (fgvideo.cpp)
       weave      the two eyes woven for the lens, the HUD and the cursor (VkWeave::frame); never a plugin's

   Today only `frame` takes a plugin's module, through the neural plugin's ABI; a manifest that names another stage is listed (so
   the hub and the logs can say what it is) but not loaded. The order is the one VkWeave::frame and runViewerVk follow; this table
   does not change it. tools/test_viewer_stages.cpp */
#pragma once

#include <string>
#include <vector>

#include "plugin_catalog.h"

namespace viewerstages {

enum class Stage { Source, Scene, Frame, Generate, Weave, Count };
inline const char *name(Stage s) {
  static const char *const n[] = {"source", "scene", "frame", "generate", "weave"};
  return s < Stage::Count ? n[(int)s] : "";
}
inline Stage of(const std::string &s) {
  for (int i = 0; i < (int)Stage::Count; i++)
    if (s == name((Stage)i)) return (Stage)i;
  return Stage::Count;
}
/* whether the viewer opens a plugin's module at that stage */
inline bool takesPlugins(Stage s) { return s == Stage::Frame; }

struct Provider {
  Stage stage;
  std::string id;        /* "capture", "neural", "efectos", "weft"… */
  bool builtIn = true;
  bool loaded = true;    /* a plugin's module the viewer opens */
  std::string module;    /* its path */
};
inline std::vector<Provider> builtIns() {
  return {{Stage::Source, "capture"},  {Stage::Source, "test"},     {Stage::Scene, "backgrounds"}, {Stage::Frame, "efectos"},
          {Stage::Generate, "weft"},   {Stage::Generate, "mako-fg"}, {Stage::Weave, "weave"}};
}
/* every provider, the plugins' viewer modules among them (installed, abi 1, enabled; `requires` is the hub's matter) */
inline std::vector<Provider> table(const std::vector<plugins::Installed> &inst, const std::map<std::string, plugins::Choice> &chosen) {
  std::vector<Provider> out = builtIns();
  for (const plugins::Installed &i : inst) {
    if (i.manifest.viewer.empty() || !i.abiOk) continue;
    const auto c = chosen.find(i.manifest.id);
    if (c != chosen.end() && c->second.enabled == 0) continue;
    const Stage s = of(i.manifest.stage);
    if (s == Stage::Count || s == Stage::Weave) continue;
    Provider p{s, i.manifest.id, false, takesPlugins(s), i.module(i.manifest.viewer)};
    /* the frame stage's plugins go before the effects, as the neural pass does */
    auto at = out.begin();
    while (at != out.end() && (int)at->stage <= (int)s && !(s == Stage::Frame && at->id == "efectos")) ++at;
    out.insert(at, p);
  }
  return out;
}
/* one line for the viewer's log: «source: capture, test · scene: backgrounds · frame: neural, efectos · …» */
inline std::string describe(const std::vector<Provider> &t) {
  std::string line;
  for (int s = 0; s < (int)Stage::Count; s++) {
    std::string these;
    for (const Provider &p : t)
      if ((int)p.stage == s) these += (these.empty() ? "" : ", ") + p.id + (p.loaded ? "" : " (not loaded: stage not open to plugins yet)");
    line += std::string(line.empty() ? "" : " · ") + name((Stage)s) + ": " + these;
  }
  return line;
}

}  // namespace viewerstages
