// CPU-only panel test of (3.5.12) a game's CPU cores row (src/cpu_placement.h) in its Integraciones page: only on a CPU with two
// L3 sizes, its four options in cpuplace::Cores' order, the game's own choice written to integraciones.conf, the notice, and
// GameMode's note under it. On a CPU with one L3 size the row is not there at all, nor (3.6.2) while serve.conf leaves CPU
// placement off, as it is by default.
// Run through tools/test_cpu_placement_panel.sh, which gives it a temporary home. CPU_PLACEMENT_RENDER=/dir paints the page.
#include "ajuste.h"
#include "cpu_placement.h"
#include "glutil.h"
#include "idioma.h"
#include "integraciones.h"
#include "preferencias.h"
#include "util.h"
#include "vkui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

static int failures = 0;
static void check(bool ok, const std::string &message) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", message.c_str());
  if (!ok) failures++;
}

int main() {
  const std::string home = std::getenv("HOME") ? std::getenv("HOME") : "";
  if (home.empty() || home.find("cpu-placement-panel") == std::string::npos) {
    std::fprintf(stderr, "run through tools/test_cpu_placement_panel.sh (a throwaway HOME)\n");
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
  const std::string app = "4000";
  std::vector<std::string> ids;
  std::vector<prefs::Juego> games(1);
  games[0].id = app, games[0].nombre = "Test Game";
  auto fill = [&] {
    prefs::llenar(st, prefs::leer(), games, ids);
    hud.begin(1920, 1080);
  };
  auto has = [&](const std::string &id) { return std::count(ids.begin(), ids.end(), id) == 1; };
  auto row = [&](const std::string &id) -> Hud::ItemPanel & { return st.items[size_t(std::find(ids.begin(), ids.end(), id) - ids.begin())]; };
  auto noteBelow = [&](const std::string &id) -> std::string {
    const auto it = std::find(ids.begin(), ids.end(), id);
    if (it == ids.end()) return std::string();
    const size_t k = size_t(it - ids.begin()) + 1;
    return k < st.items.size() && st.items[k].tipo == Hud::ItemPanel::Nota ? st.items[k].rotulo : std::string();
  };
  const char *renderDir = std::getenv("CPU_PLACEMENT_RENDER");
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

  st.pestana = 2;
  prefs::integracionesDe(app);
  fill();
  const cpuplace::Topology cpus = cpuplace::readTopology();
  const std::string id = "integ:cpu_cores";
  if (!cpus.split()) {
    check(!has(id), "one L3 size on this CPU: no CPU cores row");
    std::printf("%s\n", failures ? "FAILED" : "all right");
    return failures ? 1 : 0;
  }
  std::printf("this CPU: cache CCD %s, other %s\n", cpuplace::listText(cpus.cache).c_str(), cpuplace::listText(cpus.other).c_str());
  /* (3.6.2) CPU placement is off by default: no row until serve.conf says cpu_placement = on */
  check(!has(id), "two L3 sizes, cpu_placement not set: no CPU cores row");
  check(ajuste::fijarEnServeConf("cpu_placement", "on", &error), "cpu_placement = on in serve.conf: " + error);
  fill();
  check(has(id), "two L3 sizes and cpu_placement = on: the game's CPU cores row is there");
  check(row(id).opciones.size() == 4 && row(id).ayudas.size() == 4 && row(id).elegido == 0 && !row(id).propio,
        "four options, Automático chosen, inherited from all games");
  check(row(id).ayudas[0].find(cpuplace::listText(cpus.cache)) != std::string::npos, "its help names the cache CCD's CPUs: " + row(id).ayudas[0]);
  check(noteBelow(id).empty(), "no note without GameMode or taskset");
  paint("integ-cpu-cores", id);

  bool close = false;
  error.clear();
  check(prefs::aplicar(id, 2, 0.0f, true, games, &error, &close), "Frecuencia chosen");
  check(error == idioma::tr("Núcleos del juego: vale al volver a abrir el juego"), "and the notice says when it applies: " + error);
  fill();
  check(row(id).elegido == 2 && row(id).propio, "the row says Frecuencia, the game's own");
  check(integ::efectivo(integ::cargar(), app).at("cpu_cores") == "frequency" && integ::efectivo(integ::cargar(), "").at("cpu_cores") == "auto",
        "integraciones.conf: cpu_cores = frequency in the game, auto for all games");
  error.clear();
  check(!prefs::aplicar(id, 2, 0.0f, true, games, &error, &close), "choosing it again changes nothing");

  integ::Estado e = integ::cargar();
  integ::fijar(e, app, "comando", "gamemoderun");
  check(integ::guardar(e), "gamemoderun in the game's commands");
  fill();
  const std::string gm = idioma::tr("GameMode fija los núcleos de este juego: SpatialHub solo mueve sus procesos al otro lado");
  check(noteBelow(id) == gm, "GameMode's note under the row: " + noteBelow(id));
  check(row(id).estadosOpc == std::vector<int>({0, 2, 2, 0}) && row(id).ayudas[1] == gm, "Caché 3D and Frecuencia in grey with GameMode's reason");
  error.clear();
  const bool refused = !prefs::aplicar(id, 1, 0.0f, true, games, &error, &close);
  check(refused && error == gm, "and refused with it: " + error);
  error.clear();
  check(prefs::aplicar(id, 3, 0.0f, true, games, &error, &close), "Sin cambiar can still be chosen");
  fill();
  paint("integ-cpu-cores-gamemode", id);

  std::printf("%s\n", failures ? "FAILED" : "all right");
  return failures ? 1 : 0;
}
