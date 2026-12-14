/* prueba_headshare.cpp — the head shared through the runtime (src/headshare.h), alone: a writer in a child process and the reader here.
     g++ -std=c++17 -O1 -Isrc tools/prueba_headshare.cpp -o /tmp/prueba_headshare && /tmp/prueba_headshare
   On Windows (CTest `headshare`, the named sections) the writers are this program started again with --writer. */
#include "headshare.h"

#include <cstdio>
#ifdef _WIN32
#include <chrono>
#include <string>
#include <thread>
static void sleepUs(long us) { std::this_thread::sleep_for(std::chrono::microseconds(us)); }
#else
#include <chrono>
#include <sys/wait.h>
static void sleepUs(long us) { ::usleep((useconds_t)us); }
#endif

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

/* the camera's owner: 0.8 s of a head that moves (by the clock: a Windows sleep of 10 ms lasts a tick of 15.6), then no face,
   then alive without writing */
static void movingWriter() {
  const auto start = std::chrono::steady_clock::now();
  for (int k = 0; std::chrono::steady_clock::now() - start < std::chrono::milliseconds(800); k++) {
    const double cm[3] = {(double)k * 0.1, 2.0, 70.0};
    headshare::publish(true, cm);
    sleepUs(10000);
  }
  const double cm[3] = {9.0, 9.0, 99.0};
  headshare::publish(false, cm);
  sleepUs(300000);
}
/* one pose, and gone */
static void onceWriter() {
  const double cm[3] = {1, 2, 3};
  headshare::publish(true, cm);
}

#ifdef _WIN32
static std::string self;
static HANDLE startWriter(const char *which, long *pid) {
  std::string line = "\"" + self + "\" --writer " + which;
  STARTUPINFOA si{};
  si.cb = sizeof si;
  PROCESS_INFORMATION pi{};
  if (!CreateProcessA(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return nullptr;
  CloseHandle(pi.hThread);
  *pid = (long)pi.dwProcessId;
  return pi.hProcess;
}
static void waitWriter(HANDLE h) {
  if (!h) return;
  WaitForSingleObject(h, 10000);
  CloseHandle(h);
}
#endif

int main(int argc, char **argv) {
#ifdef _WIN32
  if (argc == 3 && std::string(argv[1]) == "--writer") {
    if (std::string(argv[2]) == "moving") movingWriter();
    else onceWriter();
    return 0;
  }
  self = argv[0];
  const std::string name = "spatialhub-head-test-" + std::to_string((unsigned long)GetCurrentProcessId());
  _putenv_s("ODYSSEYVK_HEADSHARE", name.c_str());
#else
  (void)argc, (void)argv;
  const std::string name = "/spatialhub-head-test-" + std::to_string((unsigned)::getpid());
  ::setenv("ODYSSEYVK_HEADSHARE", name.c_str(), 1);
#endif
  headshare::Pose p;
  check(!headshare::read(p), "nobody has written: nothing");
#ifdef _WIN32
  long child = 0;
  HANDLE writer = startWriter("moving", &child);
  check(writer != nullptr, "the writer started");
#else
  const pid_t child = ::fork();
  if (child == 0) {
    movingWriter();
    ::_exit(0);
  }
#endif
  sleepUs(200000);
  const bool got = headshare::read(p);
  check(got && p.seen && p.pid == child && p.cm[1] == 2.0 && p.cm[2] == 70.0 && p.cm[0] > 0.5, "the owner's pose, whole");
  double x0 = p.cm[0];
  sleepUs(100000);
  check(headshare::read(p) && p.cm[0] > x0, "and the next one");
  sleepUs(700000);
  check(headshare::read(p) && !p.seen && p.cm[2] == 99.0, "without a face: said, not taken for one");
  sleepUs(400000);
  check(!headshare::read(p), "older than half a second: not good");
#ifdef _WIN32
  waitWriter(writer);
  long c2 = 0;
  waitWriter(startWriter("once", &c2));
#else
  int st = 0;
  ::waitpid(child, &st, 0);
  {
    const pid_t c2 = ::fork();
    if (c2 == 0) {
      onceWriter();
      ::_exit(0);
    }
    ::waitpid(c2, &st, 0);
  }
#endif
  check(!headshare::read(p), "its writer is gone: not good, even if fresh");
#ifndef _WIN32
  shm_unlink(name.c_str());
#endif
  {   /* (3.1.2) the angles say whether they come from the face mesh */
    headshare::Angles a, b;
    a.valid = true, a.yaw = 12.5, a.mesh = true;
    headshare::publishAngles(a);
    check(headshare::readAngles(b) && b.mesh && b.valid && b.yaw == 12.5, "the angles from the face mesh say so");
    a.mesh = false;
    headshare::publishAngles(a);
    check(headshare::readAngles(b) && !b.mesh, "and the five points' do not");
#ifndef _WIN32
    ::shm_unlink((name + "-angles").c_str());
#endif
  }
  std::printf("%s\n", bad ? "FAILED" : "all ok");
  return bad != 0;
}
