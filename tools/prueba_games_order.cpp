/* prueba_games_order.cpp — Juegos by name and its strip of letters (src/games_order.h)

     g++ -std=c++17 -O2 -Isrc tools/prueba_games_order.cpp -o /tmp/prueba_games_order && /tmp/prueba_games_order */
#include "games_order.h"

#include <cstdio>
#include <vector>

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

int main() {
  using namespace games;
  check(letterOf("Alice: Madness Returns") == "A" && letterOf("raji") == "R" && letterOf("007 First Light") == "#" && letterOf("Ándale") == "A" && letterOf("ñandú") == "N" &&
            letterOf("  \"Quoted\"") == "Q" && letterOf("龍が如く") == "#" && letterOf("") == "#" && letterOf("Éclair") == "E", "the letter of each name");
  std::vector<std::string> v = {"Raji", "007 First Light", "alice", "Ándale", "Zelda", "Red Dead Redemption 2", "Ándalo", "龍"};
  std::stable_sort(v.begin(), v.end(), before);
  check(v[0] == "alice" && v[1] == "Ándale" && v[2] == "Ándalo" && v[3] == "Raji" && v[4] == "Red Dead Redemption 2" && v[5] == "Zelda" && letterOf(v[6]) == "#" && letterOf(v[7]) == "#", "sorted, with # at the end");
  bool strict = true;
  for (const auto &a : v) for (const auto &b : v) strict = strict && !(before(a, b) && before(b, a));
  check(strict, "a strict order");
  for (int n : {1, 5, 14, 27})
    for (float h : {300.0f, 640.0f, 1200.0f}) {
      bool round = true, inside = true;
      for (int k = 0; k < n; k++) round = round && stripAt(stripY(k, n, h), n, h) == k, inside = inside && stripY(k, n, h) >= 0.0f && stripY(k, n, h) <= h;
      char t[90];
      std::snprintf(t, sizeof t, "%d letters in %.0f points: each one is taken where it is", n, h);
      check(round && inside && stripAt(-50.0f, n, h) == 0 && stripAt(h + 50.0f, n, h) == n - 1, t);
    }
  check(stripAt(10.0f, 0, 300.0f) == -1, "without letters, none");
  check(wave(0.0f) == 1.0f && wave(34.0f) < 0.7f && wave(120.0f) < 0.01f && wave(-20.0f) == wave(20.0f), "the wave");
  std::printf("%s\n", bad ? "FAILED" : "all right");
  return bad != 0;
}
