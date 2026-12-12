/* prueba_priority.cpp — the priority on the card by what the viewer is over (src/priority_choice.h), alone.

     g++ -std=c++17 -O1 -Isrc tools/prueba_priority.cpp -o /tmp/prueba_priority && /tmp/prueba_priority */
#include "priority_choice.h"

#include <cstdio>

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

int main() {
  using namespace priority;
  check(overVideo("", "") == "tiempo_real" && overGame("", "") == "alta", "by default: real time over a video, high over a game");
  check(overVideo("alta", "tiempo_real") == "alta" && overGame("normal", "tiempo_real") == "normal", "what the user changed wins");
  check(overVideo("", "normal") == "normal" && overGame("", "normal") == "normal", "whoever had it off keeps it off");
  check(overVideo("", "alta") == "alta" && overGame("", "alta") == "alta", "whoever had high keeps high");
  check(overVideo("", "tiempo_real") == "tiempo_real" && overGame("", "tiempo_real") == "alta", "real time holds for the videos, high for the games");
  check(overVideo("basura", "basura") == "tiempo_real" && overGame("TIEMPO", "") == "alta", "what is not one of the three is as if it were not there");
  /* (3.2.36) a game drawn on another card than the viewer's: normal unless the new key says otherwise; the old key does not count */
  check(overGameElsewhere("") == "normal" && overGameElsewhere("basura") == "normal", "a game on another card: normal by default");
  check(overGameElsewhere("alta") == "alta" && overGameElsewhere("tiempo_real") == "tiempo_real" && overGameElsewhere("normal") == "normal",
        "a game on another card: what the user chose with the new key wins");
  check(overDesk("", "", "") == "tiempo_real" && overDesk("alta", "normal", "") == "tiempo_real", "Full 3D mode: real time");
  check(overDesk("normal", "normal", "") == "normal" && overDesk("", "", "normal") == "normal", "Full 3D mode: off only when both were taken off");
  std::printf("%s\n", bad ? "FAILED" : "all ok");
  return bad != 0;
}
