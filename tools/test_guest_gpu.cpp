// CPU-only checks for moving the display cable and for the viewer's load controller.
#include "guest_gpu.h"
#include <cassert>
#include <iostream>
#include <unistd.h>

int main(int argc, char **argv) {
  namespace fs = std::filesystem;
  using namespace guestgpu;
  if (argc > 1) {
    for (int i = 1; i < argc; ++i) std::cout << argv[i] << " " << connectedOutput(argv[i]) << "\n";
    return 0;
  }
  char dir[] = "/tmp/spatialhub-drm-XXXXXX";
  const auto temp = mkdtemp(dir);
  assert(temp);
  const fs::path root(temp);
  const std::string a = "0000:01:00.0", b = "0000:03:00.0";
  auto port = [&](const std::string &card, const std::string &pci, bool on) {
    fs::create_directories(root / card);
    fs::create_directories(root / pci);
    if (!fs::exists(root / card / "device")) fs::create_directory_symlink(root / pci, root / card / "device");
    fs::create_directories(root / (card + "-DP-3"));
    std::ofstream(root / (card + "-DP-3") / "status") << (on ? "connected" : "disconnected");
  };
  port("card0", a, false);
  port("card1", b, true);
  assert(connectedOutput("DP-3", root) == b);
  port("card0", a, true);
  assert(connectedOutput("DP-3", root).empty());
  port("card1", b, false);
  assert(connectedOutput("DP-3", root) == a);
  assert(connectedOutput("DP-1", root).empty());
  fs::remove_all(root);

  offload::Choice manual;
  manual.set(offload::kViewer, offload::kOther).set(offload::kBeam, offload::kOther).set(offload::kAnalysis, offload::kOther);
  const auto guest = onDisplay(manual);
  assert(guest[offload::kViewer] == offload::kOutput && guest[offload::kBeam] == offload::kOutput);
  assert(guest[offload::kAnalysis] == offload::kOther && manual[offload::kViewer] == offload::kOther);
  const std::vector<offload::Card> cards{{a, "A", 4, 8, 16, true, 95}, {b, "B", 4, 8, 16, true, 20}};
  const auto paired = offload::layoutOf(cards, a, a), split = offload::layoutOf(cards, a, b);
  offload::Load load{1280, 720, 144, 25, 4};
  const Memory free{5000, 8000};
  Balance balance;
  auto tick = [&](double at, Feedback feedback = {}) { return balance.sample(at, paired, load, free, true, feedback); };
  assert(tick(0) == Work::Local && tick(0) == Work::Local);
  assert(tick(2) == Work::Analysis && tick(4, {true}) == Work::Analysis);
  assert(tick(6, {true, 48}) == Work::Analysis && tick(8, {true, 96}) == Work::Whole);
  assert(tick(10, {true, 36, 12}) == Work::Analysis);
  assert(tick(12, {true, 40}) == Work::Analysis && tick(14, {true, 80}) == Work::Analysis);
  assert(tick(16, {true, 88, 2}) == Work::Local);
  assert(tick(18) == Work::Local && tick(20) == Work::Local);
  assert(candidate(paired, load, {}, true, Work::Local) == Work::Local);
  assert(candidate(paired, load, {100, 8000}, true, Work::Whole) == Work::Local);
  assert(candidate(split, load, free, true, Work::Local) == Work::Local);
  assert(candidate(paired, load, free, false, Work::Analysis) == Work::Analysis);
  assert(tick(40) == Work::Local && tick(42) == Work::Analysis);
  assert(tick(44) == Work::Analysis && tick(46) == Work::Local);
  assert(tick(60) == Work::Local && tick(62) == Work::Analysis);
  assert(balance.sample(64, split, load, free, true, {}) == Work::Local);
  std::cout << "Guest GPU routing passed\n";
}
