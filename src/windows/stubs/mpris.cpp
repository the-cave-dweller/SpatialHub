/* Windows stub for M0 of docs/PORT-WINDOWS.md: the seam links and says "not available" until the real implementation lands. */
#include "mpris.h"

Mpris::~Mpris() = default;
bool Mpris::open(std::string *err, uint64_t callTimeoutUs) { return connect(err, callTimeoutUs); }
bool Mpris::connect(std::string *err, uint64_t) {
  if (err) *err = "media control is not implemented on Windows yet";
  return false;
}
bool Mpris::refresh(std::string *err, uint32_t) { return connect(err, 0); }
bool Mpris::status(std::string *, std::string *err) { return connect(err, 0); }
bool Mpris::titulo(std::string *) { return false; }
bool Mpris::playPause(std::string *err) { return connect(err, 0); }
bool Mpris::seekVideo(uint32_t, std::string_view, int64_t) { return false; }
bool Mpris::resumeIfNeeded(std::string *err) { return connect(err, 0); }
