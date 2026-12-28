#pragma once

#include <cstdint>
#include <string>

namespace neuralviewer {

enum class Feed { Capture, Direct, Forge, Guest, Hook, Wgc };

// Each producer numbers its own frames. The DirectX hook also reports the
// first frame after a resize, device reset or swapchain replacement.
struct Original {
  Feed feed;
  uint64_t sequence;
  long pid = 0;
  uint64_t epoch = 0;
};

class TemporalHistory {
public:
  // Observe accepted originals even when the pass is temporarily bypassed.
  // A pointer redraw may repeat a guest frame. Forward gaps are fine too:
  // the pass measures motion between its own two submissions, not presents.
  void observe(const std::string &window, Original next) {
    if (window != window_ || next.feed != last_.feed || next.pid != last_.pid || next.epoch != last_.epoch ||
        (next.sequence && next.sequence < last_.sequence)) {
      invalidate();
      window_ = window;
    }
    last_ = next;
  }

  void invalidate() { valid_ = false; }

  // An unrelated page may have changed in the same configuration file.
  void configure(int content, const std::string &lines) {
    if (content == content_ && configs_[content] != lines) invalidate();
    configs_[content] = lines;
  }

  // A module that declines a frame, or a failed submit, must not let the
  // next call carry a stale edit. Only a successful submit restores history.
  bool begin(int content, int width, int height, int format, bool comparing) {
    const bool reset = !valid_ || content != content_ || width != width_ || height != height_ || format != format_ || comparing != comparing_;
    valid_ = false;
    content_ = content, width_ = width, height_ = height, format_ = format, comparing_ = comparing;
    return reset;
  }
  void submitted() { valid_ = true; }

private:
  std::string window_, configs_[3];
  Original last_{};
  int content_ = -1, width_ = 0, height_ = 0, format_ = 0;
  bool comparing_ = false, valid_ = false;
};

}  // namespace neuralviewer
