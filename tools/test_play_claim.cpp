/* test_play_claim.cpp — src/play_claim.h: the claim `spatialhub play` leaves for the service, read back, ignored when its
   process is gone, removed only by its owner, and the viewer mode it asks for.
   g++ -std=c++17 -O1 -Isrc tools/test_play_claim.cpp -o /tmp/test_play_claim && /tmp/test_play_claim */
#include "play_claim.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

static int failures = 0;
#define CHECK(c)                                                                     \
  do {                                                                               \
    if (!(c)) std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c), failures++; \
  } while (0)

int main() {
  using namespace playclaim;
  // Parsing and the mode the viewer starts with.
  CHECK(parse("pid = 42\nmode = tb\n").pid == 42 && parse("pid = 42\nmode = tb\n").mode == "tb");
  CHECK(parse("pid=7\nmode=flat\n").mode.empty());   // only sbs, tb or nothing
  CHECK(!parse("garbage"));
  CHECK(viewerMode(Claim{1, "sbs"}, "flat") == "sbs");
  CHECK(viewerMode(Claim{1, ""}, "tb") == "tb");
  CHECK(viewerMode(Claim{1, ""}, "conv") == "conv");
  CHECK(viewerMode(Claim{1, ""}, "flat") == "detectar");   // play asked for 3D
  CHECK(viewerMode(Claim{1, ""}, "") == "detectar");

  char dir[] = "/tmp/test_play_claim.XXXXXX";
  CHECK(::mkdtemp(dir) != nullptr);
  const std::string path = std::string(dir) + "/play-claim";

  // A live process: read back.
  CHECK(write(path, Claim{(long)::getpid(), "sbs"}));
  Claim c = read(path);
  CHECK(c.pid == (long)::getpid() && c.mode == "sbs");

  // Another owner does not remove it; the owner does.
  clear(path, (long)::getpid() + 1);
  CHECK(::access(path.c_str(), F_OK) == 0);
  clear(path, (long)::getpid());
  CHECK(::access(path.c_str(), F_OK) != 0);

  // A finished process: ignored.
  const pid_t gone = ::fork();
  if (gone == 0) ::_exit(0);
  ::waitpid(gone, nullptr, 0);
  CHECK(write(path, Claim{(long)gone, ""}));
  CHECK(!read(path));
  CHECK(!read(std::string(dir) + "/missing"));

  ::unlink(path.c_str());
  ::rmdir(dir);
  std::printf("%s\n", failures ? "test_play_claim: FAILED" : "test_play_claim: ok");
  return failures ? 1 : 0;
}
