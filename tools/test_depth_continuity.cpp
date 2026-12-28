// CPU tests for the source policy and the short video cut guard.
// c++ -std=c++17 -O2 tools/test_depth_continuity.cpp -o /tmp/test-depth-continuity
#include "../src/depth_continuity.h"
#include <cstdio>
#include <cstdlib>

namespace {
int checks = 0;
void check(bool ok, const char *why) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", why);
    std::exit(1);
  }
  ++checks;
}
void sourcePolicy() {
  using Probe = depth_continuity::GameProbe;
  Probe probe;
  auto native = [&](double t, bool valid, bool change) {
    return probe.step(t, true, 2, valid, !valid, change);
  };
  check(native(0, false, false) == Probe::None, "cold start");
  check(native(20, false, false) == Probe::None, "a static menu never starts a probe by timeout");
  check(native(21, false, true) == Probe::None, "scene cut gives native depth a chance");
  check(native(21.39, false, false) == Probe::None, "allow a 4 Hz probe to arrive");
  check(native(21.41, true, false) == Probe::None, "native arrival cancels the request");
  check(native(22, false, false) == Probe::None, "no pending request");
  check(native(23, false, true) == Probe::None, "second visual change");
  check(native(23.42, false, false) == Probe::TryDlss, "try DLSS with no depth");
  check(probe.step(23.5, true, 1, true, false, false) == Probe::KeepDlss, "keep a successful probe");
  for (int i = 0; i < 1000; ++i) {
    check(probe.step(24 + i, true, 1, true, false, true) == Probe::None, "DLSS across cuts");
    check(native(24 + i, true, true) == Probe::None, "native across cuts");
  }
  probe = {};
  native(0, false, true);
  check(native(.45, false, true) == Probe::TryDlss, "frequent cuts cannot restart a pending timer");
  check(probe.step(2.44, true, 1, false, true, true) == Probe::None, "allow up to two seconds");
  check(probe.step(2.46, true, 1, false, true, false) == Probe::RestoreNative, "timeout");
  check(native(2.5, false, true) == Probe::None && native(3, false, true) == Probe::None, "cooldown");
  check(native(15, false, false) == Probe::None, "need another visual transition");
  check(native(16, false, true) == Probe::None && native(16.5, false, false) == Probe::TryDlss, "retry");
  check(probe.step(17, false, 0, false, true, true) == Probe::None, "do not undo OEM selection");
  check(probe.step(18, false, 1, false, true, true) == Probe::None, "disabled");
  check(probe.step(19, true, 1, false, true, true) == Probe::None, "respect selected DLSS");
}
void transition() {
  depth_continuity::VideoTransition v;
  for (int n : {64, 224, 518, 777}) {
    std::vector<float> a(n * n, .8f), b(n * n, .12f), c(n * n, .5f), caption = a;
    std::fill(caption.begin() + n * (n * 82 / 100), caption.end(), 0);
    check(!v.remember(a, caption, n, true), "ignore subtitles and playback controls");
    check(v.remember(a, b, n, true), "store distinct shot");
    check(!v.returned(b, n, .04), "different shot");
    check(!v.returned(c, n, .04), "third shot");
    check(v.returned(caption, n, .04), "return with new subtitles");
    check(!v.returned(a, n, .01), "consume once");
    v.remember(a, b, n, true);
    check(!v.returned(a, n, .251), "expiry");
    v.remember(a, b, n, true);
    v.reset();
    check(!v.returned(a, n, .01), "reset clears the reference");
    check(v.ease(.3f, .01) == .3f, "no startup ramp");
  }
  for (int rate : {6, 15, 24, 30, 60, 165}) {
    v.start(.2f);
    float value = v.ease(.9f, 1. / rate);
    check(value > .2f && value < .36f, "limit the first jump");
    for (int i = 0; i < rate; ++i) {
      float next = v.ease(.9f, 1. / rate);
      check(next >= value && next <= .900001f, "monotonic approach");
      value = next;
    }
    check(std::abs(value - .9f) < 1e-5f, "a real cut settles");
  }
}
} // namespace

int main() {
  sourcePolicy();
  transition();
  std::printf("PASS: %d game source and video transition checks\n", checks);
}
