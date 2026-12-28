// Host-side placement for a selected Guesthouse game. The VM owns its
// rendering device for the entire boot. Only the viewer's Weft work can
// move at a frame boundary. No preference is written back to the monitor.
#pragma once

#include "offload.h"

namespace guestgpu {
// Connector names may repeat across DRM devices. Ignore disconnected
// sockets, and leave placement to the compositor on an ambiguous match.
inline std::string connectedOutput(const std::string &connector,
                                   const std::filesystem::path &root = "/sys/class/drm") {
  namespace fs = std::filesystem;
  if (connector.empty()) return {};
  std::error_code ec;
  std::string result;
  for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
    const std::string name = it->path().filename().string();
    const size_t split = name.find('-');
    if (name.rfind("card", 0) || split == std::string::npos || name.substr(split + 1) != connector) continue;
    std::string status;
    if (!(std::ifstream(it->path() / "status") >> status) || status != "connected") continue;
    const auto device = fs::canonical(root / name.substr(0, split) / "device", ec);
    const auto pci = device.filename().string();
    if (ec || pci.empty() || (!result.empty() && result != pci)) return {};
    result = pci;
  }
  return ec ? std::string{} : result;
}

// Never persist this constraint. The same output may have a different
// viewer/beam preference when it shows a local game.
inline offload::Choice onDisplay(offload::Choice choice) {
  return choice.set(offload::kViewer, offload::kOutput).set(offload::kBeam, offload::kOutput);
}

enum class Work { Local, Analysis, Whole };

struct Feedback {
  bool ready = false;
  long completed = 0, late = 0;
  double firstMs = 0.0;
};

struct Memory {
  long freeMiB = -1;
  long totalMiB = -1;
};

inline const char *name(Work w) {
  return w == Work::Whole ? "full Weft" : w == Work::Analysis ? "motion analysis" : "local";
}

// Use the existing link model, but keep headroom for contention, staging
// buffers and other effects. Both the VM and the compositor can allocate
// memory between samples. A full batch needs more room than a flow field.
inline Work candidate(const offload::Layout &layout, const offload::Load &load, Memory spare,
                      bool canCompose, Work current) {
  using namespace offload;
  const Card &a = layout.output, &b = layout.other;
  if (!layout.second || layout.split || !load.weft || !b.dedicated || !helperReady(layout) ||
      load.w <= 0 || load.h <= 0 || !(load.fps > 0) || !(load.hz > 0) ||
      a.busy < 0 || b.busy < 0 || spare.totalMiB <= 0 || spare.freeMiB < 0)
    return Work::Local;

  // Do not immediately undo a successful move when it lowers render load.
  const bool away = current != Work::Local;
  if (a.busy < (away ? 55 : 75) || b.busy >= (away ? 80 : 60) ||
      (!away && a.busy - b.busy < 20)) return Work::Local;
  const double flow = weftCrossingMs(load.w, load.h, a, b);
  const long reserve = std::max(256L, spare.totalMiB / 16);
  const double pixelsMiB = double(load.w) * load.h / (1024.0 * 1024.0);
  if (!(flow > 0.0 && flow * load.fps < 250.0) ||
      spare.freeMiB < reserve + (away ? 0 : 128)) return Work::Local;
  if (!canCompose || load.mult < 2 || spare.freeMiB < reserve + (current == Work::Whole ? 0.0 : 128.0 + 64.0 * pixelsMiB))
    return Work::Analysis;

  // Start with the small luminance/flow exchange. Only promote it when
  // the full batch also fits the existing per-link and refresh budgets.
  const bool whole = current == Work::Whole;
  return away && a.busy >= (whole ? 70 : 85) && b.busy < (whole ? 75 : 60) && wholeFits(layout, load)
             ? Work::Whole : Work::Analysis;
}

class Balance {
public:
  Work work() const { return active; }

  // Called once per fresh monitor sample. Duplicate frames cannot count as
  // repeated load measurements. Changing devices starts a new trial.
  Work sample(double now, const offload::Layout &layout, const offload::Load &load,
              Memory spare, bool canCompose, Feedback seen) {
    if (output != layout.output.pci || other != layout.other.pci || now < last ||
        now - last > 12.0 || w != load.w || h != load.h) {
      *this = {};
      output = layout.output.pci;
      other = layout.other.pci;
      w = load.w;
      h = load.h;
    } else if (now <= last) return active;
    last = now;
    if (!layout.second || layout.split || !load.weft) return set(Work::Local);

    if (active != Work::Local) {
      // Opening an auxiliary device is asynchronous. Give it a short grace
      // period. Late or dropped batches count only once, not for the session.
      const long done = seen.completed - previous.completed;
      const long missed = seen.late - previous.late;
      previous = seen;
      if (active == Work::Analysis && (!seen.ready || done < 4 || missed < 0)) canCompose = false;
      const bool unreliable = done >= 0 && missed >= 0 && done + missed >= 8 && missed * 8 > done + missed;
      const bool slow = done >= 4 && seen.firstMs > 900.0 / std::max(1.0, load.fps);
      if (seen.ready) unavailable = 0;
      else ++unavailable;
      if (unavailable >= 2 || unreliable || slow) {
        if (active == Work::Whole) wholeAfter = now + 60.0;
        else retryAfter = now + 30.0;
        const Work fallback = candidate(layout, load, spare, false, active);
        return set(active == Work::Whole ? fallback : Work::Local);
      }
    }
    Work next = candidate(layout, load, spare, canCompose && now >= wholeAfter, active);
    if (now < retryAfter) next = Work::Local;
    if (next == active || next == Work::Local || active == Work::Whole)
      return set(next);
    // Require two independent readings before spending more bandwidth.
    if (pending != next) {
      pending = next;
      return active;
    }
    return set(next);
  }

private:
  Work set(Work next) {
    pending = Work::Local;
    if (next != active) {
      previous = {};
      unavailable = 0;
      active = next;
    }
    return active;
  }
  Work active = Work::Local, pending = Work::Local;
  Feedback previous;
  std::string output, other;
  int w = 0, h = 0, unavailable = 0;
  double last = -1.0, retryAfter = 0.0, wholeAfter = 0.0;
};
}  // namespace guestgpu
