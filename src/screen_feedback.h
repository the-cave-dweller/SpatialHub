// Count confirmed viewer presentations, and classify distinct Weft pictures when their identity is known.
#pragma once

#include "frame_trace.h"
#include "bfi_auto.h"
#include <chrono>
#include <cstdint>
#include <cstring>
#include <map>
#include <time.h>
#include "presentation-time-client-protocol.h"

class ScreenFeedback {
 public:
  void open(wl_display *display, wl_surface *surface) {
    if (!display || !surface) return;
    surface_ = surface;
    wl_registry *registry = wl_display_get_registry(display);
    if (!registry) return;
    static constexpr wl_registry_listener registryListener{
      [](void *data, wl_registry *reg, uint32_t name, const char *iface, uint32_t) {
        if (std::strcmp(iface, wp_presentation_interface.name) != 0) return;
        auto &self = *static_cast<ScreenFeedback *>(data);
        self.manager_ = static_cast<wp_presentation *>(wl_registry_bind(reg, name, &wp_presentation_interface, 1));
        static constexpr wp_presentation_listener listener{
          [](void *owner, wp_presentation *, uint32_t clockId) {
            static_cast<ScreenFeedback *>(owner)->monotonic_ = clockId == CLOCK_MONOTONIC;
          }
        };
        if (self.manager_) wp_presentation_add_listener(self.manager_, &listener, &self);
      },
      [](void *, wl_registry *, uint32_t) {}
    };
    wl_registry_add_listener(registry, &registryListener, this);
    wl_display_roundtrip(display);
    wl_registry_destroy(registry);
  }

  bool available() const { return manager_ != nullptr; }

  struct wp_presentation_feedback *request(const frame_trace::Presented &frame, long fallback, bool fallbackGenerated, long inputCount = -1) {
    if (!manager_ || pending_.size() >= 64) return nullptr;
    auto *feedback = wp_presentation_feedback(manager_, surface_);
    if (!feedback) return nullptr;
    const auto &src = frame.usesGenerated ? frame.generated.current : frame.capture;
    const bool identified = frame.usesGenerated ? frame.generated.batch != 0 : src.sequence != 0;
    pending_[feedback] = {++requestOrder_, identified ? src.sequence : uint64_t(fallback), src.received,
                          identified ? frame.generated.batch : 0, identified ? frame.generated.position : 0,
                          identified ? frame.usesGenerated : fallbackGenerated, identified, inputCount};
    static constexpr wp_presentation_feedback_listener listener{
      [](void *, struct wp_presentation_feedback *, wl_output *) {},
      [](void *data, struct wp_presentation_feedback *id, uint32_t hi, uint32_t lo, uint32_t ns,
         uint32_t, uint32_t seqHi, uint32_t seqLo, uint32_t) {
        auto &self = *static_cast<ScreenFeedback *>(data);
        const uint64_t stamp = ((uint64_t(hi) << 32) | lo) * 1000000000ULL + ns;
        self.presented(stamp, self.pending_.at(id), (uint64_t(seqHi) << 32) | seqLo);
        self.cancel(id);
      },
      [](void *data, struct wp_presentation_feedback *id) { static_cast<ScreenFeedback *>(data)->cancel(id); }
    };
    wp_presentation_feedback_add_listener(feedback, &listener, this);
    return feedback;
  }

  void cancel(struct wp_presentation_feedback *id) {
    if (id && pending_.erase(id)) wp_presentation_feedback_destroy(id);
  }

  void reset() {
    while (!pending_.empty()) cancel(pending_.begin()->first);
    stamp_ = start_ = sequence_ = 0;
    vrrPeriod_ = 0;
    inputBase_ = -1;
    inputRate_ = -1.0f;
    run_ = {};
    lastPicture_ = {};
    total_ = real_ = made_ = 0;
    totalRate_ = -1.0f;
    realRate_ = madeRate_ = 0.0f;
    resetLatency();
  }

  void close() {
    reset();
    if (manager_) wp_presentation_destroy(manager_);
    manager_ = nullptr;
    monotonic_ = false;
  }

  double cleanSeconds(double panel) {
    if (Clock::now() - heard_ > std::chrono::milliseconds(50)) {
      run_ = {};
      return 0.0;
    }
    return run_.seconds(panel);
  }
  // Only consecutive compositor refresh IDs give a VRR interval. A
  // repeated commit, a dropped presentation or a stalled player cannot
  // lower the panel target. This hint is local to video slot selection.
  double variableHz(double nominal) const {
    if (vrrPeriod_ <= 0 || Clock::now()-heard_ > std::chrono::milliseconds(50)) return nominal;
    const double active = 1.0 / vrrPeriod_;
    return active < 30 || active >= nominal * 0.995 ? nominal : active;
  }
  float input() const { return recent() ? inputRate_ : -1.0f; }
  float total() const { return recent() ? totalRate_ : -1.0f; }
  float real() const { return recent() ? realRate_ : 0.0f; }
  float latencyMs() const { return recent() ? latencyMs_ : -1.0f; }
  float generated() const { return recent() ? madeRate_ : 0.0f; }

 private:
  struct Picture {
    uint64_t order = 0, sequence = 0;
    frame_trace::Time received{};
    uint64_t batch = 0;
    unsigned position = 0;
    bool generated = false, identified = false;
    // Running input count when this commit was submitted. New input may
    // arrive while the very same picture is repeated, so omit it from identity.
    long inputCount = -1;
    bool sameImage(const Picture &p) const {
      return p.order && sequence == p.sequence && received == p.received && batch == p.batch && position == p.position &&
             generated == p.generated && identified == p.identified;
    }
  };
  using Clock = std::chrono::steady_clock;
  bool recent() const { return Clock::now() - heard_ < std::chrono::seconds(2); }

  void resetLatency() {
    latencyTotalMs_ = 0;
    latencySamples_ = 0;
    latencyMs_ = -1.0f;
  }

  void presented(uint64_t stamp, Picture next, uint64_t sequence = 0) {
    if (stamp < stamp_) { run_ = {}; return; }
    run_.observe(stamp, next.order);
    // Several requests can land on the same surface commit in Mailbox. Only
    // the newest candidate at that refresh can contribute a picture.
    if (stamp == stamp_) {
      if (next.order >= latest_.order) latest_ = next;
      return;
    }
    const double dt = double(stamp - stamp_) * 1e-9;
    if (sequence_ && sequence && sequence == sequence_+1 && dt >= 0.001 && dt <= 1.0/30.0) {
      vrrPeriod_ = vrrPeriod_ > 0 ? 0.75*vrrPeriod_ + 0.25*dt : dt;
    } else vrrPeriod_ = 0;
    sequence_ = sequence;
    if (stamp_ && stamp - stamp_ < 2000000000ULL) {
      if (next.inputCount < 0 || next.inputCount < latest_.inputCount) inputBase_ = -1;
      ++total_;
      if (!latest_.sameImage(lastPicture_)) {
        if (latest_.generated) ++made_;
        else ++real_;
        // The previous refresh is now final. Generated pictures use their newest source.
        const auto sourceNs = std::chrono::duration_cast<std::chrono::nanoseconds>(latest_.received.time_since_epoch()).count();
        if (monotonic_ && latest_.identified && sourceNs > 0 && uint64_t(sourceNs) <= stamp_) {
          latencyTotalMs_ += double(stamp_ - uint64_t(sourceNs)) / 1e6;
          ++latencySamples_;
        }
        lastPicture_ = latest_;
      }
      const double seconds = double(stamp - start_) * 1e-9;
      if (seconds >= 1.0) {
        // Use the same two presentation boundaries as the output counters.
        // Keep inputs skipped by the compositor, but never add them to output.
        inputRate_ = inputBase_ >= 0 ? float((next.inputCount - inputBase_) / seconds) : -1.0f;
        inputBase_ = next.inputCount;
        totalRate_ = float(total_ / seconds);
        realRate_ = float(real_ / seconds);
        madeRate_ = float(made_ / seconds);
        latencyMs_ = latencySamples_ ? float(latencyTotalMs_ / latencySamples_) : -1.0f;
        latencyTotalMs_ = 0;
        latencySamples_ = 0;
        start_ = stamp;
        total_ = real_ = made_ = 0;
      }
    } else {
      start_ = stamp;
      inputBase_ = next.inputCount;
      inputRate_ = -1.0f;
      total_ = real_ = made_ = 0;
      totalRate_ = -1.0f;
      realRate_ = madeRate_ = 0.0f;
      lastPicture_ = {};
      resetLatency();
    }
    stamp_ = stamp;
    latest_ = next;
    heard_ = Clock::now();
  }

  wl_surface *surface_ = nullptr;
  wp_presentation *manager_ = nullptr;
  std::map<struct wp_presentation_feedback *, Picture> pending_;
  Picture latest_{}, lastPicture_{};
  haz::BfiRun run_;
  uint64_t requestOrder_ = 0;
  uint64_t stamp_ = 0, start_ = 0, sequence_ = 0;
  double vrrPeriod_ = 0;
  long inputBase_ = -1;
  float inputRate_ = -1.0f;
  unsigned total_ = 0, real_ = 0, made_ = 0;
  float totalRate_ = -1.0f;
  float realRate_ = 0.0f, madeRate_ = 0.0f;
  bool monotonic_ = false;
  double latencyTotalMs_ = 0.0;
  unsigned latencySamples_ = 0;
  float latencyMs_ = -1.0f;
  Clock::time_point heard_{};
};
