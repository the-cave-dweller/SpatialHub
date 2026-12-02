/* prueba_gamepad_uinput.cpp — the controller reader (src/linux/gamepad.cpp) against a fake controller made with uinput: that it is found,
   that its buttons arrive, and what the grab does to another reader (the game): MEASURED, not assumed. Only the fake one is read
   (ODYSSEYVK_MANDO_NOMBRE): a real controller plugged in is not touched. Nothing is pressed on it while another program could act on it
   (Steam reads every controller): the buttons that could do something (A, the central one) only go while it is taken.

     g++ -std=c++17 -O1 -Isrc tools/prueba_gamepad_uinput.cpp src/linux/gamepad.cpp -o /tmp/prueba_gamepad_uinput && /tmp/prueba_gamepad_uinput

   It needs /dev/uinput writable (steam-devices' udev rule gives it to the seat's user). */
#include "gamepad.h"

#include <linux/input.h>
#include <linux/uinput.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <string>
#include <sys/ioctl.h>
#include <thread>
#include <unistd.h>

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

static const char *kName = "OdysseyVK prueba mando";

static double clockNow() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static void emit(int fd, int type, int code, int value) {
  input_event e{};
  e.type = (unsigned short)type, e.code = (unsigned short)code, e.value = value;
  if (write(fd, &e, sizeof e) != (ssize_t)sizeof e) std::perror("write");
}
static void syn(int fd) { emit(fd, EV_SYN, SYN_REPORT, 0); }

/* the fake one's /dev/input/eventN, by its name in sysfs */
static std::string findNode() {
  DIR *d = opendir("/sys/class/input");
  std::string found;
  while (d && !found.size()) {
    dirent *e = readdir(d);
    if (!e) break;
    if (std::strncmp(e->d_name, "event", 5) != 0) continue;
    std::ifstream f(std::string("/sys/class/input/") + e->d_name + "/device/name");
    std::string n;
    std::getline(f, n);
    if (n == kName) found = std::string("/dev/input/") + e->d_name;
  }
  if (d) closedir(d);
  return found;
}

/* what another reader (the game) got since the last look: its key events and its ABS_X values */
struct Game {
  int fd = -1;
  int keys = 0, absX = 0, lastX = 999999;
  void read() {
    input_event evs[64];
    for (ssize_t n; (n = ::read(fd, evs, sizeof evs)) > 0;)
      for (size_t k = 0; k < (size_t)n / sizeof(input_event); k++) {
        if (evs[k].type == EV_KEY) keys++;
        if (evs[k].type == EV_ABS && evs[k].code == ABS_X) absX++, lastX = evs[k].value;
      }
  }
  void reset() { keys = 0, absX = 0, lastX = 999999; }
};

static int countOf(const std::vector<pad::Event> &ev, pad::Button b, pad::Event::Kind k) {
  int n = 0;
  for (const pad::Event &e : ev) n += e.button == b && e.kind == k;
  return n;
}

static void pump(Gamepads &g, std::vector<pad::Event> &out, double seconds) {
  const double end = clockNow() + seconds;
  while (clockNow() < end) {
    g.poll(clockNow(), out);
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
}

int main() {
  setenv("ODYSSEYVK_MANDO_NOMBRE", kName, 1);
  const int ui = open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
  if (ui < 0) {
    std::printf("no /dev/uinput to write to (%s): nothing tested\n", std::strerror(errno));
    return 2;
  }
  ioctl(ui, UI_SET_EVBIT, EV_KEY);
  for (int b : {BTN_SOUTH, BTN_EAST, BTN_NORTH, BTN_WEST, BTN_TL, BTN_TR, BTN_SELECT, BTN_START, BTN_MODE, BTN_THUMBL, BTN_THUMBR}) ioctl(ui, UI_SET_KEYBIT, b);
  ioctl(ui, UI_SET_EVBIT, EV_ABS);
  auto axis = [&](int code, int lo, int hi) {
    uinput_abs_setup a{};
    a.code = (unsigned short)code, a.absinfo.minimum = lo, a.absinfo.maximum = hi;
    ioctl(ui, UI_ABS_SETUP, &a);
  };
  axis(ABS_X, -32768, 32767), axis(ABS_Y, -32768, 32767), axis(ABS_RX, -32768, 32767), axis(ABS_RY, -32768, 32767);
  axis(ABS_Z, 0, 1023), axis(ABS_RZ, 0, 1023), axis(ABS_HAT0X, -1, 1), axis(ABS_HAT0Y, -1, 1);
  uinput_setup setup{};
  setup.id.bustype = BUS_VIRTUAL, setup.id.vendor = 0x1209, setup.id.product = 0x0001;
  std::snprintf(setup.name, sizeof setup.name, "%s", kName);
  ioctl(ui, UI_DEV_SETUP, &setup);
  if (ioctl(ui, UI_DEV_CREATE) != 0) {
    std::printf("the fake controller could not be made (%s)\n", std::strerror(errno));
    return 2;
  }
  std::string node;
  for (int k = 0; k < 100 && node.empty(); k++) node = findNode(), std::this_thread::sleep_for(std::chrono::milliseconds(20));
  Game game;
  for (int k = 0; k < 100 && game.fd < 0; k++) {   /* udev gives the seat's user its ACL a moment after */
    game.fd = node.empty() ? -1 : open(node.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (game.fd < 0) std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  std::printf("     fake controller: %s\n", node.c_str());
  check(game.fd >= 0, "the fake one can be read by the seat's user, as a game would");
  {
    Gamepads hub;
    std::vector<pad::Event> ev;
    pump(hub, ev, 0.3);
    check(hub.count() == 1 && hub.names() == kName, "the reader finds it (and only it)");

    /* not taken: R3 (nobody's) goes to both */
    game.read(), game.reset(), ev.clear();
    emit(ui, EV_KEY, BTN_THUMBR, 1), syn(ui), emit(ui, EV_KEY, BTN_THUMBR, 0), syn(ui);
    pump(hub, ev, 0.1), game.read();
    check(countOf(ev, pad::R3, pad::Event::Press) == 1 && countOf(ev, pad::R3, pad::Event::Release) == 1, "not taken: R3 reaches the hub");
    check(game.keys == 2, "not taken: R3 reaches the game too");

    /* the stick half tilted (under the 55 % that is a direction), then the hub takes it: the game is told it is centred */
    emit(ui, EV_ABS, ABS_X, 15000), syn(ui);
    pump(hub, ev, 0.1), game.read(), game.reset();
    hub.grab(true);
    pump(hub, ev, 0.1), game.read();
    std::printf("     the game's last stick value after the grab: %d (%d events)\n", game.lastX, game.absX);
    check(hub.grabbed() && game.absX == 1 && std::abs(game.lastX) <= 1, "on taking it, the game's stick goes back to the middle (it does not keep walking)");

    /* taken: A, down and the central button reach the hub and not the game */
    game.reset(), ev.clear();
    emit(ui, EV_KEY, BTN_SOUTH, 1), syn(ui), emit(ui, EV_KEY, BTN_SOUTH, 0), syn(ui);
    emit(ui, EV_ABS, ABS_HAT0Y, 1), syn(ui), emit(ui, EV_ABS, ABS_HAT0Y, 0), syn(ui);
    emit(ui, EV_KEY, BTN_MODE, 1), syn(ui), emit(ui, EV_KEY, BTN_MODE, 0), syn(ui);
    emit(ui, EV_ABS, ABS_X, 30000), syn(ui), emit(ui, EV_ABS, ABS_X, 0), syn(ui);
    pump(hub, ev, 0.1), game.read();
    check(countOf(ev, pad::A, pad::Event::Press) == 1 && countOf(ev, pad::Down, pad::Event::Press) == 1 &&
              countOf(ev, pad::Guide, pad::Event::Release) == 1 && countOf(ev, pad::Right, pad::Event::Press) == 1,
          "taken: A, the d-pad, the stick and the central button reach the hub");
    check(game.keys == 0 && game.absX == 0, "taken: the game gets nothing");

    /* the settings panel wants it while the viewer has it: it cannot yet, and gets it as soon as the viewer lets go */
    {
      Gamepads panel;
      std::vector<pad::Event> pev;
      panel.grab(true);
      pump(panel, pev, 0.05);
      hub.grab(false);
      pump(panel, pev, 0.05);
      pev.clear(), game.reset(), ev.clear();
      emit(ui, EV_KEY, BTN_EAST, 1), syn(ui), emit(ui, EV_KEY, BTN_EAST, 0), syn(ui);
      pump(panel, pev, 0.1), pump(hub, ev, 0.05), game.read();
      check(countOf(pev, pad::B, pad::Event::Press) == 1 && ev.empty() && game.keys == 0,
            "handed over: the panel takes it once the viewer lets go, and only the panel gets B");
      panel.grab(false);
    }
    /* closing with B still down (what Rodolfo's controller showed: given back at once, B's release reached the game): the hub that is
       destroyed waits for it to be let go before giving the controller back */
    {
      Gamepads closing;
      std::vector<pad::Event> cev;
      hub.grab(false);
      closing.grab(true);
      pump(closing, cev, 0.1);
      emit(ui, EV_KEY, BTN_EAST, 1), syn(ui);
      pump(closing, cev, 0.05);
      game.read(), game.reset();
      std::thread later([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        emit(ui, EV_KEY, BTN_EAST, 0), syn(ui);
      });
      later.detach();
    }   /* `closing` ends here with B down */
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    game.read();
    check(game.keys == 0, "closed with B held: its release does not reach the game");
    /* let go: R3 reaches the game again */
    pump(hub, ev, 0.05), game.read(), game.reset();
    emit(ui, EV_KEY, BTN_THUMBR, 1), syn(ui), emit(ui, EV_KEY, BTN_THUMBR, 0), syn(ui);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    game.read();
    check(!hub.grabbed() && game.keys == 2, "let go: the game gets it again");

    /* (2.0) another program takes it (Rodolfo: «me movio el mouse solo»): this reader sees nothing more, not even the stick going back
       to the middle; takenElsewhere() notices by comparing with what the kernel says it holds. Only R3 (nobody's) and the right stick */
    ev.clear();
    pump(hub, ev, 0.1);
    check(!hub.takenElsewhere(), "nothing held, all read: not taken elsewhere");
    emit(ui, EV_ABS, ABS_RX, 30000), emit(ui, EV_KEY, BTN_THUMBR, 1), syn(ui);
    pump(hub, ev, 0.1);
    float rx = 0.0f, ry = 0.0f;
    hub.rightStick(&rx, &ry);
    check(rx > 0.8f && !hub.takenElsewhere(), "the right stick tilted and R3 held, all read: not taken elsewhere (holding still is not that)");
    std::this_thread::sleep_for(std::chrono::milliseconds(120));
    check(!hub.takenElsewhere(), "held still for a while: still not");
    const int other = open(node.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    check(other >= 0 && ioctl(other, EVIOCGRAB, 1) == 0, "another program takes it");
    emit(ui, EV_ABS, ABS_RX, 0), emit(ui, EV_KEY, BTN_THUMBR, 0), syn(ui);
    ev.clear();
    pump(hub, ev, 0.1);
    hub.rightStick(&rx, &ry);
    std::printf("     the stick back in the middle while taken: this reader still says %.2f (%zu events)\n", rx, ev.size());
    check(ev.empty() && hub.takenElsewhere(), "the stick goes back while it is taken: nothing arrives, and it is noticed");
    ioctl(other, EVIOCGRAB, 0);
    close(other);
    emit(ui, EV_ABS, ABS_RY, 200), syn(ui);
    ev.clear();
    pump(hub, ev, 0.1);
    hub.settle();
    hub.rightStick(&rx, &ry);
    check(!hub.takenElsewhere() && std::fabs(rx) < 0.05f, "let go and read again: the stick in the middle, not taken");
    emit(ui, EV_ABS, ABS_RY, 0), syn(ui);
  }
  close(game.fd);
  ioctl(ui, UI_DEV_DESTROY);
  close(ui);
  std::printf("%s\n", bad ? "SOMETHING FAILED" : "all good");
  return bad ? 1 : 0;
}
