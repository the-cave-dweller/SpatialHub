/* prueba_hdr_eyes.cpp — which 3D monitors «HDR sin mezclar los ojos» is for (src/hdr_eyes.h), in a HOME of its own

     g++ -std=c++17 -O1 -Isrc tools/prueba_hdr_eyes.cpp src/util.cpp -o /tmp/prueba_hdr_eyes && /tmp/prueba_hdr_eyes */
#include "hdr_eyes.h"

#include <cstdlib>
#include <unistd.h>

using namespace hdreyes;

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}

int main() {
  char dir[] = "/tmp/prueba_hdr_eyes.XXXXXX";
  if (!mkdtemp(dir)) return 1;
  setenv("HOME", dir, 1), setenv("XDG_STATE_HOME", (std::string(dir) + "/state").c_str(), 1), unsetenv("XDG_CONFIG_HOME");
  auto screens = [] { return pantallas::deTexto("DP-4|SAM|Odyssey G90XF|3840x2160;DP-1|ACR|ASV27-2P|3840x2160|0001;HDMI-A-1|GSM|LG ULTRAGEAR|2560x1440"); };
  auto tried = [&] {   /* the Acer, with its 3D being tried */
    auto v = screens();
    for (auto &p : v)
      if (p.conector == "DP-1") p.clase = pantallas::Con3D, p.trial = true;
    return v;
  };
  check(of("DP-4", screens()) == Mixes::Yes, "the Odyssey, as it was seen on it");
  check(of("HDMI-A-1", screens()) == Mixes::No, "a screen without 3D, never");
  check(of("DP-1", screens()) == Mixes::No, "a candidate whose 3D is not being used, neither");
  check(of("DP-1", tried()) == Mixes::Unknown, "with its 3D being tried it is not known: the test is offered");
  check(of("DP-9", tried()) == Mixes::No, "one that is not connected, no");
  check(tell(pantallas::keyOf("DP-1", tried()), false) && of("DP-1", tried()) == Mixes::No, "answered that it does not: it is no longer offered, in a new home too");
  check(of("DP-4", tried()) == Mixes::Yes, "and it does not touch the others");
  check(tell(pantallas::keyOf("DP-1", tried()), true) && of("DP-1", tried()) == Mixes::Yes && told().size() == 1, "answered that it does: the option is its own, and the answer is changed and not added");
  check(here(screens()) && !here(pantallas::deTexto("HDMI-A-1|GSM|LG ULTRAGEAR|2560x1440")), "whether a connected one has it");
  check(!tell("", true) && !tell("a b", true) && told().size() == 1, "a key that is not one is not kept");
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::printf("%s\n", bad ? "FAILED" : "all right");
  return bad != 0;
}
