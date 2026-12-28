// Build with c++ -std=c++17 -Isrc tools/test_video_pause.cpp
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "video_pause.h"

#include <cassert>
#include <iostream>

int main() {
  videopause::Window viewer;
  videopause::Report hub;
  const std::string player = "{test-window}";
  const std::string live = "streaming · PipeWire";
  const double start = 110000.25;
  auto holds = [&](double now) { return viewer.keepStream(player, now, true, true, live); };
  assert(!holds(start));
  assert(viewer.update("visible 110000", start) && !holds(start));
  assert(viewer.update("oculta 110000", start) && viewer.hidden);
  assert(!viewer.update("visible", start));
  assert(!viewer.update("visible 110007 paused {test-window}", start));
  assert(!viewer.update("visible 109990 paused {test-window}", start));
  hub.observe(player, start, true);
  assert(viewer.update(hub.mark("visible", start, player), start) && holds(start));
  assert(!viewer.keepStream("game", start, true, true, live));
  assert(!viewer.keepStream(player, start, true, false, live));
  assert(!viewer.keepStream(player, start, false, true, live));
  for (auto state : {"error", "connecting", "unconnected", "paused", ""})
    assert(!viewer.keepStream(player, start, true, true, state));
  assert(!holds(start + 5));
  assert(viewer.update(hub.mark("visible", start + 3, player), start + 3) && !holds(start + 3));
  assert(viewer.update(hub.mark("visible", start, "other"), start) && !holds(start));
  assert(viewer.update(hub.mark("oculta", start, player), start) && !holds(start));
  // Long pause with a new visibility marker while the window is idle.
  for (int i = 0; i <= 1230; i++) {
    const double t = start + i;
    hub.observe(player, t, true);
    assert(viewer.update(hub.mark("visible", t, player), t));
    assert(holds(t + .25));
    assert(!viewer.update("", t + .5) && holds(t + .5));
  }
  const double after = start + 1231;
  hub.observe(player, after, false);
  assert(viewer.update(hub.mark("visible", after, player), after));
  assert(!holds(after));
  // Replay retry times from a real pause when provided on standard input.
  double t;
  int checked = 0;
  while (std::cin >> t) {
    hub.observe(player, t - .5, true);
    assert(viewer.update(hub.mark("visible", t - .2, player), t));
    assert(holds(t));
    ++checked;
  }
  std::cout << "Pause, visibility, expiry, disconnected streams, missing frames, resume and "
            << checked << " replayed checks passed\n";
}
