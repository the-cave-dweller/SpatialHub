// Smoke, the layer's crash monitor (capa/feature_guard.h), on made-up games: a synthetic slow path must be switched off within seconds, and
// nothing else may be.
// g++ -std=c++20 -O1 -Wall -o /tmp/test_feature_guard tools/test_feature_guard.cpp && /tmp/test_feature_guard
#include "../capa/feature_guard.h"

#include <cstdio>
#include <cmath>
#include <functional>

static int fails = 0;
#define CHECK(c, ...)                         \
  do {                                        \
    if (!(c)) {                               \
      std::printf("FAIL %s:%d: ", __FILE__, __LINE__); \
      std::printf(__VA_ARGS__);               \
      std::printf("\n");                      \
      fails++;                                \
    }                                         \
  } while (0)

/* A game: `base(t)` is its own frame time; each feature that works adds `cost[f]` seconds (the synthetic slow path). The
   features work on every frame unless the guard holds them. Returns the time at which `f` went off (or -1) */
struct Run {
  double offAt[fguard::kCount] = {-1, -1, -1};
  double reducedAt[fguard::kCount] = {-1, -1, -1};
  int probes = 0, neuralProbes = 0;
};
static Run play(double seconds, std::function<double(double)> base, const double cost[fguard::kCount], uint32_t working,
                fguard::Guard &g) {
  Run r;
  double t = 0.0, next[fguard::kCount] = {};
  while (t < seconds) {
    double frame = base(t);
    for (int f = 0; f < fguard::kCount; f++)
      if ((working & (1u << f)) && !g.hold(f)) {
        if (g.reduced(f)) {   /* the layer's reduced way: at most kReducedPerSecond times per second */
          if (t < next[f]) continue;
          next[f] = t + 1.0 / fguard::kReducedPerSecond;
        }
        g.worked(f);
        frame += cost[f];
      }
    t += frame;
    g.present(t);
    fguard::Event e;
    while (g.pop(&e)) {
      if (e.kind == fguard::kProbe) r.probes++, r.neuralProbes += e.feature == fguard::kNeuralHook;
      if (e.kind == fguard::kOff && r.offAt[e.feature] < 0) r.offAt[e.feature] = t;
      if (e.kind == fguard::kReduced && r.reducedAt[e.feature] < 0) r.reducedAt[e.feature] = t;
    }
  }
  return r;
}

int main() {
  const uint32_t all = (1u << fguard::kDepthCopy) | (1u << fguard::kHudMask) | (1u << fguard::kNeuralHook);
  {  /* Spyro, 7 Dec 2026: ~4 ms per frame by itself, the depth copy adds ~120 ms */
    fguard::Guard g;
    const double cost[] = {0.120, 0.0002, 0.0};
    const Run r = play(30.0, [](double) { return 0.004; }, cost, all, g);
    CHECK(r.offAt[fguard::kDepthCopy] > 0 && r.offAt[fguard::kDepthCopy] < 8.0, "slow depth copy off at %.2f s", r.offAt[fguard::kDepthCopy]);
    CHECK(r.offAt[fguard::kHudMask] < 0, "the HUD mask went off too");
    CHECK(r.offAt[fguard::kNeuralHook] < 0, "the neural hook went off too");
    CHECK(g.off(fguard::kDepthCopy) && g.hold(fguard::kDepthCopy), "depth copy not held");
    CHECK(r.reducedAt[fguard::kDepthCopy] < 0, "a copy too costly even reduced went through the reduced step");
    std::printf("synthetic 120 ms depth copy (too costly even at %u per second): switched off (estimated depth) after %.2f s, %d probes\n",
                fguard::kReducedPerSecond, r.offAt[fguard::kDepthCopy], r.probes);
  }
  {  /* a copy costing 20 ms on a 4 ms game: reduced to 10 per second is enough, and it stays reduced (the 3D keeps the game's depth) */
    fguard::Guard g;
    const double cost[] = {0.020, 0.0, 0.0};
    const Run r = play(60.0, [](double) { return 0.004; }, cost, 1u << fguard::kDepthCopy, g);
    CHECK(r.reducedAt[fguard::kDepthCopy] > 0 && r.reducedAt[fguard::kDepthCopy] < 8.0, "moderate copy reduced at %.2f s", r.reducedAt[fguard::kDepthCopy]);
    CHECK(r.offAt[fguard::kDepthCopy] < 0, "a copy that is fine reduced went off");
    CHECK(g.reduced(fguard::kDepthCopy) && !g.hold(fguard::kDepthCopy), "reduced, not held");
    std::printf("synthetic 20 ms depth copy: reduced after %.2f s and kept reduced\n", r.reducedAt[fguard::kDepthCopy]);
  }
  {  /* the guilty one is the second feature: the first is probed, comes out clear, then the second */
    fguard::Guard g;
    const double cost[] = {0.0005, 0.060, 0.0};
    const Run r = play(40.0, [](double) { return 0.006; }, cost, all, g);
    CHECK(r.offAt[fguard::kHudMask] > 0 && r.offAt[fguard::kHudMask] < 30.0, "slow HUD mask off at %.2f s", r.offAt[fguard::kHudMask]);
    CHECK(r.offAt[fguard::kDepthCopy] < 0, "the cheap depth copy went off");
  }
  {  /* cheap features in a fast game: nothing is ever probed */
    fguard::Guard g;
    const double cost[] = {0.0008, 0.0002, 0.0001};
    const Run r = play(60.0, [](double) { return 0.004; }, cost, all, g);
    CHECK(r.probes <= 2, "%d probes in a fast game (only the copies' first checks)", r.probes);
    for (int f = 0; f < fguard::kCount; f++) CHECK(r.offAt[f] < 0, "%s off in a fast game", fguard::key(f));
  }
  {  /* a game slow by itself (20 FPS) with cheap features: probed now and then, never switched off */
    fguard::Guard g;
    const double cost[] = {0.0008, 0.0002, 0.0};
    const Run r = play(120.0, [](double) { return 0.050; }, cost, all, g);
    CHECK(r.probes > 0, "a slow game was never probed");
    std::printf("a game at 20 FPS by itself: %d probes in 120 s, nothing switched off\n", r.probes);
    for (int f = 0; f < fguard::kCount; f++) CHECK(r.offAt[f] < 0, "%s off in a game slow by itself", fguard::key(f));
  }
  {  /* loading screens: a 3 s frame every 15 s, fast otherwise */
    fguard::Guard g;
    const double cost[] = {0.0008, 0.0002, 0.0};
    const Run r = play(90.0, [](double t) { return std::fmod(t, 15.0) < 0.01 ? 3.0 : 0.005; }, cost, all, g);
    for (int f = 0; f < fguard::kCount; f++) CHECK(r.offAt[f] < 0, "%s off by loading stalls", fguard::key(f));
  }
  {  /* noisy frame times (4-12 ms) and a feature adding 1 ms: kept */
    fguard::Guard g;
    const double cost[] = {0.001, 0.0, 0.0};
    unsigned s = 1;
    const Run r = play(60.0, [&s](double) { s = s * 1103515245u + 12345u; return 0.004 + 0.008 * ((s >> 16) % 1000) / 1000.0; }, cost, all, g);
    for (int f = 0; f < fguard::kCount; f++) CHECK(r.offAt[f] < 0, "%s off with noise", fguard::key(f));
  }
  {  /* a feature that degrades a fast game (300 -> 40 FPS) without dropping under 30: the "worse than its best" trigger */
    fguard::Guard g;
    const double cost[] = {0.0, 0.0, 0.0};
    double extra = 0.0;
    double costLate[] = {0.0, 0.0, 0.0};
    (void)cost;
    const Run r = play(40.0, [&](double t) {
      costLate[fguard::kDepthCopy] = t > 5.0 ? 0.022 : 0.0;   /* from 5 s on the copy costs 22 ms */
      return 0.0033 + (g.hold(fguard::kDepthCopy) ? 0.0 : costLate[fguard::kDepthCopy]) + extra;
    }, cost, 1u << fguard::kDepthCopy, g);
    CHECK(r.offAt[fguard::kDepthCopy] > 5.0 && r.offAt[fguard::kDepthCopy] < 15.0, "degrading copy off at %.2f s", r.offAt[fguard::kDepthCopy]);
    std::printf("copy degrading a 300 FPS game to 40: switched off %.2f s after it started costing\n", r.offAt[fguard::kDepthCopy] - 5.0);
  }
  {  /* Raji, 7 Dec 2026: the neural model ON (the user's choice) costs ~4.7 ms on a ~5.8 ms frame. Its price, not a fault */
    fguard::Guard g;
    const double cost[] = {0.0003, 0.0002, 0.0047};
    const Run r = play(90.0, [](double t) { return t > 20.0 ? 0.0058 : 0.0030; }, cost, all, g);   /* a heavier scene from 20 s */
    for (int f = 0; f < fguard::kCount; f++) CHECK(r.offAt[f] < 0, "%s off for a feature's own price", fguard::key(f));
  }
  {  /* Raji, 7 Dec 2026 (later): the neural network at 1080p costs ~14 ms on a game that runs 3.9 ms by itself (256 -> 55 FPS).
        3.0.24's effect rule (2.5x and 8 ms) switched it off for good; the user chose it, the game is fine: kept */
    fguard::Guard g;
    const double cost[] = {0.0003, 0.0002, 0.0};
    /* a menu first (the network's 3 ms on a 2 ms frame), then the level: what set off 3.0.24's «frames slower than before» */
    const Run r = play(120.0, [&g](double t) {
      const bool hook = !g.hold(fguard::kNeuralHook);
      if (hook) g.worked(fguard::kNeuralHook);
      return t < 10.0 ? 0.002 + (hook ? 0.003 : 0.0) : 0.0039 + (hook ? 0.0142 : 0.0);
    }, cost, all & ~(1u << fguard::kNeuralHook), g);
    CHECK(r.offAt[fguard::kNeuralHook] < 0, "the neural hook went off for its own price (%.1f s)", r.offAt[fguard::kNeuralHook]);
    CHECK(r.neuralProbes == 0, "the neural hook was held off %d times to measure it (each time the effect leaves the screen)", r.neuralProbes);
    std::printf("neural hook at 14 ms on a 3.9 ms game (256 -> 55 FPS): kept, %d probes of it in 120 s\n", r.neuralProbes);
  }
  {  /* but an effect that sinks the game (60 FPS to 12) still goes */
    fguard::Guard g;
    const double cost[] = {0.0, 0.0, 0.0};
    const Run r = play(60.0, [&g](double) {
      const bool hook = !g.hold(fguard::kNeuralHook);
      if (hook) g.worked(fguard::kNeuralHook);
      return 0.012 + (hook ? 0.070 : 0.0);
    }, cost, 0, g);
    CHECK(r.offAt[fguard::kNeuralHook] > 0 && r.offAt[fguard::kNeuralHook] < 15.0, "a neural hook sinking the game off at %.2f s", r.offAt[fguard::kNeuralHook]);
  }
  {  /* forceOff (the per-game memory, a device error) */
    fguard::Guard g;
    g.forceOff(fguard::kNeuralHook, "device lost");
    fguard::Event e;
    CHECK(g.pop(&e) && e.kind == fguard::kOff && e.feature == fguard::kNeuralHook, "forceOff event");
    CHECK(g.hold(fguard::kNeuralHook) && !g.hold(fguard::kDepthCopy), "forceOff holds only that one");
  }
  {  /* the store */
    const std::string path = "/tmp/test_feature_guard-" + std::to_string((long)::getpid());
    std::remove(path.c_str());
    CHECK(fguard::readStore(path).empty(), "empty store");
    CHECK(fguard::remember(path, {"996580", "depth-copy", "3.0.24", "120.0 ms per frame with it, 4.0 ms without it", 1765000000}), "remember");
    fguard::Record red{"996580", "hud-mask", "3.0.24", "x", 1765000001};
    red.level = "reduced";
    CHECK(fguard::remember(path, red), "remember 2");
    CHECK(fguard::remember(path, {"1580790", "depth-copy", "3.0.24", "device lost", 1765000002}), "remember 3");
    CHECK(fguard::remember(path, {"996580", "depth-copy", "3.0.24", "again", 1765000003}), "replace");
    std::vector<fguard::Record> recs = fguard::readStore(path);
    CHECK(recs.size() == 3, "%zu records", recs.size());
    bool seen = false;
    for (const fguard::Record &r : recs)
      if (r.app == "996580" && r.feature == "depth-copy") {
        seen = true;
        CHECK(r.why == "again" && r.when == 1765000003 && r.version == "3.0.24", "replaced: %s", r.why.c_str());
      }
    CHECK(seen, "replaced record missing");
    for (const fguard::Record &r : recs)
      if (r.feature == "hud-mask") CHECK(r.level == "reduced", "level kept: %s", r.level.c_str());
    CHECK(fguard::forget(path, "996580", "hud-mask") == 1, "forget one");
    CHECK(fguard::forget(path, "1580790", "") == 1, "forget all of a game");
    CHECK(fguard::readStore(path).size() == 1, "one left");
    std::remove(path.c_str());
  }
  if (fails) {
    std::printf("%d failures\n", fails);
    return 1;
  }
  std::printf("test_feature_guard: all passed\n");
  return 0;
}
