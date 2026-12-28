#pragma once

#include <iomanip>
#include <sstream>
#include <string>

namespace videopause {

// The service knows the browser state. A paused browser can keep a healthy
// PipeWire stream open without sending another frame for hours.
struct Report {
  std::string window;
  double sampled = -1;
  void observe(const std::string &id, double now, bool paused) {
    window = paused ? id : std::string();
    sampled = paused ? now : -1;
  }
  std::string mark(const char *visibility, double now, const std::string &target) const {
    std::ostringstream out;
    out << visibility << ' ' << std::fixed << std::setprecision(3) << now;
    if (window == target && !window.empty() && sampled >= 0 && now >= sampled && now - sampled < 2)
      out << " paused " << window;
    return out.str();
  }
};

struct Window {
  bool hidden = false;
  std::string pausedWindow;
  double validUntil = -1;
  bool update(const std::string &line, double now) {
    std::istringstream input(line);
    std::string visibility, status, id;
    double written;
    if (!(input >> visibility >> written) || (visibility != "visible" && visibility != "oculta") ||
        written < 0 || now - written >= 5 || written > now + .01) return false;
    hidden = visibility == "oculta";
    validUntil = written + 5;
    pausedWindow = (input >> status >> id) && status == "paused" ? id : std::string();
    return true;
  }
  bool keepStream(const std::string &target, double now, bool hasFrame, bool video, const std::string &stream) const {
    return video && hasFrame && !hidden && !pausedWindow.empty() && pausedWindow == target && now < validUntil &&
           stream.rfind("streaming", 0) == 0;
  }
};
} // namespace videopause
