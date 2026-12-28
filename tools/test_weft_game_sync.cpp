#include "weft_game_sync.h"
#include "weft_neural.h"
#include <utility>
#include "fg_pacing.h"
#include <cassert>
#include <cstdio>
using namespace weftgamesync;
int main() {
  assert(eligible(true,6,true,false,false));
  assert(!eligible(false,6,true,false,false));
  assert(!eligible(true,2,false,false,false));
  assert(!eligible(true,6,false,false,false));
  assert(eligible(true,6,false,false,true));
  assert(eligible(true,6,false,true,false));
  assert(!eligible(true,0,true,false,false));
  assert(!eligible(true,1,true,false,false));
  for (int multiplier=2; multiplier<=6; ++multiplier) {
    assert(eligible(true,multiplier,true,false,false));
    assert(!eligible(false,multiplier,true,false,false));
    assert(!eligible(true,multiplier,false,false,false));
    for (int p=0; p<3; ++p) {
      fgpacing::RouteInput in;
      in.hz=165; in.realFps=145; in.overGame=true;
      in.game.on=true; in.game.weft=true; in.game.multiplier=multiplier;
      in.game.mailbox=p==1; in.game.justInTime=p==2;
      auto r=fgpacing::route(in);
      assert(r.weft && !r.fill && !r.adaptive && r.multiplier==multiplier && r.present==p);
      assert(fgpacing::manualGameSix(in)==(multiplier==6));
      in.game.target=3;
      assert(!fgpacing::manualGameSix(in) && fgpacing::route(in).adaptive);
      in.game.target=2;
      assert(fgpacing::route(in).fill && fgpacing::route(in).every==2);
    }
  }
  assert(!desktopsync::supported(0x1002,0x2c02,3840,2160,165));
  assert(!desktopsync::compatibleBeam(true,false,1));
  assert(!desktopsync::compatibleBeam(true,true,2));
  assert(!desktopsync::supported(0x10de,0x2c02,3840,2160,60));
  assert(desktopsync::supported(0x10de,0x2c02,3840,2160,165));
  using weftneural::applyModelScale;
  using weftneural::modelScale;
  assert(modelScale(0, 1080) == 0.f && modelScale(1920, -1) == 0.f);
  assert(modelScale(1280, 720) == 1.f && modelScale(1920, 1080) == 1.f);
  assert(modelScale(2560, 1440) == 0.75f && modelScale(3840, 2160) == 0.5f);
  assert(modelScale(6144, 3456) == 0.3125f && modelScale(7680, 4320) == 0.25f);
  assert(modelScale(15360, 8640) == 0.25f);  // Plugin floor.
  for (auto [w, h] : {std::pair{2560,1080}, {3440,1440}, {3840,1600}, {5120,1440},
                      {5120,2160}, {6016,3384}, {6144,3456}, {7680,2160}, {7680,4320}, {2160,3840}}) {
    const double scale = modelScale(w, h);
    assert(std::abs(w * scale * h * scale - 1920.0 * 1080) < 1);
    assert(modelScale(h, w) == scale);
  }
  for (int target : weftneural::targets) {
    for (auto [w,h] : {std::pair{1280,720}, {1920,1080}, {2560,1440}, {3440,1440},
                      {3840,2160}, {5120,1440}, {6144,3456}, {7680,2160}, {7680,4320}}) {
      const double scale = modelScale(w, h, target);
      const double expected = std::clamp(target * target * (16.0 / 9.0), w * h / 16.0, double(w * h));
      assert(scale <= 1. && scale >= .25 && std::abs(w * scale * h * scale - expected) < 1);
    }
  }
  assert(modelScale(7680,4320,720) == modelScale(7680,4320,1080));
  assert(modelScale(1920,1080,1440) == modelScale(1920,1080,1080));
  assert(modelScale(3840,2160,9999) == .5f);
  const std::string baseline = "enabled = 1\nmodel_resolution = 1\nmodel_resolution = 0.333\nmodel = official\n";
  std::string source = baseline;
  assert(!applyModelScale(source, 0.f) && baseline == source);
  assert(applyModelScale(source, 0.5f));
  assert(source == "enabled = 1\nmodel = official\nmodel_resolution = 0.500000\n");
  const auto once = source;
  assert(applyModelScale(source, 0.5f) && once == source);
  std::string partial = "compare_model_resolution = 1\npass2_scale = 0.33\nmodel_resolution = 0.25";
  assert(applyModelScale(partial, 1.f));
  assert(partial == "compare_model_resolution = 1\npass2_scale = 0.33\nmodel_resolution = 1.000000\n");
  std::string missing = "history = flow";
  assert(applyModelScale(missing, 0.25f) && missing == "history = flow\nmodel_resolution = 0.250000\n");
  assert(!applyModelScale(missing, 0.2f) && !applyModelScale(missing, 1.1f));
  fgpacing::Filler f;
  for (int i=0;i<16;++i) f.arrived(i/57.);
  auto x=f.turn(15./57.,165);
  assert(x.fresh);
  assert(!f.turn(15./57.+0.001,165).fresh);
  f.submitted();
  auto y=f.turn(15./57.+0.002,165);
  assert(y.fresh && y.refresh==x.refresh+1);
  // Both sides of a FIFO refresh boundary, including the same
  // picture intentionally submitted for the second refresh.
  for (int every : {1, 2}) {
    fgpacing::Filler clock;
    for (int i=0; i<=14; ++i) clock.arrived(i/57.);
    constexpr double hz=164.975;
    int count=0;
    for (int i=0; i<1650; ++i) {
      const double now=14./57. + i/hz + (i%2 ? .0039 : 0.);
      if (i && !(i%3)) clock.arrived(now);
      const auto pick=clock.turn(now,hz,every);
      assert(pick.fresh == (i%every == 0));
      if (pick.fresh) { ++count; assert(pick.refresh==i); }
      assert(!clock.turn(now,hz,every).fresh);
      clock.submitted();
    }
    assert(count==1650/every);
  }
  std::puts("Weft game pacing passed");
}
