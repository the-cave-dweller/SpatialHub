/* prueba_fg_memory.cpp — frame generation off by default and remembered per game (src/fg_memory.h), with a MAKO conf.toml and a
   state folder of its own: never the real ones.

     g++ -std=c++17 -O1 -Isrc tools/prueba_fg_memory.cpp src/mako.cpp src/util.cpp src/idioma.cpp -o /tmp/prueba_fg_memory -lpthread
     D=$(mktemp -d); HOME=$D XDG_STATE_HOME=$D/state MAKO_CONFIG=$D/conf.toml /tmp/prueba_fg_memory */
#include "fg_memory.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}
static std::string all(const std::string &path) {
  std::ifstream f(path);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

int main() {
  const char *conf = std::getenv("MAKO_CONFIG"), *state = std::getenv("XDG_STATE_HOME"), *home = std::getenv("HOME");
  if (!conf || !state || !home || std::string(home).rfind("/home/", 0) == 0) {
    std::fprintf(stderr, "set HOME, XDG_STATE_HOME and MAKO_CONFIG to a folder of its own (see the top of this file)\n");
    return 2;
  }
  std::filesystem::create_directories(std::string(home) + "/.local/share/vulkan/implicit_layer.d");
  std::ofstream(std::string(home) + "/.local/share/vulkan/implicit_layer.d/VkLayer_MAKO_render.json") << "{}\n";
  std::filesystem::create_directories(std::filesystem::path(fgmem::path()).parent_path());
  std::ofstream(conf) << "version = 2\n\n"
                         "[[profile]]\nname = 'OdysseyVK · A.exe'\nactive_in = 'A.exe'\nframe_generation_enabled = true\nmultiplier = 4\n\n"
                         "[[profile]]\nname = 'OdysseyVK · B.exe'\nactive_in = 'B.exe'\nframe_generation_enabled = false\nmultiplier = 2\n\n"
                         "[[profile]]\nname = 'two'\nactive_in = ['C.exe', 'D=1.exe']\nframe_generation_enabled = true\nmultiplier = 2\n";
  std::ofstream(fgmem::path()) << "# a comment\n\n  Other.exe   =   si  \nBroken line\nThird.exe = maybe\n";

  check(fgmem::choiceOf("Other.exe") == 1 && fgmem::choiceOf("Third.exe") == -1 && fgmem::choiceOf("A.exe") == -1, "the file is read, with its spaces and what is not a line");

  fgmem::Applied a = fgmem::apply("A.exe");
  check(a.changed && !a.on && a.choice == -1 && a.err.empty() && !mako::leer("A.exe").puesta, "on in an old profile and nothing chosen: off");
  check(mako::leer("A.exe").multiplicador == 4, "and the rest of its profile stays");
  check(!fgmem::apply("A.exe").changed, "again: nothing to do");

  check(fgmem::store("A.exe", true) && fgmem::choiceOf("A.exe") == 1 && fgmem::choiceOf("Other.exe") == 1, "chosen on: noted, and the other games' lines stay");
  a = fgmem::apply("A.exe");
  check(a.changed && a.on && a.choice == 1 && mako::leer("A.exe").puesta, "and it comes back on when the game appears");
  fgmem::store("A.exe", false);
  a = fgmem::apply("A.exe");
  check(a.changed && !a.on && a.choice == 0 && !mako::leer("A.exe").puesta, "chosen off: off");

  check(!fgmem::apply("B.exe").changed, "off and nothing chosen: nothing to do");
  const std::string before = all(conf);
  check(!fgmem::apply("Unknown.exe").changed && all(conf) == before, "a game without a profile: none is created for it");
  fgmem::store("Unknown.exe", true);
  check(!fgmem::apply("Unknown.exe").changed && all(conf) == before, "not even with it chosen on");

  fgmem::store("C.exe", true);
  check(!fgmem::apply("C.exe").changed && mako::leer("C.exe").puesta, "a profile of two games: the one that has it on keeps it");
  a = fgmem::apply("D=1.exe");
  check(a.changed && !mako::leer("D=1.exe").puesta, "the other one turns it off when it appears");
  a = fgmem::apply("C.exe");
  check(a.changed && mako::leer("C.exe").puesta, "and the first one brings it back");
  fgmem::store("D=1.exe", false);
  check(fgmem::choiceOf("D=1.exe") == 0, "an executable with an equals sign is remembered too");

  std::ofstream(rutaEstadoOdyssey("fg-por-haz")) << "C.exe\n";
  mako::fijar("C.exe", {{"frame_generation_enabled", "false"}});
  check(!fgmem::apply("C.exe").changed && !mako::leer("C.exe").puesta, "ShaderBeam is holding it off: it is not turned on under it");
  std::filesystem::remove(rutaEstadoOdyssey("fg-por-haz"));
  check(fgmem::apply("C.exe").changed && mako::leer("C.exe").puesta, "and without ShaderBeam it comes back");

  std::printf("%d wrong\n", bad);
  return bad ? 1 : 0;
}
