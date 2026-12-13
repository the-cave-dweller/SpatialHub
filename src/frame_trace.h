#pragma once

#include <chrono>
#include <cstdint>

namespace frame_trace {

using Clock = std::chrono::steady_clock;
using Time = Clock::time_point;

enum Event { Startup, Source, Focus, Mode, Desktop, EventCount };

struct Capture {
  uint64_t sequence = 0;
  Time received{};
  bool neuralEdited = false;  // True only when the viewer actually replaces this original's image.
};

struct Boundary {
  Time start{};
  uint64_t sequence = 0;

  bool includes(Capture frame) const { return frame.sequence > sequence && frame.received >= start; }
};

struct Publication {
  Capture frame;
  Time published{};
};

struct Generated {
  uint64_t batch = 0;
  unsigned position = 0;
  Capture previous, current;
};

struct Presented {
  Capture capture;
  Generated generated;
  bool usesGenerated = false;
  Time at{};  // Set only after VK_SUCCESS.
};

struct OriginalPresents {
  Capture last;
  uint64_t edited = 0, raw = 0;
  void observe(const Presented &p) {
    if (p.at == Time{} || p.usesGenerated || !p.capture.sequence) return;
    if (last.sequence == p.capture.sequence && last.received == p.capture.received) return;
    if (p.capture.neuralEdited) ++edited;
    else ++raw;
    last = p.capture;
  }
};

struct History {
  uint64_t capture = 0, batch = 0;
  uint64_t positions = 0;

  bool repeated(const Presented &frame) {
    if (frame.at == Time{}) return false;
    if (!frame.usesGenerated) {
      if (!frame.capture.sequence) return false;
      if (frame.capture.sequence <= capture) return true;
      capture = frame.capture.sequence;
      return false;
    }
    const auto &generated = frame.generated;
    if (!generated.batch || generated.position >= 64) return false;
    if (generated.batch < batch) return true;
    if (generated.batch > batch) batch = generated.batch, positions = 0;
    const uint64_t bit = uint64_t{1} << generated.position;
    const bool seen = positions & bit;
    positions |= bit;
    return seen;
  }
};

struct Transition {
  Boundary boundary;
  Time accepted{}, presented{}, firstGenerated{};
  uint64_t acceptedSequence = 0, presentedSequence = 0;
  unsigned fresh = 0, repeated = 0, old = 0, generated = 0, otherGenerated = 0, unknown = 0;

  void accept(Capture frame, Time at) {
    if (accepted == Time{} && boundary.includes(frame)) accepted = at, acceptedSequence = frame.sequence;
  }

  void present(const Presented &frame, bool seen) {
    if (frame.at == Time{}) return;
    if (frame.usesGenerated) {
      if (!frame.generated.batch || !boundary.includes(frame.generated.previous) || !boundary.includes(frame.generated.current)) {
        ++otherGenerated;
      } else if (seen) {
        ++repeated;
      } else {
        ++generated;
        if (firstGenerated == Time{}) firstGenerated = frame.at;
      }
    } else if (!frame.capture.sequence) ++unknown;
    else if (!boundary.includes(frame.capture)) ++old;
    else if (seen) ++repeated;
    else {
      ++fresh;
      if (presented == Time{}) presented = frame.at, presentedSequence = frame.capture.sequence;
    }
  }
};

}  // namespace frame_trace
