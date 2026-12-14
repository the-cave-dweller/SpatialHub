/* test_depth_pick.cpp — the DirectX hook's choice of the game's depth buffer (capa/depth_pick.h) on made-up frames:
   shadow maps against the scene, a render scale, a weapon pass that clears the scene's depth, reversed Z, multisampled
   surfaces, menus and released surfaces. No DirectX: tools/test_depth_pick.sh builds and runs it (the Windows CI runs
   it too, under CTest). */
#include "../capa/depth_pick.h"

#include <cstdio>

static int g_failed = 0, g_checks = 0;
#define CHECK(x)                                                                    \
  do {                                                                              \
    g_checks++;                                                                     \
    if (!(x)) g_failed++, std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
  } while (0)

using namespace depthpick;

namespace {

constexpr uint64_t kShadow = 0x1000, kScene = 0x2000, kWeapon = 0x3000, kMsaa = 0x4000, kProbe = 0x5000;

void draws(Tracker &t, uint64_t id, int n, uint64_t vertices) {
  t.bind(id);
  for (int i = 0; i < n; i++) t.draw(vertices);
}

/* a usual frame: the shadow map, then the scene cleared to `far` and drawn */
const Choice &frame(Tracker &t, float far = 1.0f, int sceneDraws = 500, int shadowDraws = 300) {
  t.clear(kShadow, 1.0f);
  draws(t, kShadow, shadowDraws, 1000);
  t.clear(kScene, far);
  draws(t, kScene, sceneDraws, 3000);
  t.bind(0);
  return t.present();
}

void sizes() {
  CHECK(sizeFit(2560, 1440, 2560, 1440) == 1.0);
  CHECK(sizeFit(1707, 960, 2560, 1440) == 0.85);    /* DLSS Quality */
  CHECK(sizeFit(1280, 720, 2560, 1440) == 0.85);    /* Performance */
  CHECK(sizeFit(5120, 2880, 2560, 1440) == 0.85);   /* supersampled */
  CHECK(sizeFit(2048, 2048, 2560, 1440) == 0.3);    /* a large square map: another shape */
  CHECK(sizeFit(512, 512, 2560, 1440) == 0.02);     /* a probe */
  CHECK(sizeFit(0, 0, 2560, 1440) == 0.0);
  CHECK(copySegment({}) == -1);
  CHECK(copySegment({0.0, 900.0}) == -1);            /* cleared at the start, drawn to the end: at the present */
  CHECK(copySegment({0.0, 900.0, 50.0}) == 1);       /* the weapon after the scene: before the second clear */
  CHECK(copySegment({0.0, 500.0, 500.0}) == -1);     /* a tie: the later one */
}

void picksTheScene() {
  Tracker t;
  t.backBuffer(2560, 1440);
  t.describe({kShadow, 4096, 4096, 1, Format::D32});
  t.describe({kScene, 2560, 1440, 1, Format::D24S8});
  const Choice &c = frame(t, 1.0f, 500, 3000);   /* six times the scene's draws in the shadow map */
  CHECK(c.id == kScene);
  CHECK(c.width == 2560 && c.height == 1440 && c.format == Format::D24S8);
  CHECK(c.copyAtClear == -1);
  CHECK(c.drawn);
  CHECK(!c.reversed && c.reversedKnown);
}

void renderScale() {
  Tracker t;
  t.backBuffer(3840, 2160);
  t.describe({kShadow, 2048, 2048, 1, Format::D16});
  t.describe({kScene, 2560, 1440, 1, Format::D32});   /* DLSS Quality at 4K */
  const Choice &c = frame(t, 0.0f, 400, 2000);
  CHECK(c.id == kScene);
  CHECK(c.reversed && c.reversedKnown);
}

void weaponPass() {
  Tracker t;
  t.backBuffer(1920, 1080);
  t.describe({kShadow, 2048, 2048, 1, Format::D32});
  t.describe({kScene, 1920, 1080, 1, Format::D32});
  for (int f = 0; f < 3; f++) {
    bool copied = false;
    t.clear(kShadow, 0.0f);
    draws(t, kShadow, 200, 1000);
    copied |= t.clear(kScene, 0.0f);   /* clear 0: ends an empty segment */
    draws(t, kScene, 600, 3000);
    const bool beforeWeapon = t.clear(kScene, 0.0f);   /* clear 1: the weapon's pass clears the scene */
    copied |= beforeWeapon;
    draws(t, kScene, 10, 2000);
    const Choice &c = t.present();
    CHECK(c.id == kScene);
    CHECK(c.copyAtClear == 1);
    if (f == 0) CHECK(!copied);         /* the first frame did not know yet */
    else CHECK(beforeWeapon);           /* the next ones copy the scene before the weapon's clear */
  }
}

void hysteresis() {
  Tracker t;
  t.backBuffer(2560, 1440);
  t.describe({kScene, 2560, 1440, 1, Format::D32});
  t.describe({kWeapon, 2560, 1440, 1, Format::D32});
  t.clear(kScene, 1.0f);
  draws(t, kScene, 100, 3000);
  CHECK(t.present().id == kScene);
  for (int f = 0; f < kSwitchFrames; f++) {
    t.clear(kScene, 1.0f);
    draws(t, kScene, 100, 3000);
    t.clear(kWeapon, 1.0f);
    draws(t, kWeapon, 400, 3000);   /* four times the work */
    const uint64_t id = t.present().id;
    if (f + 1 < kSwitchFrames) CHECK(id == kScene);
    else CHECK(id == kWeapon);
  }
  /* a little more than the pick is not enough to switch back */
  for (int f = 0; f < 10; f++) {
    t.clear(kScene, 1.0f);
    draws(t, kScene, 120, 3000);
    t.clear(kWeapon, 1.0f);
    draws(t, kWeapon, 100, 3000);
    CHECK(t.present().id == kWeapon);
  }
}

void multisampleLeftOut() {
  Tracker t;
  t.backBuffer(1920, 1080);
  t.describe({kMsaa, 1920, 1080, 4, Format::D24S8});
  t.describe({kProbe, 512, 512, 1, Format::D32});
  t.clear(kMsaa, 1.0f);
  draws(t, kMsaa, 900, 3000);
  t.clear(kProbe, 1.0f);
  draws(t, kProbe, 10, 100);
  CHECK(t.present().id == kProbe);   /* the probe is all there is that can be copied */
}

void menusAndRelease() {
  Tracker t;
  t.backBuffer(2560, 1440);
  t.describe({kScene, 2560, 1440, 1, Format::D32});
  frame(t);
  CHECK(t.choice().id == kScene);
  /* a menu: nothing drawn with depth. The pick stays for a while, not drawn */
  for (int f = 0; f < kDropFrames - 1; f++) {
    const Choice &c = t.present();
    CHECK(c.id == kScene && !c.drawn);
  }
  CHECK(t.present().id == 0);   /* let go */
  frame(t);
  CHECK(t.choice().id == kScene);
  t.forget(kScene);
  CHECK(t.choice().id == 0);
  CHECK(t.present().id == 0);
  t.describe({kScene, 2560, 1440, 1, Format::D32});   /* a new surface at the same address */
  frame(t);
  CHECK(t.choice().id == kScene);
}

void reversedVotes() {
  Tracker t;
  t.backBuffer(1920, 1080);
  t.describe({kScene, 1920, 1080, 1, Format::D32});
  CHECK(frame(t, 0.0f).reversed);
  for (int f = 0; f < 3; f++) frame(t, 1.0f);
  CHECK(!t.choice().reversed);
  /* a frame cleared to another value does not vote */
  frame(t, 0.5f);
  CHECK(!t.choice().reversed && t.choice().reversedKnown);
}

/* D3D11 can hide the clears from the hook: the depth tests set while the scene is bound vote instead */
void reversedFromTests() {
  Tracker t;
  t.backBuffer(1600, 900);
  t.describe({kShadow, 2048, 2048, 1, Format::D32});
  t.describe({kScene, 1068, 604, 1, Format::D32S8});   /* a render scale of two thirds */
  for (int f = 0; f < 3; f++) {
    t.bind(kShadow);
    t.depthTest(false);   /* the shadow map is not reversed: it does not count for the scene */
    t.draw(1000);
    t.bind(kScene);
    for (int i = 0; i < 20; i++) t.depthTest(true), t.draw(3000);
    t.depthTest(false);   /* a pass with LESS (a decal, say) is outvoted */
    t.bind(0);
    t.present();
  }
  CHECK(t.choice().id == kScene && t.choice().reversed && t.choice().reversedKnown);
  /* a clear seen in a frame decides that frame, whatever the tests say */
  for (int f = 0; f < 8; f++) {
    t.clear(kScene, 1.0f);
    t.bind(kScene);
    t.depthTest(true), t.draw(3000);
    t.bind(0);
    t.present();
  }
  CHECK(!t.choice().reversed);
  /* tests with no majority do not vote */
  Tracker u;
  u.backBuffer(1600, 900);
  u.describe({kScene, 1600, 900, 1, Format::D32});
  u.bind(kScene);
  u.depthTest(true), u.depthTest(false), u.draw(100);
  u.bind(0);
  CHECK(!u.present().reversedKnown);
}

void listRule() {
  Choice c;
  CHECK(ListRule::atClear(1000.0, c, false, true, false) == 0);   /* no pick */
  c.id = kScene, c.bestSegment = 1000.0, c.drawn = true;
  CHECK(ListRule::atClear(600.0, c, false, false, true) == 1);    /* this list drew most of the scene */
  CHECK(ListRule::atClear(100.0, c, false, false, true) == 0);    /* only a little: the weapon */
  CHECK(ListRule::atClear(0.0, c, false, true, false) == 2);      /* the frame's first clear, nothing fresh last frame */
  CHECK(ListRule::atClear(0.0, c, false, true, true) == 0);       /* last frame had its copy */
  CHECK(ListRule::atClear(0.0, c, true, true, false) == 0);
}

void stencilOnlyClear() {
  Tracker t;
  t.backBuffer(1920, 1080);
  t.describe({kScene, 1920, 1080, 1, Format::D24S8});
  t.clear(kScene, 1.0f);
  draws(t, kScene, 100, 3000);
  CHECK(!t.clear(kScene, 0.0f, false));   /* stencil only: no segment, no vote */
  draws(t, kScene, 100, 3000);
  const Choice &c = t.present();
  CHECK(c.copyAtClear == -1 && !c.reversed);
}

}  // namespace

int main() {
  sizes();
  picksTheScene();
  renderScale();
  weaponPass();
  hysteresis();
  multisampleLeftOut();
  menusAndRelease();
  reversedVotes();
  reversedFromTests();
  listRule();
  stencilOnlyClear();
  std::printf("test_depth_pick: %d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
