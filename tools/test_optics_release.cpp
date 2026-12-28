// Link the real shutdown path with test devices only.
// g++ -std=c++17 -O1 -ffunction-sections -fdata-sections -Isrc tools/test_optics_release.cpp src/session.cpp -Wl,--gc-sections -o /tmp/test-optics
#include "optics_release.h"
#include "session.h"
#include <cassert>
#include <cstdio>

struct Reply {
  int calls = 0, successAt = 1;
  bool send() { return ++calls == successAt; }
};
static Reply lensReply, scalerReply;

Lens::~Lens() { close(); }
void Lens::close() { fd_ = -1; }
bool Lens::off() { assert(isOpen()); return lensReply.send(); }
Scaler::~Scaler() { close(); }
void Scaler::close() { fd_ = -1; }
bool Scaler::set3d(bool on, int *, int *) { assert(!on && fd_ >= 0); return scalerReply.send(); }

int main() {
  for (const int success : {1, 2, 3}) {
    Rig rig;
    rig.lens.adoptDeviceFd(70);
    rig.scaler.adoptDeviceFd(71);
    rig.lensOk = rig.scalerOn = true;
    scalerReply = lensReply = {0, success};
    rig.stopOptics();
    assert(!rig.lensOk && !rig.scalerOn);
    assert(!rig.lens.isOpen() && rig.scaler.deviceFd() < 0);
    rig.stopOptics();
    assert(lensReply.calls == (success == 1 ? 1 : 2));
    assert(scalerReply.calls == lensReply.calls);
  }
  Lens lens;
  int calls = 0;
  auto noReply = [&] { ++calls; return false; };
  assert(!optics::turnOff(lens, noReply) && !calls);
  lens.adoptDeviceFd(70);
  assert(!optics::turnOff(lens, noReply, std::chrono::milliseconds(0)) && calls == 1);
  assert(!optics::turnOff(lens, [&] { lens.adoptDeviceFd(72); return noReply(); }));
  assert(calls == 2);
  // The outgoing viewer can transfer its devices to Full 3D without
  // switching them off. Its destructor must never schedule a retry.
  lensReply = scalerReply = {};
  {
    Rig transferred;
    transferred.lens.adoptDeviceFd(70);
    transferred.scaler.adoptDeviceFd(71);
    transferred.lensOk = transferred.scalerOn = true;
  }
  assert(!lensReply.calls && !scalerReply.calls);
  std::puts("Optical shutdown checks passed");
}
