/* prueba_native.cpp — gamescope at the monitor's resolution, without upscaling (integ::isNative): what the Steam line says, what is read
   back from one, what each choice leaves set and what a game takes from everybody's. Without Steam, windows or card, and in a home of its
   own, made and deleted here.
   g++ -std=c++17 -O1 -Isrc tools/prueba_native.cpp src/integraciones.cpp src/anticheat.cpp src/mako.cpp src/ajuste.cpp src/idioma.cpp src/util.cpp \
       -o /tmp/native -lpthread && /tmp/native   */
#include "integraciones.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>

static int failures = 0;
static void check(bool ok, const char *what, const std::string &got = std::string()) {
  if (!ok) ++failures;
  std::printf("%s  %s%s%s\n", ok ? "ok   " : "FAIL ", what, ok || got.empty() ? "" : "\n         ", ok ? "" : got.c_str());
}
using integ::Ajustes;
using integ::Estado;
static std::string lineOf(const Estado &e, const std::string &id) { return integ::linea(integ::efectivo(e, id), ""); }
static bool has(const std::string &s, const char *x) { return s.find(x) != std::string::npos; }

int main() {
  std::string home = (std::filesystem::temp_directory_path() / "native-XXXXXX").string();
  if (!mkdtemp(home.data())) return 2;
  ::setenv("HOME", home.c_str(), 1);
  ::setenv("PATH", "/nonexistent", 1);
  for (const char *v : {"XDG_STATE_HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME"}) ::unsetenv(v);

  /* the line */
  Estado e;
  e.todos = integ::deFabrica();
  integ::fijar(e, "", "native", "1");
  std::string l = lineOf(e, "");
  check(l == "gamescope -f --force-grab-cursor -- env DISABLE_GAMESCOPE_WSI=1 spatialhub juego %command%", "use the canonical wrapper and the monitor's resolution", l);
  check(e.todos["gamescope"] == "1" && e.todos["reescalado"] == "0" && e.todos["render"] == "2048x1536" && e.todos["salida"] == "3840x2160", "it turns gamescope on, the upscaling off, and the sizes stay");
  integ::fijar(e, "", "gs_otros", "-r 60");
  l = lineOf(e, "");
  check(has(l, "-r 60") && !has(l, "-w ") && !has(l, "-W ") && !has(l, "-S "), "gamescope's other options stay", l);

  /* going back */
  Estado b = e;
  integ::fijar(b, "", "reescalado", "1");
  l = lineOf(b, "");
  check(has(l, "gamescope -w 2048 -h 1536 -W 3840 -H 2160 -S stretch -F fsr ") && b.todos["native"] == "0", "upscaling again: the sizes there were", l);
  b = e;
  integ::fijar(b, "", "render", "1920x1080");
  l = lineOf(b, "");
  check(has(l, "gamescope -w 1920 -h 1080 -W 3840 -H 2160 -S stretch -f") && !has(l, "-F "), "a size: that one, without upscaling", l);
  b = e;
  integ::fijar(b, "", "gamescope", "0");
  check(!has(lineOf(b, ""), "gamescope") && b.todos["native"] == "0", "without gamescope it is not kept", lineOf(b, ""));
  integ::fijar(b, "", "gamescope", "1");
  check(has(lineOf(b, ""), "-w 2048 -h 1536"), "and turned on by hand, with its sizes", lineOf(b, ""));

  /* what is read back */
  integ::Leida r;
  check(integ::leerLinea("gamescope -f --force-grab-cursor -- env DISABLE_GAMESCOPE_WSI=1 odysseyvk juego %command%", r) && r.ajustes["native"] == "1" && r.ajustes["reescalado"] == "0" &&
            !r.ajustes.count("render") && !r.ajustes.count("salida") && !r.ajustes.count("escala") && r.ajustes["comando"].empty(),
        "saved launch lines with the legacy wrapper still use the monitor's resolution");
  check(integ::leerLinea("gamescope -f -- env DISABLE_GAMESCOPE_WSI=1 spatialhub game %command%", r) &&
            r.wrapped && r.ajustes["native"] == "1" && r.ajustes["comando"].empty(),
        "the English game command also works in a launch line");
  check(integ::leerLinea("gamescope -w 3840 -h 2160 -W 3840 -H 2160 -S fit -f -- %command%", r) && r.ajustes["native"] == "0" && r.ajustes["render"] == "3840x2160" && r.ajustes["escala"] == "fit", "one with them, not");
  check(integ::leerLinea("gamescope -F fsr -f -- %command%", r) && r.ajustes["native"] == "0" && r.ajustes["reescalado"] == "1" && r.ajustes["render"].empty(), "nor one that upscales");
  check(integ::leerLinea("gamescope -F linear -f -- %command%", r) && r.ajustes["native"] == "1" && r.ajustes["gs_otros"] == "-F linear", "a filter that only shows it does not matter");
  check(integ::leerLinea("gamescope -w wide -f -- %command%", r) && r.ajustes["native"] == "0" && r.ajustes["gs_otros"] == "-w wide", "an odd one is left as it is");
  check(integ::leerLinea("MANGOHUD=1 %command%", r) && !r.ajustes.count("native"), "without gamescope, nothing is said");
  check(integ::leerLinea("%command% -w 1280", r) && r.ajustes["opciones"] == "-w 1280" && !r.ajustes.count("native"), "the game's own -w is the game's");

  /* Gamescope sync defaults and overrides belong to the game's environment. */
  for (const bool hdr : {false, true}) {
    const std::string prefix = hdr ? "gamescope --hdr-enabled -- env " : "gamescope -- env ";
    const std::string layers = "ODYSSEYVK=1 ENABLE_MAKO=1 NEURAL_FORGE_ENABLE=1 NEURAL_FORGE_TARGET_EXE=\"Game Name.exe\" ";
    const std::string sync = hdr ? "__NV_DISABLE_EXPLICIT_SYNC" : "DISABLE_GAMESCOPE_WSI";
    const std::string note = "PROBE_NOTE=\"mentions " + sync + "=0 here\"";
    const std::string suffix = " spatialhub juego %command%";
    check(integ::leerLinea(prefix + layers + note + suffix, r) && r.faltaWsi,
          "a sync name inside an unrelated value does not satisfy the default");
    l = integ::linea(r.ajustes, r.nfExe, "", true);
    const std::string expected = prefix + "ODYSSEYVK=1 NEURAL_FORGE_ENABLE=1 NEURAL_FORGE_TARGET_EXE=\"Game Name.exe\" ENABLE_MAKO=1 ";
    check(l.rfind(expected, 0) == 0 && l.find(sync + "=1 " + note + suffix) != std::string::npos &&
              !has(l, "ODYSSEYVK_RENDER=") && !has(l, "ODYSSEYVK_CONTAR_MAKO="),
          "native Gamescope keeps MAKO and Neural Forge alongside the sync default", l);
    check(integ::leerLinea(l, r) && !r.faltaWsi, "the regenerated line satisfies the sync default");

    const std::string override = "\"" + sync + "\"=0";
    check(integ::leerLinea(prefix + override + suffix, r) && !r.faltaWsi, "an explicit quoted sync assignment is recognized");
    l = integ::linea(r.ajustes, "");
    check(l == prefix + override + suffix, "an explicit quoted assignment stays the only sync setting", l);
  }
  check(integ::leerLinea("gamescope -- env ENABLE_GAMESCOPE_WSI=1 odysseyvk juego %command%", r) && !r.faltaWsi &&
            integ::linea(r.ajustes, "") == "gamescope -- env ENABLE_GAMESCOPE_WSI=1 spatialhub juego %command%",
        "an explicit WSI enable also overrides the SDR default");

  /* a game and everybody's */
  Estado g;
  g.todos = integ::deFabrica();
  integ::fijar(g, "", "reescalado", "1");
  integ::fijar(g, "10", "native", "1");
  l = lineOf(g, "10");
  check(has(l, "gamescope -f ") && has(l, "spatialhub juego"), "a game at the monitor's with everybody upscaling", l);
  check(has(lineOf(g, "20"), "-F fsr"), "the others, as they were");
  integ::fijar(g, "10", "reescalado", "1");
  check(lineOf(g, "10") == lineOf(g, "20"), "and back with them", lineOf(g, "10"));
  Estado o;
  o.todos = integ::deFabrica();
  integ::fijar(o, "30", "gamescope", "1");
  integ::fijar(o, "30", "render", "3840x2160");
  integ::fijar(o, "", "native", "1");
  l = lineOf(o, "30");
  check(has(l, "-w 3840 -h 2160 -W 3840 -H 2160"), "a size of the game's own rules over everybody's", l);
  integ::fijar(o, "30", "native", "1");
  check(lineOf(o, "30") == lineOf(o, "40"), "and it can go at the monitor's too", lineOf(o, "30"));
  integ::fijar(o, "40", "render", "1280x720");
  check(has(lineOf(o, "40"), "-w 1280 -h 720"), "a game with a size, everybody at the monitor's", lineOf(o, "40"));
  integ::fijar(o, "50", "gamescope", "0");
  check(!has(lineOf(o, "50"), "gamescope"), "a game without gamescope", lineOf(o, "50"));

  /* kept and read again */
  std::string err;
  std::filesystem::create_directories(std::filesystem::path(integ::rutaConf()).parent_path());
  check(integ::guardar(o, &err), "stored", err);
  const Estado back = integ::cargar();
  check(lineOf(back, "30") == lineOf(o, "30") && lineOf(back, "40") == lineOf(o, "40") && lineOf(back, "") == lineOf(o, ""), "and the same on reading it");
  Estado empty;   /* what an earlier version read from a line without sizes */
  empty.todos = integ::deFabrica();
  for (const char *k : {"render", "salida", "escala"}) empty.juegos["60"].propios[k] = "";
  empty.juegos["60"].propios["gamescope"] = "1";
  check(integ::isNative(integ::efectivo(empty, "60")) && has(lineOf(empty, "60"), "spatialhub juego"), "both sizes empty, from before, is the same");

  /* changed in Steam */
  const std::map<std::string, std::string> steam = {{"70", "gamescope -f -- %command%"}, {"80", "gamescope -w 1920 -h 1080 -W 3840 -H 2160 -S fit -f -- %command%"}};
  Estado s;
  s.todos = integ::deFabrica();
  integ::fijar(s, "", "reescalado", "1");
  integ::fijar(s, "70", "render", "1280x720");
  integ::sincronizar(s, {"70", "80"}, steam);
  l = lineOf(s, "70");
  check(has(l, "gamescope -f ") && !has(l, "-w "), "a line typed in Steam without sizes, with a size of the game's own kept here", l);
  check(has(lineOf(s, "80"), "gamescope -w 1920 -h 1080 -W 3840 -H 2160 -S fit -f ") && !has(lineOf(s, "80"), "-F"), "and one with them, without upscaling", lineOf(s, "80"));

  /* (review) a line at the monitor's without the wrapper that gives it that size is written again */
  Estado w;
  w.todos = integ::deFabrica();
  for (const char *k : {"render", "salida", "escala"}) w.juegos["90"].propios[k] = "";
  w.juegos["90"].propios["gamescope"] = "1";
  w.juegos["90"].visto = true, w.juegos["90"].lineaSteam = "gamescope -f -- env DISABLE_GAMESCOPE_WSI=1 %command%";
  auto pend = integ::porEscribir(w, {"90"}, {{"90", w.juegos["90"].lineaSteam}});
  check(pend.count("90") && has(pend["90"], "spatialhub juego"), "without its wrapper it is written again", pend.count("90") ? pend["90"] : std::string("(nothing pending)"));
  integ::fijar(w, "95", "native", "1");
  pend = integ::porEscribir(w, {"95"}, {{"95", integ::linea(integ::paraLinea(w, "95"), "")}});   /* as it is written */
  check(!pend.count("95"), "with it, it is up to date");
  pend = integ::porEscribir(w, {"95"}, {{"95", "gamescope -f --force-grab-cursor -- env DISABLE_GAMESCOPE_WSI=1 /usr/bin/odysseyvk juego %command%"}});
  check(!pend.count("95"), "an equivalent saved Steam line is kept with the legacy wrapper");

  /* (review) what is pending is not undone by an unrelated change in Steam */
  Estado p;
  p.todos = integ::deFabrica();
  integ::fijar(p, "", "reescalado", "1");
  const std::string upscaled = lineOf(p, "100");
  p.juegos["100"].visto = true, p.juegos["100"].lineaSteam = upscaled;
  integ::fijar(p, "100", "reescalado", "0");   /* «Nada», waiting for Steam to close */
  integ::sincronizar(p, {"100"}, {{"100", upscaled + " -dx12"}});
  l = lineOf(p, "100");
  check(!has(l, "gamescope") && has(l, "-dx12"), "«Nada» pending, and -dx12 added in Steam: still without gamescope", l);
  Estado q;
  q.todos = integ::deFabrica();
  integ::fijar(q, "", "native", "1");
  const std::string atMonitor = lineOf(q, "110");
  q.juegos["110"].visto = true, q.juegos["110"].lineaSteam = atMonitor;
  integ::fijar(q, "110", "render", "1920x1080");   /* a size, waiting for Steam to close */
  integ::sincronizar(q, {"110"}, {{"110", atMonitor + " -dx12"}});
  l = lineOf(q, "110");
  check(has(l, "-w 1920 -h 1080") && has(l, "-dx12"), "a size pending, and -dx12 added in Steam: the size stays", l);

  /* (review) what is not the monitor's */
  check(integ::leerLinea("gamescope -S fit -f -- %command%", r) && r.ajustes["native"] == "0" && r.ajustes["escala"] == "fit", "a scaler without sizes: not the monitor's, and it keeps it");
  Estado h;
  h.todos = integ::deFabrica();
  integ::sincronizar(h, {"120", "130"}, {{"120", "gamescope -S integer -f -- %command%"}, {"130", "gamescope -F pixel -f -- %command%"}});
  check(!integ::isNative(integ::efectivo(h, "120")) && has(lineOf(h, "120"), "-S integer"), "and it is written with it", lineOf(h, "120"));
  check(!integ::isNative(integ::efectivo(h, "130")) && has(lineOf(h, "130"), "-F pixel"), "nor one that upscales with another filter", lineOf(h, "130"));

  /* (second review) a game that matches everybody's follows a later «Nada» for everybody */
  Estado f;
  f.todos = integ::deFabrica();
  integ::fijar(f, "", "native", "1");
  const std::string nat = integ::linea(integ::paraLinea(f, "140"), "");
  f.juegos["140"].visto = true, f.juegos["140"].lineaSteam = "-dx12 %command%";
  integ::sincronizar(f, {"140"}, {{"140", nat}});
  integ::fijar(f, "", "gamescope", "0");
  check(!has(lineOf(f, "140"), "gamescope"), "gamescope put back in Steam is not pinned to the game", lineOf(f, "140"));
  /* (second review) at the monitor's, and an upscaling filter among gamescope's own: not the monitor's */
  Estado x;
  x.todos = integ::deFabrica();
  integ::fijar(x, "150", "native", "1");
  integ::fijar(x, "150", "gs_otros", "-F pixel");
  check(!integ::isNative(integ::efectivo(x, "150")), "native with -F pixel in its own options is not");
  integ::fijar(x, "150", "gs_otros", "-F linear -r 60");
  check(integ::isNative(integ::efectivo(x, "150")), "with -F linear it is");

  std::filesystem::remove_all(home);
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all right");
  return failures ? 1 : 0;
}
