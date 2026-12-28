/* prueba_oem.cpp — the OEM mode's rules (src/oem.h), alone: what each distance is shifted, what the screen's plane does when
   something near comes in, and the separation by what is on screen.

     g++ -std=c++17 -O1 -Isrc tools/prueba_oem.cpp -o /tmp/prueba_oem && /tmp/prueba_oem */
#include "oem.h"

#include <cstdio>
#include <vector>

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}
/* px per eye at 3840 of a thing at `z` metres, with the map's 8 bits and the weave's formula (its clamp, without its curve) */
static float shiftPx(float z, float dc, float separation, int margin = 0) {
  const float v = std::min(1.0f, std::max(0.0f, (1.0f / z) / (oem::kSpan * dc)));
  const float s = (std::round(v * 255.0f) / 255.0f - oem::kPlane) * oem::kGain * separation * oem::widened(margin);
  const float limits = oem::limitsFor(separation, margin);
  return 3840.0f * std::max(-oem::kInner * limits, std::min(oem::kOuter * limits, s));
}
/* the nearness that leaves that share behind, from a list of nearnesses */
static float at(std::vector<float> v, float q) {
  std::sort(v.begin(), v.end());
  return v[(size_t)(q * (float)(v.size() - 1))];
}

int main() {
  {
    oem::MapRecovery r;
    check(r.accept(7, 1, 1, 0, true), "a healthy source starts immediately");
    check(!r.accept(7, 1, 2, 0.1, false) && !r.accept(7, 1, 3, 0.2, true) && !r.accept(7, 1, 3, 0.3, true) &&
          !r.accept(7, 1, 4, 0.4, true) && r.accept(7, 1, 5, 0.5, true), "three fresh depth frames after corruption");
    for (int i = 0; i < 22; ++i) {
      if (r.accept(7, 1, 6 + i * 2, 1 + i, false) || r.accept(7, 1, 7 + i * 2, 1.1 + i, true)) ++bad;
    }
    check(r.remaining == 2 && !r.accept(7, 1, 50, 23, true) && r.remaining == 2, "isolated maps cannot toggle the scene");
    check(r.accept(7, 0, 1, 24, true), "a new depth source starts clean");
  }
  using namespace oem;
  /* infinity, the screen and the front */
  check(std::fabs(shiftPx(1e9f, 0.25f, 1.0f) + 9.98f) < 0.1f, "infinity falls on the inner limit (-9.98 px)");
  check(std::fabs(shiftPx(4.0f, 0.25f, 1.0f)) < 0.1f, "what is at dc stays on the screen");
  check(std::fabs(shiftPx(0.5f, 0.25f, 1.0f) - 12.67f) < 0.1f, "what is very near stops at the outer limit (+12.67 px)");
  check(std::fabs(shiftPx(8.0f, 0.25f, 1.0f) + 4.99f) < 0.1f, "twice as far as the screen: half way to the limit");
  check(std::fabs(shiftPx(1e9f, 0.25f, 2.0f) + 19.97f) < 0.1f, "depth bar 20: twice that");
  /* (v1.56) the margin of reach: everything by the same, and 0 is Samsung's rule; the head's parallax and its limit */
  check(std::fabs(shiftPx(1e9f, 0.25f, 1.0f, 15) + 11.48f) < 0.1f && std::fabs(shiftPx(0.5f, 0.25f, 1.0f, 15) - 14.57f) < 0.1f, "margin 15: -11.48 and +14.57 px");
  check(std::fabs(shiftPx(8.0f, 0.25f, 1.0f, 15) / shiftPx(8.0f, 0.25f, 1.0f) - 1.15f) < 0.001f && std::fabs(shiftPx(4.0f, 0.25f, 1.0f, 15)) < 0.1f, "and the proportions and the screen's plane are the same");
  check(shiftPx(8.0f, 0.25f, 0.5f, 0) == shiftPx(8.0f, 0.25f, 0.5f) && std::fabs(shiftPx(1e9f, 0.25f, 2.0f, 15) + 22.96f) < 0.1f, "with the bar too: at 20, -22.96 px");
  check(headLimit(0.0) == 1.0 && headLimit(1.0) == 1.0 && headLimit(-1.2) == 1.2 && headLimit(2.0) == 1.5, "the head: one view up to 100 %, one and a half at most");
  check(separation(kDepthBar) == 1.0f && separation(0) == 0.0f && separation(100) == 2.0f, "the depth bar: 10 is x1, 0 is flat, no more than x2");
  check(std::fabs(behind(kPopoutBar) - 0.961f) < 0.001f && behind(-50) > 0.979f && behind(50) < 0.601f, "the popout bar: -45 leaves 96 % behind");

  /* a scene from 5 to 60 m; something at 1.2 m comes in over 3, 8 and 20 % of it, and is there for 4 s */
  for (float share : {0.005f, 0.03f, 0.08f, 0.20f}) {
    Convergence c;
    std::vector<float> scene;
    for (int i = 0; i < 2000; i++) scene.push_back(1.0f / (5.0f + 55.0f * (float)i / 2000.0f));
    std::vector<float> with = scene;
    for (size_t i = 0; i < (size_t)(share * (float)with.size()); i++) with[with.size() - 1 - i] = 1.0f / 1.2f;
    auto wanted = [&](const std::vector<float> &s) { return wantedConvergence(at(s, behind(kPopoutBar)), at(s, 0.5f)); };
    c.follow(wanted(scene), 0.016, false);
    const float before = shiftPx(20.0f, c.dc, 1.0f);
    float jump = 0.0f, last = before;
    for (int k = 0; k < 240; k++) {   /* 4 s of maps */
      c.follow(wanted(with), 1.0 / 60.0, false);
      const float now = shiftPx(20.0f, c.dc, 1.0f);
      jump = std::max(jump, std::fabs(now - last)), last = now;
    }
    std::printf("     near over %4.1f %%: a thing at 20 m goes from %.1f to %.1f px, at most %.2f px from one map to the next\n", share * 100.0f,
                before, last, jump);
    check(jump < 0.35f, "nothing jumps when something near comes in");
    if (share < 0.035f) check(std::fabs(last - before) < 0.5f, "and under 3 % the rest does not move");
  }
  /* a first person game: a weapon at 0.4 m over 12 % of the frame, the scene at 4 to 60 m */
  {
    std::vector<float> s;
    for (int i = 0; i < 2000; i++) s.push_back(i < 240 ? 1.0f / 0.4f : 1.0f / (4.0f + 56.0f * (float)i / 2000.0f));
    const float dc = wantedConvergence(at(s, behind(kPopoutBar)), at(s, 0.5f));
    std::printf("     first person: the screen at %.1f m; 8 m at %.1f px and 60 m at %.1f px\n", 1.0f / dc, shiftPx(8.0f, dc, 1.0f), shiftPx(60.0f, dc, 1.0f));
    check(shiftPx(8.0f, dc, 1.0f) - shiftPx(60.0f, dc, 1.0f) > 2.0f, "the weapon does not flatten the scene");
  }
  /* shot change and stillness */
  {
    Convergence c;
    c.follow(0.1f, 0.016, false);
    c.follow(0.105f, 0.016, false);
    check(c.dc == 0.1f, "5 % of change: still");
    c.follow(0.5f, 0.016, true);
    check(c.dc == 0.5f, "a shot change: at once");
    c.follow(NAN, 0.016, false), c.follow(0.0f, 0.016, true);
    check(c.dc == 0.5f, "what is not a number does not count");
  }
  /* by what is on screen */
  {
    SceneState s;
    for (int i = 0; i < 60; i++) s.step(false, 0.05f, 1.0 / 60.0);
    check(s.k == 1.0f && s.what == SceneState::kPlaying, "playing, with its HUD: x1");
    for (int i = 0; i < 30; i++) s.step(false, 0.30f, 1.0 / 60.0);
    check(std::fabs(s.k - 0.2f) < 1e-4f, "the interface open: x0.2 in 0.3 s");
    for (int i = 0; i < 30; i++) s.step(false, 0.80f, 1.0 / 60.0);
    check(s.k == 0.0f, "a menu: x0");
    s.step(false, 0.55f, 1.0 / 60.0);
    check(s.what == SceneState::kMenu, "and it does not come and go at 55 %");
    for (int i = 0; i < 30; i++) s.step(false, -1.0f, 1.0 / 60.0);
    check(s.k == 1.0f, "back to the game in 0.3 s (and with no mask it is playing)");
    for (int i = 0; i < 30; i++) s.step(true, -1.0f, 1.0 / 60.0);
    check(s.k == 0.0f, "no scene: x0");
  }
  std::printf("%s\n", bad ? "FAILED" : "all ok");
  return bad != 0;
}
