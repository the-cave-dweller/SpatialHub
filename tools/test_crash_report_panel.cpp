// CPU-only panel test of (3.0.5x) Smoke's crash rows on the report's page (src/preferencias.cpp, src/crash_report.h): a game Smoke saw
// die shows what happened and the likely cause, the action to switch the guilty layer feature off in that game, and the question.
// «Sí» prepares the English draft (fields filled, the report file written, nothing opened), «Apagar» writes Smoke's per-game line,
// «Abrir el informe en GitHub» (test mode: no browser) marks it filed, and «No» is remembered so it is not asked again.
// Run through tools/test_crash_report_panel.sh, which gives it a temporary home. CRASH_PANEL_RENDER=/dir paints the pages.
#include "crash_report.h"
#include "glutil.h"
#include "idioma.h"
#include "preferencias.h"
#include "util.h"
#include "vkui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <csignal>
#include <cstdlib>
#include <filesystem>

static int failures = 0;
static void check(bool ok, const std::string &message) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", message.c_str());
  if (!ok) failures++;
}

/* a stored crash, as `spatialhub game` leaves it */
static std::string storeCrash(const std::string &id, double ago) {
  using crashline::Event;
  const double t0 = crashline::wallNow() - ago - 50.0;
  crashreport::Facts f;
  f.appid = "4242", f.game = "Stand-In Game", f.launchedAt = t0, f.endedAt = t0 + 50.0;
  f.exit.signaled = true, f.exit.signal = SIGSEGV, f.exit.seconds = 50.0;
  f.timeline = {{t0, 1, "launch", "Stand-In Game (app 4242)"}, {t0 + 0.1, 1, "options", "layer, weft"}, {t0 + 2, 500, "device", "NVIDIA GeForce RTX 4090"},
                {t0 + 2.2, 500, "layers", "mako, neural-plugin"}, {t0 + 3, 500, "swapchain", "2560x1440 FIFO"}, {t0 + 47, 500, "feature", "hud-mask started"}};
  const crashreport::Verdict v = crashreport::classify(f);
  crashreport::Record r;
  r.id = id, r.when = (long)(t0 + 50.0), r.appid = f.appid, r.game = f.game, r.kind = crashreport::kindKey(v.kind), r.confidence = v.confidence;
  r.cause = v.cause, r.suspect = v.suspect, r.suspectWhat = v.suspectWhat, r.action = v.action;
  const std::string log = "===== summary =====\ncause: " + v.cause + "\n\n===== steps =====\n" + crashreport::steps(f, v) +
                          "\n===== environment =====\n- SpatialHub test\n\n===== evidence =====\n" + v.evidence +
                          "\n===== log around the end =====\n[hud] mask on\n\n";
  crashreport::saveRecord(r);   /* (it makes the folder) */
  crashreport::writeFile(crashreport::sessionLogPath(id), log);
  return id;
}

int main() {
  const std::string home = std::getenv("HOME") ? std::getenv("HOME") : "";
  if (home.empty() || home.find("/tmp") == std::string::npos) {
    std::fprintf(stderr, "run through tools/test_crash_report_panel.sh (a throwaway HOME)\n");
    return 2;
  }
  std::string error;
  idioma::cargar();
  Hud hud;
  if (!hud.buildAtlas(&error)) {
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
  }
  hud.animaciones(false);
  auto &st = hud.state();
  st.panel = st.marco = true;
  st.ask = false;
  std::vector<std::string> ids;
  std::vector<prefs::Juego> games;
  auto fill = [&] {
    prefs::llenar(st, prefs::leer(), games, ids);
    hud.begin(1920, 1080);
  };
  auto has = [&](const std::string &id) { return std::count(ids.begin(), ids.end(), id) == 1; };
  auto row = [&](const std::string &id) -> Hud::ItemPanel & {
    static Hud::ItemPanel none;
    if (!has(id)) return none;
    return st.items[size_t(std::find(ids.begin(), ids.end(), id) - ids.begin())];
  };
  auto apply = [&](const std::string &id) {
    bool close = false;
    error.clear();
    const bool done = prefs::aplicar(id, 0, 0.0f, true, games, &error, &close);
    if (const int p = prefs::tomarPestana(); p >= 0) st.pestana = p;
    fill();
    return done;
  };
  auto anyRow = [&](const std::string &text) {
    for (const Hud::ItemPanel &it : st.items)
      if (it.rotulo.find(text) != std::string::npos || it.nota.find(text) != std::string::npos) return true;
    return false;
  };
  const char *renderDir = std::getenv("CRASH_PANEL_RENDER");
  const auto paint = [&](const std::string &name, const std::string &id) {
    if (!renderDir) return;
    const int width = 1920, height = 1080;
    st.corrida = 0.0f;
    std::vector<float> pixels;
    hud.begin(width, height);
    hud.pintarCpu(0, 0, width, height, pixels);
    if (has(id)) {
      hud.padFocusRow(int(std::find(ids.begin(), ids.end(), id) - ids.begin()));
      hud.begin(width, height);
      hud.pintarCpu(0, 0, width, height, pixels);
    }
    std::vector<uint8_t> rgba(pixels.size());
    for (size_t i = 0; i < pixels.size(); ++i) {
      const float a = pixels[(i / 4) * 4 + 3];
      const float value = (i % 4 == 3 || a < .0001f) ? pixels[i] : pixels[i] / a;
      rgba[i] = static_cast<uint8_t>(std::lround(255 * std::clamp(value, 0.0f, 1.0f)));
    }
    const std::string path = std::string(renderDir) + "/" + name + ".png";
    check(glPngSave(path.c_str(), width, height, rgba.data()), "painted " + path);
  };

  // ---- no crash: the page is as before ----
  apply("informe:abrir");
  check(st.pestana == 3 && !anyRow(idioma::tr("EL JUEGO SE CERRÓ")), "without a crash the report's page has no crash rows");

  // ---- a crash: what happened, the action and the question; nothing written outside the crashes folder ----
  const std::string id = storeCrash("4242-20261207-120000", 60.0);
  fill();
  check(anyRow(idioma::tr("EL JUEGO SE CERRÓ")), "the crash section");
  check(anyRow(std::string("Stand-In Game: ") + idioma::tr("se cayó (fallo del programa)")), "what happened, in the interface's language");
  check(anyRow(idioma::trf("Smoke (monitor anticrasheo) cree que fue {}", {idioma::tr("la máscara del HUD")})), "the likely cause");
  check(has("informe:crash:off:" + id) && row("informe:crash:off:" + id).valor, "the action: switch the HUD mask off in this game");
  check(has("informe:crash:yes:" + id) && has("informe:crash:no:" + id), "the question: Sí / No");
  check(!has("informe:crash:view") && !has("informe:crash:folder"), "no draft before the yes");
  check(!std::filesystem::exists(crashreport::draftPath(id)), "no report file before the yes");
  paint("crash-ask", "informe:crash:yes:" + id);

  // ---- Sí: the draft ----
  check(apply("informe:crash:yes:" + id), "Sí prepares the report");
  crashreport::Record r;
  check(crashreport::loadRecord(id, &r) && r.state == "accepted", "the record says accepted");
  check(std::filesystem::exists(crashreport::draftPath(id)), "the report file, in the crashes folder");
  check(row("integ:bug_que").valorTexto.rfind("Stand-In Game (app 4242) died: it crashed with SIGSEGV", 0) == 0, "«Qué pasó» filled, in English");
  check(!row("integ:bug_esperaba").valorTexto.empty(), "«Qué esperabas» filled");
  check(has("informe:crash:view") && has("informe:crash:folder") && !has("informe:crash:yes:" + id), "the draft's rows instead of the question");
  check(anyRow("SpatialHub's HUD mask started working.") && anyRow("The game died: it crashed with SIGSEGV."), "Smoke's last steps in sight");
  {
    std::string text;
    readSmallFile(crashreport::draftPath(id), text);
    check(text.find("# [Smoke] Stand-In Game (app 4242): it crashed with SIGSEGV") == 0, "the report's title");
    check(text.find("<details><summary>Log around the end (anonymised)</summary>") != std::string::npos, "the log in a details block");
    check(text.find(id + "-session.log") != std::string::npos, "the session log to attach is named");
  }
  paint("crash-draft", "integ:bug_que");

  // ---- Apagar: Smoke's per-game line ----
  check(apply("informe:crash:off:" + id), "the HUD mask switched off");
  bool line = false;
  for (const fguard::Record &g : fguard::readStore(fguard::storePath()))
    line = line || (g.app == "4242" && g.feature == "hud-mask" && g.level == "off");
  check(line, "Smoke's memory: 4242 hud-mask = off");

  // ---- Abrir en GitHub (tests open nothing): filed, and not shown again ----
  check(apply("informe:enviar"), "opened (test mode)");
  check(crashreport::loadRecord(id, &r) && r.state == "filed", "filed");
  crashreport::Record p;
  check(!crashreport::pending(&p), "a filed crash is not pending");

  // ---- No: remembered ----
  apply("informe:volver");
  const std::string id2 = storeCrash("4242-20261207-130000", 10.0);
  apply("informe:abrir");
  check(has("informe:crash:no:" + id2), "a second crash asks");
  check(apply("informe:crash:no:" + id2), "No");
  check(crashreport::loadRecord(id2, &r) && r.state == "dismissed", "No is remembered");
  check(!anyRow(idioma::tr("EL JUEGO SE CERRÓ")), "and not asked again");
  check(!crashreport::pending(&p), "nothing pending");

  std::printf(failures ? "%d FAILED\n" : "all crash panel tests passed\n", failures);
  return failures ? 1 : 0;
}
