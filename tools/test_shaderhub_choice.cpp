/* test_shaderhub_choice.cpp — ShaderHub's per-monitor choice on displays without 3D (src/shaderhub_choice.h).
   g++ -std=c++17 -Isrc tools/test_shaderhub_choice.cpp -o /tmp/test_shaderhub_choice && /tmp/test_shaderhub_choice */
#include "shaderhub_choice.h"

#include <cstdio>

static int failures = 0;
#define CHECK(cond, what)                                   \
  do {                                                      \
    std::printf("%s  %s\n", (cond) ? "ok  " : "FAIL", what); \
    if (!(cond)) failures++;                                \
  } while (0)

int main() {
  using namespace shaderhubchoice;
  const auto all = parse("# comment\nSAM-7861-305a4634 off\nSUN-0000-00000006 on\n\nbroken\nAOC-1234-00000000-DP-2 maybe\n");
  CHECK(of(all, "SAM-7861-305a4634") == Off, "an off line reads as off");
  CHECK(of(all, "SUN-0000-00000006") == On, "an on line reads as on");
  CHECK(of(all, "AOC-1234-00000000-DP-2") == Ask, "an unknown value is not chosen");
  CHECK(of(all, "DP-3") == Ask, "a monitor with no line is not chosen yet");
  CHECK(parse(format(all)) == all, "format and parse round-trip");
  CHECK(validKey("SAM-7861-305a4634") && !validKey("") && !validKey("a b") && !validKey("#x"), "keys are one word");

  CHECK(decide(Ask, true, false, false, false) == AskFirst, "not chosen: ask the first time");
  CHECK(decide(On, true, false, false, false) == Start, "on: start ShaderHub");
  CHECK(decide(Off, true, false, false, false) == Leave2D, "off: leave it 2D");
  CHECK(decide(Ask, true, false, true, false) == Start, "an application's own auto mode counts as asked");
  CHECK(decide(Off, true, false, true, false) == Start, "an application's own auto mode wins over the monitor's off");
  CHECK(decide(Ask, true, false, false, true) == Start, "a 3D monitor in 2D mode is ShaderHub already");
  CHECK(decide(On, true, true, false, false) == Leave2D, "a flat application stays 2D");
  CHECK(decide(On, false, false, true, true) == Leave2D, "shaderhub = no turns it off everywhere");

  CHECK(!fullDesktopYields(false, Leave2D), "PR #7: a game on a 2D monitor left without ShaderHub keeps Full 3D");
  CHECK(fullDesktopYields(false, Start), "PR #7: ShaderHub on the other monitor needs the viewer, Full 3D steps aside");
  CHECK(fullDesktopYields(false, AskFirst), "PR #7: asked first: Full 3D steps aside so the question can come");
  CHECK(fullDesktopYields(true, Leave2D), "PR #7: a game on another 3D monitor gets a 3D session");

  std::printf(failures ? "FAILURES: %d\n" : "all ok\n", failures);
  return failures ? 1 : 0;
}
