/* (3.5.14) src/loop_wait.h: what a viewer turn that draws nothing sleeps on.
   c++ -std=c++17 -O2 -pthread -Isrc tools/test_loop_wait.cpp -o /tmp/test_loop_wait && /tmp/test_loop_wait
   The sleep part runs for real (an eventfd written from another thread, as the capture's PipeWire thread does), so its
   timings are measured with margins wide enough for a loaded machine. */
#include "loop_wait.h"

#include <sys/eventfd.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <thread>
#include <vector>

static int failures = 0;
#define CHECK(c)                                                         \
  do {                                                                   \
    if (!(c)) std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c), ++failures; \
  } while (0)

static bool near(double a, double b, double tol = 1e-9) { return std::fabs(a - b) <= tol; }

static double since(std::chrono::steady_clock::time_point t) {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count();
}

int main() {
  using namespace loopwait;
  /* how long: nothing due sleeps the whole most; something due sooner cuts it; something already due does not sleep */
  {
    Turn t;
    CHECK(near(seconds(10.0, t), kMost));
    CHECK(near(seconds(10.0, t, 0.0004), 0.0004));
    t.by(10.0005);
    CHECK(near(seconds(10.0, t), 0.0005));
    t.by(10.002);   /* a later one does not move it */
    CHECK(near(t.due, 10.0005));
    t.by(-1.0);     /* nothing */
    CHECK(near(t.due, 10.0005));
    CHECK(seconds(10.001, t) == 0.0);
    Turn floor30;
    floor30.by(10.0 + 1.0 / 30.0);
    CHECK(near(seconds(10.0, floor30), kMost));
    CHECK(near(seconds(10.0 + 1.0 / 30.0 - 0.0002, floor30), 0.0002, 1e-12));
  }
  /* a frame offered and not ready, or a source nothing signals: looked at again soon */
  {
    Turn t;
    t.offered = true;
    CHECK(near(seconds(1.0, t), kOffered));
    t.offered = false, t.unsignalled = true;
    CHECK(near(seconds(1.0, t), kOffered));
    CHECK(near(seconds(1.0, t, 0.0001), 0.0001));   /* a nap shorter than that stays as it is */
    t.by(1.0001);
    CHECK(near(seconds(1.0, t), 0.0001, 1e-12));
  }
  /* the sleep: a timeout without a descriptor, a descriptor that is already readable, one written while it sleeps */
  {
    pollfd none[1] = {{-1, POLLIN, 0}};
    auto t0 = std::chrono::steady_clock::now();
    CHECK(!sleep(none, 1, 0.002));
    const double slept = since(t0);
    CHECK(slept >= 0.0019 && slept < 0.012);
    t0 = std::chrono::steady_clock::now();
    CHECK(!sleep(none, 1, 0.0));
    CHECK(!sleep(none, 1, -1.0));
    CHECK(since(t0) < 0.001);

    const int fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    CHECK(fd >= 0);
    pollfd fds[1] = {{fd, POLLIN, 0}};
    const uint64_t one = 1;
    CHECK(write(fd, &one, sizeof one) == (ssize_t)sizeof one);
    t0 = std::chrono::steady_clock::now();
    CHECK(sleep(fds, 1, 0.5));
    CHECK(since(t0) < 0.005);
    uint64_t n = 0;
    CHECK(read(fd, &n, sizeof n) == (ssize_t)sizeof n && n == 1);
    CHECK(read(fd, &n, sizeof n) < 0);   /* drained */

    t0 = std::chrono::steady_clock::now();
    std::thread writer([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(3));
      [[maybe_unused]] const ssize_t w = write(fd, &one, sizeof one);
    });
    CHECK(sleep(fds, 1, 0.5));
    const double woke = since(t0);
    writer.join();
    CHECK(woke >= 0.0029 && woke < 0.050);
    [[maybe_unused]] const ssize_t r = read(fd, &n, sizeof n);
    close(fd);
  }
  /* the viewer's pattern, against a publisher at 240 frames a second: each turn takes what is new, then drains the
     eventfd, looks at the count again and only then sleeps. Every frame is picked up, a frame waits less than a couple of
     milliseconds for it (the wakeup, not the 1.5 ms of kMost) and the loop goes round about once per frame */
  {
    const int fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    std::mutex m;
    uint64_t count = 0;
    std::vector<std::chrono::steady_clock::time_point> published(1, std::chrono::steady_clock::time_point{});
    std::atomic<bool> done{false};
    const int frames = 240;
    std::thread publisher([&] {
      for (int i = 0; i < frames; i++) {
        std::this_thread::sleep_for(std::chrono::microseconds(4167));
        {
          std::lock_guard<std::mutex> g(m);
          count++;
          published.push_back(std::chrono::steady_clock::now());
        }
        const uint64_t one = 1;
        [[maybe_unused]] const ssize_t w = write(fd, &one, sizeof one);
      }
      done = true;
    });
    uint64_t taken = 0;
    long turns = 0, picked = 0;
    Delays late;
    const auto t0 = std::chrono::steady_clock::now();
    while (since(t0) < 5.0) {
      turns++;
      Turn turn;
      {
        std::lock_guard<std::mutex> g(m);
        turn.seen = count;
        if (count != taken) {
          late.add(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - published[count]).count());
          taken = count, picked++;
        }
      }
      if (done && taken == (uint64_t)frames) break;
      uint64_t n = 0;
      [[maybe_unused]] const ssize_t r = read(fd, &n, sizeof n);
      {
        std::lock_guard<std::mutex> g(m);
        if (count != turn.seen) continue;
      }
      pollfd fds[1] = {{fd, POLLIN, 0}};
      sleep(fds, 1, seconds(0.0, turn));
    }
    publisher.join();
    close(fd);
    std::printf("pattern: %ld frames picked of %d in %ld turns · picked up %.3f ms after publishing (mean), %.3f (p99), %.3f (most)\n",
                picked, frames, turns, late.mean(), late.percentile(0.99), late.most());
    CHECK(taken == (uint64_t)frames);
    CHECK(picked >= frames * 9 / 10);   /* a frame may land on top of the one before on a loaded machine */
    CHECK(late.mean() < 0.5);
    CHECK(turns < (long)frames * 8);    /* not a spinning loop: about one turn per frame plus the 1.5 ms looks */
  }
  /* the delays' figures */
  {
    Delays d;
    CHECK(d.count() == 0 && d.mean() == 0.0 && d.percentile(0.99) == 0.0);
    for (int i = 1; i <= 100; i++) d.add(i);
    d.add(-1.0);   /* not a delay */
    CHECK(d.count() == 100);
    CHECK(near(d.mean(), 50.5));
    CHECK(near(d.most(), 100.0));
    CHECK(near(d.percentile(0.5), 51.0) || near(d.percentile(0.5), 50.0));
    CHECK(d.percentile(0.99) >= 98.0);
    for (int i = 0; i < 5000; i++) d.add(1.0);   /* more than it keeps: the percentile is of the newest */
    CHECK(near(d.percentile(0.99), 1.0));
    CHECK(near(d.most(), 100.0));
    d.reset();
    CHECK(d.count() == 0 && d.most() == 0.0);
  }
  std::printf("%s test_loop_wait (%d failures)\n", failures ? "FAILED" : "PASS", failures);
  return failures ? 1 : 0;
}
