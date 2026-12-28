#include "library_schedule.h"
#include <cstdio>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>

int main() {
  using namespace storesync;
  const long long now = 200000;
  assert(due(now,0,0));
  assert(!due(now,now-21599,0));
  assert(due(now,now-21600,0));
  assert(!due(now,0,now-1799));
  assert(due(now,now-21601,now-1800));
  assert(due(now,now-2000,now-1800)); // Manual failure after a recent success.
  assert(!due(now,now-300,now-1800));
  assert(due(now,now+100,now+100));
  Schedule clock;
  assert(!clock.checkAccounts(100) && !clock.checkAccounts(129.99));
  assert(clock.checkAccounts(130) && !clock.checkAccounts(131));
  assert(!clock.checkAccounts(429) && clock.checkAccounts(430));
  assert(!clock.localDue(100) && !clock.localDue(21699));
  assert(clock.localDue(21700));
  clock.scanned(21701);
  assert(!clock.localDue(21702));
  clock.scanned(27000);
  assert(!clock.localDue(48599) && clock.localDue(48600));
  std::puts("Library schedule boundaries passed");
}
