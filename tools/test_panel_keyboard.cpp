// CPU-only controller and layout tests, no compositor or input service.
#include "panel_keyboard.h"
#include <cstdio>
#include <cstdlib>

namespace {
void check(bool ok, const char *what) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", what);
    std::exit(1);
  }
  std::printf("ok   %s\n", what);
}
}

int main() {
  padkb::PanelKeyboard keys;
  Hud::State s;
  double t = 100.0;
  auto press = [&](pad::Button b) { return keys.input({b, pad::Event::Press}, t); };
  auto up = [&](pad::Button b) { return keys.input({b, pad::Event::Release}, t); };
  auto sync = [&] { return keys.sync(s, 0, 0, 1280, 720); };
  check(!keys.active() && press(pad::A).empty(), "inactive controller keyboard does nothing");
  keys.open(false);
  check(sync() && s.panelKeyboard && !s.padKeyboard && !s.padKeys.empty(), "a panel keyboard keeps the panel visible");
  check(!sync(), "no rebuild while idle");
  check(up(pad::A).empty(), "the release which opened the field never types");
  check(press(pad::A).text == "g" && up(pad::A).empty(), "a normal letter only once");
  for (int i = 0; i < 4; ++i) press(pad::Left);
  check(press(pad::A).empty() && up(pad::A).text == "a", "a short press writes the unaccented vowel");
  press(pad::LB);
  press(pad::A);
  t += 0.50;
  check(keys.tick(t).text == "Á" && keys.tick(t).empty() && up(pad::A).empty(), "a long press gives one capital accented vowel");
  press(pad::A);
  keys.releaseAll();
  t += 1.0;
  check(keys.tick(t).empty() && up(pad::A).empty(), "disconnect discards a pending accent");
  press(pad::Left);
  check(press(pad::A).text == "ñ", "the ring wraps to the last key in the row");
  check(press(pad::X).text == " ", "X inserts a space");
  check(press(pad::B).combo == "Backspace" && keys.tick(t + 0.1).empty(), "B deletes one letter immediately");
  t += 0.5;
  check(keys.tick(t).combo == "Backspace", "a held B repeats");
  keys.releaseAll();
  t += 0.5;
  check(keys.tick(t).empty(), "disconnect stops repeating");
  check(press(pad::LT).combo == "Ctrl+A" && press(pad::RT).combo == "Ctrl+V" &&
        keys.input({pad::RT, pad::Event::Repeat}, t).empty(), "selection and paste only on explicit presses");
  press(pad::RB);
  check(sync() && s.padKbSigns, "RB switches to signs");
  check(keys.click(0, t).text == "1", "a pointer can also type on the board");
  press(pad::RB);
  check(sync() && !s.padKbSigns, "RB restores letters after a pointer click");
  keys.click(10, t);   // Focus an accented vowel.
  press(pad::A);
  press(pad::RB);
  check(sync() && s.padKbSigns && keys.tick(t + 1.0).empty() && up(pad::A).empty(),
        "changing the page cancels a pending accent without typing a symbol");
  keys.click(20, t);
  check(sync() && s.padKbSigns && keys.click(0, t).text == "~", "the second signs page accepts input");
  press(pad::B);
  press(pad::LT);
  check(keys.tick(t + 1.0).empty(), "a held delete cannot erase a new selection");
  check(press(pad::Menu).combo == "Return" && press(pad::Y).combo == "Escape" && press(pad::View).combo == "Escape",
        "confirm and cancel are separate actions");
  check(press(pad::Effects).empty() && press(pad::Guide).empty(), "reserved buttons never insert text");
  keys.open(true);
  sync();
  check(press(pad::A).text == "р", "Russian letters are sent as UTF-8");
  for (int width : {400, 640, 800, 1280, 3840}) {
    const int h = width == 400 ? 280 : width * 9 / 16;
    keys.sync(s, 30, 20, (float)width, (float)h);
    bool inside = true;
    for (const auto &key : s.padKeys)
      inside = inside && key.w > 0 && key.h > 0 && key.x >= 30 && key.y >= 20 &&
               key.x + key.w <= 30 + width && key.y + key.h <= 20 + h;
    check(inside, "all keys fit the panel");
  }
  keys.close(s);
  check(!s.panelKeyboard && !s.padKeyboard && s.padKeys.empty() && !keys.active(), "closing releases the surface and all inputs");
}
