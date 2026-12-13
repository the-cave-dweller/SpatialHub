/* prueba_efectos_capa.cpp — (2.6.20) the effects inside the game: the config written for vkDaedalus's or vkBasalt's layer from the
   Efectos menu's settings (efectos::textoCapa), and that saving the effects rewrites the configs already there. Without a card or
   windows, in a home of its own, made and deleted here.
   g++ -std=c++17 -O1 -Isrc -Ithird_party/reshadefx tools/prueba_efectos_capa.cpp src/efectos.cpp src/ajuste.cpp src/util.cpp \
       BUILD/libreshadefx.a -o /tmp/capa && /tmp/capa   (BUILD: a configured build folder, `ninja reshadefx`) */
#include "efectos.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

static int failures = 0;
static void check(bool ok, const char *what, const std::string &got = std::string()) {
  if (!ok) ++failures;
  std::printf("%s  %s%s%s\n", ok ? "ok   " : "FAIL ", what, ok || got.empty() ? "" : "\n         ", ok ? "" : got.c_str());
}
static bool has(const std::string &s, const char *x) { return s.find(x) != std::string::npos; }
static std::string readAll(const std::string &path) {
  std::ifstream f(path);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

static void checkRouteSettings() {
  using efectos::EffectRoute;
  const std::string app = "402", path = efectos::rutaAjustes(app);
  const std::string legacy = "puestos = si\neffects = Tone:Bloom.2:Film\ndisabledEffects = Bloom.2\n"
                             "Tone.Gain[1] = 0.75\nTone@MODE = 2\n";
  std::ofstream(path) << legacy;
  efectos::Ajustes settings = efectos::cargar(app);
  check(settings.lista.size() == 3, "a legacy chain loads all three effects");
  if (settings.lista.size() != 3) return;
  const auto &chain = settings.lista;
  check(settings.propio && settings.puestos && chain[0].nombre == "Tone" && chain[1].nombre == "Bloom.2" && chain[2].nombre == "Film" &&
            chain[0].activo && !chain[1].activo && chain[2].activo && chain[0].route == EffectRoute::Inherit &&
            chain[1].route == EffectRoute::Inherit && chain[2].route == EffectRoute::Inherit && readAll(path) == legacy,
        "a legacy file keeps its order, switches and contents and inherits every route");
  std::string err;
  check(efectos::guardar(app, settings, &err), "legacy settings can be saved", err);
  const std::string baseline = readAll(path);
  settings.lista[0].route = EffectRoute::Game;
  settings.lista[1].route = EffectRoute::Viewer;
  check(efectos::guardar(app, settings, &err), "explicit routes can be saved", err);
  const std::string saved = readAll(path);
  check(has(saved, "effectRoute[Tone] = game\n") && has(saved, "effectRoute[Bloom.2] = viewer\n") && !has(saved, "effectRoute[Film]") &&
            has(saved, "effects = Tone:Bloom.2:Film\n") && has(saved, "Tone.Gain[1] = 0.75\n") && has(saved, "Tone@MODE = 2\n"),
        "only overrides are written, alongside the existing order, array values and defines", saved);
  std::ofstream(path, std::ios::app) << "effectRoute[Film] = unknown\neffectRoute[Orphan] = game\n";
  settings = efectos::cargar(app);
  const auto matches = [](const efectos::Ajustes &a) {
    return a.lista.size() == 3 && a.lista[0].nombre == "Tone" && a.lista[0].route == EffectRoute::Game &&
           a.lista[1].nombre == "Bloom.2" && !a.lista[1].activo && a.lista[1].route == EffectRoute::Viewer &&
           a.lista[2].nombre == "Film" && a.lista[2].route == EffectRoute::Inherit;
  };
  check(matches(settings), "an unknown route inherits and an unlisted name does not create an effect");
  efectos::Ajustes profile;
  check(efectos::guardarPerfil(app, "Placement", settings, &err) && efectos::cargarPerfil(app, "Placement", profile) && matches(profile),
        "a named profile round-trips the routes, including the disabled effect", err);
  for (efectos::Efecto &effect : settings.lista) effect.route = EffectRoute::Inherit;
  check(efectos::guardar(app, settings, &err) && readAll(path) == baseline && !has(baseline, "effectRoute["),
        "clearing the overrides restores the exact legacy serialization", err);
}

static void checkLayerSnapshots(const std::vector<efectos::Efecto> &chain, const efectos::EffectPartition &plan) {
  const std::string app = "403";
  const auto dir = std::filesystem::path(efectos::rutaAjustes(app)).parent_path() / "render-launch";
  const std::string daedalus = (dir / "403.conf").string(), basalt = (dir / "403-basalt.conf").string();
  efectos::Ajustes settings;
  settings.lista = chain;
  settings.propio = settings.puestos = true;
  std::string err;
  check(efectos::guardar(app, settings, &err), "the game settings contain the complete chain", err);
  efectos::Ajustes prefix = settings;
  prefix.lista.clear();
  for (const auto &name : plan.game)
    if (const auto *effect = settings.buscar(name)) prefix.lista.push_back(*effect);
  check(efectos::escribirCapa(prefix, app, daedalus, true, &err) && efectos::escribirCapa(prefix, app, basalt, false, &err),
        "both layer templates can be written from the supplied game prefix", err);
  const std::string d = readAll(daedalus), b = readAll(basalt);
  for (const auto *text : {&d, &b}) {
    check(has(*text, "\neffects = Tone:Bloom\n") && has(*text, "\nTone.Exposure = 0.75\n") && has(*text, "\nBloom = ") &&
              !has(*text, "Focus") && !has(*text, "Film") && !has(*text, "effectRoute["),
          "the snapshot contains only the ordered game prefix and its parameters", *text);
  }
  check(has(d, "for vkDaedalus") && has(d, "\ndisabledEffects = \n") && has(b, "for vkBasalt") && !has(b, "disabledEffects"),
        "each partitioned template uses its layer's format");
  settings.lista.clear();
  check(efectos::guardar(app, settings, &err) && readAll(daedalus) == d && readAll(basalt) == b,
        "saving the game again leaves its launch snapshots byte-for-byte intact", err);
}

static void checkPartition(const std::string &folder) {
  using efectos::EffectRoute;
  using efectos::EffectRouteIssue;
  std::map<std::string, std::string> files;
  std::set<std::string> depth;
  for (const std::string name : {"Tone", "Bloom", "Focus", "Film"}) {
    const std::string path = folder + "/Shaders/" + name + ".fx";
    std::ofstream(path) << (name == "Focus" ? "texture SceneDepth : DEPTH;\n" : "float Exposure;\n");
    files.emplace(name, path);
    if (efectos::usaProfundidad(path)) depth.insert(name);
  }
  check(depth == std::set<std::string>{"Focus"}, "the resource check identifies the depth shader by its source");
  std::vector<efectos::Efecto> chain = {{"Tone", true, {{"Exposure", "0.75"}}, {}, EffectRoute::Game}, {"Off", false, {}, {}, EffectRoute::Viewer},
                                        {"Bloom", true, {}, {}}, {"Focus", true, {}, {}}, {"Film", true, {}, {}}};
  auto plan = efectos::partitionEffects(chain, EffectRoute::Game, files, depth);
  check(plan.valid() && plan.game == std::vector<std::string>{"Tone", "Bloom"} && plan.viewer == std::vector<std::string>{"Focus", "Film"},
        "the compatible game prefix and viewer suffix reproduce the active chain exactly once");
  checkLayerSnapshots(chain, plan);
  for (const EffectRoute inherited : {EffectRoute::Viewer, EffectRoute::Inherit}) {
    plan = efectos::partitionEffects(chain, inherited, files, depth);
    check(plan.valid() && plan.game == std::vector<std::string>{"Tone"} && plan.viewer == std::vector<std::string>{"Bloom", "Focus", "Film"},
          "an explicit game effect can precede an inherited viewer chain");
  }
  chain.back().route = EffectRoute::Game;
  plan = efectos::partitionEffects(chain, EffectRoute::Game, files, depth);
  check(plan.issue == EffectRouteIssue::ChainOrder && plan.effect == "Film" && plan.game.empty() && plan.viewer.empty(),
        "returning to the game after a viewer effect rejects the whole candidate");
  chain.back().route = EffectRoute::Inherit;
  chain[3].route = EffectRoute::Game;
  plan = efectos::partitionEffects(chain, EffectRoute::Game, files, depth);
  check(plan.issue == EffectRouteIssue::ViewerDepth && plan.effect == "Focus" && plan.game.empty() && plan.viewer.empty(),
        "requesting a depth shader on the game is rejected even when its file exists");
  chain[3].route = EffectRoute::Inherit;
  chain[1].activo = true;
  plan = efectos::partitionEffects(chain, EffectRoute::Game, files, depth);
  check(plan.valid() && plan.game == std::vector<std::string>{"Tone"} && plan.viewer == std::vector<std::string>{"Off", "Bloom", "Focus", "Film"},
        "enabling a viewer effect closes the inherited game prefix at its original position");
  plan = efectos::partitionEffects(chain, EffectRoute::Game, {}, depth);
  check(plan.issue == EffectRouteIssue::GameUnavailable && plan.effect == "Tone" && plan.game.empty() && plan.viewer.empty(),
        "an explicit game route requires a compatible resource");
  chain.front().route = EffectRoute::Inherit;
  plan = efectos::partitionEffects(chain, EffectRoute::Game, {}, depth);
  check(plan.valid() && plan.game.empty() && plan.viewer == std::vector<std::string>{"Tone", "Off", "Bloom", "Focus", "Film"},
        "an inherited chain with no game resources stays in order on the viewer");
  plan = efectos::partitionEffects({{"Tone", true, {}, {}, EffectRoute::Game}, {"Film", true, {}, {}, EffectRoute::Viewer}, {"Tone", true, {}, {}}},
                                   EffectRoute::Game, files, depth);
  check(plan.issue == EffectRouteIssue::ChainOrder && plan.effect == "Tone" && plan.game.empty() && plan.viewer.empty(),
        "a repeated effect name cannot be claimed by both sides of the same plan");
  files[efectos::kReescalado] = files.at("Tone");
  plan = efectos::partitionEffects({{efectos::kReescalado, true, {}, {}, EffectRoute::Game}}, EffectRoute::Game, files, depth);
  check(plan.issue == EffectRouteIssue::GameUnavailable && plan.game.empty(), "the viewer's upscaler is never a game effect");
}

int main() {
  std::string home = (std::filesystem::temp_directory_path() / "capa-XXXXXX").string();
  if (!mkdtemp(home.data())) return 2;
  ::setenv("HOME", home.c_str(), 1);
  for (const char *v : {"XDG_STATE_HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME"}) ::unsetenv(v);

  efectos::Ajustes a;
  a.puestos = true;
  a.lista.push_back({"CRT", false, {{"Gamma", "2.4"}}, {{"PI", "3.14"}}});
  a.lista.push_back({"DPX", true, {{"Saturation", "2.25"}, {"Angle[1]", "0.2"}}, {}});
  a.lista.push_back({"Missing", true, {}, {}});
  a.lista.push_back({efectos::kReescalado, true, {}, {}});
  const std::map<std::string, std::string> disp = {{"CRT", "/fx/Shaders/CRT.fx"}, {"DPX", "/fx/Shaders/SweetFX/DPX.fx"}};
  std::string t = efectos::textoCapa(a, disp, "/fx", true, "300");
  check(has(t, "\neffects = CRT:DPX\n") && has(t, "\ndisabledEffects = CRT\n"), "vkDaedalus: the whole list, the off ones in disabledEffects", t);
  check(has(t, "\nCRT = /fx/Shaders/CRT.fx\n") && has(t, "\nDPX = /fx/Shaders/SweetFX/DPX.fx\n") && has(t, "\nDPX.Angle[1] = 0.2\n") && has(t, "\nCRT@PI = 3.14\n"),
        "each effect with its path, its values and its #defines", t);
  check(!has(t, "Missing") && !has(t, efectos::kReescalado), "what is not in the folder, and the video upscaling, stay out", t);
  check(has(t, "\nenableOnLaunch = true\n") && has(t, "\ndepthCapture = off\n") && has(t, "\nreshadeIncludePath = /fx/Shaders\n") &&
            has(t, "\nreshadeTexturePath = /fx/Textures\n"),
        "on at launch, without the depth, and with the folders", t);
  t = efectos::textoCapa(a, disp, "/fx", false, "300");
  check(has(t, "\neffects = DPX\n") && !has(t, "disabledEffects") && !has(t, "CRT") && !has(t, "@"), "vkBasalt: only those that are on, and no #defines it does not know", t);
  a.puestos = false;
  check(has(efectos::textoCapa(a, disp, "/fx", true, "300"), "\nenableOnLaunch = false\n"), "the general switch off: the layer starts with them off");

  /* written, and rewritten when the effects are saved (with an effect in the folder, which is made here the first time) */
  const std::string folder = efectos::carpeta();
  std::ofstream(folder + "/Shaders/Clarity.fx") << "// a test effect\n";
  check(efectos::disponibles().count("Clarity") == 1, "the effects folder of this home has the test effect", folder);
  const std::string layer = home + "/.config/spatialhub/effects/layer/";
  std::string err;
  check(efectos::escribirCapa("300", layer + "300.conf", true, &err) && has(readAll(layer + "300.conf"), "for vkDaedalus"), "written for a game", err);
  check(efectos::escribirCapa("301", layer + "301.conf", false, &err) && has(readAll(layer + "301.conf"), "for vkBasalt"), "and for another", err);
  efectos::Ajustes all;
  all.puestos = true;
  all.lista.push_back({"Clarity", true, {{"Strength", "0.7"}}, {}});
  check(efectos::guardar("", all, &err), "everybody's saved", err);
  check(has(readAll(layer + "300.conf"), "Clarity.Strength = 0.7") && has(readAll(layer + "301.conf"), "Clarity.Strength = 0.7") &&
            has(readAll(layer + "301.conf"), "for vkBasalt"),
        "the games that take everybody's follow them, each for its own layer", readAll(layer + "300.conf"));
  efectos::Ajustes own = all;
  own.lista[0].valores = {{"Strength", "0.2"}};
  check(efectos::guardar("300", own, &err), "a game's own saved", err);
  all.lista[0].valores = {{"Strength", "0.9"}};
  check(efectos::guardar("", all, &err), "everybody's saved again", err);
  check(has(readAll(layer + "300.conf"), "Clarity.Strength = 0.2") && has(readAll(layer + "301.conf"), "Clarity.Strength = 0.9"),
        "the game with its own keeps them; the other follows everybody's", readAll(layer + "300.conf"));
  check(efectos::quitarPropios("300") && has(readAll(layer + "300.conf"), "Clarity.Strength = 0.9"), "back to everybody's, its layer config too",
        readAll(layer + "300.conf"));

  checkRouteSettings();
  checkPartition(folder);

  std::filesystem::remove_all(home);
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all right");
  return failures ? 1 : 0;
}
