/* prueba_native.cpp — gamescope at the monitor's resolution, without upscaling (integ::isNative): what the Steam line says, what is read
   back from one, what each choice leaves set and what a game takes from everybody's. Without Steam, windows or card, and in a home of its
   own, made and deleted here.
   g++ -std=c++17 -O1 -ffunction-sections -fdata-sections -Wl,--gc-sections -Isrc tools/prueba_native.cpp src/integraciones.cpp src/stores.cpp src/anticheat.cpp src/mako.cpp src/ajuste.cpp src/idioma.cpp src/util.cpp \
       -o /tmp/native -lpthread && /tmp/native   */
#include "ajuste.h"
#include "cpu_placement.h"
#include "game_command.h"
#include "integraciones.h"
#include "mako.h"
#include "weft_profile.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

static int failures = 0;
static void check(bool ok, const char *what, const std::string &got = std::string()) {
  if (!ok) ++failures;
  std::printf("%s  %s%s%s\n", ok ? "ok   " : "FAIL ", what, ok || got.empty() ? "" : "\n         ", ok ? "" : got.c_str());
}
using integ::Ajustes;
using integ::Estado;
static std::string lineOf(const Estado &e, const std::string &id) { return integ::linea(integ::efectivo(e, id), ""); }
static bool has(const std::string &s, const char *x) { return s.find(x) != std::string::npos; }

// Run only the literal fixture recipes below. PATH contains the test wrappers and coreutils env/nice.
static bool gameReceives(std::string line, const std::string &checkArgs) {
  const size_t game = line.find("%command%");
  if (game == std::string::npos) return false;
  line.replace(game, 9, "/bin/sh -c '" + checkArgs + "' test-game");
  return std::system(("export PATH=\"$HOME/test-bin\"; " + line).c_str()) == 0;
}

int main(int argc, char **argv) {
  std::string home = (std::filesystem::temp_directory_path() / "native-XXXXXX").string();
  if (!mkdtemp(home.data())) return 2;
  ::setenv("HOME", home.c_str(), 1);
  ::setenv("PATH", "/nonexistent", 1);
  for (const char *v : {"XDG_STATE_HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME"}) ::unsetenv(v);

  if (argc == 2 && std::string(argv[1]) == "--with-mako") {
    const auto layers = std::filesystem::path(home) / ".local/share/vulkan/implicit_layer.d";
    std::filesystem::create_directories(layers);
    std::ofstream(layers / "VkLayer_MAKO_render.json") << "{}";
    check(mako::instalado(), "the scratch MAKO manifest enables the installed branch");
  }

  /* the line */
  Estado e;
  e.todos = integ::deFabrica();
  integ::fijar(e, "", "native", "1");
  std::string l = lineOf(e, "");
  /* (3.0.4) nothing generates in the game: gamescope's own way, its WSI layer, with only the sync variable it needs */
  check(l == "gamescope -f --force-grab-cursor -- env __NV_DISABLE_EXPLICIT_SYNC=1 spatialhub game %command%", "the launch line names the English command", l);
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
    /* with Neural Forge the game goes through gamescope's WSI layer in SDR too (integ::gamescopeWsiPath) */
    const std::string sync = "__NV_DISABLE_EXPLICIT_SYNC";
    /* (3.0.4) without MAKO or lsfg-vk generating, the WSI layer in SDR too */
    const std::string plainSync = "__NV_DISABLE_EXPLICIT_SYNC";
    const std::string note = "PROBE_NOTE=\"mentions " + sync + "=0 here\"";
    const std::string suffix = " spatialhub game %command%";
    check(integ::leerLinea(prefix + layers + note + suffix, r) && r.faltaWsi,
          "a sync name inside an unrelated value does not satisfy the default");
    l = integ::linea(r.ajustes, r.nfExe, "", true);
    const std::string expected = prefix + "ODYSSEYVK=1 NEURAL_FORGE_ENABLE=1 NEURAL_FORGE_TARGET_EXE=\"Game Name.exe\" ENABLE_MAKO=1 ";
    check(l.rfind(expected, 0) == 0 && l.find(sync + "=1 " + note + suffix) != std::string::npos &&
              !has(l, "ODYSSEYVK_RENDER=") && !has(l, "ODYSSEYVK_CONTAR_MAKO="),
          "native Gamescope keeps MAKO and Neural Forge alongside the sync default", l);
    check(integ::leerLinea(l, r) && !r.faltaWsi, "the regenerated line satisfies the sync default");

    check(integ::leerLinea(prefix + layers + "DISABLE_GAMESCOPE_WSI=1" + suffix, r) && r.faltaWsi,
          "a Neural Forge line through gamescope's Xwayland is rewritten for the WSI layer");
    const std::string override = "\"" + plainSync + "\"=0";
    check(integ::leerLinea(prefix + override + suffix, r) && !r.faltaWsi, "an explicit quoted sync assignment is recognized");
    l = integ::linea(r.ajustes, "");
    check(l == prefix + override + suffix, "an explicit quoted assignment stays the only sync setting", l);
  }
  /* (3.0.4) gamescope sets ENABLE_GAMESCOPE_WSI=1 itself: a hand-written one without MAKO or lsfg-vk is left out */
  check(integ::leerLinea("gamescope -- env ENABLE_GAMESCOPE_WSI=1 spatialhub game %command%", r) && r.faltaWsi &&
            integ::linea(r.ajustes, "") == "gamescope -- env __NV_DISABLE_EXPLICIT_SYNC=1 spatialhub game %command%",
        "a hand-written WSI enable without MAKO is left out of the line, and the line is written again", integ::linea(r.ajustes, ""));

  /* a game and everybody's */
  Estado g;
  g.todos = integ::deFabrica();
  integ::fijar(g, "", "reescalado", "1");
  integ::fijar(g, "10", "native", "1");
  l = lineOf(g, "10");
  check(has(l, "gamescope -f ") && has(l, "spatialhub game"), "a game at the monitor's with everybody upscaling", l);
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
  check(integ::isNative(integ::efectivo(empty, "60")) && has(lineOf(empty, "60"), "spatialhub game"), "both sizes empty, from before, is the same");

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
  check(pend.count("90") && has(pend["90"], "spatialhub game"), "without its wrapper it is written again", pend.count("90") ? pend["90"] : std::string("(nothing pending)"));
  integ::fijar(w, "95", "native", "1");
  const std::string saved = "spatialhub game";
  auto variablesOf = [](const integ::Recipe &recipe) {
    std::string variables;
    for (const auto &var : recipe.vars) variables += var + " ";
    return variables;
  };
  const std::string nativePrefix = "gamescope -f --force-grab-cursor -- env " + variablesOf(integ::recipeOf(w, "95"));
  const std::string native = nativePrefix + saved + " %command%";
  auto pending = [&](const std::string &current) { return integ::porEscribir(w, {"95"}, {{"95", current}}); };
  check(integ::linea(integ::paraLinea(w, "95"), "") == native && pending(native).empty(), "the saved native recipe is up to date");
  // Vary only the wrapper. The legacy path must compare against the very same MAKO and WSI assignments.
  check(pending(nativePrefix + "/usr/bin/spatialhub game %command%").empty(), "the English command by path stays current with the same MAKO variables");
  for (const char *alias : {"odysseyvk juego", "/usr/bin/odysseyvk juego", "spatialhub juego", "odysseyvk game", "'/usr/local/bin/odysseyvk' juego"}) {
    const auto edits = pending(nativePrefix + alias + " %command%");
    check(edits.count("95") && edits.at("95") == native, "a legacy wrapper is migrated to the English command", alias);
  }

  Estado nf;
  integ::fijar(nf, "96", "neural_forge", "1");
  const std::string variables = variablesOf(integ::recipeOf(nf, "96"));
  const auto missing = variables + "%command%";
  const auto repair = integ::porEscribir(nf, {"96"}, {{"96", missing}});
  check(repair.count("96") && repair.at("96") == variables + saved + " %command%",
        "restore a missing NF wrapper even when all variables match", missing);
  if (mako::instalado()) {
    Estado makoOnly;
    const auto vars = variablesOf(integ::recipeOf(makoOnly, "96"));
    const auto edits = integ::porEscribir(makoOnly, {"96"}, {{"96", vars + "%command%"}});
    check(has(vars, "ENABLE_MAKO=1") && edits.count("96") && edits.at("96") == vars + saved + " %command%",
          "MAKO alone repairs an absent wrapper with identical settings", vars);
  }

  const std::string custom = "gamemoderun mangohud --dlsym";
  const std::string options = "-dx12 --title 'spatialhub game profile'";
  for (const std::string &prefix : {std::string(), custom + " "}) {
    const std::string current = "NEURAL_FORGE_ENABLE=1 " + prefix + "'/usr/bin/spatialhub' game -- %command% " + options;
    check(integ::leerLinea(current, r) && r.wrapped && r.ajustes["comando"] == strTrim(prefix) && r.ajustes["opciones"] == options,
          "import removes only the executable wrapper and its separator", current);
    Estado imported;
    integ::sincronizar(imported, {"97"}, {{"97", current}});
    integ::fijar(imported, "97", "neural_forge", "0");
    const auto edits = integ::porEscribir(imported, {"97"}, {{"97", current}});
    Estado clean;
    integ::fijar(clean, "97", "comando", strTrim(prefix));
    integ::fijar(clean, "97", "opciones", options);
    const auto expected = integ::linea(integ::paraLinea(clean, "97"), "");
    check(edits.count("97") && edits.at("97") == expected && has(expected, "spatialhub game") == mako::instalado(),
          "turning off NF preserves custom launchers and options and leaves only a required MAKO wrapper",
          edits.count("97") ? edits.at("97") : "(nothing pending)");
  }
  Ajustes stored = integ::deFabrica();
  stored["neural_forge"] = "1";
  stored["comando"] = "gamemoderun spatialhub juego -- mangohud --dlsym";
  check(integ::linea(stored, "") == "NEURAL_FORGE_ENABLE=1 spatialhub game gamemoderun mangohud --dlsym %command%",
        "a wrapper saved in the old custom field does not get emitted twice");
  const std::string profile = "./launcher --profile spatialhub game --windowed";
  check(integ::leerLinea(profile + " %command%", r) && !r.wrapped && r.ajustes["comando"] == profile,
        "arguments to an unknown launcher stay literal");

  const std::string missingPrefix = "'/usr/bin/env'  " + variables + "NOTE='keep  both spaces'  ";
  const std::string child = profile + " %command%  " + options;
  Estado missingState;
  const std::string raw = missingPrefix + child;
  integ::sincronizar(missingState, {"98"}, {{"98", raw}});
  const auto fixed = integ::porEscribir(missingState, {"98"}, {{"98", raw}});
  check(fixed.count("98") && fixed.at("98") == missingPrefix + saved + " " + child,
        "repair inserts the wrapper before the real command without changing any surrounding token", raw);

  const std::string title = "--title 'spatialhub  game --framerate-limit 45 profile'";
  check(integ::leerLinea("gamescope " + title + " -- env NEURAL_FORGE_ENABLE=1 spatialhub game -- %command%", r) &&
            has(integ::linea(r.ajustes, ""), title.c_str()), "quoted Gamescope title text survives recipe generation");
  const std::string legacyImport = "NEURAL_FORGE_ENABLE=1 spatialhub game -- gamemoderun %command% -dx12";
  Estado previous;
  integ::sincronizar(previous, {"98"}, {{"98", legacyImport}});
  integ::fijar(previous, "98", "comando", "-- gamemoderun");  // Stored by an earlier import.
  integ::fijar(previous, "98", "neural_forge", "0");
  check(integ::sincronizar(previous, {"98"}, {{"98", legacyImport}}) && integ::efectivo(previous, "98").at("comando") == "gamemoderun" &&
            !integ::sincronizar(previous, {"98"}, {{"98", legacyImport}}),
        "repair the old separator field once, even when Steam's line has not changed");
  integ::fijar(previous, "98", "comando", "--different");
  check(!integ::sincronizar(previous, {"98"}, {{"98", legacyImport}}) && integ::efectivo(previous, "98").at("comando") == "--different",
        "a separately edited custom command stays intact");

  const auto migrateLine = [&](const std::string &current, const std::string &expected) {
    Estado state;
    integ::sincronizar(state, {"99"}, {{"99", current}});
    const auto edits = integ::porEscribir(state, {"99"}, {{"99", current}});
    return edits.count("99") && edits.at("99") == expected && integ::porEscribir(state, {"99"}, {{"99", expected}}).empty();
  };
  const std::string start = "env  " + variables + "gamemoderun  ";
  const std::string end = "   mangohud --dlsym %command%  " + options;
  check(migrateLine(start + "'/usr/bin/odysseyvk' juego --" + end, start + saved + end),
        "migration changes just the alias, preserving launcher order, quoting and spacing");
  check(migrateLine(start + "spatialhub juego -- prime-run odysseyvk juego --" + end, start + saved + " prime-run mangohud --dlsym %command%  " + options),
        "duplicate executable wrappers become one compatible invocation and the next sync is clean");
  check(!integ::leerLinea("env A=1 spatialhub game %command% | tee launch.log", r),
        "compound commands remain outside automatic Steam imports");

  const auto bin = std::filesystem::path(home) / "test-bin";
  std::filesystem::create_directory(bin);
  std::filesystem::create_symlink("/usr/bin/env", bin / "env");
  std::filesystem::create_symlink("/usr/bin/nice", bin / "nice");
  // Dispatch only the English game action.
  std::ofstream(bin / "spatialhub") << "#!/bin/sh\n[ \"$1\" = game ] || exit 2\nshift\nexec \"$@\"\n";
  std::ofstream(bin / "gamescope") << "#!/bin/sh\n[ \"$STEAM_OUTER\" = 'outer  value' ] && [ -z \"${NOTE+x}\" ] || exit 2\n"
                                     "while [ \"$#\" -gt 0 ] && [ \"$1\" != -- ]; do shift; done\nshift\nexec \"$@\"\n";
  for (const char *name : {"gamescope", "spatialhub"}) std::filesystem::permissions(bin / name, std::filesystem::perms::owner_all);

  auto pendingLine = [](const Estado &state, const std::string &line) {
    const auto pending = integ::porEscribir(state, {"301"}, {{"301", line}});
    return pending.count("301") ? pending.at("301") : line;
  };
  const std::string received = "[ \"$NOTE\" = \"dos palabras\" ] && [ \"$1\" = -dx12 ]";
  for (const char *assignment : {"'NOTE=dos palabras'", "\"NOTE\"='dos palabras'", "N\\OTE=dos\\ palabras"}) {
    const std::string raw = std::string("/usr/bin/env -- ") + assignment + " %command%";
    Estado state;
    integ::sincronizar(state, {"301"}, {{"301", raw}});
    integ::fijar(state, "301", "opciones", "-dx12");
    const auto edited = pendingLine(state, raw);
    check(gameReceives(edited, received) && pendingLine(state, edited) == edited,
          "rewriting an env argument with a quoted name gives the shell a working launch", edited);
  }
  const std::string outside = "STEAM_OUTER='outer  value'";
  const std::string inner = variablesOf(integ::recipeOf(w, "95")) + "'NOTE=dos palabras' ";
  const std::string original = outside + "  gamescope -f --force-grab-cursor -- env " + inner + "nice -n 5 -- spatialhub game -- %command%";
  const std::string legacy = outside + "  gamescope -f --force-grab-cursor -- env " + inner + "nice -n 5 -- odysseyvk juego -- %command%";
  const std::string compatible = outside + "  gamescope -f --force-grab-cursor -- env " + inner + "nice -n 5 -- spatialhub game %command%";
  check(migrateLine(legacy, compatible), "migration changes only the nested legacy wrapper after leading shell assignments", legacy);
  {
    // A line of the user's own, or one that cannot be read, keeps every word but the legacy wrapper.
    Estado own;
    own.juegos["302"].propia = true, own.juegos["302"].visto = true;
    const std::string mine = "DXVK_HUD=fps /usr/local/bin/odysseyvk juego gamemoderun %command% -dx12 odysseyvk juego";
    auto edits = integ::porEscribir(own, {"302"}, {{"302", mine}});
    check(edits.count("302") && edits.at("302") == "DXVK_HUD=fps spatialhub game gamemoderun %command% -dx12 odysseyvk juego",
          "a line of the user's own only loses the legacy wrapper before the game", edits.count("302") ? edits.at("302") : "(nothing pending)");
    own.juegos["302"].lineaSteam = "spatialhub game %command%";
    check(integ::porEscribir(own, {"302"}, {{"302", "spatialhub game %command%"}}).empty(), "an English line of the user's own is left alone");
    Estado unread;
    const std::string compound = "odysseyvk juego %command% | tee log";
    edits = integ::porEscribir(unread, {"303"}, {{"303", compound}});
    check(edits.count("303") && edits.at("303") == "spatialhub game %command% | tee log", "an unreadable line loses only the legacy wrapper",
          edits.count("303") ? edits.at("303") : "(nothing pending)");
    std::string modern = "env A=1 'odysseyvk' game %command%";
    check(game_command::modernizeWrappers(modern) && modern == "env A=1 spatialhub game %command%", "a quoted legacy name is replaced", modern);
    modern = "spatialhub game %command%";
    check(!game_command::modernizeWrappers(modern), "the English wrapper is current");
    // (3.5.12) a taskset or numactl before the wrapper forwards to it, as nice does: the line is wrapped already
    for (const std::string &line : {std::string("taskset -c 8-15 spatialhub game %command%"), std::string("taskset -ac 0-7,16-23 spatialhub game %command%"),
                                    std::string("taskset --cpu-list 8-15 spatialhub game %command%"), std::string("taskset 0xff00 spatialhub game %command%"),
                                    std::string("taskset -a -- ff spatialhub game %command%"), std::string("numactl -C 8-15 spatialhub game %command%"),
                                    std::string("numactl --physcpubind=8-15 -l spatialhub game %command%"),
                                    std::string("numactl -C8-15 --membind 0 spatialhub game %command%"),
                                    std::string("gamemoderun taskset -c 8-15 spatialhub game %command%")}) {
      std::vector<game_command::Word> words;
      game_command::split(line, words);
      check(game_command::readPrefix(words, 0, words.size() - 1).wrappers.size() == 1, "the wrapper after a taskset or numactl is found", line);
    }
    for (const std::string &line : {std::string("taskset -p 4242 spatialhub game %command%"), std::string("taskset -c spatialhub game %command%"),
                                    std::string("numactl --hardware spatialhub game %command%")}) {
      std::vector<game_command::Word> words;
      game_command::split(line, words);
      check(game_command::readPrefix(words, 0, words.size() - 1).wrappers.empty(), "a taskset or numactl that runs no child is not read past", line);
    }
    {
      // (3.5.12) a side of the CPU chosen by hand is applied by the wrapper: it brings it into the line (on two L3 sizes)
      Ajustes plain = integ::deFabrica();
      const bool before = integ::recipe(plain, "").gameWrapper;
      plain["cpu_cores"] = "cache";
      /* (3.6.2) CPU placement is off by default (serve.conf has no cpu_placement here): no wrapper for it */
      check(integ::recipe(plain, "").gameWrapper == before, "cpu_cores cache with CPU placement off: no wrapper for it");
      std::string err;
      check(ajuste::fijarEnServeConf("cpu_placement", "on", &err), "cpu_placement = on in serve.conf", err);
      const bool cache = integ::recipe(plain, "").gameWrapper;
      plain["cpu_cores"] = "auto";
      check(cache == (before || cpuplace::readTopology().split()) && integ::recipe(plain, "").gameWrapper == before,
            "cpu_cores cache brings the wrapper on a CPU with two L3 sizes; auto adds nothing");
      check(ajuste::fijarEnServeConf("cpu_placement", "", &err), "cpu_placement back to unset", err);
    }
    Estado pinned;
    const std::string typed = "taskset -c 8-15 spatialhub game %command%";
    integ::sincronizar(pinned, {"304"}, {{"304", typed}});
    const auto again = integ::porEscribir(pinned, {"304"}, {{"304", typed}});
    const std::string after = again.count("304") ? again.at("304") : typed;
    size_t wrappers = 0;
    for (size_t at = after.find("spatialhub game"); at != std::string::npos; at = after.find("spatialhub game", at + 1)) ++wrappers;
    check(wrappers == 1 && has(after, "taskset -c 8-15"), "a hand-written taskset before the wrapper does not get a second wrapper", after);
  }
  Estado scoped;
  integ::sincronizar(scoped, {"301"}, {{"301", original}});
  integ::fijar(scoped, "301", "opciones", "-dx12");
  const auto enabled = pendingLine(scoped, original);
  const std::string both = received + " && [ \"$STEAM_OUTER\" = \"outer  value\" ]";
  check(gameReceives(enabled, both), "Gamescope sees its outer environment and the game sees its quoted child assignment", enabled);
  integ::fijar(scoped, "301", "gamescope", "0");
  const auto disabled = pendingLine(scoped, enabled);
  check(!has(disabled, "gamescope") && gameReceives(disabled, both), "removing Gamescope preserves both environments", disabled);
  integ::sincronizar(scoped, {"301"}, {{"301", disabled}});
  integ::fijar(scoped, "301", "native", "1");
  const auto enabledAgain = pendingLine(scoped, disabled);
  check(gameReceives(enabledAgain, both) && pendingLine(scoped, enabledAgain) == enabledAgain,
        "returning to native Gamescope restores the environment on each side", enabledAgain);

  // 0f5523b imported everything from Gamescope to the placeholder as a custom command.
  const std::string oldCommand = "gamescope -f --force-grab-cursor -- env " + inner + "nice -n 5 -- spatialhub game --";
  Estado seen;
  auto &entry = seen.juegos["301"];
  entry.visto = true;
  entry.lineaSteam = original;
  entry.propios = {{"otros", outside}, {"comando", oldCommand}};
  Estado edited = seen;
  integ::fijar(edited, "301", "opciones", "-dx12");
  check(integ::sincronizar(seen, {"301"}, {{"301", original}}) && pendingLine(seen, original) == compatible &&
        !integ::sincronizar(seen, {"301"}, {{"301", original}}), "repair an already-seen prefixed Gamescope recipe exactly once");
  check(integ::sincronizar(edited, {"301"}, {{"301", original}}) && gameReceives(pendingLine(edited, original), both),
        "repair a stale command without replacing a pending game option");
  check(integ::guardar(edited) && gameReceives(pendingLine(integ::cargar(), original), both),
        "the repaired outer and child environments survive saving and loading");
  Estado varsEdit;
  varsEdit.juegos["301"].visto = true;
  varsEdit.juegos["301"].lineaSteam = original;
  const std::string newOuter = outside + " USER_CHOICE='keep this'";
  varsEdit.juegos["301"].propios = {{"otros", newOuter}, {"comando", oldCommand}, {"opciones", "-dx12"}};
  check(integ::sincronizar(varsEdit, {"301"}, {{"301", original}}) &&
        pendingLine(varsEdit, original).rfind(newOuter + " gamescope ", 0) == 0 &&
        gameReceives(pendingLine(varsEdit, original), both + " && [ \"$USER_CHOICE\" = \"keep this\" ]"),
        "a pending edit to the old outer variables reaches Gamescope and the game without losing the original child variables");
  Estado customEdit;
  customEdit.juegos["301"] = entry;
  customEdit.juegos["301"].propios = {{"otros", "NEW_VAR=2"}, {"comando", "./my-launcher"}};
  check(!integ::sincronizar(customEdit, {"301"}, {{"301", original}}) &&
        integ::efectivo(customEdit, "301").at("comando") == "./my-launcher" && integ::efectivo(customEdit, "301").at("otros") == "NEW_VAR=2",
        "a user replacement for the saved Gamescope command and variables stays intact");
  Estado inherited;
  integ::fijar(inherited, "", "reescalado", "1");
  const std::string sdl = "SDL_VIDEODRIVER=wayland";
  const std::string savedChild = "gamescope -f --force-grab-cursor -- env " + variablesOf(integ::recipeOf(w, "95")) + "spatialhub game";
  const std::string legacyLine = sdl + " " + savedChild + " %command%";
  auto &oldGame = inherited.juegos["301"];
  oldGame.visto = true;
  oldGame.lineaSteam = legacyLine;
  oldGame.propios = {{"otros", sdl}, {"comando", savedChild}, {"gamescope", "0"}};
  const std::string legacyFixed = sdl + " " + nativePrefix + saved + " %command%";
  check(integ::sincronizar(inherited, {"301"}, {{"301", legacyLine}}) && pendingLine(inherited, legacyLine) == legacyFixed &&
        integ::isNative(integ::efectivo(inherited, "301")), "the exact SDL upgrade keeps native Gamescope even when global upscaling is on");
  check(integ::leerLinea("ENABLE_GAMESCOPE_WSI=1 gamescope -- %command%", r) && r.faltaWsi &&
        !has(integ::linea(r.ajustes, ""), "GAMESCOPE_WSI"), "an ENABLE_GAMESCOPE_WSI before gamescope without MAKO is left out too", integ::linea(r.ajustes, ""));
  const std::string outerEnv = "'/usr/bin/env' -- 'STEAM_OUTER=outer  value'";
  const std::string nestedEnv = outerEnv + " " + oldCommand + " %command%";
  Estado nested;
  integ::sincronizar(nested, {"301"}, {{"301", nestedEnv}});
  integ::fijar(nested, "301", "opciones", "-dx12");
  integ::fijar(nested, "301", "gamescope", "0");
  const auto nestedOff = pendingLine(nested, nestedEnv);
  integ::sincronizar(nested, {"301"}, {{"301", nestedOff}});
  integ::fijar(nested, "301", "native", "1");
  check(nestedOff.rfind(outerEnv, 0) == 0 && gameReceives(nestedOff, both) &&
        gameReceives(pendingLine(nested, nestedOff), both), "an explicit outer env retains its quoted assignment across a Gamescope off/on cycle");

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

  /* (2.6.12) the game's card is the one that shows the image: a saved card that is not the 3D monitor's is not applied */
  for (const integ::TarjetaJuego &tj : integ::tarjetasParaJuego()) {
    if (tj.pci == integ::pciJuego() || integ::pciJuego().empty()) continue;
    integ::Ajustes a = integ::deFabrica();
    a["juego_tarjeta"] = tj.pci;
    const std::string ln = integ::linea(a, "");
    check(!has(ln, "DXVK_FILTER_DEVICE_NAME=") && !has(ln, "MESA_VK_DEVICE_SELECT="),
          "a saved card other than the 3D monitor's does not move the game", ln);
  }
  /* (2.6.20) a card chosen to DRAW on (`tarjeta_render`, the Offload section's «Tarjeta de render») does move it: the line
     says so unless it is where the game goes by itself. Chosen for everybody, a game takes it; a game's own rules over it,
     the card that shows it included; and a card that is not in the computer is the same as none */
  for (const integ::TarjetaJuego &tj : integ::tarjetasParaJuego()) {
    integ::Ajustes a = integ::deFabrica();
    a["tarjeta_render"] = tj.pci;
    const std::string ln = integ::linea(a, "");
    check(integ::renderCard(a) == tj.pci, "the card chosen to draw on is the one the game goes to", integ::renderCard(a));
    check(tj.predeterminada ? !has(ln, "MESA_VK_DEVICE_SELECT=") : has(ln, ("MESA_VK_DEVICE_SELECT=" + tj.ids).c_str()),
          "and the line says it, unless it is where the game goes with nothing said", ln);
    Estado all;
    all.todos = integ::deFabrica();
    integ::fijar(all, "", "tarjeta_render", tj.pci);
    check(integ::renderCard(integ::efectivo(all, "150")) == tj.pci, "chosen for everybody, every game takes it");
    integ::fijar(all, "150", "tarjeta_render", "");
    check(integ::renderCard(integ::efectivo(all, "150")) == integ::pciJuego() && all.juegos["150"].propios.count("tarjeta_render") == (tj.pci.empty() ? 0u : 1u),
          "a game's own choice of the card that shows it rules over everybody's");
    check(integ::renderCard(integ::efectivo(all, "151")) == tj.pci, "and the other games are not touched by it");
  }
  {
    integ::Ajustes a = integ::deFabrica();
    check(integ::renderCard(a) == integ::pciJuego(), "nothing chosen: the card that shows the game, as since 2.6.12");
    a["tarjeta_render"] = "0000:ff:1f.7";
    check(integ::renderCard(a) == integ::pciJuego(), "a card that is not in this computer is the same as none");
    const std::string ln = integ::linea(a, ""), plain = integ::linea(integ::deFabrica(), "");
    check(ln == plain, "and it leaves the line as it was", ln);
  }

  /* (2.6.17) one decision for the line (launch_decision.h): who generates a game's frames decides MAKO and gamescope's way */
  {
    using launchdecision::Generator;
    Estado w;
    w.todos = integ::deFabrica();
    integ::fijar(w, "", "gamescope", "1");
    w.juegos["200"].nfExe = "Woven-Win64-Shipping.exe";
    w.juegos["210"].nfExe = "Plain-Win64-Shipping.exe";
    /* (2.7.5) a game nobody chose anything for: Weft in x0 (weft_profile.h) */
    check(integ::generatorOf(w, "200") == Generator::Weft, "a game nobody chose a generator for gets Weft");
    weftprofile::Game chosen, other;
    chosen.selected = true;
    check(weftprofile::store("Woven-Win64-Shipping.exe", chosen) && weftprofile::store("Plain-Win64-Shipping.exe", other) &&
              integ::generatorOf(w, "200") == Generator::Weft && integ::generatorOf(w, "210") != Generator::Weft,
          "Weft chosen in a game is that game's generator, and a game that left it does not get it back");
    std::string ln = integ::linea(integ::paraLinea(w, "200"), "");
    check(has(ln, "__NV_DISABLE_EXPLICIT_SYNC=1") && !has(ln, "DISABLE_GAMESCOPE_WSI") && !has(ln, "ENABLE_MAKO") && has(ln, "spatialhub game"),
          "Weft inside gamescope: the WSI layer, no MAKO, and the launcher in front", ln);
    check(integ::leerLinea(ln, r, Generator::Weft) && !r.faltaWsi && r.ajustes["otros"].empty(), "read back for Weft, that line is whole and nothing of it is the user's", r.ajustes["otros"]);
    check(integ::leerLinea(ln, r) && !r.faltaWsi, "(3.0.4) read back for a game where nothing generates, it is whole too: the same WSI layer");
    const std::string plain = integ::linea(integ::paraLinea(w, "210"), "");
    check(has(plain, "__NV_DISABLE_EXPLICIT_SYNC=1") && !has(plain, "GAMESCOPE_WSI") && !has(plain, "ENABLE_MAKO"),
          "(3.0.4) without Weft and with nothing generating: the WSI layer, no DISABLE_GAMESCOPE_WSI, and MAKO out", plain);
    const auto pending = integ::porEscribir(w, {"200", "210"}, {{"200", ln}, {"210", plain}});
    check(pending.empty(), "both lines are up to date", pending.empty() ? std::string() : pending.begin()->second);
    const std::string before = "gamescope -f --force-grab-cursor -- env ODYSSEYVK=1 ENABLE_MAKO=1 DISABLE_GAMESCOPE_WSI=1 spatialhub game %command%";
    const auto stale = integ::porEscribir(w, {"200"}, {{"200", before}});
    check(stale.count("200") && stale.at("200") == ln, "a line from before (Xwayland, MAKO asleep) is written again for the WSI layer", stale.count("200") ? stale.at("200") : std::string());
    integ::fijar(w, "210", "neural_forge", "1");
    ln = integ::linea(integ::paraLinea(w, "210"), "");
    check(has(ln, "__NV_DISABLE_EXPLICIT_SYNC=1") && !has(ln, "ENABLE_MAKO"), "Neural Forge inside gamescope: the WSI layer, and never MAKO with it", ln);
    integ::fijar(w, "210", "neural_forge", "0");
    integ::fijar(w, "210", "hdr_gamescope", "1");
    ln = integ::linea(integ::paraLinea(w, "210"), "");
    check(has(ln, "--hdr-enabled") && has(ln, "__NV_DISABLE_EXPLICIT_SYNC=1") && !has(ln, "ENABLE_MAKO"), "gamescope's HDR: the WSI layer, and never MAKO with it", ln);
    integ::fijar(w, "210", "hdr_gamescope", "0");
    integ::fijar(w, "210", "otros", "ENABLE_GAMESCOPE_WSI=1");
    ln = integ::linea(integ::paraLinea(w, "210"), "");
    check(integ::wsiSaid(integ::efectivo(w, "210")) == launchdecision::Said::Wsi && !has(ln, "ENABLE_MAKO") && !has(ln, "DISABLE_GAMESCOPE_WSI"),
          "the game's own ENABLE_GAMESCOPE_WSI=1 keeps the layer, and MAKO out of it", ln);
    /* (2.6.32) a hand-written way to Xwayland: dropped from the line with Weft or Neural Forge, kept with MAKO or neither */
    integ::fijar(w, "200", "otros", "DISABLE_GAMESCOPE_WSI=1 MANGOHUD=1");
    integ::fijar(w, "210", "otros", "DISABLE_GAMESCOPE_WSI=1 MANGOHUD=1");
    ln = integ::linea(integ::paraLinea(w, "200"), "");
    check(!has(ln, "DISABLE_GAMESCOPE_WSI") && has(ln, "__NV_DISABLE_EXPLICIT_SYNC=1") && has(ln, "MANGOHUD=1") && !has(ln, "ENABLE_MAKO") &&
              w.juegos["200"].propios["otros"] == "DISABLE_GAMESCOPE_WSI=1 MANGOHUD=1" && !integ::ignoredWsiWords(integ::paraLinea(w, "200")).empty(),
          "the game's own DISABLE_GAMESCOPE_WSI=1 with Weft: left out of the line, kept in its other parameters", ln);
    check(integ::leerLinea("gamescope -- env __NV_DISABLE_EXPLICIT_SYNC=1 DISABLE_GAMESCOPE_WSI=1 spatialhub game %command%", r, Generator::Weft) && r.faltaWsi &&
              has(r.ajustes["otros"], "DISABLE_GAMESCOPE_WSI=1"),
          "a Weft line that still carries it is the user's, and is written again", r.ajustes["otros"]);
    const auto mended = integ::porEscribir(w, {"200"}, {{"200", "gamescope -- env __NV_DISABLE_EXPLICIT_SYNC=1 DISABLE_GAMESCOPE_WSI=1 MANGOHUD=1 spatialhub game %command%"}});
    check(mended.count("200") && mended.at("200") == ln, "so Steam's line from before is written again without it", mended.count("200") ? mended.at("200") : std::string());
    check(integ::porEscribir(w, {"200"}, {{"200", ln}}).empty(), "and the new one is left alone");
    ln = integ::linea(integ::paraLinea(w, "210"), "");
    check(!has(ln, "DISABLE_GAMESCOPE_WSI") && has(ln, "__NV_DISABLE_EXPLICIT_SYNC=1") && has(ln, "MANGOHUD=1") && !integ::ignoredWsiWords(integ::paraLinea(w, "210")).empty(),
          "(3.0.4) without Weft or Neural Forge, and nothing generating, it is left out too", ln);
    integ::fijar(w, "210", "otros", "DISABLE_GAMESCOPE_WSI=1 ENABLE_LSFG=1");
    ln = integ::linea(integ::paraLinea(w, "210"), "");
    check(has(ln, "DISABLE_GAMESCOPE_WSI=1") && has(ln, "ENABLE_LSFG=1") && !has(ln, "__NV_DISABLE_EXPLICIT_SYNC") && integ::ignoredWsiWords(integ::paraLinea(w, "210")).empty(),
          "(3.0.4) with lsfg-vk turned on in the game it is kept: Xwayland", ln);
    integ::fijar(w, "210", "otros", "DISABLE_GAMESCOPE_WSI=1 MANGOHUD=1");
    integ::fijar(w, "210", "neural_forge", "1");
    ln = integ::linea(integ::paraLinea(w, "210"), "");
    check(!has(ln, "DISABLE_GAMESCOPE_WSI") && has(ln, "__NV_DISABLE_EXPLICIT_SYNC=1") && has(ln, "MANGOHUD=1") && !has(ln, "ENABLE_MAKO"),
          "with Neural Forge it is left out of the line", ln);
    integ::fijar(w, "210", "otros", "ENABLE_GAMESCOPE_WSI=0");
    ln = integ::linea(integ::paraLinea(w, "210"), "");
    check(!has(ln, "GAMESCOPE_WSI") && has(ln, "__NV_DISABLE_EXPLICIT_SYNC=1"), "and ENABLE_GAMESCOPE_WSI=0 the same", ln);
    {
      integ::Ajustes m = integ::efectivo(w, "210");
      m[integ::kGeneratorKey] = "mako-fg", m["otros"] = "DISABLE_GAMESCOPE_WSI=1";
      ln = integ::linea(m, "");
      check(has(ln, "DISABLE_GAMESCOPE_WSI=1") && integ::ignoredWsiWords(m).empty(), "with Neural Forge and MAKO generating it is kept", ln);
    }
    integ::fijar(w, "210", "neural_forge", "0");
    integ::fijar(w, "200", "otros", "");
    integ::fijar(w, "210", "otros", "");
    integ::fijar(w, "210", "gamescope", "0");
    integ::fijar(w, "200", "gamescope", "0");
    ln = integ::linea(integ::paraLinea(w, "200"), "");
    check(!has(ln, "ENABLE_MAKO") && !has(ln, "GAMESCOPE_WSI") && !has(ln, "__NV_DISABLE_EXPLICIT_SYNC"), "Weft outside gamescope: no MAKO and nothing of gamescope's", ln);
    check(has(integ::linea(integ::paraLinea(w, "210"), ""), "ENABLE_MAKO=1") == mako::instalado(), "and another game outside gamescope, with MAKO if it is installed");
    /* (3.0.4) NINJA GAIDEN 2 Black, 6 Dec 2026: outside gamescope its other parameters still carried what a launch inside gamescope
       had left, and ENABLE_GAMESCOPE_WSI=1 loaded gamescope's layer without gamescope: «Gamescope WSI Layer Error», a white window */
    integ::fijar(w, "210", "otros", "ENABLE_GAMESCOPE_WSI=1 __NV_DISABLE_EXPLICIT_SYNC=1");
    integ::fijar(w, "210", "neural_forge", "1");
    ln = integ::linea(integ::paraLinea(w, "210"), "");
    check(!has(ln, "GAMESCOPE_WSI") && !has(ln, "__NV_DISABLE_EXPLICIT_SYNC") && !has(ln, "gamescope") && has(ln, "NEURAL_FORGE_ENABLE=1") &&
              w.juegos["210"].propios["otros"] == "ENABLE_GAMESCOPE_WSI=1 __NV_DISABLE_EXPLICIT_SYNC=1" && integ::ignoredWsiWords(integ::paraLinea(w, "210")).size() == 2,
          "outside gamescope with Neural Forge: ENABLE_GAMESCOPE_WSI and the sync variable left out of the line, kept in its parameters", ln);
    const std::string ng2 = "ODYSSEYVK=1 NEURAL_FORGE_ENABLE=1 ENABLE_MAKO=1 ODYSSEYVK_FIFO=1 ENABLE_GAMESCOPE_WSI=1 __NV_DISABLE_EXPLICIT_SYNC=1 spatialhub game %command%";
    check(integ::leerLinea(ng2, r) && r.faltaWsi, "that Steam line, read back, is to be written again");
    const auto ng2pending = integ::porEscribir(w, {"210"}, {{"210", ng2}});
    check(ng2pending.count("210") && !has(ng2pending.at("210"), "GAMESCOPE_WSI") && !has(ng2pending.at("210"), "__NV_DISABLE_EXPLICIT_SYNC") &&
              has(ng2pending.at("210"), "NEURAL_FORGE_ENABLE=1"), "and is written again without them", ng2pending.count("210") ? ng2pending.at("210") : std::string());
    integ::fijar(w, "210", "neural_forge", "0");
    integ::fijar(w, "200", "otros", "ENABLE_GAMESCOPE_WSI=1");
    ln = integ::linea(integ::paraLinea(w, "200"), "");
    check(!has(ln, "GAMESCOPE_WSI"), "and with Weft outside gamescope the same", ln);
    {
      integ::Ajustes m = integ::efectivo(w, "210");
      m[integ::kGeneratorKey] = "mako-fg", m["otros"] = "ENABLE_GAMESCOPE_WSI=1 DISABLE_GAMESCOPE_WSI=1 __NV_DISABLE_EXPLICIT_SYNC=1";
      ln = integ::linea(m, "");
      check(!has(ln, "ENABLE_GAMESCOPE_WSI") && has(ln, "DISABLE_GAMESCOPE_WSI=1") && has(ln, "__NV_DISABLE_EXPLICIT_SYNC=1"),
            "with MAKO generating outside gamescope its own WSI variables stay, except ENABLE_GAMESCOPE_WSI", ln);
    }
    integ::fijar(w, "200", "otros", "");
    integ::fijar(w, "210", "otros", "");
    /* the generator named in the settings is the one the line is made for (what paraLinea leaves there) */
    integ::Ajustes a = integ::efectivo(w, "");
    a[integ::kGeneratorKey] = "mako-fg", a["neural_forge"] = "1", a["hdr_gamescope"] = "1";
    ln = integ::linea(a, "");
    check(has(ln, "DISABLE_GAMESCOPE_WSI=1") && !has(ln, "__NV_DISABLE_EXPLICIT_SYNC"), "MAKO generating: Xwayland, even with Neural Forge and gamescope's HDR", ln);
    a[integ::kGeneratorKey] = "lsfg", a["neural_forge"] = "0", a["hdr_gamescope"] = "0";
    check(has(integ::linea(a, ""), "DISABLE_GAMESCOPE_WSI=1"), "and LSFG the same");
  }

  /* (2.6.20) where the effects run: the viewer by default, the game's layer when chosen for it, kept per game */
  {
    Estado fx;
    fx.todos = integ::deFabrica();
    const std::string cfg = integ::rutaCapaEfectos("300");
    check(cfg == home + "/.config/spatialhub/effects/layer/300.conf" && launchdecision::isEffectsLayerConfig(cfg), "the layer config lives in the effects folder", cfg);
    check(integ::efectivo(fx, "300")["efectos_juego"] == "0", "by default the effects run in the viewer");
    std::string ln = integ::linea(integ::paraLinea(fx, "300"), "");
    check(!has(ln, "CONFIG_FILE") && !has(ln, "ENABLE_VKDAEDALUS") && !has(ln, "ENABLE_VKBASALT"), "and the line carries no effects layer", ln);
    integ::fijar(fx, "300", "efectos_juego", "1");
    std::string err;
    check(integ::guardar(fx, &err), "saved", err);
    const Estado back = integ::cargar();
    check(integ::efectivo(back, "300")["efectos_juego"] == "1" && integ::efectivo(back, "301")["efectos_juego"] == "0" && integ::efectivo(back, "")["efectos_juego"] == "0",
          "the choice is kept for that game alone");
    Estado reset = back;
    integ::comoTodos(reset, "300");
    check(integ::efectivo(reset, "300")["efectos_juego"] == "1", "Integraciones' «like all» keeps where its effects run");
    /* the line, for each layer (named as paraLinea leaves it, so that it does not depend on what this machine has) */
    integ::Ajustes a = integ::efectivo(back, "300");
    a[integ::kEffectsConfigKey] = cfg;
    a[integ::kEffectsLayerKey] = "vkdaedalus";
    ln = integ::linea(a, "");
    check(has(ln, ("ENABLE_VKDAEDALUS=1 VKDAEDALUS_CONFIG_FILE=" + cfg).c_str()) && !has(ln, "VKBASALT") && has(ln, "spatialhub game"),
          "in the game with vkDaedalus: its layer, our config and the launcher, which writes it at launch", ln);
    integ::Leida r;
    check(integ::leerLinea(ln, r) && r.ajustes["efectos_juego"] == "1" && r.ajustes["vkdaedalus"] == "0" && r.ajustes["otros"].empty(),
          "read back: the effects go in the game, and the layer is not taken for its own switch", r.ajustes["otros"]);
    integ::Ajustes again = integ::efectivo(fx, "");
    for (const auto &[k, v] : r.ajustes) again[k] = v;
    again[integ::kEffectsConfigKey] = cfg, again[integ::kEffectsLayerKey] = "vkdaedalus";
    check(integ::linea(again, "") == ln, "and it makes the same line again", integ::linea(again, ""));
    a["vkdaedalus"] = "1";
    check(integ::linea(a, "") == ln, "with vkDaedalus's own switch on too, the same line (one ENABLE_VKDAEDALUS)", integ::linea(a, ""));
    a["vkdaedalus"] = "0", a["vkdaedalus_run"] = "1";
    ln = integ::linea(a, "");
    check(has(ln, ("VKDAEDALUS_CONFIG_FILE=" + cfg).c_str()) && !has(ln, "ENABLE_VKDAEDALUS") && has(ln, "vkdaedalus-run"), "with vkdaedalus-run, only its config", ln);
    check(integ::leerLinea(ln, r) && r.ajustes["efectos_juego"] == "1" && r.ajustes["vkdaedalus_run"] == "1", "and read back the same");
    a["vkdaedalus_run"] = "0", a["vkbasalt"] = "1", a[integ::kEffectsLayerKey] = "vkbasalt";
    ln = integ::linea(a, "");
    check(has(ln, ("ENABLE_VKBASALT=1 VKBASALT_CONFIG_FILE=" + cfg).c_str()) && !has(ln, "VKDAEDALUS") && ln.find("ENABLE_VKBASALT") == ln.rfind("ENABLE_VKBASALT"),
          "the game's own vkBasalt: our config in it, once, and never vkDaedalus as well", ln);
    a["vkbasalt"] = "0", a[integ::kEffectsLayerKey] = "";
    ln = integ::linea(a, "");
    check(!has(ln, "CONFIG_FILE") && !has(ln, "ENABLE_VKDAEDALUS") && !has(ln, "ENABLE_VKBASALT"), "without either layer installed, nothing goes in and the viewer keeps them", ln);
    /* what this machine has: the line Steam would get, and that it is up to date once written */
    const bool any = integ::instalado("vkdaedalus") || integ::instalado("vkbasalt");
    ln = integ::linea(integ::paraLinea(back, "300"), "");
    check(has(ln, ("_CONFIG_FILE=" + cfg).c_str()) == any, any ? "this machine has a layer: the line carries the effects" : "this machine has no layer: the line carries none", ln);
    check(integ::porEscribir(back, {"300"}, {{"300", ln}}).empty(), "and once written it is up to date");
    const auto other = integ::porEscribir(back, {"301"}, {{"301", ln}});
    check(!any || (other.count("301") && !has(other.at("301"), "CONFIG_FILE")), "the same line in a game left in the viewer is written again without the layer",
          other.count("301") ? other.at("301") : std::string());
  }

  /* (2.6.25) Neural Forge's second card: Automatic as it comes, what each choice leaves in the line, a game's own, what a file
     from before says, and a line read for the first time. The layer is a file of this test's, named by its manifest */
  {
    using launchdecision::NfApplied;
    using launchdecision::NfMode;
    const std::string gpu = "10de:ffff@0000:7f:00.0";   /* a card no machine has: the line carries what it is given */
    const std::string card = "NEURAL_FORGE_OFFLOAD_GPU=" + gpu;
    const std::string layers = home + "/.local/share/vulkan/implicit_layer.d", lib = home + "/nf/libneural_forge_layer.so";
    std::filesystem::create_directories(layers);
    std::filesystem::create_directories(home + "/nf");
    const auto layerIs = [&](const std::string &bytes) { std::ofstream(lib, std::ios::binary | std::ios::trunc) << bytes; };
    const std::string before47 = "NEURAL_FORGE_ENABLE NEURAL_FORGE_TARGET_EXE NEURAL_FORGE_OFFLOAD_GPU the second GPU covers only before DLSS";
    const std::string with47 = "NEURAL_FORGE_ENABLE NEURAL_FORGE_TARGET_EXE NEURAL_FORGE_OFFLOAD_GPU NEURAL_FORGE_OFFLOAD_TRIAL NEURAL_FORGE_OFFLOAD_PACING "
                               "second_gpu_present before and after DLSS, its edits applied one frame later";
    check(integ::neuralForgeLayerPath().empty() && !integ::neuralForgeLayer().known, "no layer of Neural Forge's in this home");
    Estado n;
    n.todos = integ::deFabrica();
    check(n.todos["nf_offload"] == "auto" && n.todos["nf_trial"] == "auto", "as it comes: Automatic");
    integ::fijar(n, "", "neural_forge", "1");
    std::string ln = integ::linea(integ::efectivo(n, ""), "", gpu);
    check(has(ln, "NEURAL_FORGE_ENABLE=1") && !has(ln, "NEURAL_FORGE_OFFLOAD"), "Automatic without knowing the layer: the game's card, nothing in the line", ln);
    check(integ::nfInput(integ::efectivo(n, "")).mode == NfMode::Auto &&
              launchdecision::nfSecondCard(integ::nfInput(integ::efectivo(n, ""))).notes == launchdecision::kNfNoTrial, "and the decision says why");

    layerIs(before47);
    std::ofstream(layers + "/neural_forge_layer.json") << "{ \"layer\": { \"library_path\": \"" << lib << "\", \"enable_environment\": { \"NEURAL_FORGE_ENABLE\": \"1\" } } }";
    check(integ::neuralForgeLayerPath() == lib, "the layer's library, from the manifest NEURAL_FORGE_ENABLE turns on", integ::neuralForgeLayerPath());
    launchdecision::NfLayer layer = integ::neuralForgeLayer();
    check(layer.known && layer.offload && !layer.trial && !layer.secondPresent && !layer.afterDlss, "a layer from before 4.7.0: a second card, no trial");
    ln = integ::linea(integ::efectivo(n, ""), "", gpu);
    check(!has(ln, "NEURAL_FORGE_OFFLOAD"), "Automatic with a layer that cannot compare the cards: still the game's card", ln);

    layerIs(with47);
    layer = integ::neuralForgeLayer();
    check(layer.known && layer.trial && layer.secondPresent && layer.afterDlss && layer.pacing, "the layer changed: read again, 4.7.0");
    check(!layer.sink, "4.7.0 cannot hand its finished frame to the viewer");
    layerIs(with47 + " NEURAL_FORGE_SECOND_GPU_SINK");
    check(integ::neuralForgeLayer().sink, "4.8 (3.5.6): the finished frame goes to the viewer");
    layerIs(with47);
    layer = integ::neuralForgeLayer();
    const std::string automatic = integ::linea(integ::efectivo(n, ""), "", gpu);
    check(has(automatic, ("NEURAL_FORGE_ENABLE=1 " + card + " ").c_str()) && !has(automatic, "NEURAL_FORGE_OFFLOAD_TRIAL"),
          "Automatic where Neural Forge compares: the card named and its trial left on", automatic);
    check(integ::linea(integ::efectivo(n, "40"), "", gpu) == automatic, "a game that says nothing gets Automatic too");
    Estado off = n;
    integ::fijar(off, "", "neural_forge", "0");
    check(off.todos["nf_offload"] == "auto" && !has(integ::linea(integ::efectivo(off, ""), "", gpu), "NEURAL_FORGE"),
          "without Neural Forge nothing of it goes in, and Automatic stays chosen");

    /* the choices of the row */
    integ::fijar(n, "", "nf_offload", "0");
    check(!has(integ::linea(integ::efectivo(n, ""), "", gpu), "NEURAL_FORGE_OFFLOAD"), "the game's card: nothing of the second one");
    integ::fijar(n, "", "nf_offload", "1");
    check(integ::linea(integ::efectivo(n, ""), "", gpu) == automatic, "the second card by hand with its trial on: the line `nf_offload = 1` always wrote");
    integ::fijar(n, "", "nf_trial", "off");
    const std::string kept = integ::linea(integ::efectivo(n, ""), "", gpu);
    check(has(kept, (card + " NEURAL_FORGE_OFFLOAD_TRIAL=off ").c_str()), "round trip, kept there: the trial off, right after the card", kept);
    const launchdecision::NfDecision shows = launchdecision::nfSecondCard(integ::nfInput(integ::efectivo(n, ""), true, 3));
    integ::fijar(n, "", "nf_trial", "auto");
    check(shows.offloadGpu && shows.secondPresent && !shows.trialOff && shows.applied == NfApplied::SecondShows &&
              integ::linea(integ::efectivo(n, ""), "", gpu) == automatic,
          "the second card showing the frame is Neural Forge's own setting: the line only names the card");
    integ::fijar(n, "", "nf_trial", "off");
    integ::fijar(n, "", "nf_offload", "auto");
    check(integ::linea(integ::efectivo(n, ""), "", gpu) == automatic, "back to Automatic: its trial is on whatever was left in nf_trial");
    integ::fijar(n, "", "nf_trial", "auto");

    /* read back */
    integ::Leida r;
    check(integ::leerLinea(kept, r) && r.ajustes["nf_offload"] == "1" && r.ajustes["nf_trial"] == "off" && r.nfGpu == gpu && r.ajustes["otros"].empty(),
          "read back: the card, and the trial off as ours", r.ajustes["otros"]);
    integ::Ajustes again = integ::deFabrica();
    for (const auto &[k, v] : r.ajustes) again[k] = v;
    check(integ::linea(again, r.nfExe, r.nfGpu) == kept, "and it makes the same line again", integ::linea(again, r.nfExe, r.nfGpu));
    check(integ::leerLinea(automatic, r) && r.ajustes["nf_offload"] == "1" && r.ajustes["nf_trial"] == "auto" && r.ajustes["otros"].empty(), "the card alone: the trial as Neural Forge has it");
    check(integ::leerLinea("NEURAL_FORGE_ENABLE=1 NEURAL_FORGE_OFFLOAD_TRIAL=off %command%", r) && r.ajustes["nf_offload"] == "0" && !r.ajustes.count("nf_trial") &&
              r.ajustes["otros"] == "NEURAL_FORGE_OFFLOAD_TRIAL=off", "the trial's variable without the card is the user's", r.ajustes["otros"]);
    check(integ::leerLinea("NEURAL_FORGE_ENABLE=1 NEURAL_FORGE_OFFLOAD_GPU=1 NEURAL_FORGE_OFFLOAD_TRIAL=on %command%", r) && r.ajustes["nf_trial"] == "auto" &&
              r.nfGpu == "1" && r.ajustes["otros"] == "NEURAL_FORGE_OFFLOAD_TRIAL=on", "a test's «on» stays with the user's variables", r.ajustes["otros"]);
    check(integ::leerLinea("NEURAL_FORGE_ENABLE=1 NEURAL_FORGE_OFFLOAD_GPU=same NEURAL_FORGE_OFFLOAD_TRIAL=0 %command%", r) && r.ajustes["nf_trial"] == "off" && r.nfGpu == "same",
          "«0» turns the trial off like «off»");

    /* a game's own, over everybody's */
    Estado g;
    g.todos = integ::deFabrica();
    integ::fijar(g, "", "neural_forge", "1");
    for (const char *id : {"400", "410", "420", "430"}) g.juegos[id].nfGpu = gpu;
    integ::fijar(g, "410", "nf_offload", "0");
    integ::fijar(g, "420", "nf_offload", "1");
    integ::fijar(g, "420", "nf_trial", "off");
    const auto gameLine = [&](const char *id) { return integ::linea(integ::paraLinea(g, id), integ::exeDe(g, id), integ::gpuDe(g, id)); };
    check(has(gameLine("400"), card.c_str()) && !has(gameLine("400"), "OFFLOAD_TRIAL"), "everybody's Automatic reaches a game that says nothing", gameLine("400"));
    check(!has(gameLine("410"), "NEURAL_FORGE_OFFLOAD") && g.juegos["410"].propios.count("nf_offload"), "a game on its own card, as its own", gameLine("410"));
    check(has(gameLine("420"), (card + " NEURAL_FORGE_OFFLOAD_TRIAL=off").c_str()) && g.juegos["420"].propios.count("nf_trial"), "a game kept on the second card", gameLine("420"));
    integ::fijar(g, "420", "nf_offload", "auto");
    integ::fijar(g, "420", "nf_trial", "auto");
    check(!g.juegos["420"].propios.count("nf_offload") && !g.juegos["420"].propios.count("nf_trial") && gameLine("420") == gameLine("400"),
          "back to Automatic it is everybody's again");
    integ::fijar(g, "430", "nf_offload", "1");
    integ::fijar(g, "430", "neural_forge", "0");
    check(g.juegos["430"].propios["nf_offload"] == "0" && !has(gameLine("430"), "NEURAL_FORGE"), "a card named by hand leaves with Neural Forge, as since 1.18");
    layerIs(before47);
    check(!has(gameLine("400"), "NEURAL_FORGE_OFFLOAD"), "the layer goes back to one without the trial: Automatic takes the card out of the line", gameLine("400"));
    integ::fijar(g, "420", "nf_offload", "1");
    check(has(gameLine("420"), card.c_str()), "and a card named by hand stays in it, whatever the layer", gameLine("420"));
    layerIs(with47);

    /* what a version before this one saved: 0 and 1 mean what they meant, and Automatic is only for what says nothing */
    {
      const std::string conf = integ::rutaConf();
      std::filesystem::create_directories(std::filesystem::path(conf).parent_path());
      std::ofstream(conf) << "[todos]\nneural_forge = 1\nnf_offload = 1\n\n[500]\nnf_offload = 0\n.nf_gpu = " << gpu << "\n\n[510]\n.nf_gpu = " << gpu << "\n";
      Estado was = integ::cargar();
      check(was.todos["nf_offload"] == "1" && was.todos["nf_trial"] == "auto" && integ::nfInput(integ::efectivo(was, "510")).mode == NfMode::RoundTrip,
            "a saved `nf_offload = 1` is still the second card named by hand");
      check(integ::linea(integ::paraLinea(was, "510"), "", integ::gpuDe(was, "510")) == integ::linea(integ::paraLinea(g, "400"), "", gpu),
            "and writes the line it always wrote: the card, nothing else", integ::linea(integ::paraLinea(was, "510"), "", integ::gpuDe(was, "510")));
      check(!has(integ::linea(integ::paraLinea(was, "500"), "", integ::gpuDe(was, "500")), "NEURAL_FORGE_OFFLOAD"), "a game saved with 0 stays on its own card");
      layerIs(before47);
      check(has(integ::linea(integ::paraLinea(was, "510"), "", integ::gpuDe(was, "510")), card.c_str()), "with an older layer too: a saved 1 never depended on the trial");
      layerIs(with47);
      const std::string old = integ::linea(integ::paraLinea(was, "510"), integ::exeDe(was, "510"), integ::gpuDe(was, "510"));
      check(integ::porEscribir(was, {"510"}, {{"510", old}}).empty(), "the line an earlier version wrote for it is up to date");
      std::ofstream(conf) << "[todos]\nneural_forge = 1\nnf_offload = 0\n\n[520]\nnf_offload = 1\n";
      was = integ::cargar();
      check(was.todos["nf_offload"] == "0" && integ::nfInput(integ::efectivo(was, "")).mode == NfMode::GameCard &&
                integ::nfInput(integ::efectivo(was, "520")).mode == NfMode::RoundTrip, "a saved 0 for everybody is still the game's card, and a game's 1 its own");
      std::ofstream(conf) << "[todos]\nneural_forge = 1\n";
      was = integ::cargar();
      check(was.todos["nf_offload"] == "auto" && integ::nfInput(integ::efectivo(was, "530")).mode == NfMode::Auto, "a file that says nothing: Automatic");
      std::string err;
      check(integ::guardar(was, &err) && integ::cargar().todos["nf_offload"] == "auto", "and it is saved as that", err);
    }

    /* Steam's line, seen for the first time or changed from outside, with Automatic */
    {
      Estado sy;
      sy.todos = integ::deFabrica();
      integ::fijar(sy, "", "neural_forge", "1");
      const std::string plain = "NEURAL_FORGE_ENABLE=1 spatialhub game %command%", named = "NEURAL_FORGE_ENABLE=1 NEURAL_FORGE_OFFLOAD_GPU=same spatialhub game %command%";
      integ::sincronizar(sy, {"600", "610"}, {{"600", plain}, {"610", named}});
      check(!sy.juegos["600"].propios.count("nf_offload") && integ::nfInput(integ::efectivo(sy, "600")).mode == NfMode::Auto,
            "a line seen for the first time without the card chose nothing: the game stays on Automatic");
      check(!sy.juegos["610"].propios.count("nf_offload") && sy.juegos["610"].nfGpu == "same" && has(integ::linea(integ::paraLinea(sy, "610"), "", integ::gpuDe(sy, "610")), "NEURAL_FORGE_OFFLOAD_GPU=same"),
            "one that names a card where Automatic names one too: still Automatic, with the card its line brought");
      integ::sincronizar(sy, {"610"}, {{"610", plain}});
      check(sy.juegos["610"].propios.count("nf_offload") && sy.juegos["610"].propios["nf_offload"] == "0", "the card taken out of the line by hand: the game's card, as its own");
      layerIs(before47);
      integ::sincronizar(sy, {"620", "630"}, {{"620", named}, {"630", plain}});
      check(sy.juegos["620"].propios.count("nf_offload") && sy.juegos["620"].propios["nf_offload"] == "1" && !sy.juegos["630"].propios.count("nf_offload"),
            "a card Automatic would not name is the game's own choice, and is kept");
      layerIs(with47);
    }

    /* the library named by hand, and not at all */
    ::setenv("ODYSSEYVK_NEURAL_FORGE_LAYER", "-", 1);
    check(integ::neuralForgeLayerPath().empty() && !integ::neuralForgeLayer().known, "ODYSSEYVK_NEURAL_FORGE_LAYER=-: no layer");
    ::setenv("ODYSSEYVK_NEURAL_FORGE_LAYER", lib.c_str(), 1);
    check(integ::neuralForgeLayer().trial, "and a path: that file");
    ::unsetenv("ODYSSEYVK_NEURAL_FORGE_LAYER");
  }

  std::filesystem::remove_all(home);
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all right");
  return failures ? 1 : 0;
}
