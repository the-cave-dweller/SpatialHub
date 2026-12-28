#pragma once

// Common cadence for the resident viewer and standalone panel. Use the wall
// clock for persisted file dates and elapsed time for cheap in-process gates.
namespace storesync {
constexpr long long interval = 6 * 60 * 60;
constexpr long long retry = 30 * 60;

inline bool due(long long now, long long success, long long failure) {
  auto recent = [now](long long stamp, long long seconds) {
    return stamp > 0 && stamp <= now && now - stamp < seconds;
  };
  if (failure > 0 && failure >= success && failure <= now) return !recent(failure, retry);
  return !recent(success, interval);
}

struct Schedule {
  double checkAt = -1;
  double scanAt = -1;

  bool checkAccounts(double now) {
    if (checkAt < 0) checkAt = now + 30; // Stay off the startup path.
    if (now < checkAt) return false;
    checkAt = now + 5*60;
    return true;
  }

  // A panel already discovers local games when it opens. Manual rescans
  // and automatic rescans both start a fresh interval.
  void scanned(double now) { scanAt = now + interval; }
  bool localDue(double now) {
    if (scanAt < 0) scanned(now);
    return now >= scanAt;
  }
};
} // namespace storesync
