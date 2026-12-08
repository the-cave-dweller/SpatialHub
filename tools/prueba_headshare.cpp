/* prueba_headshare.cpp — the head shared through the runtime (src/headshare.h), alone: a writer in a child process and the reader here.
     g++ -std=c++17 -O1 -Isrc tools/prueba_headshare.cpp -o /tmp/prueba_headshare && /tmp/prueba_headshare */
#include "headshare.h"

#include <cstdio>
#include <sys/wait.h>

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

int main() {
  const std::string name = "/spatialhub-head-test-" + std::to_string((unsigned)::getpid());
  ::setenv("ODYSSEYVK_HEADSHARE", name.c_str(), 1);
  headshare::Pose p;
  check(!headshare::read(p), "nobody has written: nothing");
  const pid_t child = ::fork();
  if (child == 0) {   /* the camera's owner: 0.8 s of a head that moves */
    for (int k = 0; k < 80; k++) {
      const double cm[3] = {(double)k * 0.1, 2.0, 70.0};
      headshare::publish(true, cm);
      ::usleep(10000);
    }
    const double cm[3] = {9.0, 9.0, 99.0};
    headshare::publish(false, cm);
    ::usleep(300000);   /* alive, without writing */
    ::_exit(0);
  }
  ::usleep(200000);
  const bool got = headshare::read(p);
  check(got && p.seen && p.pid == child && p.cm[1] == 2.0 && p.cm[2] == 70.0 && p.cm[0] > 0.5, "the owner's pose, whole");
  double x0 = p.cm[0];
  ::usleep(100000);
  check(headshare::read(p) && p.cm[0] > x0, "and the next one");
  ::usleep(700000);
  check(headshare::read(p) && !p.seen && p.cm[2] == 99.0, "without a face: said, not taken for one");
  ::usleep(400000);
  check(!headshare::read(p), "older than half a second: not good");
  int st = 0;
  ::waitpid(child, &st, 0);
  const double cm[3] = {1, 2, 3};
  {
    const pid_t c2 = ::fork();
    if (c2 == 0) {
      headshare::publish(true, cm);
      ::_exit(0);
    }
    ::waitpid(c2, &st, 0);
  }
  check(!headshare::read(p), "its writer is gone: not good, even if fresh");
  shm_unlink(name.c_str());
  {   /* (3.1.2) the angles say whether they come from the face mesh */
    headshare::Angles a, b;
    a.valid = true, a.yaw = 12.5, a.mesh = true;
    headshare::publishAngles(a);
    check(headshare::readAngles(b) && b.mesh && b.valid && b.yaw == 12.5, "the angles from the face mesh say so");
    a.mesh = false;
    headshare::publishAngles(a);
    check(headshare::readAngles(b) && !b.mesh, "and the five points' do not");
    ::shm_unlink((name + "-angles").c_str());
  }
  std::printf("%s\n", bad ? "FAILED" : "all ok");
  return bad != 0;
}
