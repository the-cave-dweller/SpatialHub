/* prueba_pad_text_keyboard.cpp — a text field opened with the controller brings the on-screen keyboard (src/pad_text_keyboard.h)

     g++ -std=c++17 -O2 -Isrc tools/prueba_pad_text_keyboard.cpp src/linux/teclado_link.cpp -o /tmp/prueba_pad_text_keyboard && /tmp/prueba_pad_text_keyboard

   The second part is the panel's link to a stand-in for the keyboard on a socket of its own: what it sends, and what it hears back. */
#include "pad_text_keyboard.h"
#include "teclado.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

using namespace padtextkb;

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

int main() {
  {
    Route r;
    check(r.begun(Origin::Pad, true, 1.0) == Ask::Show, "A on a field asks for the keyboard");
    check(r.forwards(1.2, true), "until it answers, the buttons already go to it");
    check(!r.forwards(2.5, true), "and if it never answers, the panel gets its buttons back");
    r.state(true, true);
    check(r.forwards(9.0, true) && r.shown(), "the keyboard up: the buttons are its own");
    check(!r.forwards(9.0, false), "with no field being typed in they are not");
    check(r.ended() == Ask::Hide, "the field ending (Return) hides it");
    check(r.state(false, false) == false && !r.forwards(9.5, false), "and the hide is not taken for the user closing it");
  }
  {
    Route r;
    check(r.begun(Origin::Pad, false, 1.0) == Ask::None && !r.forwards(1.1, true), "without a keyboard to ask nothing is asked and nothing is held back");
  }
  {
    Route r;
    check(r.begun(Origin::Pointer, true, 1.0) == Ask::ShowIfLead, "a field opened with the mouse asks only if the controller is the desktop's mouse");
    check(!r.forwards(1.1, true), "and it does not hold the controller's buttons back meanwhile");
    check(r.ended() == Ask::Hide, "its end still lets go of what it asked");
  }
  {
    Route r;
    r.begun(Origin::Pad, true, 1.0);
    r.state(true, true);
    check(r.state(false, true), "the keyboard closed with its own buttons while typing: the typing ends there");
    check(!r.forwards(5.0, false), "and the buttons are the panel's again");
    check(r.ended() == Ask::None, "nothing left to hide");
  }
  {
    Route r;
    r.begun(Origin::Pad, true, 1.0);
    r.state(true, true);
    check(r.begun(Origin::Pad, true, 3.0) == Ask::Show && r.forwards(3.1, true), "another field while it is up asks again (the keyboard checks it)");
  }
  check(!std::strcmp(buttonName(pad::A), "a") && !std::strcmp(buttonName(pad::View), "view") && buttonName(pad::Guide) == nullptr && buttonName(pad::LT) == nullptr,
        "the buttons the keyboard knows");
  check(kindLetter(pad::Event::Press) == 'p' && kindLetter(pad::Event::Repeat) == 'r' && kindLetter(pad::Event::Release) == 'x', "press, repeat, release");
  /* the link */
  char dir[] = "/tmp/prueba_pad_text_keyboard.XXXXXX";
  if (!mkdtemp(dir)) return 2;
  setenv("XDG_RUNTIME_DIR", dir, 1);
  const std::string panelPath = keyboardSocketPath(true);
  check(panelPath != keyboardSocketPath() && panelPath.find("-panel") != std::string::npos, "the panel has a socket of its own, not the service's");
  const int srv = ::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0);
  sockaddr_un a{};
  a.sun_family = AF_UNIX;
  std::strcpy(a.sun_path, panelPath.c_str());
  check(::bind(srv, reinterpret_cast<sockaddr *>(&a), sizeof a) == 0 && ::listen(srv, 2) == 0, "a stand-in keyboard listens there");
  KeyboardLink link(true);
  link.step(100.0);
  const int conn = ::accept4(srv, nullptr, nullptr, SOCK_NONBLOCK);
  check(link.linked() && conn >= 0, "the panel's link connects");
  auto heard = [&] {
    char b[128];
    const ssize_t n = ::recv(conn, b, sizeof b - 1, MSG_DONTWAIT);
    return n > 0 ? std::string(b, (size_t)n) : std::string();
  };
  link.layout(pad::Family::DualSense);
  check(heard() == "layout dualsense", "the keyboard receives the active controller layout");
  link.layout(pad::Family::DualSense);
  check(heard().empty(), "a steady controller does not keep waking the input method");
  link.layout(pad::Family::Xbox);
  check(heard() == "layout xbox", "switching to a generic pad restores Xbox prompts");
  link.show();
  check(heard() == "show", "A on a field: «show»");
  link.showIfLead();
  check(heard() == "show-if-lead", "a click on a field: «show-if-lead»");
  link.pad("a", 'p');
  check(heard() == "pad a p", "the buttons go to it while it is up");
  link.hide();
  check(heard() == "hide", "and «hide» when the field ends");
  const char st[] = "state 1 0";
  ::send(conn, st, sizeof st - 1, 0);
  link.step(100.5);
  check(link.shown() && !link.field(), "it hears when the keyboard is up");
  ::close(conn);
  ::close(srv);
  ::unlink(panelPath.c_str());
  ::rmdir(dir);
  std::printf(bad ? "FAILED\n" : "all good\n");
  return bad != 0;
}
