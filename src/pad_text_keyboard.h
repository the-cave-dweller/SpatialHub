/* pad_text_keyboard.h — (3.0.58) a text field of the hub's panel opened with the controller brings the controller's on-screen keyboard
   (teclado.h), and what is typed goes into that field. Rodolfo: «las casillas de integraciones no abren el teclado del gamepad
   automáticamente».

   The panel holds the controller while its ring is on, so the service (which feeds the keyboard on the desktop) sees nothing: the panel asks
   the keyboard for itself, on its own socket (KeyboardLink(true)), and passes it the buttons while it is up. The keyboard writes with KWin's
   keys, which reach the field through the panel's keyboard focus as any typing. Pure, so tools/prueba_pad_text_keyboard.cpp tests it.

   · a field opened with the controller (A on the ring): `begun(Pad)` asks for the keyboard (`Show`);
   · a field opened with the mouse: `begun(Pointer)` asks only `ShowIfLead`: the keyboard comes if the controller is the desktop's mouse (the
     service says so), as a click on a text field does anywhere else; with a real mouse or keyboard nothing comes;
   · the field ends (Return, Escape, a click elsewhere, the panel closing): `ended()` hides what was asked for;
   · the keyboard closed by itself (Y, View) while the field was still being typed in: `closedByUser` ends the typing, the focus stays on
     the field, and the buttons are the panel's again */
#pragma once

#include "gamepad.h"

namespace padtextkb {

enum class Origin { Pointer, Pad };
enum class Ask { None, Show, ShowIfLead, Hide };

/* the name the keyboard knows a button by (teclado.cpp onPad); nullptr = not one of its buttons */
inline const char *buttonName(pad::Button b) {
  switch (b) {
    case pad::A: return "a";
    case pad::B: return "b";
    case pad::X: return "x";
    case pad::Y: return "y";
    case pad::LB: return "lb";
    case pad::RB: return "rb";
    case pad::Menu: return "menu";
    case pad::View: return "view";
    case pad::Up: return "up";
    case pad::Down: return "down";
    case pad::Left: return "left";
    case pad::Right: return "right";
    default: return nullptr;
  }
}
/* the kind letter of KeyboardLink::pad */
inline char kindLetter(pad::Event::Kind k) { return k == pad::Event::Press ? 'p' : k == pad::Event::Repeat ? 'r' : 'x'; }

/* the keyboard is asked for, and its answer takes this long at most to come: the buttons are passed on meanwhile */
constexpr double kAnswerWithin = 0.8;

class Route {
public:
  /* a field started to be typed in. `linked`: the keyboard is there to ask */
  Ask begun(Origin from, bool linked, double now) {
    if (!linked) return Ask::None;
    asked_ = true;
    pending_ = from == Origin::Pad;
    askedAt_ = now;
    return from == Origin::Pad ? Ask::Show : Ask::ShowIfLead;
  }
  /* the typing ended: hide the keyboard we may have brought */
  Ask ended() {
    const bool had = asked_ || shown_;
    asked_ = pending_ = false;
    return had ? Ask::Hide : Ask::None;
  }
  /* what the keyboard says (KeyboardLink::shown). True: it was closed by its own buttons while `typing`, and the panel ends the typing */
  bool state(bool shown, bool typing) {
    const bool closed = shown_ && !shown && typing;
    shown_ = shown;
    if (shown || closed) pending_ = false;   /* the answer came */
    if (closed) asked_ = false;
    return closed;
  }
  /* do the controller's buttons go to the keyboard now? Only while a field is being typed in and the keyboard is up (or just asked for) */
  bool forwards(double now, bool typing) const {
    return typing && (shown_ || (pending_ && now - askedAt_ < kAnswerWithin));
  }
  bool shown() const { return shown_; }

private:
  bool asked_ = false, pending_ = false, shown_ = false;
  double askedAt_ = 0.0;
};

}  // namespace padtextkb
