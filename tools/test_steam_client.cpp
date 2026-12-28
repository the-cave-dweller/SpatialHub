// Linux only. Compile with c++ -std=c++17 -Isrc tools/test_steam_client.cpp.
// The only executables visible to the dispatcher are links to this fixture.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "linux/steam_client.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using namespace steamstore;

int main(int argc, char **argv) {
  if (argc > 1) {
    // Record the exact argv after exec. Publish the result atomically.
    const char *root = std::getenv("SPATIALHUB_STORE_FIXTURE");
    if (!root) return 2;
    const auto tmp = fs::path(root) / "args.tmp";
    std::ofstream out(tmp);
    for (int i = 0; i < argc; ++i) out << argv[i] << '\n';
    out.close();
    if (!out) return 3;
    fs::rename(tmp, fs::path(root) / "args");
    return 0;
  }
  char tmp[] = "/tmp/spatialhub-store-XXXXXX";
  if (!::mkdtemp(tmp) || ::setenv("PATH",tmp,1) || ::setenv("SPATIALHUB_STORE_FIXTURE",tmp,1)) return 1;
  const fs::path root(tmp);
  for (const char *name : {"steam", "flatpak", "xdg-open"})
    fs::create_symlink(fs::read_symlink("/proc/self/exe"), root/name);
  const auto run = [&](const Request &request, bool flatpak) {
    assert(dispatch(request,flatpak));
    for (int i=0; i<200 && !fs::exists(root/"args"); ++i) ::usleep(10000);
    std::ifstream input(root/"args");
    assert(input);
    const std::string args(std::istreambuf_iterator<char>(input), {});
    fs::remove(root/"args");
    return args;
  };
  const auto store = Request::home(Surface::Desktop);
  assert(run(store,true) == "steam\nsteam://store\n");
  fs::remove(root/"steam");
  assert(run(*Request::product(Surface::Controller,"480"),true) ==
         "flatpak\nrun\ncom.valvesoftware.Steam\nsteam://store/480\n");
  assert(run(store,false) == "xdg-open\nsteam://store\n");
  fs::remove(root/"flatpak");
  assert(run(Request::bigPicture(),true) == "xdg-open\nsteam://open/bigpicture\n");
  fs::remove(root/"xdg-open");
  assert(!dispatch(store,true));
  fs::remove_all(root);
  std::puts("PASS isolated Steam, Flatpak, URI handler and missing executable");
}
