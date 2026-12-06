/* test_viewer_stages.cpp — src/viewer_stages.h: the built-in order, the neural plugin's viewer module before the effects, a module
   of a stage not open to plugins listed and not loaded, one turned off left out.
   g++ -std=c++17 -O1 -Isrc tools/test_viewer_stages.cpp -o /tmp/test_viewer_stages && /tmp/test_viewer_stages */
#include "viewer_stages.h"

#include <cstdio>

int main() {
  int failures = 0;
  auto check = [&](bool ok, const char *what) {
    if (!ok) std::printf("FAIL %s\n", what), failures++;
  };
  std::vector<plugins::Installed> inst(3);
  inst[0].manifest = plugins::parseManifest("id = neural\nabi = 1\nviewer = viewer.so\n"), inst[0].dir = "/p/neural", inst[0].abiOk = true;
  inst[1].manifest = plugins::parseManifest("id = scenes2\nabi = 1\nviewer = v.so\nstage = scene\n"), inst[1].dir = "/p/s", inst[1].abiOk = true;
  inst[2].manifest = plugins::parseManifest("id = off\nabi = 1\nviewer = v.so\nstage = frame\n"), inst[2].dir = "/p/o", inst[2].abiOk = true;
  std::map<std::string, plugins::Choice> chosen;
  chosen["off"].enabled = 0;
  const auto t = viewerstages::table(inst, chosen);
  std::vector<std::string> ids;
  for (const auto &p : t) ids.push_back(p.id);
  const std::vector<std::string> want = {"capture", "test", "backgrounds", "scenes2", "neural", "efectos", "weft", "mako-fg", "weave"};
  check(ids == want, "order");
  for (const auto &p : t) {
    if (p.id == "neural") check(p.loaded && p.module == "/p/neural/viewer.so" && !p.builtIn, "neural loaded at frame");
    if (p.id == "scenes2") check(!p.loaded, "scene stage listed, not loaded");
  }
  const std::string line = viewerstages::describe(t);
  check(line.find("frame: neural, efectos") != std::string::npos, line.c_str());
  std::printf(failures ? "test_viewer_stages: %d failures\n" : "test_viewer_stages: all passed\n", failures);
  return failures ? 1 : 0;
}
