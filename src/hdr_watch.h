/* hdr_watch.h — (2.7.5) the screen's HDR, followed while a viewer is open (Rodolfo: «asegúrate de que apagar y encender HDR altere
   también los visores de aquí en adelante»). With `hdr_sin_mezcla = si` the viewer draws its window in HDR10 and converts each eye's
   colour itself (vkweave.cpp, toPanel); that was decided once, on opening. Turning HDR on or off in the display settings left the
   window as it was: HDR10 with its conversion on an SDR screen, or the other way round. A thread of its own reads the output's HDR
   with kscreen-doctor (as the session does on entering; each read takes tenths of a second, never on the drawing thread) every few
   seconds, and the viewer remakes its swapchain when it changed. */
#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "panel.h"

class HdrWatch {
 public:
  ~HdrWatch() { stop(); }
  /* the output to follow and what it was on opening (1 on, 0 off) */
  void start(const std::string &output, int initial) {
    if (output.empty() || thread_.joinable()) return;
    output_ = output, last_ = initial;
    thread_ = std::thread([this] { loop(); });
  }
  void stop() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      stop_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
  }
  /* 1 or 0 when the screen's HDR changed since the last call; -1 when it did not */
  int changed() { return changed_.exchange(-1); }

 private:
  void loop() {
    std::unique_lock<std::mutex> lock(mutex_);
    while (!wake_.wait_for(lock, std::chrono::seconds(3), [this] { return stop_; })) {
      lock.unlock();
      std::vector<PanelState> all;
      int now = -1;
      if (Panel::allOutputs(all, nullptr))
        for (const PanelState &s : all)
          if (s.name == output_ && s.hdrReported) now = s.hdr ? 1 : 0;
      if (now >= 0 && now != last_) last_ = now, changed_.store(now);
      lock.lock();
    }
  }
  std::string output_;
  int last_ = -1;
  std::atomic<int> changed_{-1};
  std::thread thread_;
  std::mutex mutex_;
  std::condition_variable wake_;
  bool stop_ = false;
};
