#pragma once

#include <algorithm>
#include <array>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>
#include <system_error>
#include <thread>

namespace hud {

inline unsigned rowThreadCount(std::size_t pixels, unsigned pixelsPerThread) {
  static const unsigned limit = std::clamp(std::thread::hardware_concurrency(), 1u, 8u);
  return static_cast<unsigned>(std::clamp(pixels / pixelsPerThread, std::size_t{1}, std::size_t{limit}));
}

// Each rendering thread reuses its workers for painting and pixel conversion.
class RowWorkers {
public:
  ~RowWorkers() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      stopping_ = true;
    }
    for (unsigned index = 0; index < started_; ++index) workers_[index].wake.notify_one();
    for (unsigned index = 0; index < started_; ++index) workers_[index].thread.join();
  }

  using DrawRows = std::function<void(std::size_t, std::size_t)>;

  void run(std::size_t rows, unsigned threads, const DrawRows &draw) {
    const unsigned helpers = std::min(threads - 1, static_cast<unsigned>(workers_.size()));
    while (started_ < helpers) {
      const unsigned index = started_;
      try {
        workers_[index].thread = std::thread([this, index] { work(workers_[index]); });
      } catch (const std::system_error &) {
        break;
      }
      ++started_;
    }

    const unsigned active = std::min(started_, helpers);
    const std::size_t strip = (rows + active) / (active + 1);
    {
      std::lock_guard<std::mutex> lock(mutex_);
      job_ = &draw;
      remaining_ = active;
      for (unsigned index = 0; index < active; ++index) {
        Worker &worker = workers_[index];
        worker.first = std::min(rows, (index + 1) * strip);
        worker.last = std::min(rows, (index + 2) * strip);
        worker.pending = true;
        worker.wake.notify_one();
      }
    }

    draw(0, strip);
    std::unique_lock<std::mutex> lock(mutex_);
    done_.wait(lock, [this] { return remaining_ == 0; });
    job_ = nullptr;
  }

private:
  struct Worker {
    std::condition_variable wake;
    std::thread thread;
    std::size_t first = 0, last = 0;
    bool pending = false;
  };

  void work(Worker &worker) {
    std::unique_lock<std::mutex> lock(mutex_);
    while (true) {
      worker.wake.wait(lock, [this, &worker] { return worker.pending || stopping_; });
      if (stopping_) return;
      const DrawRows &draw = *job_;
      lock.unlock();
      if (worker.first < worker.last) draw(worker.first, worker.last);
      lock.lock();
      worker.pending = false;
      if (--remaining_ == 0) done_.notify_one();
    }
  }

  std::array<Worker, 7> workers_;
  std::mutex mutex_;
  std::condition_variable done_;
  const DrawRows *job_ = nullptr;
  unsigned started_ = 0, remaining_ = 0;
  bool stopping_ = false;
};

inline void paintRows(std::size_t rows, unsigned threads, const RowWorkers::DrawRows &draw) {
  if (threads <= 1 || rows < 2) {
    draw(0, rows);
    return;
  }
  thread_local RowWorkers pool;
  pool.run(rows, threads, draw);
}

} // namespace hud
