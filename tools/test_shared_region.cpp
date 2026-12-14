/* test_shared_region.cpp — capa/shared_region.h on Linux: a region made by one side and mapped by the other (in another
   process too), exclusive creation, a region made again under its name, names and the clock. The Windows branch of the
   same header is checked by the Windows CI (CTest). tools/test_shared_region.sh builds and runs it. */
#include "../capa/shared_region.h"

#include <cstdio>
#include <cstring>
#include <string>

#ifndef _WIN32
#include <sys/wait.h>
#endif

static int g_failed = 0, g_checks = 0;
#define CHECK(x)                                                                    \
  do {                                                                              \
    g_checks++;                                                                     \
    if (!(x)) g_failed++, std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
  } while (0)

int main() {
#ifdef _WIN32
  const std::string name = "spatialhub-test-region-" + std::to_string((unsigned long)GetCurrentProcessId());
#else
  const std::string name = "/spatialhub-test-region-" + std::to_string((long)getpid());
#endif
  {
    shregion::Region w, r, ro, ex;
    bool made = false;
    CHECK(w.create(name, 10000, false, &made));
    CHECK(made);
    CHECK(w.size() >= 10000);
    CHECK(w.data()[0] == 0 && w.data()[9999] == 0);
    std::memcpy(w.data(), "spatial", 8);
    CHECK(!ex.create(name, 10000, true));   /* taken */
    CHECK(r.open(name, true, 4096));
    CHECK(std::strcmp((const char *)r.data(), "spatial") == 0);
    r.data()[100] = 42;
    CHECK(w.data()[100] == 42);
    CHECK(ro.open(name, false));
    CHECK(ro.data()[100] == 42);
    CHECK(!ro.open(name, false, 1u << 30));   /* smaller than asked */
    CHECK(!ro.mapped());
    bool again = true;
    shregion::Region w2;
    CHECK(w2.create(name, 4096, false, &again));   /* the one there, not new */
    CHECK(!again && w2.data()[100] == 42);
#ifndef _WIN32
    /* another process sees and writes the same memory */
    const pid_t child = fork();
    if (child == 0) {
      shregion::Region c;
      if (!c.open(name, true) || c.data()[100] != 42) _exit(1);
      c.data()[200] = 7;
      _exit(0);
    }
    int st = 0;
    waitpid(child, &st, 0);
    CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0);
    CHECK(w.data()[200] == 7);
    /* made again under its name: the old mapping says so */
    CHECK(!r.replaced());
    shregion::Region::remove(name);
    shregion::Region w3;
    CHECK(w3.create(name, 20000, false, &made));
    CHECK(made && w3.data()[100] == 0);
    CHECK(r.replaced());
    CHECK(!w3.replaced());
#endif
  }
  shregion::Region::remove(name);
  shregion::Region gone;
  CHECK(!gone.open(name, false));

#ifdef _WIN32
  CHECK(shregion::systemName("/odysseyvk-profundidad-1") == "Local\\odysseyvk-profundidad-1");
  CHECK(shregion::systemName("spatialhub-dx-7") == "Local\\spatialhub-dx-7");
#else
  CHECK(shregion::systemName("/odysseyvk-profundidad-1") == "/odysseyvk-profundidad-1");
  CHECK(shregion::systemName("spatialhub-dx-7") == "/spatialhub-dx-7");
  CHECK(shregion::userTag() == std::to_string((long)getuid()));
#endif
  CHECK(shregion::versioned("/spatialhub-dx-7", 3) == "/spatialhub-dx-7.3");

  uint64_t last = shregion::monotonicNs();
  CHECK(last > 0);
  for (int i = 0; i < 1000; i++) {
    const uint64_t now = shregion::monotonicNs();
    CHECK(now >= last);
    last = now;
  }
  std::printf("test_shared_region: %d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
