#include "desktop_progress.h"
#include <cassert>
#include <cstdio>
#include <csignal>
#include <poll.h>
#include <sys/prctl.h>
#include <sys/wait.h>

using namespace desktopprogress;

int main(int argc, char **) {
  if (argc==2) {
    panelhandoff::Fd out(panelhandoff::inheritedChannel(kName));
    assert(out.get()>=0 && (fcntl(out.get(), F_GETFD) & FD_CLOEXEC));
    Reporter{}.tick(out.get(),0,true);
    alarm(5);
    for (;;) pause();
  }
  Watch watch;
  int pair[2];
  assert(panelhandoff::create(pair));
  panelhandoff::Fd receiver(pair[0]), sender(pair[1]);
  Reporter report;
  auto step = [&](double now, bool desktop=true) { return watch.poll(receiver.get(), now, desktop); };
  assert(step(100) == Action::None); // a viewer that never opted in
  for (int i=0; i<100; ++i) {
    const double t=101+i*.25;
    report.tick(sender.get(), t, true);
    assert(step(t) == Action::None); // a still desktop, no damage
  }
  report.tick(sender.get(), 126, false);
  assert(step(127)==Action::None && step(400)==Action::None);
  report.tick(sender.get(), 401, true);
  assert(step(401)==Action::None && step(405)==Action::None);
  report.tick(sender.get(), 406, true);
  assert(step(408)==Action::None); // late service poll sees queued progress first
  assert(step(414)==Action::Stop && step(415)==Action::None);
  assert(step(417)==Action::Force && step(420)==Action::None);
  watch = {};
  report.tick(sender.get(), 421, true);
  assert(step(421)==Action::None && step(450, false)==Action::None && step(470)==Action::None);
  report.tick(sender.get(), 471, true);
  assert(step(471)==Action::None && step(477)==Action::Stop);
  report.tick(sender.get(), 478, false);
  assert(step(478)==Action::None && step(510)==Action::None);
  assert(watch.poll(-1, 800, true)==Action::None);
  setenv("SPATIALHUB_SMOKE","0",1);
  assert(!smokeEnabled());
  unsetenv("SPATIALHUB_SMOKE");
  assert(smokeEnabled());
  Recovery recovery;
  assert(recovery.delay(100)==1 && recovery.pending);
  assert(recovery.delay(115)==60 && recovery.pending);
  assert(recovery.delay(180)==1);

  // Simulate a renderer that is stuck even though another worker is alive.
  int fds[2];
  assert(panelhandoff::create(fds));
  panelhandoff::Fd parent(fds[0]), child(fds[1]);
  const auto pid = fork();
  assert(pid>=0);
  if(!pid) {
    parent.reset();
    prctl(PR_SET_PDEATHSIG,SIGKILL);
    signal(SIGTERM,SIG_IGN);
    publish(child.get());
    execl("/proc/self/exe","desktop-progress-test","pulse",static_cast<char*>(nullptr));
    _exit(11);
  }
  child.reset();
  pollfd ready{parent.get(), POLLIN, 0};
  assert(::poll(&ready,1,3000)>0 && (ready.revents & POLLIN));
  Watch stuck;
  assert(stuck.poll(parent.get(),0,true)==Action::None);
  assert(stuck.poll(parent.get(),6,true)==Action::Stop);
  assert(kill(pid,SIGTERM)==0);
  assert(stuck.poll(parent.get(),9,true)==Action::Force);
  assert(kill(pid,SIGKILL)==0);
  int status=0;
  assert(waitpid(pid,&status,0)==pid && WIFSIGNALED(status) && WTERMSIG(status)==SIGKILL);
  // The replacement must opt in again. An old timeout cannot affect it.
  int next[2];
  assert(panelhandoff::create(next));
  panelhandoff::Fd live(next[0]), replacement(next[1]);
  Watch fresh;
  assert(fresh.poll(live.get(),20,true)==Action::None && fresh.last<0);
  Reporter running;
  for(int i=0;i<=40;++i) {
    double now=21+i*.5;
    running.tick(replacement.get(),now,true);
    assert(fresh.poll(live.get(),now,true)==Action::None && fresh.last==now);
  }
  std::puts("desktop progress tests passed");
}
