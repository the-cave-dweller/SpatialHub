/* prueba_dodge.cpp — (1.98) the windows out of the way of what comes to the front (src/dodge.h), and where the toasters will pass (src/toasters.h).
   g++ -std=c++17 -O1 -Isrc tools/prueba_dodge.cpp -o /tmp/dodge && /tmp/dodge screensavers/2/toast.mesh   */
#include "dodge.h"
#include "toasters.h"

#include <cstdio>
#include <fstream>
#include <sstream>

static int failures = 0;
#define CHECK(c, what)                                      \
  do {                                                      \
    const bool ok_ = (c);                                   \
    if (!ok_) ++failures;                                   \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what); \
  } while (0)

using namespace dodge;

int main(int argc, char **argv) {
  const double W = 3840, H = 2160;
  std::vector<Card> cards(2);
  cards[0].home = cards[0].at = cards[0].goal = {1500, 800, 900, 600};
  cards[1].home = cards[1].at = cards[1].goal = {200, 200, 600, 400};
  std::vector<Threat> none, middle = {{1950, 1100, 300}};
  double t = 0;
  for (int k = 0; k < 60; k++) step(cards, none, W, H, 1.0 / 60, t += 1.0 / 60);
  CHECK(!cards[0].away && std::fabs(cards[0].at.x - 1500) < 1e-6, "with nothing coming, each one stays where it is");
  bool crossed = false;
  for (int k = 0; k < 120; k++) {
    step(cards, middle, W, H, 1.0 / 60, t += 1.0 / 60);
    if (k > 50) crossed = crossed || hits(cards[0].at, middle[0], 0);
  }
  CHECK(cards[0].away && !crossed && !hits(cards[0].goal, middle[0], 0), "it goes out of the way of what comes, and stays out");
  CHECK(!cards[1].away && std::fabs(cards[1].at.x - 200) < 1, "the one that nothing crosses does not move");
  CHECK(overlap(cards[0].goal, cards[1].goal) < 0.25 * cards[0].goal.w * cards[0].goal.h, "nor does it go on top of another one");
  double far = 0;
  for (int k = 0; k < 60; k++) step(cards, none, W, H, 1.0 / 60, t += 1.0 / 60), far = std::max(far, std::hypot(cards[0].at.x - 1500, cards[0].at.y - 800));
  CHECK(cards[0].away && far > 100, "it does not go back at once");
  for (int k = 0; k < 60 * 4; k++) step(cards, none, W, H, 1.0 / 60, t += 1.0 / 60);
  CHECK(!cards[0].away && home(cards, 2.0), "once its place has been free for a while, back to it");
  for (int k = 0; k < 90; k++) step(cards, middle, W, H, 1.0 / 60, t += 1.0 / 60);
  for (int k = 0; k < 60; k++) step(cards, middle, W, H, 1.0 / 60, t += 1.0 / 60, true);
  CHECK(home(cards, 2.0), "when the screen saver ends, all of them back where they were, even with things still coming");
  if (argc > 1) {
    std::ifstream in(argv[1], std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    meshes::File f;
    meshes::read(s.str(), f);
    toasters::Flight fl;
    size_t most = 0, some = 0;
    bool inside = true;
    for (int k = 0; k < 60 * 30; k++) {
      fl.step(1.0f / 60, 1);
      const std::vector<Threat> th = fl.threats(45.0f, 1.2f, (float)W, (float)H);
      most = std::max(most, th.size()), some += !th.empty();
      for (const Threat &x : th) inside = inside && std::isfinite(x.x) && std::isfinite(x.y) && x.r > 0 && x.r < W;
    }
    CHECK(some > 100 && most < 45 * 8 && inside, "where the toasters will pass in front of the windows");
  }
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
