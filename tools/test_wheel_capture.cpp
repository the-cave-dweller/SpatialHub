// (3.1.2) The controller wheel is never shown a second time under itself, over the Full 3D desktop or over a game (wheel_capture.h).
//   g++ -std=c++17 -Isrc tools/test_wheel_capture.cpp -o /tmp/test_wheel_capture && /tmp/test_wheel_capture
#include "wheel_capture.h"
#include <cassert>
#include <cstdio>

int main() {
  using namespace wheelcapture;
  assert(keepOutOfCapture("full3d"));      // the desktop is captured and shown again
  assert(keepOutOfCapture("video"));       // a game or a video: the window stream may fall back to the monitor's
  assert(!keepOutOfCapture("escritorio")); // the forced desktop session draws a pattern, nothing captured
  assert(!keepOutOfCapture("ninguna"));
  assert(!keepOutOfCapture(""));
  static_assert(!kFlattenDepthUnderWheel, "a depth map arrives every few frames: a patch flattened in it trails the carried wheel");
  std::puts("wheel capture: ok");
}
