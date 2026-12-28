// CPU-only. Build with c++ -std=c++17 tools/test_neural_history.cpp
#include "../src/neural_history.h"

#include <cstdio>
#include <cstdlib>

int main() {
  using namespace neuralviewer;
  TemporalHistory h;
  int checks = 0;
  const auto frame = [&](bool reset, bool submit = true, int content = 2, int width = 1920, int height = 1080, int format = 37, bool comparing = false) {
    ++checks;
    if (h.begin(content, width, height, format, comparing) != reset) {
      std::fprintf(stderr, "Unexpected history at step %d\n", checks);
      std::exit(1);
    }
    if (submit) h.submitted();
  };

  h.configure(2, "model = A\nmodel_interval = 3");
  h.observe("A", {Feed::Capture, 10});
  frame(true);
  h.observe("A", {Feed::Capture, 11});
  frame(false);
  h.observe("A", {Feed::Capture, 15});  // Producer dropped frames.
  h.observe("A", {Feed::Capture, 18});  // One accepted capture bypassed the pass.
  frame(false);
  h.observe("A", {Feed::Capture, 18});
  frame(false);
  h.observe("A", {Feed::Capture, 1});
  frame(true);
  h.observe("B", {Feed::Capture, 2});
  frame(true);
  h.observe("A", {Feed::Capture, 3});
  frame(true);
  h.observe("A", {Feed::Guest, 4});
  frame(true);
  h.observe("A", {Feed::Guest, 4});  // Guesthouse pointer redraw.
  frame(false);
  h.observe("A", {Feed::Wgc, 5, 222});
  frame(true);
  h.observe("A", {Feed::Hook, 6, 222, 1});
  frame(true);
  h.observe("A", {Feed::Hook, 14, 222, 1});
  frame(false);
  h.observe("A", {Feed::Hook, 15, 222, 15});
  frame(true, false);  // The module is not ready at the start of the new epoch.
  h.observe("A", {Feed::Hook, 16, 222, 15});
  frame(true);
  h.observe("A", {Feed::Hook, 17, 223, 15});
  frame(true);
  h.configure(0, "model = B");
  h.configure(2, "model = A\nmodel_interval = 3");
  frame(false);
  h.configure(2, "model = B");
  frame(true);
  h.configure(2, "model = A\nmodel_interval = 3");
  frame(true);
  frame(false);
  frame(true, true, 1);
  frame(true);
  frame(true, true, 2, 1280, 720);
  frame(true);
  frame(true, true, 2, 1920, 1080, 44);
  frame(true, true, 2, 1920, 1080, 44, true);
  frame(false, true, 2, 1920, 1080, 44, true);
  h.invalidate();
  frame(true, true, 2, 1920, 1080, 44, true);
  std::printf("%d neural history checks passed\n", checks);
}
