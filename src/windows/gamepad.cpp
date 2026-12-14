/* gamepad.cpp — (Windows, M8 of docs/PORT-WINDOWS.md) the controllers through XInput (see gamepad.h and xinput_pad.h).

   The four XInput slots are read on each poll (a disconnected slot is asked again only every two seconds: asking an empty slot
   is slow). xinput1_4.dll is loaded at run time, with XInputGetStateEx (ordinal 100) for the Guide button; Windows 7's
   xinput9_1_0.dll serves without Guide. Controllers that are not XInput ones (a DualSense without Steam Input, generic HID pads)
   are not seen yet: GameInput or SDL would add them.

   There is no grab on Windows: XInput has no exclusive mode, so while the hub has the controller the game still sees it (the
   design's «no grab»). grab() only remembers it, for whoever asks, and the hub's open/close stays on the Guide release, as on
   Linux. */
#include "gamepad.h"
#include "xinput_pad.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace {

struct XInputStateRaw {   /* XINPUT_STATE, without xinput.h (the library is loaded at run time) */
  DWORD packet;
  WORD buttons;
  BYTE lt, rt;
  SHORT lx, ly, rx, ry;
};
struct XInputVibrationRaw {
  WORD left, right;
};
using GetStateFn = DWORD(WINAPI *)(DWORD, XInputStateRaw *);
using SetStateFn = DWORD(WINAPI *)(DWORD, XInputVibrationRaw *);

struct Library {
  HMODULE module = nullptr;
  GetStateFn getState = nullptr;
  SetStateFn setState = nullptr;
  bool guide = false;
  Library() {
    for (const wchar_t *name : {L"xinput1_4.dll", L"xinput9_1_0.dll", L"xinput1_3.dll"}) {
      module = LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
      if (module) break;
    }
    if (!module) return;
    getState = reinterpret_cast<GetStateFn>(reinterpret_cast<void *>(GetProcAddress(module, MAKEINTRESOURCEA(100))));
    guide = getState != nullptr;
    if (!getState) getState = reinterpret_cast<GetStateFn>(reinterpret_cast<void *>(GetProcAddress(module, "XInputGetState")));
    setState = reinterpret_cast<SetStateFn>(reinterpret_cast<void *>(GetProcAddress(module, "XInputSetState")));
  }
  static Library &get() {
    static Library l;
    return l;
  }
};

constexpr DWORD kSlots = 4;

}  // namespace

struct Gamepads::Impl {
  bool stickArrows = true;
  padxinput::Slot slots[kSlots];
  double nextProbe[kSlots] = {0, 0, 0, 0};
  pad::Edges edges;
  pad::Bindings bindings;
  bool grabbed = false, east = false, fresh = false;
  double rumbleUntil = -1.0;
  int rumbleSlot = -1;

  void unite(bool down[pad::kButtons]) {
    bool raw[pad::kButtons] = {};
    for (padxinput::Slot &s : slots)
      if (s.connected) s.addTo(raw, stickArrows);
    for (int b = 0; b < pad::kButtons; ++b) down[b] = raw[bindings.input[b]];
    if (east) std::swap(down[pad::A], down[pad::B]);
  }
  const padxinput::Slot *active() const {
    const padxinput::Slot *best = nullptr;
    for (const padxinput::Slot &s : slots)
      if (s.connected && (!best || s.activity > best->activity)) best = &s;
    return best;
  }
};

Gamepads::Gamepads() : d(new Impl) {
  const Library &l = Library::get();
  if (!l.getState) std::printf("[mando] XInput is not on this system: no controllers\n");
  else if (!l.guide) std::printf("[mando] XInput without XInputGetStateEx: the Guide button is not seen (Menu opens the hub)\n");
}
Gamepads::~Gamepads() {
  const Library &l = Library::get();
  if (d->rumbleSlot >= 0 && l.setState) {
    XInputVibrationRaw off{0, 0};
    l.setState((DWORD)d->rumbleSlot, &off);
  }
}

bool Gamepads::poll(double now, std::vector<pad::Event> &out) {
  static const bool logAll = [] {
    const char *e = std::getenv("ODYSSEYVK_MANDO_REGISTRO");
    return e && e[0] == '1';
  }();
  const size_t from = out.size();
  const Library &l = Library::get();
  if (!l.getState) return false;
  bool input = false, changedSet = false;
  for (DWORD i = 0; i < kSlots; i++) {
    padxinput::Slot &s = d->slots[i];
    if (!s.connected && now < d->nextProbe[i]) continue;
    XInputStateRaw raw{};
    if (l.getState(i, &raw) != ERROR_SUCCESS) {
      if (s.connected) {
        std::printf("[mando] controller %lu unplugged\n", (unsigned long)i + 1);
        s = padxinput::Slot{};
        d->edges.reset();   /* its releases will not come */
      }
      d->nextProbe[i] = now + 2.0;
      continue;
    }
    padxinput::State n;
    n.buttons = raw.buttons, n.lt = raw.lt, n.rt = raw.rt, n.lx = raw.lx, n.ly = raw.ly, n.rx = raw.rx, n.ry = raw.ry;
    if (!s.connected) {
      s.connected = true, s.guideKnown = l.guide, s.s = n, s.packet = raw.packet, s.activity = now;
      std::printf("[mando] XInput controller %lu%s\n", (unsigned long)i + 1, l.guide ? "" : " (without its Guide button)");
      changedSet = true;
      continue;
    }
    if (raw.packet == s.packet) continue;
    s.packet = raw.packet;
    if (s.take(n, now)) input = true;
  }
  std::fflush(stdout);
  bool down[pad::kButtons];
  d->unite(down);
  if (changedSet || d->fresh) {   /* what a controller just found holds is not a press */
    d->fresh = false;
    d->edges.prime(down);
  } else {
    d->edges.step(down, now, out);
  }
  if (d->rumbleSlot >= 0 && (double)GetTickCount64() / 1000.0 >= d->rumbleUntil && l.setState) {
    XInputVibrationRaw off{0, 0};
    l.setState((DWORD)d->rumbleSlot, &off);
    d->rumbleSlot = -1;
  }
  if (logAll)
    for (size_t i = from; i < out.size(); i++) std::printf("[mando] %s %s\n", pad::name(out[i].button), pad::kindName(out[i].kind));
  return input;
}

void Gamepads::grab(bool on) {
  if (on == d->grabbed) return;
  d->grabbed = on;
  std::printf("[mando] %s\n", on ? "the hub has the controller (Windows has no exclusive mode: the game still sees it)"
                                 : "the controller goes back to the game");
  std::fflush(stdout);
}
bool Gamepads::grabbed() const { return d->grabbed; }
bool Gamepads::ownsGrab() const { return false; }
void Gamepads::settle() { d->fresh = true; }
bool Gamepads::takenElsewhere() { return false; }   /* XInput is never taken from us */
bool Gamepads::idle() const {
  for (const padxinput::Slot &s : d->slots)
    if (s.connected && !s.atRest()) return false;
  return true;
}
int Gamepads::count() const {
  int n = 0;
  for (const padxinput::Slot &s : d->slots) n += s.connected ? 1 : 0;
  return n;
}
std::string Gamepads::names() const {
  std::string s;
  for (DWORD i = 0; i < kSlots; i++)
    if (d->slots[i].connected) s += (s.empty() ? "" : ", ") + std::string("XInput controller ") + std::to_string(i + 1);
  return s;
}
pad::Snapshot Gamepads::snapshot() const {
  const padxinput::Slot *s = d->active();
  if (!s) return {};
  pad::Snapshot r;
  r.name = "XInput controller " + std::to_string((s - d->slots) + 1);
  r.rumble = Library::get().setState != nullptr;
  r.grabbed = false;
  r.lx = padxinput::axis(s->s.lx), r.ly = padxinput::axis(s->s.ly, true);
  r.rx = padxinput::axis(s->s.rx), r.ry = padxinput::axis(s->s.ry, true);
  for (int b = 0; b < pad::kButtons; ++b) r.pressure[b] = s->pressure(static_cast<pad::Button>(b));
  return r;
}
bool Gamepads::testRumble() {
  const Library &l = Library::get();
  const padxinput::Slot *s = d->active();
  if (!s || !l.setState) return false;
  XInputVibrationRaw v{0x7800, 0x5000};
  const int slot = (int)(s - d->slots);
  if (l.setState((DWORD)slot, &v) != ERROR_SUCCESS) return false;
  d->rumbleSlot = slot;
  d->rumbleUntil = (double)GetTickCount64() / 1000.0 + 0.4;   /* the first poll 400 ms later stops it */
  return true;
}
void Gamepads::setBindings(const pad::Bindings &bindings) {
  if (d->bindings.input != bindings.input && idle()) d->bindings = bindings;
}
const pad::Bindings &Gamepads::bindings() const { return d->bindings; }
void Gamepads::confirmEast(bool on) { d->east = on; }
void Gamepads::rightStick(float *x, float *y) const {
  float bx = 0.0f, by = 0.0f;
  for (const padxinput::Slot &s : d->slots) {
    if (!s.connected) continue;
    const float sx = padxinput::axis(s.s.rx), sy = padxinput::axis(s.s.ry, true);
    if (sx * sx + sy * sy > bx * bx + by * by) bx = sx, by = sy;
  }
  *x = bx, *y = by;
}
void Gamepads::leftStick(float *x, float *y) const {
  float bx = 0.0f, by = 0.0f;
  for (const padxinput::Slot &s : d->slots) {
    if (!s.connected) continue;
    const float sx = padxinput::axis(s.s.lx), sy = padxinput::axis(s.s.ly, true);
    if (sx * sx + sy * sy > bx * bx + by * by) bx = sx, by = sy;
  }
  *x = bx, *y = by;
}
void Gamepads::leftStickArrows(bool on) { d->stickArrows = on; }
void Gamepads::triggers(float *lt, float *rt) const {
  float l = 0.0f, r = 0.0f;
  for (const padxinput::Slot &s : d->slots) {
    if (!s.connected) continue;
    l = std::max(l, s.pressure(d->bindings.input[pad::LT]));
    r = std::max(r, s.pressure(d->bindings.input[pad::RT]));
  }
  if (lt) *lt = l;
  if (rt) *rt = r;
}
