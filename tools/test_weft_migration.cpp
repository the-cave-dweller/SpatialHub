// (3.0.12) every game to Weft, once (src/weft_migration.h), and the frame generation defaults (src/fg_defaults.h), in a throwaway
// home: MAKO profiles that generate (x3 adaptive, x2 LSFG in Mailbox), one that only scales, a launcher's, a game chosen as `other`,
// one already on Weft, generacion-juegos lines; then what each game ends up with, the backups, the mark, the notice once, a second
// run that does nothing, and MAKO chosen again afterwards being kept.
// Run through tools/test_weft_migration.sh, which builds it with the panel's objects and gives it its home.
#include "fg_defaults.h"
#include "fg_memory.h"
#include "mako.h"
#include "util.h"
#include "weft_migration.h"
#include "weft_profile.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

static int failures = 0;
static void check(bool ok, const std::string &message) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", message.c_str());
  if (!ok) failures++;
}
static std::string read(const std::string &p) {
  std::ifstream f(p);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

int main() {
  const std::string home = std::getenv("HOME") ? std::getenv("HOME") : "";
  if (home.find("/tmp") == std::string::npos) {
    std::fprintf(stderr, "run through tools/test_weft_migration.sh (a throwaway HOME)\n");
    return 2;
  }
  namespace fs = std::filesystem;
  fs::create_directories(home + "/.local/share/vulkan/implicit_layer.d");
  std::ofstream(home + "/.local/share/vulkan/implicit_layer.d/VkLayer_MAKO_render.json") << "{}\n";
  fs::create_directories(fs::path(mako::rutaConf()).parent_path());
  std::ofstream(mako::rutaConf()) << "version = 2\n\n[global]\nallow_fp16 = true\n\n"
                                     "[[profile]]\nactive_in = [ \"vkcube\", \"vkcubepp\" ]\nframe_generation_enabled = true\nmultiplier = 4\nname = \"test cube\"\n\n"
                                     "[[profile]]\nactive_in = \"Adaptive-Win64-Shipping.exe\"\nadaptive = true\nframe_generation_enabled = true\nmultiplier = 3\nname = \"A\"\n\n"
                                     "[[profile]]\nactive_in = \"Lossless.exe\"\nframe_generation_enabled = true\nframe_generation_model = \"lossless-scaling\"\nmailbox_presentation_compatibility = true\nmultiplier = 2\nname = \"B\"\n\n"
                                     "[[profile]]\nactive_in = \"Scaler.x86_64\"\nframe_generation_enabled = false\nscaling_enabled = true\nscaling_method = \"mako\"\nname = \"C\"\n\n"
                                     "[[profile]]\nactive_in = [\"/Launcher.exe\", \"/explorer.exe\"]\nframe_generation_enabled = true\nname = \"launchers\"\n";
  {
    weftprofile::Game other;   // MAKO chosen in it, Weft off and kept at x5 for when it comes back
    other.selected = false, other.on = false, other.multiplier = 5;
    check(weftprofile::store("Other.exe", other), "a game with MAKO chosen (`other`)");
    weftprofile::Game weft;
    weft.selected = true, weft.on = true, weft.multiplier = 4, weft.mailbox = true;
    check(weftprofile::store("Already-Weft.exe", weft), "a game already on Weft, x4 Mailbox");
  }
  fgmem::store("Adaptive-Win64-Shipping.exe", true), fgmem::store("NoProfile.exe", true), fgmem::store("Already-Weft.exe", true);
  const std::string serve = ajuste::rutaServeConf();
  fs::create_directories(fs::path(serve).parent_path());
  std::ofstream(serve, std::ios::app) << "fg_video_modelo = mako\n";

  check(weftmigration::due(), "due before it ran");
  const weftmigration::Report r = weftmigration::run();
  std::printf("     games %d, kept on %d, MAKO off %d, videos %d, error «%s»\n", r.games, r.kept, r.makoOff, r.videos ? 1 : 0, r.error.c_str());
  check(r.ran && r.error.empty(), "it ran without errors");
  const auto lines = weftprofile::load();
  const auto a = lines.find("Adaptive-Win64-Shipping.exe"), b = lines.find("Lossless.exe"), o = lines.find("Other.exe"), w = lines.find("Already-Weft.exe"),
             n = lines.find("NoProfile.exe");
  check(a != lines.end() && a->second.selected && a->second.on && a->second.multiplier == 3 && a->second.target == 3 && a->second.justInTime && a->second.presentDefault,
        "MAKO x3 adaptive → Weft on x3, adaptive, just in time (by default)");
  check(b != lines.end() && b->second.selected && b->second.on && b->second.multiplier == 2 && b->second.mailbox && !b->second.justInTime,
        "LSFG x2 in Mailbox → Weft on x2, Mailbox kept");
  check(o != lines.end() && o->second.selected && !o->second.on && o->second.multiplier == 5, "`other` without MAKO generating → Weft, off, its x5 kept");
  check(w != lines.end() && w->second.selected && w->second.on && w->second.multiplier == 4 && w->second.mailbox, "the Weft game untouched");
  check(n != lines.end() && n->second.selected && n->second.on && n->second.multiplier == 2, "a generacion-juegos `si` without a profile → Weft on x2");
  check(!lines.count("Scaler.x86_64") && !lines.count("vkcube") && !lines.count("/Launcher.exe"), "no line for a scaling-only game, vkcube or the launchers");
  check(!mako::leer("Adaptive-Win64-Shipping.exe").puesta && !mako::leer("Lossless.exe").puesta, "MAKO's generation off in those profiles");
  check(mako::leer("Lossless.exe").modelo == "lossless-scaling" && mako::leer("Scaler.x86_64").escala, "the rest of MAKO's profiles kept (model, scaler)");
  check(mako::leer("vkcube").puesta, "vkcube's MAKO profile left alone");
  check(fgmem::choiceOf("Adaptive-Win64-Shipping.exe") == 0 && fgmem::choiceOf("NoProfile.exe") == 0, "generacion-juegos says `no`");
  check(ajuste::leerServeConf()["fg_video_modelo"] == "auto" && r.videos, "the videos' engine → Automático");
  for (const char *f : {"weft-games", "generacion-juegos", "conf.toml", "serve.conf"})
    check(fileExists(weftmigration::backupDir() + "/" + f), std::string("backup of ") + f);
  check(read(weftmigration::backupDir() + "/conf.toml").find("multiplier = 3") != std::string::npos, "the backup is the file of before");
  check(!weftmigration::due(), "the mark is there");
  check(weftmigration::notice() && !weftmigration::notice(), "the notice comes once");
  check(!weftmigration::run().ran, "a second run does nothing");
  {
    weftprofile::Game back = weftprofile::of("Other.exe");
    back.selected = false;
    weftprofile::store("Other.exe", back);
    check(!weftmigration::run().ran && !weftprofile::of("Other.exe").selected, "MAKO chosen again afterwards is kept");
  }
  // defaults: a game without a line follows them live; a line of its own wins; forget() goes back
  check(weftprofile::of("Unseen.exe").selected && !weftprofile::of("Unseen.exe").on && weftprofile::of("Unseen.exe").justInTime, "an unseen game: Weft x0, just in time");
  fgdefaults::Scope d = fgdefaults::of(false, "MON-1");
  d.on = true, d.multiplier = 3, d.target = 3, d.present = 0;
  check(fgdefaults::store(false, "MON-1", d), "games' default written for MON-1: x3 adaptive FIFO");
  const weftprofile::Game u1 = weftprofile::of("Unseen.exe", "MON-1"), u2 = weftprofile::of("Unseen.exe", "MON-2");
  check(u1.on && u1.multiplier == 3 && u1.target == 3 && !u1.justInTime && !u1.mailbox, "it follows them live on MON-1");
  check(u2.on && u2.multiplier == 3 && u2.target == 0 && u2.justInTime, "on MON-2: the same power and multiplier, its own presentation and target");
  d.model = fgdefaults::Model::Mako;
  fgdefaults::store(false, "MON-1", d);
  check(!weftprofile::rules(weftprofile::of("Unseen.exe")) && fgmem::choiceOf("Unseen.exe") == 1, "MAKO as the default model: not Weft, and MAKO on for it");
  check(weftprofile::rules(weftprofile::of("Already-Weft.exe")), "a game with its own line keeps Weft");
  check(weftprofile::forget("Already-Weft.exe") && !weftprofile::of("Already-Weft.exe").stored && !weftprofile::rules(weftprofile::of("Already-Weft.exe")),
        "«Volver al por defecto» drops the line: it follows the default (MAKO now)");
  std::printf("%s\n", failures ? "FAILED" : "all right");
  return failures ? 1 : 0;
}
