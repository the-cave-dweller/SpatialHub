// CPU-only panel test of (3.0) «Renderizado neuronal: tarjeta» (neural_offload.h): the arithmetic of the estimate, the Offload
// section's row (Ajustes, this machine's cards as /sys gives them), what choosing it writes, and the game page's own choice.
// Run through tools/test_neural_offload.sh, which gives it a temporary home. NEURAL_OFFLOAD_RENDER=/path.png also paints Ajustes
// (path-1.png, path-2.png… one per screenful) and the game page's row.
#include "efectos.h"
#include "glutil.h"
#include "idioma.h"
#include "integraciones.h"
#include "neural_offload.h"
#include "neural_plugin_ctl.h"
#include "preferencias.h"
#include "vkui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

static void check(bool ok, const std::string &message) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", message.c_str());
    std::exit(1);
  }
}
static std::string fileText(const std::string &path) {
  std::ifstream f(path);
  std::stringstream text;
  text << f.rdbuf();
  return text.str();
}

int main() {
  // ---- the arithmetic: the plugin's own (its src/offload.h), at the field sizes Rodolfo plays at ----
  {
    offload::Card g4090, g5080;
    g4090.gen = 4, g4090.width = 16, g5080.gen = 4, g5080.width = 4;
    const double px1080 = 1920.0 * 1080.0;
    const neuraloffload::Estimate e = neuraloffload::estimate(px1080, g4090, g5080, 7.4, 60.0);
    check(e.known && std::fabs(e.outMb - 24.88) < 0.05 && std::fabs(e.backMb - 8.29) < 0.05, "12 and 4 bytes a pixel of the field");
    // the RTX 4090 writes 24.9 MB at 26.5 GB/s and reads 8.3 at 25.5: about 1.9 ms with the carry
    check(e.gameMs > 1.5 && e.gameMs < 2.3, "the game's card's part at 1080p on x16: " + std::to_string(e.gameMs));
    // the RTX 5080 on 4.0 x4: 24.9 MB in at 6.4 GB/s, the network, 8.3 MB out at 6.8
    check(e.latencyMs > 13.0 && e.latencyMs < 15.5 && e.lagFrames == 1, "answers within a frame at 60: " + std::to_string(e.latencyMs));
    const neuraloffload::Estimate x8 = neuraloffload::estimate(px1080, g4090, g5080, 7.4, 60.0, 8);
    check(x8.latencyMs < e.latencyMs && x8.gameMs > e.gameMs, "x8 for both: the 5080 faster, the 4090 slower");
    const neuraloffload::Estimate fast = neuraloffload::estimate(3840.0 * 2160.0, g4090, g5080, 28.0, 120.0);
    check(!fast.fits && fast.lagFrames > 2, "4K at 120 does not fit an x4 link");
    check(neuraloffload::automaticIn("0000:01:00.0", "0000:05:00.0") == neuraloffload::SecondShows &&
              neuraloffload::automaticIn("0000:01:00.0", "0000:01:00.0") == neuraloffload::Auto,
          "Automatic: drawn on one card and shown by the other, the other shows it");
    const neuraloffload::Now n = neuraloffload::parseNow("offload = auto\noffload_now = roundtrip\noffload_reason = tried\n"
                                                         "offload_measured = 0.6 1.6 3.9 7.3 1.2 14.5\noffload_landed = 0.98 20 970 10 0 0 0\n");
    check(n.found && n.now == "roundtrip" && std::fabs(n.netMs - 7.3) < 1e-9 && n.lag[1] == 970, "the plugin's status lines");
  }

  // ---- gamescope on the game's card when «Tarjeta de render» is another card than the monitor's ----
  {
    const std::string display = integ::pciJuego();
    for (const offload::Card &c : integ::offloadCards()) {
      if (!c.dedicated || c.pci == display || display.empty()) continue;
      integ::Ajustes a;
      a["gamescope"] = "1", a["tarjeta_render"] = c.pci;
      const std::string line = integ::linea(a, std::string());
      check(line.find("--prefer-vk-device") != std::string::npos, "gamescope on the render card: " + line);
      integ::Leida back;
      check(integ::leerLinea(line, back) && back.ajustes["gs_otros"].find("--prefer-vk-device") == std::string::npos,
            "read back, it is not kept as one of gamescope's own options");
      integ::Estado state;
      state.todos = integ::deFabrica();
      state.todos["gamescope"] = "1";
      state.todos["tarjeta_render"] = c.pci;
      const std::string id = "19680";
      const std::string saved = integ::linea(integ::paraLinea(state, id), integ::exeDe(state, id), integ::gpuDe(state, id), integ::makoEscalaDe(state, id));
      const std::string option = "--prefer-vk-device " + integ::recipeOf(state, id).gamescopeRenderDevice;
      const size_t pos = saved.find(option);
      check(pos != std::string::npos, "dual-GPU Steam recipe includes the selected device");
      if (pos != std::string::npos) {
        const std::string stale = std::string(saved).erase(pos, option.size() + 1);
        const auto edits = integ::porEscribir(state, {id}, {{id, stale}});
        check(edits.count(id) && edits.at(id) == saved, "restore the device missing from the saved Steam line");
        check(integ::porEscribir(state, {id}, {{id, saved}}).empty(), "a repaired line stays current");
        for (const char *manual : {"--prefer-vk-device abcd:0001", "--prefer-vk-device=abcd:0001"}) {
          const std::string explicitLine = std::string(saved).replace(pos, option.size(), manual);
          check(integ::porEscribir(state, {id}, {{id, explicitLine}}).empty(), "keep an explicit Gamescope device");
        }
      }
      a["tarjeta_render"] = display;
      check(integ::linea(a, std::string()).find("--prefer-vk-device") == std::string::npos, "on the monitor's card: nothing added");
      std::printf("test_neural_offload: %s\n", line.c_str());
      break;
    }
  }

  // ---- the panel ----
  std::string error;
  idioma::cargar();
  Hud hud;
  check(hud.buildAtlas(&error), error);
  hud.animaciones(false);
  auto &st = hud.state();
  st.panel = st.marco = true;
  st.ask = false;
  st.pestana = 3;   // Ajustes
  prefs::settingsSection("offload");   // (3.0.30) its section: Ajustes opens on its tiles
  std::vector<std::string> ids;
  auto fill = [&] {
    prefs::llenar(st, prefs::leer(), {}, ids);
    hud.begin(1920, 1080);
  };
  auto has = [&](const std::string &id) { return std::count(ids.begin(), ids.end(), id) == 1; };
  auto row = [&](const std::string &id) -> Hud::ItemPanel & {
    check(has(id), "expected one row: " + id);
    return st.items[size_t(std::find(ids.begin(), ids.end(), id) - ids.begin())];
  };
  auto apply = [&](const std::string &id, int option) {
    bool close = false;
    error.clear();
    const bool changed = prefs::aplicar(id, option, 0.0f, true, {}, &error, &close);
    fill();
    return changed;
  };
  const auto paint = [&](const std::string &path) {
    const int width = 1920, height = 1080;
    hud.begin(width, height);
    std::vector<float> pixels;
    hud.pintarCpu(0, 0, width, height, pixels);
    std::vector<uint8_t> rgba(pixels.size());
    for (size_t i = 0; i < pixels.size(); ++i) {
      const float a = pixels[(i / 4) * 4 + 3];
      const float value = (i % 4 == 3 || a < .0001f) ? pixels[i] : pixels[i] / a;
      rgba[i] = static_cast<uint8_t>(std::lround(255 * std::clamp(value, 0.0f, 1.0f)));
    }
    check(glPngSave(path.c_str(), width, height, rgba.data()), "save CPU render " + path);
  };
  fill();
  if (has("offload_game_effects")) {
    check(has("offload_render") && has("offload_stage_analysis") && has("offload_stage_compose") && has("offload_stage_viewer"),
          "the main routes are available without opening diagnostics");
    check(row("offload_stage_analysis").tipo == Hud::ItemPanel::Opciones &&
          row("offload_stage_analysis").opciones.size() == 3, "automatic or either GPU");
    if (has("offload_neural"))
      check(row("offload_neural").tipo == Hud::ItemPanel::Opciones, "installed neural renderer has direct controls");
    const auto original = efectos::cargar({});
    const auto originalState = integ::cargar();
    const auto routing = fileText(offload::path());
    const auto folder = std::filesystem::path(efectos::carpetaPropia()) / "Shaders";
    std::filesystem::create_directories(folder);
    std::ofstream(folder / "Clarity.fx") << "float Exposure;\n";
    std::ofstream(folder / "Focus.fx") << "texture SceneDepth : DEPTH;\n";
    std::ofstream(folder / "Film.fx") << "float Grain;\n";
    auto profile = original;
    profile.lista = {{"Clarity", true, {{"Exposure", "0.5"}}, {}}, {"Focus", true, {}, {}}, {"Film", true, {}, {}}};
    profile.puestos = true;
    check(efectos::guardar({}, profile), "set up an ordered chain");
    if (row("offload_render").opciones.size() > 1) check(apply("offload_render", 1), "choose the other GPU for the game");
    fill();
    if (row("offload_game_effects").estadosOpc.at(1) == 0) {
      auto state = integ::cargar();
      integ::fijar(state, "730390", "efectos_juego", "1");
      check(integ::guardar(state), "keep a game override");
      prefs::efectosDe("730390");
      check(apply("offload_game_effects", 1) && row("offload_game_effects").elegido == 1, "game route for inherited effects");
      check(apply("plegar:offload-shaders", 0) && has("offload_fx:Clarity"), "expand per-effect placement");
      check(row("offload_fx:Clarity").estadosOpc.at(1) == 0 && row("offload_fx:Focus").estadosOpc.at(1) == 2 &&
            row("offload_fx:Film").estadosOpc.at(1) == 2, "depth and order block only the incompatible choices");
      check(apply("offload_fx:Clarity", 1), "move a single compatible effect");
      check(!apply("offload_fx:Focus", 1) && error == idioma::tr("Este efecto requiere la profundidad del visor."), "depth stays in the viewer");
      check(!apply("offload_fx:Film", 1) && !error.empty(), "a later effect cannot jump ahead of a viewer pass");
      const auto saved = efectos::cargar({});
      check(saved.lista.size() == 3 && saved.lista[0].route == efectos::EffectRoute::Game &&
            saved.lista[0].valores == profile.lista[0].valores && saved.lista[1].route == efectos::EffectRoute::Inherit &&
            saved.lista[2].route == efectos::EffectRoute::Inherit, "only the selected route changes");
      check(fileText(offload::path()) == routing, "effect settings do not move the viewer or Weft");
      if (const char *prefix = std::getenv("GPU_PLACEMENT_RENDER")) {
        prefs::settingsSection("offload");
        fill();
        paint(std::string(prefix) + "-placement.png");
      }
      check(apply("plegar:offload-shaders", 0) && !has("offload_fx:Clarity"), "collapse placement");
      check(apply("offload_game_effects", 0), "return to viewer by default");
      check(integ::efectivo(integ::cargar(), "730390")["efectos_juego"] == "1", "preserve the game's own route");
      std::puts("PASS individual GPU routes, game override, depth and chain order");
    } else {
      check(!apply("offload_game_effects", 1) && !error.empty(), "missing layer cannot be selected");
    }
    check(integ::guardar(originalState) && efectos::guardar({}, original), "restore test profiles");
    prefs::efectosDe("*");
    st.pestana = 5;
    st.corrida = 0;
    fill();
    if (has("efx:tab")) apply("efx:tab", 0);
    if (has("efx:pagina")) apply("efx:pagina", 1);
    check(has("haz:puesto") && !row("haz:puesto").valor, "ShaderBeam starts off");
    if (const char *prefix = std::getenv("GPU_PLACEMENT_RENDER")) paint(std::string(prefix) + "-off.png");
    if (!row("haz:puesto").apagado) {
      check(apply("haz:puesto", 0) && row("haz:auto").valor, "first enable selects automatic scan");
      if (const char *prefix = std::getenv("GPU_PLACEMENT_RENDER")) paint(std::string(prefix) + "-auto.png");
      if (!row("haz:auto").apagado) {
        check(apply("haz:auto", 0) && !row("haz:auto").valor, "manual selection is saved");
        check(apply("haz:puesto", 0) && apply("haz:puesto", 0) && !row("haz:auto").valor, "manual selection survives toggling");
      }
      check(efectos::guardar({}, original), "restore test timing");
      std::puts("PASS ShaderBeam off, automatic on first use, timing survives toggles");
    }
    st.pestana = 3;
    prefs::settingsSection("offload");
    fill();
  }
  if (!has("offload_neural")) {
    std::printf("test_neural_offload: this machine shows no Offload section with the plugin (one card, or the plugin not found): neural controls skipped\n");
    return 0;
  }
  const std::string areaConflict = idioma::tr("Para usar la ida y vuelta, desactiva «Detalle donde miras» en este juego.");
  check(!apply("offload_neural", 2) && error == areaConflict, "the default area explains why the round trip is unavailable");
  check(apply("efx:nf:fov_on:", 0), "turn the area off through the available control");
  Hud::ItemPanel &r = row("offload_neural");
  check(r.opciones.size() == 4 && r.ayudas.size() == 4, "four ways, each with its help");
  check(r.elegido == 0, "Automatic by default");
  std::printf("test_neural_offload: %s\n", r.valorTexto.c_str());
  check(apply("offload_neural", 2), "the round trip chosen");
  check(row("offload_neural").elegido == 2, "it shows");
  const std::string kept = fileText(offload::path()), plugin = fileText(neuralown::configPath());
  check(kept.find("neural=roundtrip") != std::string::npos, "kept in offload's line of the monitor:\n" + kept);
  check(plugin.find("offload = roundtrip") != std::string::npos && plugin.find("[default@") != std::string::npos,
        "and in the plugin's [default@KEY]:\n" + plugin);
  if (const char *png = std::getenv("NEURAL_OFFLOAD_RENDER")) {
    // every screenful of Ajustes, for the Offload section's
    for (int page = 0; page < 7; page++) {
      st.corrida = page * 40.0f;
      std::string path = png;
      path.insert(path.rfind('.'), "-" + std::to_string(page + 1));
      paint(path);
    }
    st.corrida = 0.0f;
  }
  check(apply("offload_neural", 0), "back to Automatic");
  check(fileText(offload::path()).find("neural=") == std::string::npos, "Automatic is not written");

  // the game page: its own choice, and back to the monitor's by choosing the same
  st.pestana = 5;
  prefs::efectosDe("730390");
  fill();
  check(apply("efx:tab", 1), "the neural rendering tab");
  // (3.0.6) SpatialHub's renderer needs our layer in the game (option_conflicts.h): refused without it, then the layer on
  const bool local = has("efx:nf:donde_local:730390");
  const std::string route = local ? "efx:nf:donde_local:730390" : "efx:nf:donde:730390";
  if (has(route)) {
    check(!apply(route, local ? 0 : 1) && error == idioma::tr("SpatialHub en el juego necesita su capa: enciende ODYSSEYVK=1 en las Integraciones de este juego"),
          "without our layer it is refused: " + error);
    integ::Estado e = integ::cargar();
    integ::fijar(e, "730390", "odysseyvk", "1");
    check(integ::guardar(e), "Raji's layer on");
    fill();
    apply(route, local ? 0 : 1);   // SpatialHub's renderer in the game, for Raji
  }
  if (has("plegar:efx-nf-more") && !has("efx:nf:tarjeta:730390")) apply("plegar:efx-nf-more", 0);
  if (!has("efx:nf:tarjeta:730390")) {
    std::printf("test_neural_offload: the game page shows its card only with SpatialHub's renderer chosen for the game: not checked here\n");
    return 0;
  }
  check(apply("efx:nf:tarjeta:730390", 3), "«la muestra ella» for Raji");
  check(fileText(neuralown::configPath()).find("offload = second") != std::string::npos, "in Raji's own section on this monitor");
  check(row("efx:nf:tarjeta:730390").propio, "marked as its own");
  if (const char *png = std::getenv("NEURAL_OFFLOAD_RENDER")) {
    std::string path = png;
    path.insert(path.rfind('.'), "-game");
    paint(path);
  }
  // (3.0.6) the round trip carries one pass, one model and no faces (option_conflicts.h): with it chosen, the second and third passes in
  // grey with the reason under them; with two passes, the round trip refused
  check(apply("efx:nf:fov_on:app:730390", 0) && !apply("efx:nf:tarjeta:730390", 2) && error == areaConflict,
        "the game's own active area blocks round-trip independently");
  check(apply("efx:nf:fov_on:app:730390", 0), "the game can turn its area off again");
  check(apply("efx:nf:tarjeta:730390", 2), "the round trip for Raji");
  {
    const std::string why = idioma::tr("Dos o tres pases no funcionan con la ida y vuelta, que lleva uno solo: elige otra tarjeta");
    const auto at = std::find(ids.begin(), ids.end(), "efx:nf:own_passes:730390");
    check(at != ids.end() && row("efx:nf:own_passes:730390").estadosOpc == std::vector<int>({0, 2, 2}) && size_t(at - ids.begin()) + 1 < st.items.size() &&
              st.items[size_t(at - ids.begin()) + 1].rotulo == why,
          "two and three passes in grey, with why");
    check(!apply("efx:nf:own_passes:730390", 1) && error == why, "and refused: " + error);
    if (const char *png = std::getenv("NEURAL_OFFLOAD_RENDER")) {
      std::vector<float> pixels;
      hud.begin(1920, 1080);
      hud.pintarCpu(0, 0, 1920, 1080, pixels);
      hud.padFocusRow(int(at - ids.begin()));
      std::string path = png;
      path.insert(path.rfind('.'), "-roundtrip-passes");
      paint(path);
    }
    check(apply("efx:nf:tarjeta:730390", 1) && apply("efx:nf:own_passes:730390", 1), "the game's card, and two passes");
    const std::string one = idioma::tr("La ida y vuelta lleva un solo pase: deja «Pases del modelo» en 1");
    check(row("efx:nf:tarjeta:730390").estadosOpc.size() == 4 && row("efx:nf:tarjeta:730390").estadosOpc[2] == 2, "now the round trip is in grey");
    check(!apply("efx:nf:tarjeta:730390", 2) && error == one, "and refused: " + error);
    if (const char *png = std::getenv("NEURAL_OFFLOAD_RENDER")) {
      std::vector<float> pixels;
      hud.begin(1920, 1080);
      hud.pintarCpu(0, 0, 1920, 1080, pixels);
      hud.padFocusRow(int(std::find(ids.begin(), ids.end(), "efx:nf:tarjeta:730390") - ids.begin()));
      std::string path = png;
      path.insert(path.rfind('.'), "-passes-roundtrip");
      paint(path);
    }
    check(apply("efx:nf:own_passes:730390", 0), "one pass again");
  }
  check(apply("efx:nf:tarjeta:730390", 0), "Automatic again, as the monitor's");
  check(fileText(neuralown::configPath()).find("offload = second") == std::string::npos, "its own line goes");
  std::printf("test_neural_offload: passed\n");
  return 0;
}
