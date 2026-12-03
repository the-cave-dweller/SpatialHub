/* idle.h — (2.0) how long the computer has not been used, as the compositor counts it (ext-idle-notify-v1): what keeps it awake, such as a video playing,
   counts as using it. Without that protocol there are no screen savers by themselves */
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

class IdleWatch {
public:
  IdleWatch();
  ~IdleWatch();
  IdleWatch(const IdleWatch &) = delete;
  IdleWatch &operator=(const IdleWatch &) = delete;

  /* `whoever`: what keeps it awake does not count (to notice that the user came back) */
  bool open(std::string *err, bool whoever = false);
  /* which waits to notice, in milliseconds; the same ones again do nothing */
  void watch(const std::vector<int> &ms);
  /* what came in, waiting up to `wait` ms */
  void step(int wait);
  bool takeResumed(int ms);
  /* has it gone that long without being used? */
  bool idle(int ms) const;

private:
  struct Impl;
  std::unique_ptr<Impl> d;
};
