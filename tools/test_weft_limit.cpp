#include "../src/fg_pacing.h"
#include "../src/weft_profile.h"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <cstdlib>

int main() {
  using namespace weftlimit;
  assert(display(0,164.975)==165 && display(240,144)==144);
  assert(adjust(0,164.975,minus)==160 && adjust(160,164.975,plus)==0);
  assert(adjust(0,144,minus)==140 && adjust(140,144,plus)==0);
  assert(adjust(30,165,minus)==30 && !enabled(30,165,minus) && !enabled(0,165,plus));
  assert(!enabled(0,0,minus) && !enabled(0,0,plus));
  for (bool game : {false,true}) for (double panel : {120.,144.,164.975,300.,400.})
    for (int goal : {0,30,55,90,120,160,300,400}) for (int mode : {0,1,2}) {
      fgpacing::RouteInput x;
      x.overGame=game; x.notGame=!game; x.hz=panel;
      auto &a=game?x.game:x.video;
      a.on=a.weft=true;
      a.mailbox=mode==1; a.justInTime=mode==2;
      a.adaptiveFps=goal;
      for (int target : {0,1,2,3}) for (int m=2;m<=6;m++) {
        a.target=target; a.multiplier=m;
        const auto r=fgpacing::route(x);
        assert(r.limitHz==(target==3?custom(goal,panel):0));
        if (!target) assert(!r.fill && r.multiplier==m && !r.adaptive);
        if (target==3) assert(r.adaptive && r.present==mode && r.fill==(!game || r.limitHz>0));
        if (target==1 || target==2) assert(r.fill && r.every==target && !r.adaptive);
      }
      x.beam=true;assert(!fgpacing::route(x).limitHz);
      x.beam=false;x.crt=true;assert(!fgpacing::route(x).limitHz);
      if (!custom(goal,panel)) continue;
      for (int base : {24,57,100,144}) {
        fgpacing::Filler player;
        double due=0, last=-1;
        int selected=0;
        for (int i=0;i<12*panel;i++) {
          const double now=i/panel;
          while (due<=now) { player.arrived(due); due+=1./base; }
          auto t=player.turn(now,panel,1,0,mode==1,goal);
          if (i>=2*panel && t.fresh) {
            selected++;
            assert(t.place+1e-6>=last);
            last=t.place;
            if (base>goal) assert(t.kind!=fgpacing::Filler::Between);
          }
          assert(!player.turn(now,panel,1,0,mode==1,goal).fresh);
          if (mode!=1) player.submitted();
        }
        assert(std::abs(selected-10*goal)<=2);
      }
    }
  const std::string old="weft on x6 just-in-time adaptive";
  auto game=weftprofile::parse(old);
  assert(game.neural.automatic && !game.adaptiveFps && weftprofile::words(game)==old);
  assert(game.neural.target == 1080);
  assert(!game.neural.select(weftneural::expand) && !game.neural.select(7));
  assert(game.neural.select(weftneural::first) && game.neural.target == 720);
  assert(game.neural.select(weftneural::toggle) && !game.neural.automatic);
  assert(!game.neural.select(weftneural::last) && game.neural.target == 720);
  assert(weftprofile::parse(old+" neural-700").neural.target == 1080);
  assert(weftprofile::parse(weftprofile::words(game)).neural.target == 720);
  assert(weftprofile::parse(weftprofile::words(game)).on && game.multiplier == 6 && game.target == 3);
  assert(!weftprofile::parse(weftprofile::words(game)).neural.automatic);
  assert(weftprofile::parse(old+" fps-120bad").adaptiveFps==0);
  game.adaptiveFps=120;
  assert(weftprofile::parse(weftprofile::words(game)).adaptiveFps==120);
  // Disk tests require an empty, disposable configuration home.
  if (std::getenv("SPATIALHUB_LIMIT_TEST_HOME")) {
    assert(!std::filesystem::exists(weftprofile::path()) && !std::filesystem::exists(fgdefaults::path()));
    assert(weftprofile::store("demo.exe",game));
    assert(weftprofile::of("demo.exe").adaptiveFps==120);
    assert(!weftprofile::of("demo.exe").neural.automatic);
    fgdefaults::Scope d;
    assert(d.neural.automatic && weftprofile::of("other").neural.automatic);
    assert(d.neural.select(weftneural::last) && d.neural.select(weftneural::toggle));
    d.on=false; d.target=3; d.adaptiveFps=90;
    assert(fgdefaults::store(false,"",d));
    d.adaptiveFps=0;
    assert(fgdefaults::store(false,"panel",d));
    assert(weftprofile::of("other","panel").adaptiveFps==0);
    assert(weftprofile::of("other","second").adaptiveFps==90);
    assert(!weftprofile::of("other","panel").neural.automatic);
    assert(!weftprofile::of("other","second").neural.automatic);
    d.adaptiveFps=75;
    assert(fgdefaults::store(true,"panel",d));
    assert(fgdefaults::of(true,"panel").adaptiveFps==75);
    assert(!fgdefaults::of(true,"second").adaptiveFps);
    assert(fgdefaults::of(true,"panel").neural.automatic);
    assert(fgdefaults::of(true,"panel").neural.target == 1080);
    d = fgdefaults::of(false,"panel");
    assert(!d.neural.automatic && d.neural.target == 1440);
    assert(d.neural.select(weftneural::toggle));
    assert(fgdefaults::store(false,"panel",d));
    assert(weftprofile::of("other","panel").neural.automatic);
    assert(!weftprofile::of("demo.exe","panel").neural.automatic);
    assert(weftprofile::of("demo.exe","panel").neural.target == 720);
    assert(weftprofile::of("other","panel").neural.target == 1440);
    assert(weftprofile::of("demo.exe").adaptiveFps==120);
    assert(weftprofile::forget("demo.exe"));
    assert(weftprofile::of("demo.exe","panel").neural.target == 1440);
  }
  std::puts("OK adaptive target, profiles, manual isolation and output cadence");
}
