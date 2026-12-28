#pragma once

#include "panel_handoff.h"
#include <cstdio>

// Monitor only the desktop viewer's main loop. Camera and capture workers can
// keep running after a blocked present. A still desktop can also legitimately
// have no new capture for a long time, so image arrival is not a heartbeat.
namespace desktopprogress {

inline constexpr const char *kName = "ODYSSEYVK_DESKTOP_PROGRESS_FD";
enum class Action { None, Stop, Force };

inline bool smokeEnabled() {
  const char *off = std::getenv("SPATIALHUB_SMOKE");
  return !off || off[0] != '0';
}

inline void publish(int fd) {
  if (fd < 3 || ::fcntl(fd,F_SETFD,0) != 0) {
    ::unsetenv(kName);
    return;
  }
  char number[24];
  std::snprintf(number,sizeof number,"%d",fd);
  ::setenv(kName,number,1);
}

struct Reporter {
  double due = -1.0;
  bool active = false;
  void tick(int fd, double now, bool showing) {
    if (fd < 0 || (active == showing && (!showing || now < due))) return;
    const char state = showing ? 'R' : 'P';
    if (::send(fd,&state,1,MSG_DONTWAIT | MSG_NOSIGNAL)==1) {
      active = showing;
      due = now + 0.5;
    }
  }
};

struct Watch {
  double last = -1.0, stopping = -1.0, next = -1.0;
  bool forced = false;

  Action poll(int fd, double now, bool desktop) {
    if (fd < 0) { *this = {}; return Action::None; }
    if (now < next) return Action::None;
    next = now + 0.25;
    char state = 0;
    // Drain first: when the service wakes late, a queued pulse takes
    // precedence over the elapsed time. A lock or exit disarms the watch.
    while (::recv(fd,&state,1,MSG_DONTWAIT)==1) {
      last = state=='R' && desktop ? now : -1.0;
      stopping = -1.0;
    }
    if (!desktop) last=stopping=-1.0;
    if (last<0.0 || forced) return Action::None;
    if (stopping<0.0 && now-last>=5.0) {
      stopping=now;
      return Action::Stop;
    }
    if (stopping>=0.0 && now-stopping>=2.0) {
      forced=true;
      return Action::Force;
    }
    return Action::None;
  }
};

struct Recovery {
  double previous = -1.0;
  bool pending = false;
  double delay(double now) {
    // Stay in 2D for a minute if the replacement stalls again.
    const bool repeat = previous >= 0 && now - previous < 60.0;
    previous = now;
    pending = true;
    return repeat ? 60.0 : 1.0;
  }
};
} // namespace desktopprogress
