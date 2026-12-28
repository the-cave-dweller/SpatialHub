// Run with -fno-access-control against the build's Wayland protocol headers.
// No compositor, display or GPU is needed.
#include "screen_feedback.h"
#include "video_fps.h"
#include <cassert>
#include <cstdio>

int main() {
  ScreenFeedback s;
  uint64_t order = 0;
  auto present = [&](uint64_t stamp, long inputs, uint64_t id, bool interpolated) {
    ScreenFeedback::Picture f{};
    f.order = ++order;
    f.sequence = id;
    f.identified = true;
    f.generated = interpolated;
    f.batch = interpolated ? id : 0;
    f.inputCount = inputs;
    s.presented(stamp, f);
  };
  constexpr uint64_t sec = 1000000000ULL;
  // Synthetic data with the four rates in the screenshot. The input count
  // increases by 38. Some commits are superseded or have the same timestamp.
  for (int i = 0; i < 57; ++i) {
    const auto stamp = sec + i * sec / 57;
    const long input = 100 + 38*i/57;
    if (i % 5 == 0) present(stamp, input, i+101, i < 5);
    present(stamp, input, i+1, i >= 5);
    if (i % 7 == 0) present(stamp-1, 0, 900+i, false);
  }
  assert(s.total() < 0 && s.input() < 0);
  present(2*sec, 138, 58, false);
  assert(s.input() == 38 && s.real() == 5 && s.generated() == 52 && s.total() == 57);
  std::puts("38 inputs; 5 originals + 52 interpolated = 57 distinct presentations");
  // On the very next window, a different input sample. Input can advance
  // without changing the picture. Repaints do not count as new originals.
  for (int i = 1; i <= 165; ++i)
    present(2*sec + i*sec/165, 138 + i*24/165, 58, false);
  assert(s.real() == 1 && s.generated() == 0 && s.total() == 165 && s.input() == 24);
  std::puts("24 inputs, 165 repeated commits, 1 distinct picture");
  for (int i=1; i<=165; ++i) present(3*sec + i*sec/165, 162, 58, false);
  assert(s.input()==0 && s.real()==0 && s.generated()==0);
  std::puts("paused, same image, all counters at zero");
  present(4*sec+sec/2, 1, 59, false);
  present(5*sec, 17, 60, false);
  assert(s.input() < 0);
  present(6*sec, 77, 61, false);
  assert(s.input()==60);
  s.heard_ -= std::chrono::seconds(3);
  assert(s.total()<0 && s.input()<0);
  present(9*sec, 155, 100, true);
  assert(s.total()<0 && s.input()<0);
  s.reset();
  for (int i=0; i<=60; ++i) present(10*sec+i*sec/60,-1,900+i,false);
  assert(s.input()<0 && s.real()==60 && s.generated()==0);
  std::puts("counter restart, stale feedback, long gap and generation off");
  s.reset();
  ScreenFeedback::Picture frame{};
  frame.order = 1;
  s.presented(sec,frame,51);
  assert(s.variableHz(165)==165);
  ++frame.order;
  s.presented(sec+8000000,frame,52);
  assert(s.variableHz(165)>124.99 && s.variableHz(165)<125.01);
  assert(s.variableHz(120)==120);
  s.presented(sec+8000000,frame,52);
  s.presented(sec,frame,51);
  assert(s.variableHz(165)>124.99 && s.variableHz(165)<125.01);
  ++frame.order;
  s.presented(sec+24000000,frame,54);
  assert(s.variableHz(165)==165); // one missed vsync is not 62.5 Hz
  s.presented(sec+36000000,frame,55);
  assert(s.variableHz(165)>83 && s.variableHz(165)<84);
  s.heard_ -= std::chrono::milliseconds(55);
  assert(s.variableHz(165)==165);
  s.presented(sec+44000000,frame,0);
  assert(s.variableHz(165)==165);
  s.reset();
  assert(s.variableHz(240)==240);
  std::puts("VRR consecutive refreshes, missed refresh, duplicate, absent IDs, out of order, idle and reset");
}
