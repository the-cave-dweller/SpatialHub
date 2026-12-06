/* test_service_children.cpp — src/service_children.h with real processes of its own (/bin/sh): a built-in tick, a process
   started with its environment, stopped when not wanted, started again after a crash with a growing wait, left down after five.
   g++ -std=c++17 -O1 -Isrc tools/test_service_children.cpp -o /tmp/test_service_children && /tmp/test_service_children */
#include "service_children.h"

#include <cstdio>
#include <fstream>
#include <sstream>

static int failures = 0;
#define CHECK(c)                                                                     \
  do {                                                                               \
    if (!(c)) std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c), failures++; \
  } while (0)

static std::string slurp(const std::string &p) {
  std::ifstream f(p);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

int main() {
  char tmpl[] = "/tmp/service-children-XXXXXX";
  const std::string dir = ::mkdtemp(tmpl);
  svcchildren::Registry reg;
  int ticks = 0;
  reg.addBuiltin("backgrounds", [&](double) { ticks++; });
  bool want = true;
  reg.addProcess({"demo", {"/bin/sh", "-c", "echo \"$SPATIALHUB_PLUGIN_ID\" > " + dir + "/env; exec sleep 30"}, {{"SPATIALHUB_PLUGIN_ID", "demo"}},
                  [&] { return want; }});
  reg.addProcess({"crashy", {"/bin/sh", "-c", "exit 3"}, {}, nullptr});
  CHECK(reg.ids().size() == 3 && reg.ids()[0] == "backgrounds");

  double now = 0.0;
  reg.tick(now);
  CHECK(ticks == 1);
  ::usleep(300000);
  CHECK(slurp(dir + "/env") == "demo\n");
  CHECK(reg.status()[0].pid > 0);
  /* not wanted any more: stopped */
  want = false;
  reg.tick(now += 0.1);
  CHECK(reg.status()[0].pid < 0);
  want = true;
  reg.tick(now += 0.1);
  CHECK(reg.status()[0].pid > 0);

  /* the crashing one: started again after 1, 2, 4, 8 s of serve's time, then left down after the fifth crash */
  int starts = 1;   /* the first one, at the first tick */
  pid_t last = reg.status()[1].pid;
  for (int i = 0; i < 400; i++) {
    reg.tick(now += 0.25);
    const pid_t p = reg.status()[1].pid;
    if (p > 0 && p != last) starts++, last = p;
    ::usleep(5000);
  }
  CHECK(starts == 5);
  CHECK(reg.status()[1].gaveUp && reg.status()[1].crashes == 5);

  reg.stopAll();
  CHECK(reg.status()[0].pid < 0);
  std::system(("rm -rf " + dir).c_str());
  std::printf(failures ? "test_service_children: %d failures\n" : "test_service_children: all passed\n", failures);
  return failures ? 1 : 0;
}
