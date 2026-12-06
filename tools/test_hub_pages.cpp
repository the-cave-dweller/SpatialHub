/* test_hub_pages.cpp — src/hub_pages.h: titles and notes by number, the fallback of a page that is not available, plugin pages
   after the built-in ones and taken out again.
   g++ -std=c++17 -O1 -Isrc tools/test_hub_pages.cpp -o /tmp/test_hub_pages && /tmp/test_hub_pages */
#include "hub_pages.h"

#include <cstdio>

struct Ctx {
  bool backgrounds = false;
  std::string filled;
};

int main() {
  int failures = 0;
  auto check = [&](bool ok, const char *what) {
    if (!ok) std::printf("FAIL %s\n", what), failures++;
  };
  using P = hubpages::Page<Ctx>;
  hubpages::Registry<Ctx> r;
  auto named = [](const char *t) { return [t](const Ctx &) { return std::string(t); }; };
  r.add(P{0, "3d", named(""), named("Relieve"), nullptr, [](Ctx &c) { c.filled = "3d"; }, ""});
  r.add(P{1, "juegos", named("Juegos"), named("2 juegos"), nullptr, [](Ctx &c) { c.filled = "juegos"; }, ""});
  r.add(P{6, "fondos", [](const Ctx &c) { return c.backgrounds ? std::string("Fondos") : std::string(); }, nullptr,
          [](const Ctx &c) { return c.backgrounds; }, [](Ctx &c) { c.filled = "fondos"; }, ""});
  r.add(P{7, "gamepad", named("Gamepad"), nullptr, nullptr, [](Ctx &c) { c.filled = "gamepad"; }, ""});
  Ctx c;
  const auto t = r.titles(c);
  check(t.size() == 8 && t[1] == "Juegos" && t[6].empty() && t[3].empty() && t[7] == "Gamepad", "titles by number");
  check(r.notes(c).size() == 2, "notes only as far as the last page that has one");
  check(r.fill(6, 1, c) && c.filled == "juegos", "a page not available falls back");
  c.backgrounds = true;
  check(r.fill(6, 1, c) && c.filled == "fondos", "available");
  check(r.fill(42, 1, c) && c.filled == "juegos", "an unknown tab falls back");
  const int n = r.nextTab(8);
  check(n == 8, "plugins start after the built-in ones");
  r.add(P{n, "demo:main", named("Demo"), named("Encendido"), nullptr, [](Ctx &c) { c.filled = "demo"; }, "demo"});
  check(r.titles(c).size() == 9 && r.notes(c).size() == 9, "a plugin page extends both lists");
  check(r.fill(8, 1, c) && c.filled == "demo", "a plugin page fills");
  r.add(P{1, "juegos", named("Games"), nullptr, nullptr, [](Ctx &c) { c.filled = "games"; }, ""});
  check(r.titles(c)[1] == "Games" && r.pages().size() == 5, "the same number replaces");
  r.removePlugin("demo");
  check(r.at(8) == nullptr && r.fill(8, 1, c) && c.filled == "games", "a removed plugin's page is gone");
  std::printf(failures ? "test_hub_pages: %d failures\n" : "test_hub_pages: all passed\n", failures);
  return failures ? 1 : 0;
}
