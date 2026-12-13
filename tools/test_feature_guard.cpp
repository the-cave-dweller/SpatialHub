// Smoke, the layer's crash monitor (capa/feature_guard.h), on made-up games: a synthetic slow path must be switched off within seconds, and
// nothing else may be.
// g++ -std=c++20 -O1 -Wall -o /tmp/test_feature_guard tools/test_feature_guard.cpp && /tmp/test_feature_guard
#include "../capa/feature_guard.h"
#include "../capa/depth_device.h"

#include <cstdio>
#include <cstring>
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
  double offAt[fguard::kCount] = {-1, -1};
  double reducedAt[fguard::kCount] = {-1, -1};
  int probes = 0;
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
      if (e.kind == fguard::kProbe) r.probes++;
      if (e.kind == fguard::kOff && r.offAt[e.feature] < 0) r.offAt[e.feature] = t;
      if (e.kind == fguard::kReduced && r.reducedAt[e.feature] < 0) r.reducedAt[e.feature] = t;
    }
  }
  return r;
}

int main() {
  const uint32_t all = (1u << fguard::kDepthCopy) | (1u << fguard::kHudMask);
  {  // The game and its actual depth reader, including same-model cards and unknown addresses.
    auto game = depthdevice::pciId("0000:01:00.0");
    OdvkProfCabecera header{};
    auto split = [&](const char *viewer) {
      depthdevice::viewer.store(depthdevice::pciId(viewer));
      depthdevice::publish(&header, 10);
      return depthdevice::separate(game, &header, 10);
    };
    CHECK(!depthdevice::separate(game, &header, 10), "old reader padding");
    CHECK(!split("0000:01:00.0") && !split("") && !split("invalid"), "same or unknown device");
    CHECK(split("0000:03:00.0") && !depthdevice::separate(0, &header, 10), "two physical devices");
    CHECK(!depthdevice::separate(game, &header, 2000000010ull), "stale viewer overrode the next reader");
    CHECK(depthdevice::pciId("0000:00:00.0") && !depthdevice::pciId("0000:01:20.0"), "valid PCI range");
    fguard::Guard g;
    g.restore(fguard::kDepthCopy, "reduced", "earlier run");
    g.setSplitDepth(true);
    const double cost[] = {0.120, 0.0002};
    Run r = play(30.0, [](double) { return 0.004; }, cost, 1u << fguard::kDepthCopy, g);
    CHECK(!g.hold(fguard::kDepthCopy) && !g.reduced(fguard::kDepthCopy) && !r.probes, "split depth probed, reduced or held");
    g.setSplitDepth(false);
    CHECK(g.reduced(fguard::kDepthCopy), "same-card remembered cap lost after split");
    g.setSplitDepth(true);
    g.restore(fguard::kDepthCopy, "off", "120.0 ms per frame with it, 4.0 ms without it");
    CHECK(!g.hold(fguard::kDepthCopy), "split applied a remembered performance shutdown");
    g.setSplitDepth(false);
    CHECK(g.hold(fguard::kDepthCopy), "same-card performance shutdown lost");
    g.setSplitDepth(true);
    g.forceOff(fguard::kDepthCopy, "device lost");
    CHECK(g.hold(fguard::kDepthCopy), "device-loss shutdown dropped for split cards");
    fguard::Event event;
    CHECK(g.pop(&event) && event.kind == fguard::kOff && !g.pop(&event), "device loss must produce a fresh persistent verdict");
    fguard::Guard savedLoss;
    savedLoss.restore(fguard::kDepthCopy, "off", "the card was lost (VK_ERROR_DEVICE_LOST) while it worked");
    savedLoss.setSplitDepth(true);
    CHECK(savedLoss.hold(fguard::kDepthCopy), "remembered device loss bypassed");
    fguard::Guard probing;
    for (int frame = 1; frame <= 100 && probing.probing() < 0; ++frame) {
      probing.worked(fguard::kDepthCopy);
      probing.present(frame * 0.05);
    }
    CHECK(probing.probing() == fguard::kDepthCopy, "single-card probe never started");
    probing.setSplitDepth(true);
    CHECK(!probing.hold(fguard::kDepthCopy) && probing.probing() < 0, "depth probe survived reader switch");
    fguard::Guard hud;
    hud.setSplitDepth(true);
    const double hudCost[] = {0.0005, 0.060};
    r = play(40.0, [](double) { return 0.006; }, hudCost, all, hud);
    CHECK(r.offAt[fguard::kHudMask] > 0 && !hud.hold(fguard::kDepthCopy), "split changed the HUD guard");
    CHECK(fguard::performanceOff("120.0 ms per frame with it, 4.0 ms without it") &&
          fguard::performanceOff("120,0 ms per frame with it, 4,0 ms without it") &&
          !fguard::performanceOff("the card was lost (VK_ERROR_DEVICE_LOST) while it worked") &&
          !fguard::performanceOff("switched off by the user"), "remembered shutdown classification");
  }
  {  /* Spyro, 7 Dec 2026: ~4 ms per frame by itself, the depth copy adds ~120 ms */
    fguard::Guard g;
    const double cost[] = {0.120, 0.0002};
    const Run r = play(30.0, [](double) { return 0.004; }, cost, all, g);
    CHECK(r.offAt[fguard::kDepthCopy] > 0 && r.offAt[fguard::kDepthCopy] < 8.0, "slow depth copy off at %.2f s", r.offAt[fguard::kDepthCopy]);
    CHECK(r.offAt[fguard::kHudMask] < 0, "the HUD mask went off too");
    CHECK(g.off(fguard::kDepthCopy) && g.hold(fguard::kDepthCopy), "depth copy not held");
    CHECK(r.reducedAt[fguard::kDepthCopy] < 0, "a copy too costly even reduced went through the reduced step");
    std::printf("synthetic 120 ms depth copy (too costly even at %u per second): switched off (estimated depth) after %.2f s, %d probes\n",
                fguard::kReducedPerSecond, r.offAt[fguard::kDepthCopy], r.probes);
  }
  {  /* a copy costing 20 ms on a 4 ms game: reduced to 10 per second is enough, and it stays reduced (the 3D keeps the game's depth) */
    fguard::Guard g;
    const double cost[] = {0.020, 0.0};
    const Run r = play(60.0, [](double) { return 0.004; }, cost, 1u << fguard::kDepthCopy, g);
    CHECK(r.reducedAt[fguard::kDepthCopy] > 0 && r.reducedAt[fguard::kDepthCopy] < 8.0, "moderate copy reduced at %.2f s", r.reducedAt[fguard::kDepthCopy]);
    CHECK(r.offAt[fguard::kDepthCopy] < 0, "a copy that is fine reduced went off");
    CHECK(g.reduced(fguard::kDepthCopy) && !g.hold(fguard::kDepthCopy), "reduced, not held");
    std::printf("synthetic 20 ms depth copy: reduced after %.2f s and kept reduced\n", r.reducedAt[fguard::kDepthCopy]);
  }
  {  /* the guilty one is the second feature: the first is probed, comes out clear, then the second */
    fguard::Guard g;
    const double cost[] = {0.0005, 0.060};
    const Run r = play(40.0, [](double) { return 0.006; }, cost, all, g);
    CHECK(r.offAt[fguard::kHudMask] > 0 && r.offAt[fguard::kHudMask] < 30.0, "slow HUD mask off at %.2f s", r.offAt[fguard::kHudMask]);
    CHECK(r.offAt[fguard::kDepthCopy] < 0, "the cheap depth copy went off");
  }
  {  /* cheap features in a fast game: nothing is ever probed */
    fguard::Guard g;
    const double cost[] = {0.0008, 0.0002};
    const Run r = play(60.0, [](double) { return 0.004; }, cost, all, g);
    CHECK(r.probes <= 2, "%d probes in a fast game (only the copies' first checks)", r.probes);
    for (int f = 0; f < fguard::kCount; f++) CHECK(r.offAt[f] < 0, "%s off in a fast game", fguard::key(f));
  }
  {  /* a game slow by itself (20 FPS) with cheap features: probed now and then, never switched off */
    fguard::Guard g;
    const double cost[] = {0.0008, 0.0002};
    const Run r = play(120.0, [](double) { return 0.050; }, cost, all, g);
    CHECK(r.probes > 0, "a slow game was never probed");
    std::printf("a game at 20 FPS by itself: %d probes in 120 s, nothing switched off\n", r.probes);
    for (int f = 0; f < fguard::kCount; f++) CHECK(r.offAt[f] < 0, "%s off in a game slow by itself", fguard::key(f));
  }
  {  /* loading screens: a 3 s frame every 15 s, fast otherwise */
    fguard::Guard g;
    const double cost[] = {0.0008, 0.0002};
    const Run r = play(90.0, [](double t) { return std::fmod(t, 15.0) < 0.01 ? 3.0 : 0.005; }, cost, all, g);
    for (int f = 0; f < fguard::kCount; f++) CHECK(r.offAt[f] < 0, "%s off by loading stalls", fguard::key(f));
  }
  {  /* noisy frame times (4-12 ms) and a feature adding 1 ms: kept */
    fguard::Guard g;
    const double cost[] = {0.001, 0.0};
    unsigned s = 1;
    const Run r = play(60.0, [&s](double) { s = s * 1103515245u + 12345u; return 0.004 + 0.008 * ((s >> 16) % 1000) / 1000.0; }, cost, all, g);
    for (int f = 0; f < fguard::kCount; f++) CHECK(r.offAt[f] < 0, "%s off with noise", fguard::key(f));
  }
  {  /* a feature that degrades a fast game (300 -> 40 FPS) without dropping under 30: the "worse than its best" trigger */
    fguard::Guard g;
    const double cost[] = {0.0, 0.0};
    double extra = 0.0;
    double costLate[] = {0.0, 0.0};
    (void)cost;
    const Run r = play(40.0, [&](double t) {
      costLate[fguard::kDepthCopy] = t > 5.0 ? 0.022 : 0.0;   /* from 5 s on the copy costs 22 ms */
      return 0.0033 + (g.hold(fguard::kDepthCopy) ? 0.0 : costLate[fguard::kDepthCopy]) + extra;
    }, cost, 1u << fguard::kDepthCopy, g);
    CHECK(r.offAt[fguard::kDepthCopy] > 5.0 && r.offAt[fguard::kDepthCopy] < 15.0, "degrading copy off at %.2f s", r.offAt[fguard::kDepthCopy]);
    std::printf("copy degrading a 300 FPS game to 40: switched off %.2f s after it started costing\n", r.offAt[fguard::kDepthCopy] - 5.0);
  }
  {  /* (3.0.54) the neural plugin's hook is not Smoke's: Raji's case (14 ms of network on a 3.9 ms game, after a light menu) and
        a hook that sinks the game (60 -> 12 FPS) leave every feature Smoke knows alone; the hook has no key of its own any more */
    for (double hookCost : {0.0142, 0.070}) {
      fguard::Guard g;
      const double cost[] = {0.0, 0.0};
      const Run r = play(90.0, [hookCost](double t) { return t < 10.0 ? 0.005 : 0.0039 + hookCost; }, cost, 0, g);
      CHECK(r.probes == 0, "the game slowed by the neural hook (%.0f ms) set Smoke probing %d times", hookCost * 1e3, r.probes);
      for (int f = 0; f < fguard::kCount; f++) CHECK(r.offAt[f] < 0 && !g.hold(f), "%s held for the neural hook's cost", fguard::key(f));
    }
    CHECK(fguard::featureOf("neural-hook") < 0 && fguard::retired("neural-hook"), "neural-hook is still a feature of Smoke's");
    std::printf("neural hook at 14 ms and at 70 ms (60 -> 12 FPS): Smoke never probes, holds or switches anything off\n");
  }
  {  /* forceOff (the per-game memory, a device error) */
    fguard::Guard g;
    g.forceOff(fguard::kHudMask, "device lost");
    fguard::Event e;
    CHECK(g.pop(&e) && e.kind == fguard::kOff && e.feature == fguard::kHudMask, "forceOff event");
    CHECK(g.hold(fguard::kHudMask) && !g.hold(fguard::kDepthCopy), "forceOff holds only that one");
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
    /* (3.0.54) an old line of the neural hook (Raji's, written by 3.0.42) is never read, and goes at the next write */
    if (FILE *f = std::fopen(path.c_str(), "a")) std::fputs("730390 neural-hook = off 1796668011 3.0.42 18.1 ms per frame with it, 3.9 ms without it\n", f), std::fclose(f);
    CHECK(fguard::readStore(path).size() == 1, "an old neural-hook line was read");
    CHECK(fguard::remember(path, {"996580", "hud-mask", "3.0.54", "y", 1765000004}), "remember 4");
    {
      FILE *f = std::fopen(path.c_str(), "r");
      char buf[4096] = {};
      const size_t n = f ? std::fread(buf, 1, sizeof buf - 1, f) : 0;
      if (f) std::fclose(f);
      CHECK(n > 0 && !std::strstr(buf, "neural-hook"), "the old neural-hook line is still in the file after a write");
    }
    std::remove(path.c_str());
  }
  if (fails) {
    std::printf("%d failures\n", fails);
    return 1;
  }
  std::printf("test_feature_guard: all passed\n");
  return 0;
}
