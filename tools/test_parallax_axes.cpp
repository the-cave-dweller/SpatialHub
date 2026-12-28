// c++ -O2 -std=c++17 -Isrc tools/test_parallax_axes.cpp -o test_parallax_axes
#include "parallax_axes.h"
#include <cassert>
#include <cstdio>
#include <limits>
using namespace parallaxaxes;

int main() {
  Settings cfg;
  assert(cfg.game.axes == Horizontal && cfg.video.axes == Horizontal && !cfg.game.steady);
  cfg.update({{"parallax_axes_game","both"},{"parallax_steady_video","yes"}});
  assert(cfg.game.axes == Both && !cfg.game.steady && cfg.video.axes == Horizontal && cfg.video.steady);
  cfg.update({{"parallax_axes_video","off"},{"parallax_steady_game","yes"}});
  assert(cfg.game.axes == Both && cfg.game.steady && cfg.video.axes == Off && cfg.video.steady);
  cfg.update({{"parallax_axes_game","vertical"},{"parallax_steady_video","junk"}});
  assert(cfg.game.axes == Both && cfg.video.steady);
  assert(change(true, cfg.video, 3).empty() && change(false, cfg.game, 4).empty());
  assert(change(false, cfg.game, -1).empty());
  cfg.update(change(true, cfg.video, Both));
  assert(cfg.video.axes == Both && cfg.video.steady);
  cfg.update(change(false, cfg.game, 3));
  assert(!cfg.game.steady && cfg.video.steady);
  puts("PASS independent game/video defaults, live updates and rejected unknown modes");
  Motion m;
  Options options;
  auto step = [&](double x, double y, bool seen = true, bool depth = true, double gain = 1.0) {
    return m.project(options,depth,seen,x,y,60,gain,1./120.);
  };
  for (int i=-200; i<=200; ++i) {
    const auto out=step(i*.01,i*.05);
    assert(out.x==i*.01 && out.y==0.0);
  }
  options.axes = Both;
  assert(step(0.3,12).y == 0);
  for (int i=0; i<600; ++i) assert(step(0.3,12+(i%2? .09:-.09)).y == 0);
  assert(step(0.3,14).y > 0);
  for (int i=0; i<1000; ++i) {
    auto out = step(.3,24,true,true,8.0);
    assert(out.x == .3 && out.y > 0 && out.y <= kLimit);
  }
  for(int i=0;i<600;++i) step(.3,12,false);
  assert(step(.3,12,false).y==0);
  assert(step(.3,18).y==0);
  assert(step(.3,12).y<0);
  const auto flat=step(.3,12,true,false);
  assert(flat.x==0 && flat.y==0);
  assert(step(.3,45).y==0);
  assert(step(.3,50,true,true,0).y==0);
  assert(step(.3,std::numeric_limits<double>::quiet_NaN()).y==0);
  puts("PASS horizontal bit identity, first face, jitter, both signs, capped gain, loss, missing map and zero strength");
  options.axes=Off;
  auto off=step(.8,25);
  assert(off.x==0 && off.y==0);
  options.axes=Both;
  options.steady=true;
  assert(step(.001,25).x==0);
  for(int i=0;i<200;++i) {
    const auto out=step(.4+(i%2?.001:-.001),25+(i%2?.29:-.29));
    assert(out.x>.39 && out.y==0);
  }
  auto a=step(.4001,30), b=step(.3999,29);
  assert(a.x==b.x && a.y>0 && b.y>0);
  options.axes=Horizontal;
  options.steady=false;
  assert(step(.1234,24).x==.1234 && step(.1234,24).y==0);
  puts("PASS off, stationary reuse, intentional movement and mode changes");
}
