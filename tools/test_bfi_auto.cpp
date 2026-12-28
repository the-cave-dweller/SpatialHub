#include "bfi_auto.h"
#include "haz.h"
#include <cstdio>
#include <limits>

int main() {
  int errors = 0, tests = 0;
  auto check = [&](bool result, const char *label) {
    std::printf("%s %s\n", result ? "ok" : "FAIL", label);
    ++tests;
    if (!result) ++errors;
  };
  constexpr double hz = 164.975;
  haz::BfiRun run;
  run.seconds(hz);
  uint64_t ns = 1000000000, order = 0;
  const auto frame = uint64_t(std::llround(1e9 / hz));
  for (int j = 0; j < 498; ++j) run.observe(ns += frame, ++order);
  check(run.seconds(hz) > 3, "three seconds of consecutive confirmed presents");
  run.observe(ns += 2*frame, ++order);
  check(run.seconds(hz) == 0, "missed refresh");
  run.observe(ns += frame, ++order);
  run.observe(ns += frame, order += 2);
  check(run.seconds(hz) == 0, "discarded presentation even with constant timestamp spacing");
  run.observe(ns += frame, ++order);
  run.observe(ns, ++order);
  check(run.seconds(hz) == 0, "multiple commits at same timestamp");
  run.observe(ns += frame, ++order);
  check(run.seconds(240) == 0, "monitor change");
  haz::AutoBfi b;
  int scans = 1;
  double t = 0, clean = 0;
  auto feed = [&](double duration, double presented, double input=60, int context=11, bool allowed=true,
                  bool playing=true, double panel=164.975) {
    int peak = 1;
    for (int i=0; i<int(std::ceil(duration * hz)); ++i) {
      if (i%83 == 0) b.configure(t,panel,context,input,allowed);
      scans = b.update(t,clean,presented,playing);
      clean += 1/hz;
      peak = std::max(scans, peak);
      t += 1/hz;
    }
    return peak;
  };
  for (const double rate : {116.4,124.1,129.8,138.2}) {
    b = {};
    check(feed(15,rate,51,rate<125 ? 16 : 11) == 1 && b.depth()==0,
          rate<125 ? "YouTube with Weft, insufficient refreshes" : "YouTube without Weft, insufficient refreshes");
  }
  b = {};
  check(feed(2.48,hz)==1 && b.depth()==0, "start lit while measuring");
  check(feed(3.1,hz)==2 && b.depth()==1, "steady fixed output, 60 original FPS");
  clean = 0;
  check(b.update(t,0,hz,true)==1 && b.depth() > 0, "first gap stops black, preserves cycle-average light");
  check(feed(5.9,hz)==1 && b.depth()==0, "cooldown without black or residual dimming");
  check(feed(3.2,hz)==2, "recovery after cooldown and another stable run");
  check(feed(0.2,hz,60,11,true,false)==1, "pause");
  check(feed(3.2,hz,51,16)==2, "independent of Weft multiplier");
  check(feed(0.2,hz,51,11)==1, "reacquire when switching FrameGen");
  check(feed(5,hz,120)==1, "do not slow down a fast source");
  check(feed(5,hz,0)==1, "no live source");
  check(feed(5,hz,30,11,false)==1, "VRR or incompatible route");
  check(feed(5,120,30,11,true,true,120)==1, "avoid 60 Hz strobing");
  check(feed(5,hz,std::numeric_limits<double>::quiet_NaN())==1, "invalid input");
  check(feed(5,-1)==1, "missing compositor evidence");
  b = {};
  check(feed(4,144,60,101,true,true,144)==2, "144 Hz fixed game");
  const float n = haz::refrescosDe(haz::BfiSimple,hz,hz/2.0);
  bool pairs=true, waiting=true;
  double total=0; float prev=1;
  for (uint64_t k=0; k<100000; ++k) {
    float light=haz::automaticBfiLight(k,n,1);
    if (prev==0 && light==0) pairs=false;
    if (haz::automaticBfiLight(k,1,0)!=1 || haz::automaticBfiLight(k,n,0)!=1 ||
        haz::automaticBfiLight(k,1,1)!=0.5f) waiting=false;
    total+=light;
    prev=light;
  }
  check(pairs && std::abs(total/100000.0-0.5)<0.00002, "100000 refreshes, LCD phase slip without double black");
  check(waiting,"full image in standby, uniform light when leaving BFI");
  haz::Ajustes h;
  h.modo=haz::BfiSimple; h.enabledChoice=h.timingChoice=h.puesto=true;
  h.automatico=false;
  check(h.automaticBfi() && !h.followsOutput() && !h.forOutput(true).puesto,"CRT independent and VRR protected");
  h.bfiAuto=false;
  check(!h.automaticTiming() && haz::refrescosDe(h.modo,hz,55)==3,"manual divisor preserved");
  std::printf("passed %d/%d\n",tests-errors,tests);
  return errors ? 1 : 0;
}
