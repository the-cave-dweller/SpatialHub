/* prueba_config_dir.cpp — the settings' folder goes from ~/.config/odysseyvk to ~/.config/spatialhub (src/config_dir.h), in folders of its
   own, made and deleted here: never the real one.
   g++ -std=c++17 -O1 -Isrc tools/prueba_config_dir.cpp -o /tmp/config_dir && /tmp/config_dir   */
#include "config_dir.h"

#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

namespace fs = std::filesystem;
static int failures = 0;
#define CHECK(c, what)                                         \
  do {                                                         \
    const bool ok_ = (c);                                      \
    if (!ok_) ++failures;                                      \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what);    \
  } while (0)

static std::vector<fs::path> made;
static std::string fresh() {
  std::string t = (fs::temp_directory_path() / "config-dir-XXXXXX").string();
  if (!mkdtemp(t.data())) std::exit(2);
  made.push_back(t);
  return t;
}
static void put(const fs::path &p, const std::string &t) {
  fs::create_directories(p.parent_path());
  std::ofstream(p) << t;
}
static std::string get(const fs::path &p) {
  std::ifstream f(p);
  return std::string(std::istreambuf_iterator<char>(f), {});
}

int main() {
  using confdir::Moved;
  {
    const std::string c = fresh();
    CHECK(confdir::in(c) == c + "/spatialhub" && confdir::move(c) == Moved::Nothing && !fs::exists(c + "/odysseyvk"), "new: the new name, and nothing is made");
    fs::create_directories(c + "/spatialhub");
    CHECK(confdir::move(c) == Moved::Nothing && fs::is_symlink(c + "/odysseyvk") && confdir::in(c) == c + "/spatialhub", "with the new one alone: the link for the earlier versions");
  }
  {
    const std::string c = fresh();
    put(c + "/odysseyvk/serve.conf", "idioma = es\n");
    put(c + "/odysseyvk/effects/all.conf", "x\n");
    CHECK(confdir::in(c) == c + "/odysseyvk", "not moved yet: the one there is");
    CHECK(confdir::move(c) == Moved::Whole && get(c + "/spatialhub/serve.conf") == "idioma = es\n" && get(c + "/spatialhub/effects/all.conf") == "x\n", "moved whole");
    CHECK(fs::is_symlink(c + "/odysseyvk") && fs::read_symlink(c + "/odysseyvk") == "spatialhub" && get(c + "/odysseyvk/serve.conf") == "idioma = es\n", "and by the old name everything is where it was");
    put(c + "/odysseyvk/serve.conf", "idioma = en\n");
    CHECK(get(c + "/spatialhub/serve.conf") == "idioma = en\n", "an earlier version writes in the same one");
    CHECK(confdir::move(c) == Moved::Nothing && confdir::in(c) == c + "/spatialhub" && get(c + "/spatialhub/serve.conf") == "idioma = en\n", "the second time, nothing");
  }
  {
    const std::string c = fresh();
    put(c + "/odysseyvk/a", "old");
    put(c + "/odysseyvk/b", "old");
    put(c + "/spatialhub/a", "new");
    CHECK(confdir::move(c) == Moved::Missing && get(c + "/spatialhub/a") == "new" && get(c + "/spatialhub/b") == "old", "both there: what is missing goes to the new one, which rules");
    CHECK(get(c + "/odysseyvk/a") == "old" && !fs::is_symlink(c + "/odysseyvk"), "and what was in both is not lost");
    CHECK(confdir::in(c) == c + "/spatialhub" && confdir::move(c) == Moved::Nothing, "the second time, nothing");
  }
  {
    const std::string c = fresh();
    put(c + "/odysseyvk/b", "old");
    fs::create_directories(c + "/spatialhub");
    CHECK(confdir::move(c) == Moved::Missing && get(c + "/spatialhub/b") == "old" && fs::is_symlink(c + "/odysseyvk"), "both there and nothing left in the old one: the link");
  }
  {
    const std::string c = fresh(), dots = fresh();
    put(dots + "/mine/serve.conf", "x");
    fs::create_directory_symlink(dots + "/mine", c + "/odysseyvk");
    CHECK(confdir::move(c) == Moved::Whole && get(c + "/spatialhub/serve.conf") == "x" && get(c + "/odysseyvk/serve.conf") == "x" && get(dots + "/mine/serve.conf") == "x",
          "a folder that was a link of the user's: the link changes name, what it leads to does not move");
  }
  {
    const std::string c = fresh();
    fs::create_directory_symlink("nowhere", c + "/odysseyvk");
    CHECK(confdir::move(c) == Moved::Nothing && confdir::in(c) == c + "/spatialhub", "a link to nowhere is nothing");
  }
  if (::geteuid() != 0) {
    const std::string c = fresh();
    put(c + "/odysseyvk/serve.conf", "x");
    ::chmod(c.c_str(), 0500);
    std::string err;
    const Moved m = confdir::move(c, &err);
    CHECK(m == Moved::Failed && !err.empty() && confdir::in(c) == c + "/odysseyvk" && get(confdir::in(c) + "/serve.conf") == "x", "it cannot be moved: it is used where it is, and it says why");
    ::chmod(c.c_str(), 0700);
    CHECK(confdir::move(c) == Moved::Whole, "and the next time it is");
  }
  {
    const std::string c = fresh();
    put(c + "/spatialhub", "a file");
    put(c + "/odysseyvk/serve.conf", "x");
    CHECK(confdir::move(c) == Moved::Failed && confdir::in(c) == c + "/odysseyvk" && get(c + "/spatialhub") == "a file", "a file with that name is not touched");
  }
  {
    bool all = true;
    for (int round = 0; round < 40 && all; round++) {   /* the service, the panel and the viewer at once */
      const std::string c = fresh();
      for (int k = 0; k < 20; k++) put(c + "/odysseyvk/f" + std::to_string(k), std::to_string(k));
      pid_t p[4];
      for (pid_t &x : p)
        if ((x = ::fork()) == 0) {
          const Moved m = confdir::move(c);
          _exit(m == Moved::Failed ? 1 : 0);
        }
      for (pid_t x : p) {
        int st = 0;
        ::waitpid(x, &st, 0);
        all = all && WIFEXITED(st) && WEXITSTATUS(st) == 0;
      }
      for (int k = 0; k < 20; k++) all = all && get(confdir::in(c) + "/f" + std::to_string(k)) == std::to_string(k);
      all = all && fs::is_symlink(c + "/odysseyvk") && confdir::in(c) == c + "/spatialhub";
    }
    CHECK(all, "four programs starting at once: moved once, nothing lost");
  }
  for (const fs::path &p : made) fs::remove_all(p);
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
