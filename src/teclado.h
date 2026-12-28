/* teclado.h — (2.0) the controller's on-screen keyboard, as KWin's input method (input-method-unstable-v1). Rodolfo: «deberias poder con
   los campos de texto y el boton a no?, tipo linux movil».

   KWin starts it (`[Wayland] InputMethod` in kwinrc points at its .desktop) and tells it when a text field gets the focus and when it loses
   it, whatever was used to get there (MEASURED on 1 Dec with the mouse in several programs: an activate and a deactivate at each click). It
   shows itself as KWin's input panel, at the foot of the screen, and KWin moves the window up so that the field is not under it, as on a
   phone (or next to the field, `teclado_lugar = campo`: see teclado.cpp); it writes in the field through KWin (commit_string, and Backspace, Enter and the arrows as keysyms), in any layout and in any
   alphabet.

   It comes out by itself only when the controller is the one in use on the desktop (the service says so: `lead`): with A on a text field.
   Y brings it and hides it anywhere (KWin's forceActivate: also in programs without text fields of their own, where KWin types its keys). The
   controller's buttons reach it through the service, which already reads the controller (the desktop's mouse, desk_mouse.h), on a socket of
   the user's in XDG_RUNTIME_DIR; the mouse and a finger click its keys directly.

   Over a game, ⊙ + Y (Rodolfo: «debes pensar un poco en quitarle el control temporalmente a y de la pantalla de juego por si debes escribir algo»): the
   service takes the controller from the game while the keyboard is up (Gamepads::grab, which first lets go of what was held), and gives it
   back when it hides and nothing is held. KWin puts input panels above windows at full screen and does not resize those; what is written
   reaches the game as keys (KWin types them for programs without text fields of their own, XWayland's and Proton's).

   `spatialhub keyboard [--log FILE]` is what KWin starts (`teclado` is its alias); `keyboardRegister` puts it in kwinrc (or takes it
   out) */
#pragma once
#include "gamepad.h"

#include <cstdio>
#include <cstdlib>
#include <string>

int cmdTeclado(int argc, char **argv);

/* the socket where the keyboard listens to the service: $XDG_RUNTIME_DIR/odysseyvk-teclado.sock (empty without XDG_RUNTIME_DIR); the hub's
   panel has its own beside it (-panel), so that its link does not take the service's place */
std::string keyboardSocketPath(bool panel = false);

/* (2.0) the keyboard in KWin: on = ours is KWin's input method (its .desktop in ~/.local/share/applications, pointing at this binary, and
   kwinrc's [Wayland] InputMethod at it); off = out of kwinrc, if it is ours. Another input method (Maliit, fcitx...) is not replaced unless
   `replace`, and then it is kept (~/.local/state/odysseyvk/teclado-anterior) to put it back when ours goes. KWin finds out by itself
   (kwriteconfig6 --notify). The result for the log; empty if nothing changed */
std::string keyboardRegister(bool on, bool replace = false);

inline std::string keyboardDesktopPath() {
  const char *h = std::getenv("HOME");
  const char *x = std::getenv("XDG_DATA_HOME");
  const std::string base = x && *x ? std::string(x) : std::string(h ? h : "") + "/.local/share";
  return base + "/applications/odysseyvk-teclado.desktop";
}
/* what kwinrc has now: 0 nothing, 1 ours, 2 another one */
inline int keyboardRegistered() {
  std::string now;
  if (FILE *p = ::popen("kreadconfig6 --file kwinrc --group Wayland --key InputMethod 2>/dev/null", "r")) {
    char b[512];
    while (std::fgets(b, sizeof b, p)) now += b;
    ::pclose(p);
  }
  while (!now.empty() && (now.back() == '\n' || now.back() == '\r')) now.pop_back();
  return now.empty() ? 0 : now == keyboardDesktopPath() ? 1 : 2;
}

/* the service's end of the socket: it connects (again every 2 s while there is no keyboard) and says what the controller does */
class KeyboardLink {
public:
  KeyboardLink() = default;
  explicit KeyboardLink(bool panel) : panel_(panel) {}
  ~KeyboardLink();
  KeyboardLink(const KeyboardLink &) = delete;
  KeyboardLink &operator=(const KeyboardLink &) = delete;

  void step(double now);   /* connects when it is time and reads what the keyboard says */
  bool linked() const { return fd_ >= 0; }
  bool shown() const { return fd_ >= 0 && shown_; }   /* the keyboard is on the screen: the controller's buttons are its own */
  bool field() const { return fd_ >= 0 && field_; }   /* a text field has the focus */
  /* the controller is the one in use on the desktop: A on a text field brings the keyboard */
  void lead(bool on);
  void layout(pad::Family family);
  /* a controller button: "a", "b", "x", "y", "lb", "rb", "menu", "view", "up", "down", "left", "right"; kind 'p' pressed, 'r' repeated,
     'x' released */
  void pad(const char *button, char kind);
  void fieldPress() { send("field-press"); }
  void fieldClick() { send("field-click"); }
  void show() { send("show"); }   /* ⊙ + Y: anywhere, also over a game */
  void showIfLead();   /* a field opened with the mouse: the keyboard comes only if the controller is the one in use on the desktop */
  void hide() { send("hide"); }

private:
  void send(const std::string &m);
  void drop();
  int fd_ = -1;
  bool panel_ = false;
  double tried_ = -10.0;
  bool shown_ = false, field_ = false;
  int lead_ = -1, layout_ = -1;
};
