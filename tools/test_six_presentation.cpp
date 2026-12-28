// g++ -std=c++17 -O2 -Isrc tools/test_six_presentation.cpp -o test6 && ./test6
#include "fg_pacing.h"
#include <cassert>
#include <cstdio>
#include <cmath>
using namespace fgpacing;
struct Counts {
  long before=0, after=0, upper=0, visits=0, checks=0;
  double lag=0, oldlag=0;
  void print(const char *label) const {
    printf("%s: %ld turns, %ld polls, %ld -> %ld distinct, supply limit %ld, lag %.2f -> %.2f ms\n",
      label,visits,checks,before,after,upper,oldlag*1000/visits,lag*1000/visits);
  }
};

static void simulate(Counts &out,double rate,double panel,int mode,int variation) {
  SixPresentation s;
  Cadence arrivals;
  arrivals.inferMissed=false;
  std::vector<Slot> plan0,plan1;
  RouteInput input;
  input.notGame = input.video.on = input.video.weft = true;
  input.video.mailbox = mode==1;
  input.video.justInTime = mode==2;
  input.video.multiplier = 6;
  input.realFps = rate;
  double next=0,at=0,interval=1/rate;
  long batch=0,old=-1,high=-1,produced=0,turns=0,distinct=0;
  bool mailbox=mode==1;
  double now=0;
  for(int turn=0;at<9.999;turn++) {
    const double cases[]={59.94,120,143.856,164.975,240,360,480,540,119.88,164.975};
    const bool variable=variation==3;
    double hz=variation==2?cases[std::min(9,int(at))]:variable?panel*(.86+.14*cos(turn*.14)):panel;
    input.hz=hz;
    // These tests exercise the x6 slot selector, not the compositor's
    // waits. A slow physical CRT keeps its own display policy.
    const auto routed=route(input);
    assert(routed.present==mode && manualVideoSix(input) && !routed.fill);
    const double period=1/hz;
    const double delay=variation && !variable ? (.37+.34*cos(2.91*turn)) * period : 0;
    now=at+delay;
    if(now+1e-10>=next) {
      const double start=arrivals.taken(now);
      interval=arrivals.interval(interval);
      ++batch;
      plan0=carry(plan0,now,start,plan(start,interval,5));
      plan1=s.begin(plan1,batch,now,start,interval,hz);
      assert(plan1.size()>=6 && plan1.size()<=12);
      if (variation==4) {
        const double gaps[]={.0062,.0065,.039,.042,.034,.023};
        next+=gaps[batch%6];
      } else if (variation==5) {
        const double gaps[]={.0416,.0416,.0416,.0416,.0416,.0068,.0068,.0068,.0068,.0068};
        next+=gaps[batch%10];
      } else {
        const double speed = variation==6 ? (int(at)%2==0 ? 25.0 : 55.0) : rate;
        do { next+=1.0/speed; } while(next<=now+1e-10);
      }
      produced+=6;
    }
    const Slot &b=plan0[slotAt(plan0,lookAt(mailbox?Present::Mailbox:Present::Fifo,now,hz,true))];
    const long p=(batch-b.before)*6+(b.frame<0?5:b.frame);
    const long prior=s.last;
    const size_t i=s.choose(plan1,batch,now,hz,interval,mailbox,variable);
    assert(i<plan1.size());
    const Slot &n=plan1[i];
    const long q=(batch-n.before)*6+(n.frame<0?5:n.frame);
    assert(q==s.pending && q>=high && q<=batch*6+5);
    for(int j=0;j<2;j++){
      assert(s.choose(plan1,batch,now,hz,interval,mailbox,variable)==i);
      assert(s.last==prior);
      ++out.checks;
    }
    s.submitted();
    assert(s.last==q);
    s.submitted();
    assert(s.last==q);
    out.lag+=(batch*6+5-q)*interval/6;
    out.oldlag+=(batch*6+5-p)*interval/6;
    out.before+=p!=old;
    distinct+=q!=high;
    old=p;high=q;
    ++turns;
    at+=period;
  }
  assert(distinct<=std::min(turns,produced));
  out.after+=distinct;
  out.visits+=turns;
  out.upper+=std::min(turns,produced);
}
// One slot every turn, even when the measured interval alternates
// between slightly different representations of the same rational.
static void matchedCadence(double rate, int phase, int turns=6) {
  SixPresentation s;
  Cadence arrivals;
  arrivals.smooth=false;
  arrivals.inferMissed=false;
  std::vector<Slot> slots;
  const double hz=rate*turns;
  double interval=1/rate;
  long next=0, previous=-1;
  for(int i=0;i<5*hz;++i) {
    const double now=(i+phase/12.)/hz;
    while(next/rate<=now+1e-10) {
      const double t=next/rate, start=arrivals.taken(t);
      interval=arrivals.interval(interval);
      if(next) slots=s.begin(slots,next,t,start,interval,hz);
      ++next;
    }
    if(slots.empty()) continue;
    s.choose(slots,next-1,now,hz,interval,false,false);
    if(now>1) {
      assert(s.pending>previous);
      if(turns==6) assert(s.pending==previous+1);
    }
    s.submitted();
    previous=s.last;
  }
}
int main(){
  for(double rate : {50.,55.,57.,60.})
    for(int phase=0;phase<12;++phase) matchedCadence(rate,phase);
  // Five refreshes for six images. At 60 fps on a 300 Hz panel the
  // last image must still be available for the fifth refresh.
  for(int phase=0;phase<12;++phase) matchedCadence(60.,phase,5);
  // A pause, a rejected submission and a mode change cannot spend a
  // slot, or keep an image older than the two resident pairs.
  SixPresentation pc;
  const double dt=1./40;
  auto slots=pc.begin({},1,1,1,dt,164.975);
  pc.choose(slots,1,1,164.975,dt,false,false);
  pc.submitted();
  const long sent=pc.last;
  pc.choose(slots,1,1.003,240,dt,false,false);
  assert(pc.last==sent);
  pc.choose(slots,1,1.003,120,dt,true,false);
  assert(pc.last==sent);
  slots=pc.begin(slots,2,3,3,dt,480);
  assert(slots.size()==6 && pc.choose(slots,2,3,480,dt,false,false)==0);
  pc.submitted();
  assert(pc.last==12);
  const char *names[]={"regular","capture jitter","changing output","variable refresh"};
  for(int variation=0; variation<4; ++variation){
    Counts count;
    for(int m=0;m<3;++m)
      for(double fps:{23.976,24.,25.,30.,40.,50.,59.94,72.,120.})
        for(double hz:{100.,119.88,144.,164.975,180.,240.,360.,480.,540.})
          if (variation!=2 || hz==100.) simulate(count,fps,hz,m,variation);
    assert(count.after <= count.upper);
    if (variation==1 || variation==2) assert(count.after > count.before);
    else assert(count.after >= count.before * .998);
    count.print(names[variation]);
  }
  for(int v:{4,5,6}) {
    Counts c;
    for(double hz:{144.,164.975,180.}) simulate(c,40.,hz,2,v);
    assert(c.after>c.before && c.after<=c.upper);
    c.print(v==4?"irregular gaps":v==5?"bursts":"25/55 fps transitions");
  }
  for(int m:{0,1,2}) {
    Counts c;
    for(double fps:{25.,26.,28.,30.,40.,45.,52.,55.}) simulate(c,fps,164.975,m,1);
    assert(c.after>c.before && c.after >= c.upper*(m==1 ? .94 : .99));
    c.print(m==0?"165 FIFO":m==1?"165 Mailbox":"165 JIT selection");
  }
}
