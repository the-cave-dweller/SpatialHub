// Build with c++ -std=c++17 -Isrc tools/test_console_gesture.cpp -o test_console_gesture
#include "console_gesture.h"

#include <cstdio>
#include <cstdlib>

using consoleinput::GuideAction;
using consoleinput::GuideGesture;
using pad::Event;

static void check(bool ok, const char *message) {
  if (!ok) {
    std::fprintf(stderr, "FAIL %s\n", message);
    std::exit(1);
  }
}

int main() {
  constexpr Event press{pad::Guide, Event::Press}, release{pad::Guide, Event::Release}, repeat{pad::Guide, Event::Repeat};
  constexpr auto none = GuideAction::None, launcher = GuideAction::Launcher, console = GuideAction::Console;
  GuideGesture guide;
  check(consoleinput::freshGuide({press}) && consoleinput::freshGuide({press, release}) &&
        !consoleinput::freshGuide({repeat, release}) && !consoleinput::freshGuide({{pad::A, Event::Press}}),
        "the first new Guide after desktop handoff survives, stale events do not");
  check(guide.step(release, 0, true) == none && guide.step(repeat, 0, true) == none &&
        guide.tick(2, true) == none, "a held Guide at connection requires a fresh press");
  check(guide.step(press, 3, true) == none && guide.step(release, 3, true) == launcher &&
        guide.step(release, 3, true) == none, "a complete quick tap in a single poll opens one launcher");
  check(guide.step(press, 4, true) == none && guide.tick(5.499, true) == none &&
        guide.step(release, 5.499, true) == launcher, "a short press waits for release");
  check(guide.step(press, 6, true) == none && guide.step(repeat, 7, true) == none &&
        guide.tick(7.5, true) == console, "a hold opens Console at 1.5 seconds without a new event");
  check(guide.tick(8, true) == none && guide.step(press, 9, true) == none && guide.tick(11, true) == none &&
        guide.step(release, 12, true) == none, "a hold cannot reopen or dismiss Console");
  check(guide.step(press, 13, true) == none && guide.step(release, 14.5, true) == console &&
        guide.tick(14.5, true) == none, "release at the exact deadline opens Console once");
  check(guide.step(press, 15, true) == none && guide.step(release, 17, true) == console,
        "a late release still opens Console");

  for (int b = 0; b < pad::kButtons; ++b) {
    if (b == pad::Guide) continue;
    const auto key = static_cast<pad::Button>(b);
    const Event down{key, Event::Press}, up{key, Event::Release};
    check(guide.step(press, 20, true) == none && guide.step(down, 21.5, true) == none &&
          guide.tick(21.5, true) == none && guide.step(up, 22, true) == none &&
          guide.step(release, 23, true) == none, "a chord in the threshold poll cancels both actions");
    check(guide.step(down, 24, true) == none && guide.step(press, 25, true) == none &&
          guide.step(up, 26, true) == none && guide.tick(27, true) == none &&
          guide.step(release, 28, true) == none, "an existing button blocks a desktop hold");
    check(guide.step(press, 29, false) == none && guide.step(down, 29, false) == none &&
          guide.step(release, 30, false) == none && guide.step(up, 31, false) == none,
          "the ordinary launcher also respects Guide chords");
  }

  check(guide.step({pad::RT, Event::Press}, 32, false) == none && guide.step(press, 33, false) == none &&
        guide.tick(35, false) == none && guide.step(release, 36, false) == launcher &&
        guide.step({pad::RT, Event::Release}, 36, false) == none, "a game keeps its launcher with a held accelerator");
  check(guide.step(press, 37, false) == none && guide.tick(39, true) == none &&
        guide.step(release, 40, true) == launcher, "a hold cannot begin in a game and launch Console on the desktop");
  check(guide.step(press, 41, true) == none && guide.tick(42, false) == none && guide.tick(43, true) == none &&
        guide.step(release, 44, true) == launcher, "even a brief loss of eligibility cancels the shortcut");
  check(guide.step(press, 45, true) == none && guide.step(release, 47, false) == launcher,
        "the release poll also checks current eligibility");
  check(guide.step(press, 48, true) == none, "begin a hold before ownership changes");
  guide.reset();
  check(guide.tick(50, true) == none && guide.step(release, 51, true) == none,
        "ownership loss or a disconnect cancels a pending gesture");
  check(guide.step(press, 52, true) == none && guide.tick(53.5, true) == console,
        "a fresh hold works after reconnect");
  std::puts("Guide tap, hold, chords, playback boundaries and resets passed");
}
