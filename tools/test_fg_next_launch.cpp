/* test_fg_next_launch.cpp — (3.2.18) a frame generation chosen with a game open: live, at the next launch or never (fg_next_launch.h),
   what it holds off and puts back (fg_next_launch_state.h), and which process is the game (game_exe.h). Run by
   tools/test_fg_next_launch.sh in a throwaway home; needs no game and no card. */
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

#include "../src/fg_next_launch_state.h"
#include "../src/game_exe.h"
#include "../src/idioma.h"

static int failed = 0;
#define CHECK(what) \
  do { \
    if (!(what)) std::printf("FAILED line %d: %s\n", __LINE__, #what), failed++; \
  } while (0)

static std::string valueOf(const std::string &appid, const char *key) {
  const integ::Ajustes a = integ::efectivo(integ::cargar(), appid);
  const auto it = a.find(key);
  return it == a.end() ? std::string() : it->second;
}
static void put(const std::string &path, const std::string &text) {
  std::ofstream f(path, std::ios::trunc);
  f << text;
}

int main() {
  using launchdecision::Generator;
  using launchdecision::Path;

  /* ---- which process is the game ---- */
  for (const char *wrapper : {"pv-adverb", "pv-bwrap", "srt-bwrap", "srt-logger", "pressure-vessel", "pressure-vessel-adverb", "steam-launch-wr", "reaper", "env", "sh", "bash",
                              "gamescope-wl", "Xwayland", "wineserver", "explorer.exe", "python3", "proton", "mako-fg-host", "steam-runtime-l"})
    CHECK(gameexe::isWrapper(wrapper));
  for (const char *game : {"AliceMadnessReturns.exe", "AliceMadnessRet", "Cyberpunk2077.exe", "environment.exe", "shadow.exe", "bashful", "Harold_Halibut.x86_64", "pvz.exe", ""})
    CHECK(!gameexe::isWrapper(game));
  CHECK(gameexe::elfBits(std::string("\x7f" "ELF\x01\x01\x01", 7)) == 32);
  CHECK(gameexe::elfBits(std::string("\x7f" "ELF\x02\x01\x01", 7)) == 64);
  CHECK(gameexe::elfBits("MZ\x90") == 0 && gameexe::elfBits("") == 0);

  /* ---- when a generator starts in the game as it runs ---- */
  {
    fgnext::Running r;   /* launched as a Weft game on gamescope's WSI layer, with HDR: Alice on 12 Dec */
    r.launched.known = true, r.launched.insideGamescope = true, r.launched.path = Path::Wsi, r.launched.makoOut = true, r.gamescopeHdr = true;
    CHECK(fgnext::whenFor(Generator::Weft, r).when == fgnext::When::Live);
    CHECK(fgnext::whenFor(Generator::None, r).when == fgnext::When::Live);
    CHECK(fgnext::whenFor(Generator::MakoFg, r).when == fgnext::When::NextLaunch && fgnext::whenFor(Generator::MakoFg, r).why == fgnext::Why::WsiHdr);
    CHECK(fgnext::whenFor(Generator::Lsfg, r).why == fgnext::Why::WsiHdr);
    r.gamescopeHdr = false, r.launched.neuralForge = true;
    CHECK(fgnext::whenFor(Generator::MakoFg, r).why == fgnext::Why::WsiNeuralForge);
    r.launched.neuralForge = false;
    CHECK(fgnext::whenFor(Generator::MakoFg, r).why == fgnext::Why::Wsi);
    r.makoInGame = true;   /* MAKO's layer in a game on the WSI layer (a launch by hand): never turned on live, it hung NINJA GAIDEN 2 */
    CHECK(fgnext::whenFor(Generator::MakoFg, r).when == fgnext::When::NextLaunch);
    r.launched.path = Path::Xwayland;   /* MAKO in the game, through Xwayland: live */
    CHECK(fgnext::whenFor(Generator::MakoFg, r).when == fgnext::When::Live);
    r.makoInGame = false;
    CHECK(fgnext::whenFor(Generator::MakoFg, r).why == fgnext::Why::MakoNotLoaded);
    fgnext::Running direct;   /* outside gamescope */
    direct.launched.known = true, direct.makoInGame = true;
    CHECK(fgnext::whenFor(Generator::MakoFg, direct).when == fgnext::When::Live);
    direct.makoInGame = false;
    CHECK(fgnext::whenFor(Generator::Lsfg, direct).when == fgnext::When::NextLaunch && fgnext::whenFor(Generator::Lsfg, direct).why == fgnext::Why::MakoNotLoaded);
    direct.bits = 32;   /* a 32-bit game, MAKO's 64-bit layer: never, loaded elsewhere or not */
    CHECK(fgnext::whenFor(Generator::MakoFg, direct).when == fgnext::When::Never && fgnext::whenFor(Generator::MakoFg, direct).why == fgnext::Why::Game32);
    CHECK(fgnext::whenFor(Generator::Weft, direct).when == fgnext::When::Live);
    direct.mako32 = true, direct.makoInGame = true;
    CHECK(fgnext::whenFor(Generator::MakoFg, direct).when == fgnext::When::Live);
    direct.bits = 64, direct.mako32 = false;
    CHECK(fgnext::whenFor(Generator::MakoFg, direct).when == fgnext::When::Live);
    for (int code = 1; code <= 5; code++) CHECK(fgnext::reason(fgnext::whyOf(code))[0] != 0);
    CHECK(fgnext::reason(fgnext::Why::None)[0] == 0 && fgnext::whyOf(9) == fgnext::Why::None);
    CHECK(fgnext::whenForGame(Generator::MakoFg, 32, false).when == fgnext::When::Never);
    CHECK(fgnext::whenForGame(Generator::MakoFg, 0, false).when == fgnext::When::Live);    /* never seen running: nothing ruled out */
    CHECK(fgnext::whenForGame(Generator::MakoFg, 32, true).when == fgnext::When::Live);
    CHECK(fgnext::whenForGame(Generator::Weft, 32, false).when == fgnext::When::Live);
  }

  /* ---- the game's executable: a wrapper's name is never noted, and one noted before is passed over ---- */
  const std::string state = rutaEstadoOdyssey("juegos-exe");
  put(state, "# before 3.2.18\n19680 = pv-adverb\n730390 = Raji-Win64-Shipping.exe\n");
  CHECK(mako::exeDeJuego("19680", "AliceMadnessReturns.exe") == "AliceMadnessReturns.exe");
  CHECK(mako::exeDeJuego("19680").empty());
  CHECK(mako::exeDeJuego("730390") == "Raji-Win64-Shipping.exe");
  mako::apuntarExe("730390", "pv-adverb");
  CHECK(mako::exeDeJuego("730390") == "Raji-Win64-Shipping.exe");
  mako::apuntarExe("19680", "AliceMadnessReturns.exe");
  CHECK(mako::exeDeJuego("19680") == "AliceMadnessReturns.exe");
  CHECK(mako::appidDeExe("AliceMadnessReturns.exe") == "19680" && mako::appidDeExe("pv-adverb").empty() && mako::appidDeExe("").empty());

  /* ---- how many bits a game is, as the viewer noted it ---- */
  CHECK(fgnext::bitsOf("AliceMadnessReturns.exe") == 0);
  fgnext::noteBits("AliceMadnessReturns.exe", 32);
  fgnext::noteBits("Cyberpunk2077.exe", 64);
  fgnext::noteBits("Other.exe", 7);
  CHECK(fgnext::bitsOf("AliceMadnessReturns.exe") == 32 && fgnext::bitsOf("Cyberpunk2077.exe") == 64 && fgnext::bitsOf("Other.exe") == 0);

  /* ---- what waits for the game's next launch, and Weft going on meanwhile ---- */
  {
    weftprofile::Game was = weftprofile::parse("weft on x4 mailbox multiplier");
    CHECK(was.selected && was.on && was.multiplier == 4 && was.mailbox && !was.justInTime && was.target == 0);
    CHECK(weftprofile::words(was) == "weft on x4 mailbox multiplier");
    weftprofile::Game chosen = was;
    chosen.selected = false;   /* what the menu writes when MAKO FG is chosen: the game's line says `other` */
    CHECK(weftprofile::store("AliceMadnessReturns.exe", chosen));
    CHECK(!weftprofile::of("AliceMadnessReturns.exe").selected);
    CHECK(!fgnext::pendingOf("AliceMadnessReturns.exe").valid);
    CHECK(!fgnext::runningWeft("AliceMadnessReturns.exe").selected);   /* nothing noted: the settings rule */

    fgnext::Pending p;
    p.exe = "AliceMadnessReturns.exe", p.appid = "19680", p.pid = (long)::getpid(), p.start = fgnext::startOf((long)::getpid());
    p.wants = Generator::MakoFg, p.why = fgnext::Why::WsiHdr, p.running = was, p.weftRuns = true;
    CHECK(p.start > 0 && fgnext::mark(p));
    const fgnext::Pending got = fgnext::pendingOf("AliceMadnessReturns.exe");
    CHECK(got.valid && got.appid == "19680" && got.wants == Generator::MakoFg && got.why == fgnext::Why::WsiHdr && got.weftRuns);
    const weftprofile::Game runs = fgnext::runningWeft("AliceMadnessReturns.exe");
    CHECK(runs.selected && runs.on && runs.multiplier == 4 && runs.mailbox);          /* this run: Weft as it was */
    CHECK(!weftprofile::of("AliceMadnessReturns.exe").selected);                        /* the next launch: the choice */
    CHECK(fgnext::waiting().size() == 1);
    CHECK(!fgnext::pendingOf("Cyberpunk2077.exe").valid && weftprofile::of("Cyberpunk2077.exe").stored == false);   /* no other game touched */

    /* a run that is over: a child that has exited. Its line means nothing, and goes with the next write */
    const pid_t child = ::fork();
    if (child == 0) {
      ::pause();
      ::_exit(0);
    }
    fgnext::Pending gone = p;
    gone.exe = "Gone.exe", gone.pid = (long)child, gone.start = fgnext::startOf((long)child);
    CHECK(gone.start > 0 && fgnext::mark(gone) && fgnext::pendingOf("Gone.exe").valid && fgnext::waiting().size() == 2);
    ::kill(child, SIGKILL);
    int st = 0;
    ::waitpid(child, &st, 0);
    CHECK(!fgnext::pendingOf("Gone.exe").valid && fgnext::waiting().size() == 1);
    CHECK(fgnext::mark(p) && fgnext::loadPending().count("Gone.exe") == 0);
    fgnext::Pending wrong = p;   /* the same pid, another process (it started at another moment) */
    wrong.exe = "Reused.exe", wrong.start = p.start + 1;
    CHECK(fgnext::mark(wrong) && !fgnext::pendingOf("Reused.exe").valid);

    fgnext::clear("AliceMadnessReturns.exe");   /* the launcher's, at the next launch; or Weft chosen again */
    CHECK(!fgnext::pendingOf("AliceMadnessReturns.exe").valid && !fgnext::runningWeft("AliceMadnessReturns.exe").selected);
    fgnext::clear("Reused.exe");
    CHECK(fgnext::loadPending().empty() && !fileExists(fgnext::pendingPath()));
  }

  /* ---- what the next launch is decided with: the same calls as `spatialhub game` (arreglarEntornoDelJuego) ---- */
  {
    CHECK(fgmem::store("AliceMadnessReturns.exe", true));
    const std::string exe = mako::exeDeJuego("19680", "AliceMadnessReturns.exe");
    CHECK(exe == "AliceMadnessReturns.exe" && !weftprofile::makoStaysOut(exe));
    Generator g = launchdecision::generatorOf(weftprofile::makoStaysOut(exe), true, fgmem::choiceOf(exe) == 1, false);
    CHECK(g == Generator::MakoFg);
    launchdecision::Input in;
    in.generator = g, in.insideGamescope = true, in.hdrGamescope = false;
    launchdecision::Decision d = launchdecision::decide(in);
    CHECK(d.makoLoaded && !d.x0 && d.path == Path::Xwayland);
    /* a game the viewer noted as 32-bit, MAKO with its 64-bit layer: launched as if nothing generated in it, HDR and all */
    if (fgnext::whenForGame(g, fgnext::bitsOf(exe), false).when == fgnext::When::Never) g = Generator::None;
    CHECK(g == Generator::None);
    in.generator = g, in.hdrGamescope = true;
    d = launchdecision::decide(in);
    CHECK(!d.makoLoaded && d.path == Path::Wsi && d.hdrKept);
    /* before 3.2.18 the launcher asked about `pv-adverb`: no line, the default (Weft), MAKO out */
    CHECK(weftprofile::makoStaysOut("pv-adverb"));
  }

  /* ---- what MAKO's generation cannot work with: off while it is the game's, and back afterwards ---- */
  {
    integ::Estado e = integ::cargar();
    for (const char *game : {"19680", "730390"}) {
      integ::fijar(e, game, "gamescope", "1");
      integ::fijar(e, game, "hdr_gamescope", "1");
      integ::fijar(e, game, "hdr_juego", "1");
    }
    integ::fijar(e, "1091500", "hdr_juego", "1");   /* outside gamescope: the game's own HDR, which MAKO does not break */
    CHECK(integ::guardar(e));
    integ::quitarMarca();
    CHECK(valueOf("19680", "hdr_gamescope") == "1" && valueOf("19680", "hdr_juego") == "1" && valueOf("19680", "gamescope") == "1");

    fgnext::Settled s = fgnext::settle("19680", Generator::Weft);   /* Weft clashes with nothing */
    CHECK(s.off.empty() && s.back.empty() && !s.written && valueOf("19680", "hdr_gamescope") == "1" && !integ::hayMarca());

    s = fgnext::settle("19680", Generator::MakoFg);
    CHECK(s.off.size() == 1 && s.off[0] == optconflict::kHdrGamescope && s.back.empty() && s.written);
    CHECK(valueOf("19680", "hdr_gamescope") == "0" && valueOf("19680", "hdr_juego") == "0" && valueOf("19680", "gamescope") == "1");
    CHECK(fgnext::holds("19680", optconflict::kHdrGamescope) && !fgnext::holds("730390", optconflict::kHdrGamescope) && integ::hayMarca());
    CHECK(valueOf("730390", "hdr_gamescope") == "1" && valueOf("730390", "hdr_juego") == "1");   /* another game: as it was */
    CHECK(!fgnext::said(s, idioma::tr).empty());
    integ::quitarMarca();
    s = fgnext::settle("19680", Generator::MakoFg);   /* again: nothing more to do, nothing said */
    CHECK(s.off.empty() && !s.written && !integ::hayMarca() && fgnext::said(s, idioma::tr).empty());
    s = fgnext::settle("19680", Generator::Lsfg);     /* Lossless Scaling's, through MAKO's layer: the same pair */
    CHECK(s.off.empty() && fgnext::holds("19680", optconflict::kHdrGamescope));

    s = fgnext::settle("19680", Generator::None);     /* generation off: HDR back, for the next launch */
    CHECK(s.back.size() == 1 && s.back[0] == optconflict::kHdrGamescope && s.off.empty() && s.written && integ::hayMarca());
    CHECK(valueOf("19680", "hdr_gamescope") == "1" && valueOf("19680", "hdr_juego") == "1" && !fgnext::holds("19680", optconflict::kHdrGamescope));
    CHECK(!fileExists(fgnext::heldPath()));
    s = fgnext::settle("19680", Generator::Weft);
    CHECK(s.back.empty() && !s.written);

    /* held, and the user turns gamescope's HDR on again by hand: that one is theirs, the other goes back */
    fgnext::settle("19680", Generator::MakoFg);
    e = integ::cargar();
    integ::fijar(e, "19680", "hdr_gamescope", "1");
    CHECK(integ::guardar(e));
    s = fgnext::settle("19680", Generator::Weft);
    CHECK(valueOf("19680", "hdr_gamescope") == "1" && valueOf("19680", "hdr_juego") == "1" && !fgnext::holds("19680", optconflict::kHdrGamescope));

    /* outside gamescope the pair does not count: nothing is touched */
    s = fgnext::settle("1091500", Generator::MakoFg);
    CHECK(s.off.empty() && !s.written && valueOf("1091500", "hdr_juego") == "1" && !fileExists(fgnext::heldPath()));
    /* a game with HDR off: nothing to hold, nothing to put back later */
    e = integ::cargar();
    integ::fijar(e, "730390", "hdr_gamescope", "0");
    integ::fijar(e, "730390", "hdr_juego", "0");
    CHECK(integ::guardar(e));
    s = fgnext::settle("730390", Generator::MakoFg);
    CHECK(s.off.empty() && !fgnext::holds("730390", optconflict::kHdrGamescope));
    s = fgnext::settle("730390", Generator::Weft);
    CHECK(s.back.empty() && valueOf("730390", "hdr_gamescope") == "0");
    CHECK(fgnext::settle("", Generator::MakoFg).off.empty());   /* not a Steam game: nothing */
  }

  /* ---- who generates, as the game's files say ---- */
  if (mako::instalado()) {
    CHECK(fgnext::chosenFor("AliceMadnessReturns.exe") == Generator::MakoFg);   /* `other`, and left generating (generacion-juegos) */
    weftprofile::Game w = weftprofile::of("AliceMadnessReturns.exe");
    w.selected = true;
    CHECK(weftprofile::store("AliceMadnessReturns.exe", w) && fgnext::chosenFor("AliceMadnessReturns.exe") == Generator::Weft);
  } else {
    std::printf("(MAKO is not installed here: chosenFor with MAKO was not checked)\n");
  }
  CHECK(fgnext::chosenFor("") == Generator::None);

  std::printf(failed ? "test_fg_next_launch: %d FAILED\n" : "test_fg_next_launch: all passed\n", failed);
  return failed ? 1 : 0;
}
