/* core_check.cpp — M0 of docs/PORT-WINDOWS.md: the portable core and the Windows platform layer link and behave.
   It runs under CTest on the Windows CI job (and by hand: spatialhub-core-check.exe). It opens no window and touches no
   device. The plataforma.h checks are tools/prueba_plataforma.cpp's contract, written for Windows. */
#include "idioma.h"
#include "json_mini.h"
#include "mpris.h"
#include "notify.h"
#include "plataforma.h"
#include "scaler.h"

#include <windows.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

static int failures = 0;
#define CHECK(c, what)                                     \
  do {                                                     \
    const bool ok_ = (c);                                  \
    if (!ok_) ++failures;                                  \
    std::printf("%s  %s\n", ok_ ? "ok  " : "FAIL", what);  \
  } while (0)

int main(int argc, char **argv) {
  // the child lanzarSuelto starts: it writes the mark a little later, after its parent has moved on
  if (argc == 3 && std::strcmp(argv[1], "--write-mark") == 0) {
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    std::ofstream(argv[2]) << "detached";
    return 0;
  }
  // plataforma.h
  const std::string self = plat::rutaEjecutable();
  CHECK(self.find("spatialhub-core-check") != std::string::npos, "the executable knows its path");
  const long pid = (long)GetCurrentProcessId();
  CHECK(plat::procesoVivo(pid) && plat::procesoVivo(pid, "spatialhub-core"), "this process is alive, also by its name");
  CHECK(!plat::procesoVivo(pid, "other-name") && !plat::procesoVivo(0) && !plat::procesoVivo(4194000),
        "not with another name, not pid 0, not a missing pid");
  const std::filesystem::path mark = std::filesystem::temp_directory_path() / "spatialhub core check.txt";
  std::error_code ec;
  std::filesystem::remove(mark, ec);
  // itself again, with a path that has spaces: the arguments must survive CreateProcessW's quoting
  CHECK(plat::lanzarSuelto({self, "--write-mark", mark.string()}), "lanzarSuelto returns at once");
  const bool early = std::filesystem::exists(mark);
  std::string said;
  for (int i = 0; i < 50 && said.empty(); ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    std::ifstream(mark) >> said;
  }
  CHECK(!early && said == "detached", "and the launched program went on by itself");
  std::filesystem::remove(mark, ec);
  CHECK(!plat::lanzarSuelto({}), "nothing is launched without a program");

  // translations: the shared table compiled in
  idioma::poner(idioma::EN);
  CHECK(std::strcmp(idioma::tr("Sí"), "Yes") == 0, "idioma translates to English");
  idioma::poner(idioma::ES);
  CHECK(std::strcmp(idioma::tr("Sí"), "Sí") == 0, "and keeps the Spanish source");
  CHECK(idioma::deCodigo("ru") == idioma::RU, "language codes resolve");

  // JSON
  json::Value v;
  CHECK(json::parse("{\"name\":\"SpatialHub\",\"windows\":true}", v) && v.text("name") == "SpatialHub" && v.flag("windows"),
        "json_mini parses");

  // seams that are still stubs answer "not available" instead of failing to link
  Notifier n;
  CHECK(!n.open() && !n.available(), "notify stub reports unavailable");
  Mpris m;
  CHECK(!m.open() && !m.available(), "mpris stub reports unavailable");
  CHECK(Scaler::findDevice().empty(), "scaler stub finds no device");

  std::printf("%s\n", failures ? "FAILURES" : "all ok");
  return failures ? 1 : 0;
}
