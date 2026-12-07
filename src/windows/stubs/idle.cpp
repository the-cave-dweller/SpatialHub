/* Windows stub for M0 of docs/PORT-WINDOWS.md: the seam links and says "not available" until the real implementation lands. */
#include "idle.h"

struct IdleWatch::Impl {};
IdleWatch::IdleWatch() : d(new Impl) {}
IdleWatch::~IdleWatch() = default;
bool IdleWatch::open(std::string *err, bool) {
  if (err) *err = "idle detection is not implemented on Windows yet";
  return false;
}
void IdleWatch::watch(const std::vector<int> &) {}
void IdleWatch::step(int) {}
bool IdleWatch::takeResumed(int) { return false; }
bool IdleWatch::idle(int) const { return false; }
