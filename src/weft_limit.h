#pragma once
#include <algorithm>
#include <charconv>
#include <cmath>
#include <string>

namespace weftlimit {
// Zero follows the current display. A saved lower target survives changes of
// output or refresh rate. Never round a fractional refresh up for scheduling.
constexpr int lower = 30;
constexpr int minus = 6, plus = 7;
inline int maximum(double hz) {
  return std::isfinite(hz) && hz >= 1 ? int(std::lround(std::min(10000., hz))) : 0;
}
inline int display(int saved, double hz) {
  const int top = maximum(hz);
  return saved >= lower ? std::min(saved, top) : top;
}
inline double custom(int saved, double hz) {
  return saved >= lower && saved < maximum(hz) ? double(saved) : 0.;
}
inline int adjust(int saved, double hz, int code) {
  const int top = maximum(hz), value = display(saved, hz);
  if (top <= lower) return saved;
  if (code == minus) return std::max(lower, 5*((value-1)/5));
  if (code == plus && value < top) {
    const int next = 5*(value/5+1);
    return next >= top ? 0 : next;
  }
  return saved;
}
inline bool enabled(int saved, double hz, int code) {
  const int value = display(saved, hz);
  return code == minus ? value > lower : code == plus && value < maximum(hz);
}
// The game file splits on the last '='. This token must not contain one.
inline bool read(const std::string &word, int &value) {
  if (word.rfind("fps-",0) != 0) return false;
  int n = 0;
  const auto end = word.data() + word.size();
  const auto r = std::from_chars(word.data()+4, end, n);
  if (r.ec != std::errc() || r.ptr != end || (n && n < lower) || n > 10000) return false;
  value = n;
  return true;
}
inline std::string token(int value) {
  return value >= lower && value <= 10000 ? " fps-" + std::to_string(value) : std::string();
}
} // namespace weftlimit
