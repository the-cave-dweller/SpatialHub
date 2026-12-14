/* Windows stub for M1 of docs/PORT-WINDOWS.md: no controllers until XInput or GameInput land (M8). The viewer then works with
   the mouse and the keyboard, as on Linux with `mando = no`. */
#include "gamepad.h"

struct Gamepads::Impl {
  pad::Bindings bindings;
};

Gamepads::Gamepads() : d(new Impl) {}
Gamepads::~Gamepads() = default;
bool Gamepads::poll(double, std::vector<pad::Event> &) { return false; }
void Gamepads::grab(bool) {}
bool Gamepads::grabbed() const { return false; }
bool Gamepads::ownsGrab() const { return false; }
void Gamepads::settle() {}
bool Gamepads::takenElsewhere() { return false; }
bool Gamepads::idle() const { return true; }
int Gamepads::count() const { return 0; }
std::string Gamepads::names() const { return {}; }
pad::Snapshot Gamepads::snapshot() const { return {}; }
bool Gamepads::testRumble() { return false; }
void Gamepads::setBindings(const pad::Bindings &bindings) { d->bindings = bindings; }
const pad::Bindings &Gamepads::bindings() const { return d->bindings; }
void Gamepads::confirmEast(bool) {}
void Gamepads::rightStick(float *x, float *y) const {
  if (x) *x = 0.0f;
  if (y) *y = 0.0f;
}
void Gamepads::leftStick(float *x, float *y) const {
  if (x) *x = 0.0f;
  if (y) *y = 0.0f;
}
void Gamepads::leftStickArrows(bool) {}
void Gamepads::triggers(float *lt, float *rt) const {
  if (lt) *lt = 0.0f;
  if (rt) *rt = 0.0f;
}
