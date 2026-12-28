#include "capture_cadence.h"
#include <cassert>

int main() {
  using namespace capture_cadence;
  using namespace std::chrono;
  assert(keepVideoWindow(true,false,164.975,70.9));
  assert(keepVideoWindow(true,false,164.975,59.94));
  assert(keepVideoWindow(true,false,50,49.9));
  assert(!keepVideoWindow(true,false,164.975,25));
  assert(!keepVideoWindow(true,false,164.975,0));
  assert(!keepVideoWindow(true,false,0,70.9));
  assert(!keepVideoWindow(false,false,164.975,70.9));
  assert(!keepVideoWindow(true,true,164.975,70.9));
  assert(keepVideoWindow(true,false,164.975,53.1,39.8));
  assert(keepVideoWindow(true,false,119.88,29.97,23.976));
  assert(keepVideoWindow(true,false,240,54,40));
  assert(!keepVideoWindow(true,false,360,54,40));
  assert(!keepVideoWindow(true,false,165,53,10));
  assert(!keepVideoWindow(true,false,165,10,48));
  assert(!keepVideoWindow(true,true,165,53,40));
  assert(!keepVideoWindow(false,false,165,53,40));
  Tracker tracker;
  auto sample = [](int arrivalMs, int ptsMs, uint64_t seq, bool header = true) {
    return Sample{Clock::time_point{} + milliseconds(arrivalMs), int64_t(ptsMs) * 1000000, seq, header};
  };
  assert(!tracker.observe(sample(0, 0, 50), false));
  assert(tracker.observe(sample(5100, 20, 51), false));
  assert(tracker.longest.arrivalMs() == 5100 && tracker.longest.sourceMs() == 20);
  tracker.reported();
  assert(!tracker.observe(sample(5500, 420, 52), false));
  assert(tracker.longest.first.sequence == 51 && tracker.longest.sourceMs() == 400);
  assert(!tracker.observe(sample(5600, 0, 0), true));
  assert(!tracker.observe(sample(5620, -1, 0, false), false));
  assert(tracker.longest.arrivalMs() == 20 && tracker.longest.sourceMs() < 0);
}
