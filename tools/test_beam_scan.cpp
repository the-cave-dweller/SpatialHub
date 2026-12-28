// g++ -std=c++17 -O2 -Isrc tools/test_beam_scan.cpp -o /tmp/test_beam_scan
#include "beam_scan.h"
#include "fg_pacing.h"
#include <cassert>
#include <cstdio>

int main() {
  const double panel = 164.975;
  for (double f : {23.976,24.,25.,29.97,30.,48.,50.,59.94,60.,72.,80.,82.49,90.,96.,120.,144.,165.}) {
    haz::OutputScan a;
    int n = 1;
    for (int i = 0; i != 20; ++i) {
      n = a.update(i*.5,panel,11,f,f,panel,true);
      if (i < 3) assert(n == 1);
      if (i >= 3) assert(n == (f < 83 ? 2 : 1));
    }
    float refreshes = haz::refrescosPorCrt(panel, panel/n);
    assert(n != 2 || std::abs(refreshes - 2.001f) < 1e-5);
    std::printf("%.3f fps -> %.3f Hz (%g refreshes)\n", f, haz::hzReales(panel,refreshes), refreshes);
  }
  haz::OutputScan a;
  auto at = [&](double t, double input, double rate = 60, double actual = 164.975) {
    return a.update(t, panel, 11, rate, input, actual, true);
  };
  for (int i = 0; i <= 10; i++) at(i*.5,60);
  assert(at(5.5,82.6) == 2 && at(6,83) == 2);
  assert(at(6.5,120,81) == 1);
  assert(at(7,60) == 1 && at(7.5,60) == 1);
  assert(at(8,60) == 1 && at(8.5,60) == 2);
  assert(at(9,60,60,60) == 2 && at(10,60,60,60) == 2);
  assert(at(11,60,60,120) == 1 && at(12,60) == 1);
  assert(at(13,0,0) == 1);
  for (int i = 0; i <= 10; i++) {
    assert(a.update(14+i*.5, panel, 11,60,60,panel,false) == 1);
    assert(a.update(14+i*.5, 60, 11,24,24,60,true) == 1);
  }
  for (int i = 0; i < 10; i++) a.update(20+i*.5,240,11,60,60,240,true);
  assert(a.update(25,240,11,60,60,240,true) == 3);
  assert(a.update(25.5,240,11,120,120,240,true) == 2);
  assert(a.update(26,240,101,60,60,240,true) == 1);
  assert(a.update(26.5,240,0,60,60,240,true) == 1);
  for (double src : {23.976,30.,50.,59.94,60.,120.}) {
    haz::OutputScan weft;
    for (int i = 0; i < 50; ++i) {
      const int n = weft.update(i*.5,panel,16,i<4 ? panel : 82.4,src,panel,true,true);
      assert(n == (i < 6 || src > 83 ? 1 : 2));
    }
  }
  // Distinct rates recorded with Weft x6 at 4K. Previously only the
  // 30-54 fps inputs were considered, reserving two refreshes per picture
  // even with the beam's modulation at zero.
  for (double src : {23.976, 30., 31.996, 37., 40.7, 45., 51., 53.66, 60.}) {
    haz::OutputScan weft;
    const double demand = haz::weftDemand(panel, src, 6, 0);
    for (int k=0; k<100; ++k)
      assert(weft.update(0.5*k,panel,16,57,demand,115+(k%24),true,true) == 1);
  }
  assert(haz::weftDemand(panel,40,6,0) == panel);
  assert(haz::weftDemand(panel,24,6,0) == 144);
  assert(haz::weftDemand(panel,24,2,1) == panel);
  assert(haz::weftDemand(panel,48,6,2) == panel/2);
  assert(haz::weftDemand(panel,36,6,3) == panel);
  assert(haz::weftDemand(panel,30,2,3) == panel);
  assert(haz::weftDemand(panel,0,6,0) == 0);
  haz::OutputScan changing;
  auto video = [&](double now, double input, int mult, int target, double delivered) {
    return changing.update(now,panel,10+mult,58,haz::weftDemand(panel,input,mult,target),delivered,true,true);
  };
  for(int k=0;k<10;++k) video(.5*k,30,2,0,panel);
  assert(video(5,30,2,0,panel)==2);  // x2 still fits
  assert(video(5.5,60,2,0,panel)==1);
  for(int k=12;k<22;++k) video(.5*k,40,6,2,panel);
  assert(video(11,40,6,2,panel)==2); // explicit half target
  assert(video(11.5,40,6,0,panel)==1);
  for(int k=24;k<34;++k) video(.5*k,30,2,0,panel);
  assert(video(17,30,2,0,128)==1);   // oversubscribed even at low demand
  assert(video(18,30,2,0,panel)==1); // cooldown
  std::puts("ok - x6 full rate, x2, half refresh, adaptive, overload and recovery hold");
  // The display may show a subset. Neither the input rate nor a
  // previous target may change the size of a manual Weft batch.
  for (bool game : {false, true}) {
    fgpacing::RouteInput in;
    in.overGame = game;
    in.notGame = !game;
    in.hz = panel;
    auto &choice = game ? in.game : in.video;
    choice.weft = choice.on = true;
    for (int mode : {0, 1, 2}) {
      choice.mailbox = mode == 1;
      choice.justInTime = mode == 2;
      for (int mult : {6, 2, 5, 3, 4, 6}) {
        choice.multiplier = mult;
        for (int target : {0, 1, 0, 2, 3, 0}) {
          choice.target = target;
          for (double fps : {0., 12., 24., 27., 30., 57., 72., 90., 144., panel / mult, 0.}) {
            in.realFps = fps;
            const auto r = fgpacing::route(in);
            assert(r.weft && r.overGame == game);
            assert(fgpacing::manualVideoSix(in) == (!game && target == 0 && mult == 6));
            assert(fgpacing::manualGameSix(in) == (game && target == 0 && mult == 6));
            if (target == 0) {
              assert(!r.fill && !r.adaptive && r.every == 1 && r.present == mode && r.multiplier == mult);
            } else if (target == 3) {
              assert(r.adaptive && r.fill == !game && r.present == mode);
              assert(r.multiplier == (game ? fgpacing::kWeftMost : 2));
            } else {
              assert(!r.adaptive && r.fill && r.every == target);
              assert(r.present == (mode == 2 ? 2 : 0));
            }
          }
        }
      }
    }
    choice.justInTime = choice.mailbox = false;
    in.realFps = 58.;
    in.beam = fgpacing::beamReservesRefreshes(true, 1.);
    assert(!fgpacing::route(in).fill);
    in.beam = fgpacing::beamReservesRefreshes(true, 2.);
    assert(!fgpacing::manualVideoSix(in) && !fgpacing::manualGameSix(in));
    assert(!fgpacing::route(in).fill);
    in.beam = false;
    in.crt = true;
    assert(fgpacing::route(in).fill && !fgpacing::manualVideoSix(in) && !fgpacing::manualGameSix(in));
    in.crt = false;
    in.hz = 0;
    assert(!fgpacing::route(in).fill && fgpacing::route(in).multiplier == 6);
    in.hz = panel;
    choice.on = false;
    assert(!fgpacing::route(in).multiplier);
    choice.on = true;
    choice.weft = false;
    assert(!fgpacing::route(in).weft && !fgpacing::route(in).fill);
    if (!game) {
      choice.weft = true;
      in.movie = true;
      assert(!fgpacing::route(in).multiplier && !fgpacing::manualVideoSix(in));
      in.movie = false;
      in.overGame = true;
      assert(!fgpacing::route(in).multiplier && !fgpacing::manualVideoSix(in));
    }
  }
  std::puts("ok - manual x2 to x6, adaptive, explicit refresh targets, game/video isolation");
  // FIFO submissions come on alternate sides of a 6.06 ms boundary.
  // The display clock must cover the available slots while respecting
  // the video ceiling and ignoring a second poll of the same slot.
  for (int m : {2,6}) {
    fgpacing::Filler player;
    double last=-1, due=0;
    int unique=0;
    for (int i=0;i<1980;i++) {
      const double now=i/panel+((i%2)?0.0038:0.);
      while (due<=now) { player.arrived(now); due+=1./60; }
      if (!player.fills(panel)) continue;
      const auto t=player.turn(now,panel,1,m);
      if (t.fresh) {
        const double pos=fgpacing::fillPicture(t,player.held);
        assert(pos+1.e-6>=last);
        if (i>=330 && pos!=last) ++unique;
        last=pos;
      }
      player.submitted();
    }
    assert(std::abs(unique-(m==2?1200:1650))<=2);
  }
  fgpacing::Filler polling;
  polling.arrived(0); polling.arrived(.02); polling.arrived(.04);
  assert(polling.turn(.04,panel,1,6).fresh);
  assert(!polling.turn(.04,panel,1,6).fresh);
  std::puts("ok - FIFO/JIT display slots under alternating capture delay, x2 and x6");
  haz::OutputScan brief;
  for (int i=0; i<100; ++i) {
    const double fps = i%8 < 5 ? 13.9 : 48.;
    assert(brief.update(i*.5,panel,13,2.,fps*3,panel,true,true)==1);
  }
  haz::OutputScan unstable;
  for (int i=0; i<100; ++i) {
    const int m=2+i%5;
    assert(unstable.update(i*.5,panel,10+m,50,10*m,115,true,true)==1);
  }
  for (int i=0; i<30; ++i)
    assert(unstable.update(50+i*.5,panel,13,46,60,i%3==0 ? 120 : panel,true,true)==1);
  for (int i=0; i<8; ++i) unstable.update(65+i*.5,panel,13,46,60,panel,true,true);
  assert(unstable.update(69,panel,13,46,60,panel,true,true)==2);
  assert(unstable.update(69.5,panel,13,46,60,110,true,true)==1);
  std::puts("ok - timed x3/x6, slider, steady low input, opt-outs and no partial scan on overload");
  fgpacing::BasePriority protection;
  for (int i=0;i<6;++i) assert(!protection.sample(i,60,panel,160,false));
  assert(!protection.sample(6,45,panel,110,false));
  assert(protection.sample(7,46,panel,114,false));
  fgpacing::Filler::Turn work;
  work.kind = fgpacing::Filler::Newer;
  assert(!protection.spare(work));
  work.kind = fgpacing::Filler::Between;
  assert(protection.spare(work));
  assert(protection.sample(9,59,panel,160,false));
  assert(!protection.sample(10,0,panel,0,false));
  for (int i=0;i<5;++i) assert(!protection.sample(i,60,85,84,true));
  assert(protection.sample(5,53,85,70,true));
  assert(!protection.sample(7,53,85,70,true)); // lower scene rate, not GPU pressure
  std::puts("ok - input stability, temporary easing, CRT priority and recovery");
  fgpacing::Production meter;
  meter.sample(1.0);
  meter.submitted(3,1,5);
  meter.sample(2.0);
  assert(meter.total()==0 && meter.waiting(3));
  meter.completed(3);
  meter.completed(3);
  meter.sample(3.0);
  assert(meter.base==1 && meter.made==5 && meter.total()==6);
  meter.submitted(2,1,0);
  meter.completed(2);
  meter.submitted(4,0,3);
  meter.completed(4);
  meter.sample(4.0);
  assert(meter.total()==4 && meter.made==3); // actual count, never base times selected multiplier
  meter.sample(5.0);
  assert(meter.total()==0);
  meter.sample(9.0);
  assert(meter.total()<0);
  std::puts("ok - completed GPU batches only, partial, repeated poll, idle, gap");
  fgpacing::VideoFlowBudget budget;
  for(int i=0;i<96;i++) assert(!budget.record(i*.02, i%3!=0));  // 32 late
  for(int i=0;i<95;i++) assert(!budget.record(2+i*.02, i%5>=3));
  assert(budget.record(4,true));
  assert(!budget.probe(4.5) && !budget.probe(18.99) && budget.probe(19));
  for(int i=0;i<96;i++) assert(!budget.record(19+i*.02,true));
  assert(budget.probe(21));
  for(int i=0;i<96;i++) budget.record(21+i*.02,false);
  assert(!budget.probe(23));
  assert(budget.cooldownSeconds()==15);
  for (int i=0;i<96;i++) budget.record(40+i*.02,false);
  assert(budget.cooldownSeconds()==30 && !budget.probe(71));
  for (int i=0;i<96;i++) budget.record(74+i*.02,false);
  assert(budget.cooldownSeconds()==60 && !budget.probe(135));
  for (int i=0;i<96;i++) budget.record(140+i*.02,true);
  assert(budget.cooldownSeconds()==0);
  budget.reset();
  assert(budget.probe(23));
  std::puts("ok - intermittent late flows, local fallback and renewed probing");
  haz::OutputScan bars;
  for(int i=0;i<10;++i) bars.update(i*.5,panel,16,0,0,panel,true,true,true);
  assert(bars.update(5,panel,16,0,0,panel,true,true,true)==2);
  assert(bars.update(5.5,panel,16,0,0,panel,true,true,false)==1);
  assert(haz::manualCrt(panel,83)==panel/2 && haz::manualCrt(panel,82)==panel/2);
  assert(haz::manualCrt(panel,60)==60 && haz::manualCrt(panel,83.1)==83.1);
  assert(haz::manualCrt(119.88,60)==59.94);
  haz::ScanProtection safety;
  assert(safety.sample(0,panel,true,60)==1 && safety.sample(1,panel,true,60)==1);
  assert(safety.sample(2.1,panel,true,158)<.5);
  assert(safety.sample(2.6,panel,true,135)==0);
  assert(safety.sample(3.1,panel,true,165)==0);
  for(int i=1;i<=9;++i) safety.sample(3.1+.5*i,panel,true,panel);
  assert(safety.level==1);
  assert(safety.sample(8,panel,false,100)==1);
  // All strips of a video scan have one frame, including the LCD drift.
  const float n = haz::refrescosPorCrt(panel,haz::manualCrt(panel,83));
  int updates=0;
  for (int i=0;i<16500;++i) updates += haz::fase(i,n).cicloNuevo;
  assert(std::abs(updates-16500/n)<1.1);
  std::printf("83 Hz slider on %.3f Hz: %.3f Hz, %d updates / 16500 strips\n",panel,haz::hzReales(panel,n),updates);
  std::puts("ok - stability, source changes, low refresh, saturation, lost refreshes and opt-outs");
}
