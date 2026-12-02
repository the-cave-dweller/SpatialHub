/* virtual_input.h — (2.0) a mouse and a keyboard of our own (uinput), for the controller on the desktop.

   Rodolfo: «considera también que el stick derecho del control permita usar controles del modo mando en el escritorio normal, como dar
   click a cosas y gatillos para scroll», «o sea, para tomar el mouse». On Wayland a program cannot move the pointer of the others (KWin's
   pointer-warp only moves it over our own surface); a device of our own can: KWin (libinput) takes it as one more mouse and one more
   keyboard, in any window and in Full 3D mode. It needs /dev/uinput writable by the user (Steam's udev rule gives it to the seat's user);
   without it, `open` says so and there is no mouse. Steam does the same for its controllers' desktop layout. */
#pragma once

#include <string>

class VirtualInput {
public:
  VirtualInput() = default;
  ~VirtualInput();
  VirtualInput(const VirtualInput &) = delete;
  VirtualInput &operator=(const VirtualInput &) = delete;

  bool open(std::string *err);
  bool isOpen() const { return mouse_ >= 0 && keys_ >= 0; }
  void close();

  void move(int dx, int dy);
  void button(int code, bool down);   /* BTN_LEFT, BTN_RIGHT, BTN_MIDDLE */
  /* vertical scroll in 120ths of a notch (positive = up, as the wheel turned away from the user); the whole notches go too */
  void wheel(int units);
  void hwheel(int units);   /* (2.0) sideways, in 120ths too (positive = to the right) */
  void key(int code, bool down);      /* KEY_* */
  void tap(int code) { key(code, true), key(code, false); }
  /* everything that is down goes up (the controller was handed to a game, or the mode was turned off) */
  void releaseAll();

private:
  int mouse_ = -1, keys_ = -1;
  int wheelRest_ = 0, hwheelRest_ = 0;
  bool down_[768] = {};
};
