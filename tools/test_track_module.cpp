/* test_track_module.cpp — (3.6.28) the pure part of src/track_module.h: where the tracking module is looked for, when a table
   that opened is refused, and what each state says. Built without OpenCV, so the program's side answers NotBuilt here; the
   module itself and the program are checked by tools/test_track_module.sh, which builds and runs this.
     c++ -std=c++17 -Isrc -DODYSSEYVK_VERSION='"X"' tools/test_track_module.cpp -o test && ./test */
#include "track_module.h"

#include <cstdio>

static int failures = 0;
static void check(const char *what, bool ok) {
  std::printf("%s %s\n", ok ? "ok    " : "FAIL  ", what);
  if (!ok) failures++;
}
static bool has(const std::string &text, const char *part) { return text.find(part) != std::string::npos; }

int main() {
  {
    const std::vector<std::string> forced = trackmodule::candidates("/x/other.so", "/usr/local/bin");
    check("a forced module is the only one looked for", forced.size() == 1 && forced[0] == "/x/other.so");
    const std::vector<std::string> usual = trackmodule::candidates("", "/usr/local/bin");
    check("otherwise beside the program first", usual.size() == 2 && usual[0] == "/usr/local/bin/spatialhub-track.so");
    check("and then in the installation's lib/odysseyvk", usual.size() == 2 && usual[1] == "/usr/local/bin/../lib/odysseyvk/spatialhub-track.so");
    check("with the program's folder unknown there is nowhere to look", trackmodule::candidates("", "").empty());
  }
  {
    trackmodule::Api api{};
    api.build = trackmodule::kBuild;
    api.trackerSize = sizeof(HeadTracker);
    api.sampleSize = sizeof(TrackSample);
    api.settingsSize = sizeof(TrackSettings);
    std::string why;
    check("a table of this build and these sizes is taken", trackmodule::sameBuild(api, &why) && why.empty());
    api.build = "0.0.1/1";
    check("another build is refused, with both names",
          !trackmodule::sameBuild(api, &why) && has(why, "0.0.1/1") && has(why, trackmodule::kBuild));
    api.build = nullptr;
    check("a table without a build is refused", !trackmodule::sameBuild(api, &why) && has(why, "unknown"));
    api.build = trackmodule::kBuild;
    api.sampleSize++;
    check("the same build with another size is refused", !trackmodule::sameBuild(api, &why) && has(why, "size"));
    check("the build carries the program's version and the table's number",
          has(trackmodule::kBuild, ODYSSEYVK_VERSION) && has(trackmodule::kBuild, "/" SPATIALHUB_TRACK_TABLE));
  }
  {
    const std::string missing = trackmodule::describe(trackmodule::State::Missing, "looked for at /a, /b");
    check("missing: the file's name, where it was looked for and what to do",
          has(missing, "spatialhub-track.so is not installed") && has(missing, "/a, /b") && has(missing, "install SpatialHub again"));
    const std::string unloadable = trackmodule::describe(trackmodule::State::Unloadable, "libopencv_core.so.501: cannot open shared object file");
    check("unloadable: the loader's words, OpenCV named and the update",
          has(unloadable, "libopencv_core.so.501: cannot open") && has(unloadable, "another OpenCV") && has(unloadable, "spatialhub update"));
    const std::string foreign = trackmodule::describe(trackmodule::State::Foreign, "/m.so: it is of build 1/1 and this program is 2/1");
    check("foreign: which build it is", has(foreign, "another version") && has(foreign, "build 1/1"));
    for (const trackmodule::State s : {trackmodule::State::Missing, trackmodule::State::Unloadable, trackmodule::State::Foreign})
      check("every failure says the rest of the program works", has(trackmodule::describe(s, "x"), "everything else works"));
    check("ready: what was opened", has(trackmodule::describe(trackmodule::State::Ready, "/m.so, OpenCV 5.1.0"), "/m.so, OpenCV 5.1.0"));
  }
  {
    std::string why;
    check("built without OpenCV the state is NotBuilt", trackmodule::state(&why) == trackmodule::State::NotBuilt && has(why, "without OpenCV"));
  }
  std::printf("%s\n", failures ? "FAILED" : "all passed");
  return failures ? 1 : 0;
}
