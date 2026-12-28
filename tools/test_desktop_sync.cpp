#include "desktop_sync.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace desktopsync;

int main() {
  assert(setting(nullptr) == Mode::Normal && setting("0") == Mode::Normal);
  assert(setting("1") == Mode::Normal && setting("EARLY") == Mode::Normal);
  assert(setting("early") == Mode::Early && setting("partial") == Mode::Partial);
  assert(supported(0x10de, 0x2c02, 3840, 2160, 165));
  assert(!supported(0x1002, 0x2c02, 3840, 2160, 165));
  assert(!supported(0x10de, 0x2684, 3840, 2160, 165));
  assert(!supported(0x10de, 0x2c02, 1920, 1080, 165));
  assert(!supported(0x10de, 0x2c02, 3840, 2160, 60));
  assert(compatibleBeam(false, false, 0));
  assert(compatibleBeam(true, true, 1.0f));
  assert(!compatibleBeam(true, false, 1.0f));
  assert(!compatibleBeam(true, true, 1.5f));
  assert(!compatibleBeam(true, true, 2.0f));
  assert(!compatibleBeam(true, true, NAN));
  Control c;
  assert(c.step(Mode::Normal, 0, 165, 165, 10) == Mode::Normal);
  assert(c.step(Mode::Early, 1, 165, -1, 0) == Mode::Normal);
  assert(c.step(Mode::Early, 2, 165, 164.9, 0.8) == Mode::Partial);
  assert(c.step(Mode::Early, 4, 165, 164.9, 2.1) == Mode::Early);
  assert(c.step(Mode::Early, 4.1, 165, 164.9, 0) == Mode::Partial);
  assert(c.step(Mode::Early, 7, 165, 164.9, 2.9) == Mode::Partial);
  assert(c.step(Mode::Early, 20, 165, 164.9, 3) == Mode::Early);
  assert(c.step(Mode::Early, 20.1, 165, 158, 0.1) == Mode::Normal);
  assert(c.step(Mode::Early, 23, 165, 165, 2.8) == Mode::Normal);
  assert(c.step(Mode::Early, 40, 165, 165, 3) == Mode::Partial);
  assert(c.step(Mode::Early, 41, 165, -1, 0) == Mode::Normal);
  assert(c.step(Mode::Normal, 42, 165, 165, 3) == Mode::Normal);
  assert(c.step(Mode::Early, 46, 165, 165, 3) == Mode::Normal);  // A mode change must not erase cooldown.
  Control partial;
  assert(partial.step(Mode::Partial, 46, 165, 164.9, 3) == Mode::Partial);
  assert(partial.step(Mode::Partial, 47, 165, 160, 0) == Mode::Normal);
  assert(partial.step(Mode::Partial, 49, 165, 165, 2) == Mode::Normal);
  assert(partial.step(Mode::Partial, 57, 165, 165, 2) == Mode::Partial);
  assert(partial.step(Mode::Partial, 57.1, 165, NAN, 3) == Mode::Normal);
  assert(delay(1.0, 1.0, 165, false) > 0.004 && delay(1.0, 1.0, 165, false) < 0.0041);
  assert(delay(1.0, 1.0, 165, true) == 0);
  assert(delay(1.0, 1.1, 165, false) == 0);
  assert(delay(1.0, 0.9, 165, false) == 0);
  assert(delay(1.0, 1.0, 0, false) == 0);
  std::puts("PASS desktop timing policy");
}
