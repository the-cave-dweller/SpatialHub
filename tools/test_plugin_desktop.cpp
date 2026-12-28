#include "plugin_desktop.h"
#include "pad_window_frame.h"
#include <cassert>
#include <iostream>

int main() {
  desktopplugin::Adapter adapter;
  assert(adapter.open());
  ShdStream denied{};
  assert(!adapter.capture(SHD_CAPTURE_WINDOW, "test-1", denied));
  desktopplugin::Snapshot invalid;
  ShdWindow w{};
  w.struct_size = sizeof w;
  w.id = "first";
  assert(desktopplugin::Snapshot::window(&invalid, &w));
  assert(!desktopplugin::Snapshot::window(&invalid, &w) && !invalid.valid);
  WindowMonitor wm;
  std::string err;
  assert(wm.open(&err) && wm.fd() >= 0 && wm.available());
  int changed = 0;
  wm.setOnChange([&] { ++changed; });
  assert(wm.outputs().size() == 2 && wm.refreshHz("RIGHT") == 120 && wm.outputNames()[0] == "LEFT");
  WindowInfo window;
  assert(wm.fullscreenCandidate(window, {}) && window.uuid == "test-1");
  assert(!wm.fullscreenCandidate(window, {"sample"}));
  assert(!wm.placeWindow(window, {5, 6, 320, 180}));
  assert(wm.setState("test-1", WindowInfo::Fullscreen, false));
  assert(wm.waitAndDispatch(30) == 1 && changed == 1 && wm.takeGeometryChanged());
  assert(wm.find("test-1", window) && !window.fullscreen());
  assert(wm.placeWindow(window, {5, 6, 320, 180}));
  assert(wm.dispatchPending() == 1 && !wm.placeWindow(window, {0, 0, 20, 20}));
  assert(wm.find("test-1", window) && window.x == 5 && window.h == 180);
  assert(!wm.close("test-1") && !wm.setState("test-1", WindowInfo::ExcludeFromCapture, true));
  assert(!wm.sendToOutput("test-1", "nonexistent") && wm.sendToOutput("test-1", "RIGHT"));
  wm.sincroniza();
  assert(wm.find("test-1", window) && window.x == 1920);
  std::vector<std::string> order;
  assert(wm.requestStackingOrder() && wm.takeStackingOrder(order) && order.size() == 1 && order[0] == window.uuid);
  assert(wm.showDesktop() && wm.waitAndDispatch(30) == 1);
  assert(wm.find("test-1", window) && window.minimized());
  assert(!wm.find("missing", window));
  std::cout << "PASS desktop events, state, geometry, focus, destinations, stacking and unsupported operations\n";
}
