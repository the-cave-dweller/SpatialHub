/* prueba_scenes_update.cpp — (2.6.29) the downloaded scenes after a new version of the program (screensavers::refreshNow): those downloaded,
   and only those, are brought again from GitHub's list for this interface; those of an older interface (screensavers/1) are not used until
   then, and offline the old ones stay and it says to try again. GitHub here is a folder (file://), and HOME a temporary one.
   Rodolfo: «que las escenas descargadas se actualicen solas al instalar una versión nueva».
   B=build folder (for the embedded drawings' headers):
   g++ -std=c++17 -O1 -Isrc -Isrc/linux -I$B/shadersp -DODYSSEYVK_VERSION='"2.6.29"' tools/prueba_scenes_update.cpp src/linux/screensavers.cpp \
       src/util.cpp -o /tmp/scenes_update && /tmp/scenes_update "$SCENES"
   (2.8.2) SCENES = the plugins repository's backgrounds/scenes (tools/scenes_dir.py)   */
#include "screensavers.h"
#include "sha256.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unistd.h>

namespace fs = std::filesystem;
static int failures = 0;
#define CHECK(c, what)                                      \
  do {                                                      \
    const bool ok_ = (c);                                   \
    if (!ok_) ++failures;                                   \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what); \
  } while (0)

static std::string readAll(const std::string &p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}
static void copy(const std::string &from, const std::string &to) {
  fs::create_directories(fs::path(to).parent_path());
  fs::copy_file(from, to, fs::copy_options::overwrite_existing);
}

int main(int argc, char **argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: %s REPO/screensavers\n", argv[0]);
    return 2;
  }
  const std::string repo = fs::absolute(argv[1]).string();
  const char *tmp = std::getenv("TMPDIR");
  std::string tmpl = std::string(tmp && *tmp ? tmp : "/tmp") + "/scenes-update-XXXXXX";
  if (!::mkdtemp(tmpl.data())) return 2;
  const std::string home = tmpl;
  ::setenv("HOME", home.c_str(), 1), ::unsetenv("XDG_DATA_HOME"), ::unsetenv("XDG_CONFIG_HOME"), ::unsetenv("XDG_STATE_HOME");
  const std::string one = home + "/.local/share/odysseyvk/screensavers/1", two = home + "/.local/share/odysseyvk/screensavers/2";

  CHECK(screensavers::interfaceOf(readAll(repo + "/2/index")) == screensavers::kAbi && screensavers::kAbi == 2 &&
            screensavers::interfaceOf(readAll(repo + "/1/index")) == 0,
        "the list of screensavers/2 says interface 2, and the one left for 2.6.27 says none");

  /* as on Rodolfo's computer: skeletons and pipes downloaded by 2.6.27 into 1, and cats into 2 by a 2.6.28 whose cats are older */
  copy(repo + "/1/skeletons.spv", one + "/skeletons.spv");
  copy(repo + "/1/pipes.spv", one + "/pipes.spv");
  copy(repo + "/2/gnomes.spv", two + "/cats.spv");
  std::ofstream(two + "/program_version") << "2.6.28\n";
  std::vector<uint32_t> words;
  CHECK(screensavers::stale("skeletons") && !screensavers::here("skeletons") && !screensavers::drawing("skeletons", words, nullptr),
        "a skeletons.spv of interface 1 is not used with this program, and the panel says it needs updating");
  CHECK(screensavers::here("cats") && !screensavers::stale("cats") && !screensavers::stale("gnomes"), "cats, here; gnomes, never downloaded");

  ::setenv("ODYSSEYVK_SCREENSAVERS_RAW", ("file://" + home + "/offline/").c_str(), 1);
  CHECK(!screensavers::refreshNow() && fs::exists(one + "/skeletons.spv") && readAll(two + "/program_version") == "2.6.28\n",
        "offline: it says to try again, and the old ones and the version they were brought for stay");

  ::setenv("ODYSSEYVK_SCREENSAVERS_RAW", ("file://" + repo + "/1/").c_str(), 1);
  CHECK(!screensavers::refreshNow() && screensavers::stale("skeletons"), "a list of another interface is not taken");

  ::setenv("ODYSSEYVK_SCREENSAVERS_RAW", ("file://" + repo + "/2/").c_str(), 1);
  const bool done = screensavers::refreshNow();
  const auto same = [&](const std::string &name) { return fs::exists(two + "/" + name) && readAll(two + "/" + name) == readAll(repo + "/2/" + name); };
  CHECK(done && same("skeletons.spv") && same("pipes.spv") && same("cats.spv") && screensavers::here("skeletons") && !screensavers::stale("skeletons") &&
            screensavers::drawing("skeletons", words, nullptr),
        "online: skeletons and pipes brought for interface 2, and the older cats replaced");
  CHECK(!fs::exists(two + "/gnomes.spv") && !fs::exists(two + "/toast.spv"), "those never downloaded are not brought");
  CHECK(!fs::exists(one), "the copies for interface 1 are gone");
  CHECK(readAll(two + "/program_version") == "2.6.29\n", "the version that brought them is kept beside them");

  ::setenv("ODYSSEYVK_SCREENSAVERS_RAW", ("file://" + home + "/offline/").c_str(), 1);
  CHECK(screensavers::refreshNow(), "the same version again: nothing to do, without looking at GitHub");

  copy(repo + "/1/rodents.spv", one + "/rodents.spv");
  CHECK(screensavers::stale("rodents") && screensavers::remove("rodents") && !fs::exists(one + "/rodents.spv"),
        "taking one away takes its old copy too, so that the update does not bring it back");

  fs::remove_all(home);
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
