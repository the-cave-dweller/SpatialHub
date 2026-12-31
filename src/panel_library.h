#pragma once

#include "preferencias.h"
#include "panel_cache.h"
#include "stores.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <future>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

// Independent jobs for local artwork and bounded Steam folder checks.
// Work owns its input. UI state, row indexes and the library itself stay on the panel thread.
class PanelLibrary {
  using Games = std::vector<prefs::Juego>;
  std::atomic<bool> stopping_{false};
  std::atomic<bool> superseded_{false};
  std::future<Games> catalog_, artwork_;
  std::future<void> checks_;

  template<class T> static bool ready(std::future<T> &job) {
    return job.valid() && job.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
  }

 public:
  // Futures join before their cancellation flags are destroyed, including on early returns.
  ~PanelLibrary() { cancel(); }
  void cancel() { stopping_ = true; }

  template<class Scan> void discover(Scan scan) {
    catalog_ = std::async(std::launch::async, [this, scan] { return scan(stopping_); });
  }

  bool takeCatalog(Games &games) {
    if (!ready(catalog_)) return false;
    games = catalog_.get();
    return true;
  }

  template<class Check> bool prepare(const Games &games, Check check, size_t readers = 1) {
    std::vector<std::string> ids;
    for (const auto &g : games)
      if (g.store == stores::kSteam && g.installed) ids.push_back(g.id);
    if (ids.empty()) return false;
    // Parallelize only independent, thread-safe file checks. Never wait for a
    // slow drive on the panel thread, or spawn a reader per game.
    readers = std::clamp<size_t>(readers, 1, std::min<size_t>(3, (ids.size() + 7) / 8));
    checks_ = std::async(std::launch::async, [this, ids = std::move(ids), check, readers] {
      std::atomic<size_t> next{0};
      auto read = [&] {
        while (!stopping_) {
          const size_t i = next.fetch_add(1);
          if (i >= ids.size()) break;
          check(ids[i]);
        }
      };
      std::vector<std::future<void>> helpers;
      for (size_t i = 1; i < readers; ++i) {
        try { helpers.push_back(std::async(std::launch::async, read)); }
        catch (const std::system_error &) { break; }  // Remaining readers drain the queue.
      }
      read();
      for (auto &job : helpers) job.get();
    });
    return true;
  }

  bool checking() const { return checks_.valid(); }

  bool takeChecks() {
    if (!ready(checks_)) return false;
    checks_.get();
    return true;
  }

  template<class Load> void requestArt(const Games &games, Load load) {
    // Coalesce refreshes instead of joining an outstanding read on the event thread.
    if (artwork_.valid()) {
      superseded_ = true;
      return;
    }
    if (games.empty()) return;
    superseded_ = false;
    artwork_ = std::async(std::launch::async, [this, batch = games, load]() mutable {
      panelcache::BatchScope cache;
      for (auto &game : batch) {
        if (stopping_ || superseded_) break;
        if (!game.cara) load(game);
      }
      return std::move(batch);
    });
  }

  template<class Load> bool takeArt(Games &games, Load load) {
    if (!ready(artwork_)) return false;
    auto batch = artwork_.get();
    if (stopping_) return false;
    if (superseded_) {
      requestArt(games, load);
      return false;
    }
    games = std::move(batch);
    return true;
  }
};
