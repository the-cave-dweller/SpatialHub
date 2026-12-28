// CPU-only check of the present map (capa/present_map.h): lineages, the 96-entry ring, the newest of two lineages with equal
// counts, the age and extent filters, a torn entry, and the depth helpers. Plain memory, no shared memory, no Vulkan.
//   c++ -std=c++17 -O1 -Wall -Wextra tools/test_present_map.cpp -o /tmp/test_present_map && /tmp/test_present_map
#include "../capa/present_map.h"

#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
int checks = 0;
void require(bool ok, const std::string &message) {
  checks++;
  if (!ok) throw std::runtime_error(message);
}

struct Region {
  alignas(64) unsigned char bytes[SH_PRESENT_MAP_BYTES] = {};
  volatile ShPresentMapHead *head() { return (volatile ShPresentMapHead *)bytes; }
  Region() {
    head()->version = SH_PRESENT_MAP_VERSION, head()->pid = 42, head()->entries = SH_PRESENT_MAP_ENTRIES;
    head()->magic = SH_PRESENT_MAP_MAGIC;
  }
  void write(uint64_t present, uint64_t depth, uint64_t ns, uint32_t epoch = 1, uint16_t w = 1920, uint16_t h = 1080) {
    ShPresentEntry e{};
    e.present = present, e.devicePresents = present + 1000, e.depthSeq = depth, e.presentNs = ns, e.epoch = epoch;
    e.width = w, e.height = h;
    shPresentWrite(head(), &e);
  }
};
constexpr uint64_t kSec = 1000000000ull;
}  // namespace

int main() {
  try {
    // lineages
    {
      uint32_t counter = 0;
      ShLineage a = shLineageForNew(nullptr, &counter);
      require(a.epoch == 1 && a.presents == 0 && counter == 1, "a new lineage");
      a.presents = 41;
      const ShLineage b = shLineageForNew(&a, &counter);
      require(b.epoch == 1 && b.presents == 41 && counter == 1, "oldSwapchain inherits the count");
      const ShLineage c = shLineageForNew(nullptr, &counter);
      require(c.epoch == 2 && c.presents == 0, "destroy-first starts a new epoch at 0");
    }

    // 300 writes: only the last 96 can be found
    {
      Region r;
      for (uint64_t p = 1; p <= 300; p++) r.write(p, p * 2, 10 * kSec + p);
      require(r.head()->written == 300, "written counts every entry");
      ShPresentEntry e{};
      const uint64_t now = 10 * kSec + 400;
      for (uint64_t p = 1; p <= 204; p++) require(!shPresentFind(r.head(), p, 1920, 1080, now, kSec, &e), "overwritten " + std::to_string(p));
      for (uint64_t p = 205; p <= 300; p++)
        require(shPresentFind(r.head(), p, 1920, 1080, now, kSec, &e) && e.depthSeq == p * 2 && e.devicePresents == p + 1000,
                "kept " + std::to_string(p));
      require(!shPresentFind(r.head(), 0, 1920, 1080, now, kSec, &e), "present 0 is never an entry");
      require(shPresentNewest(r.head(), 1920, 1080, now, kSec, &e) && e.present == 300, "the newest entry");
    }

    // two lineages with equal counts: the newest wins
    {
      Region r;
      r.write(7, 70, 5 * kSec, 1);
      r.write(7, 99, 5 * kSec + 500, 2);
      ShPresentEntry e{};
      require(shPresentFind(r.head(), 7, 1920, 1080, 6 * kSec, 2 * kSec, &e) && e.epoch == 2 && e.depthSeq == 99, "newest of two lineages");
    }

    // age and extent
    {
      Region r;
      r.write(3, 30, 1 * kSec);
      r.write(3, 33, 2 * kSec, 1, 1280, 720);
      ShPresentEntry e{};
      require(!shPresentFind(r.head(), 3, 1920, 1080, 3 * kSec, kSec, &e), "too old");
      require(shPresentFind(r.head(), 3, 1920, 1080, 3 * kSec, 2 * kSec, &e) && e.depthSeq == 30, "within the age");
      require(shPresentFind(r.head(), 3, 1280, 720, 3 * kSec, kSec, &e) && e.depthSeq == 33, "the other extent");
      require(!shPresentFind(r.head(), 3, 1280, 721, 3 * kSec, 10 * kSec, &e), "a wrong height");
      require(shPresentFind(r.head(), 3, 1920, 1080, 0, kSec, &e), "an entry from the future counts as fresh");
      require(!shPresentNewest(r.head(), 640, 480, 3 * kSec, 10 * kSec, &e), "no entry at that extent");
    }

    // a torn entry (present 0 while being written) is rejected
    {
      Region r;
      r.write(5, 50, kSec);
      volatile ShPresentEntry *slot = shPresentEntries(r.head());
      slot->present = 0;
      ShPresentEntry e{};
      require(!shPresentFind(r.head(), 5, 1920, 1080, kSec, kSec, &e), "a torn entry");
      slot->present = 5;
      require(shPresentFind(r.head(), 5, 1920, 1080, kSec, kSec, &e), "whole again");
      r.head()->magic = 0;
      require(!shPresentFind(r.head(), 5, 1920, 1080, kSec, kSec, &e), "no magic, no map");
    }

    // our count running ahead of Neural Forge's (shPresentAhead)
    {
      const uint64_t frame = 16666667ull;  // 60 FPS
      const uint64_t t0 = 100 * kSec;
      // our lineage counted 5000 presents more than Neural Forge's: the last 60 presents, numbered 5001..5060
      Region ahead;
      for (uint64_t k = 0; k < 60; k++) ahead.write(5001 + k, k + 1, t0 + k * frame);
      const uint64_t last = t0 + 59 * frame, arrived = last + 5 * 1000000ull, now = arrived + 20 * 1000000ull;
      ShPresentEntry e{};
      // Neural Forge's frame names its present 56 (made about 4 presents before our last)
      require(!shPresentFind(ahead.head(), 56, 1920, 1080, now, kSec, &e), "Neural Forge's number is not ours");
      require(shPresentAhead(ahead.head(), 56, 1920, 1080, arrived, now, kSec, &e) && e.present == 5060, "ours runs ahead: told");
      require(!shPresentAhead(ahead.head(), 5056, 1920, 1080, arrived, now, kSec, &e), "the counts agree: the entry is there");
      require(!shPresentAhead(ahead.head(), 5064, 1920, 1080, arrived, now, kSec, &e), "behind is not ahead");
      require(!shPresentAhead(ahead.head(), 56, 1280, 720, arrived, now, kSec, &e), "another extent: nothing to compare");
      // the frame waited (a paused source): its present may be older than the map
      require(!shPresentAhead(ahead.head(), 56, 1920, 1080, arrived, arrived + 300 * 1000000ull, kSec, &e), "a frame that waited says nothing");
      require(!shPresentAhead(ahead.head(), 56, 1920, 1080, 0, now, kSec, &e), "no arrival time, no verdict");
      require(!shPresentAhead(ahead.head(), 56, 1920, 1080, now + 1, now, kSec, &e), "an arrival in the future");
      // the counts agree at 4 FPS but the frame took 800 ms, so its entry is just past the 1 s age: a lead of a few presents is
      // not called ahead
      Region slow;
      for (uint64_t k = 0; k < 5; k++) slow.write(20 + k, k + 1, t0 + k * 250000000ull);
      const uint64_t slowArrived = t0 + 800000000ull, slowNow = slowArrived + 240000000ull;
      require(!shPresentFind(slow.head(), 20, 1920, 1080, slowNow, kSec, &e), "the slow frame's entry is past the age");
      require(!shPresentAhead(slow.head(), 20, 1920, 1080, slowArrived, slowNow, kSec, &e), "four presents of lead: not enough to tell");
      // a ring shorter than the time a frame can take (a very high frame rate): the entry may be overwritten, say nothing
      Region fast;
      const uint64_t fastFrame = 2777778ull;  // 360 FPS: 96 entries are 267 ms
      for (uint64_t k = 0; k < 400; k++) fast.write(1 + k, k + 1, t0 + k * fastFrame);
      const uint64_t fastArrived = t0 + 399 * fastFrame + 1000000ull;
      require(!shPresentAhead(fast.head(), 100, 1920, 1080, fastArrived, fastArrived + 1000000ull, kSec, &e),
              "a ring shorter than the latency bound says nothing");
      require(SH_PRESENT_FRESH_NS + SH_PRESENT_LATENCY_NS < kSec, "the bounds stay inside the viewer's 1 s age");
    }

    // depth helpers
    {
      ShPresentEntry p{}, next{};
      p.depthSeq = 10, next.depthSeq = 11;
      require(shDepthSeqFor(0, &p, &next) == 10 && shDepthSeqFor(0, &p, nullptr) == 10, "origin 0: its own present");
      require(shDepthSeqFor(1, &p, &next) == 11, "origin 1: the next present's copy");
      require(shDepthSeqFor(1, &p, nullptr) == 0, "origin 1 before P+1: none yet");
      require(shDepthSeqFor(0, nullptr, nullptr) == 0, "nothing found");
      require(shSlotHolds(10, 10, 3) && shSlotHolds(8, 10, 3) && !shSlotHolds(7, 10, 3), "three slots");
      require(shSlotHolds(3, 10, 8) && !shSlotHolds(2, 10, 8), "eight slots");
      require(!shSlotHolds(0, 10, 8) && !shSlotHolds(11, 10, 8), "zero and the future");
    }

    char name[64];
    shPresentMapName(1234, name, sizeof name);
    require(std::strcmp(name, "/spatialhub-present-1234") == 0, "the region's name");

    std::printf("PASS present map (%d checks)\n", checks);
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "FAIL: %s\n", e.what());
    return 1;
  }
}
