// CPU-only panel test of Efectos → RENDERIZADO NEURONAL. Link with the spatialhub-panel objects in place of
// panel_main.cpp and run through tools/test_neural_section.sh, which gives it a temporary home, a stand-in
// neural-forge-cli and Neural Forge's two settings files. NEURAL_SECTION_RENDER=/path.png also writes the column.
#include "glutil.h"
#include "idioma.h"
#include "preferencias.h"
#include "vkui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

static void check(bool ok, const std::string &message) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", message.c_str());
    std::exit(1);
  }
}
static std::string asked() {
  std::ifstream f(std::getenv("NFCTL_FIXTURE"));
  std::stringstream text;
  text << f.rdbuf();
  return text.str();
}

int main() {
  check(std::getenv("NFCTL_FIXTURE") && std::getenv("ODYSSEYVK_NEURAL_FORGE_CLI"), "run through tools/test_neural_section.sh");
  std::string error;
  idioma::cargar();   // ODYSSEYVK_IDIOMA picks the language of the painted column
  Hud hud;
  check(hud.buildAtlas(&error), error);
  hud.animaciones(false);
  auto &st = hud.state();
  st.panel = st.marco = true;
  st.ask = false;
  st.pestana = 5;
  std::vector<std::string> ids;
  auto fill = [&] {
    prefs::llenar(st, prefs::leer(), {}, ids);
    check(ids.size() == st.items.size(), "row IDs match");
    hud.begin(1920, 1080);
  };
  auto has = [&](const std::string &id) { return std::count(ids.begin(), ids.end(), id) == 1; };
  auto row = [&](const std::string &id) -> Hud::ItemPanel & {
    check(has(id), "expected one row: " + id);
    return st.items[size_t(std::find(ids.begin(), ids.end(), id) - ids.begin())];
  };
  auto apply = [&](const std::string &id, int option, float fraction, bool released) {
    bool close = false;
    error.clear();
    const bool changed = prefs::aplicar(id, option, fraction, released, {}, &error, &close);
    fill();
    return changed;
  };

  fill();
  check(has("plegar:efx-neural") && !has("efx:nf:placement:"), "the section starts folded");
  check(row("plegar:efx-neural").nota == std::string("Neural Forge · ") + idioma::tr("Antes de DLSS"), "folded, it says where the model acts: " + row("plegar:efx-neural").nota);
  check(apply("plegar:efx-neural", 0, 0, true), "unfold");
  for (const char *id : {"efx:nf:donde:", "efx:nf:enabled:", "efx:nf:placement:", "efx:nf:network:", "efx:nf:strength:", "efx:nf:intensity:",
                         "efx:nf:local_tone:", "efx:nf:local_structure:", "efx:nf:style:", "efx:nf:scale:", "efx:nf:passes:",
                         "efx:nf:model_interval:", "efx:nf:auto_mask:", "efx:nf:mask_sky:", "efx:nf:mask_dark:", "efx:nf:mask_motion:",
                         "efx:nf:hud_detect:", "efx:nf:ghost_guard:", "efx:nf:hold_frame:", "efx:nf:sharpen_cas:", "efx:nf:clarity_strength:",
                         "efx:nf:compare_mode:"})
    check(has(id), std::string("row: ") + id);
  check(row("efx:nf:donde:").estadosOpc == std::vector<int>({0, 2}) && row("efx:nf:donde:").elegido == 0, "«En el visor» is grey");
  check(!apply("efx:nf:donde:", 1, 0, true) && asked().empty(), "and choosing it does nothing");
  check(row("efx:nf:placement:").opciones.size() == 4 && row("efx:nf:placement:").ayudas.size() == 4 && row("efx:nf:placement:").elegido == 1,
        "four placements with their help, the saved one chosen");
  check(row("efx:nf:strength:").elegido == 3 && row("efx:nf:enabled:").valor && row("efx:nf:network:").estadosOpc == std::vector<int>({0, 2}),
        "Overdrive recognised, the model on, no small network extracted");
  check(!has("efx:nf:compare_split:") && !has("efx:nf:compare_swap:"), "no divider while nothing is compared");

  check(apply("efx:nf:placement:", 2, 0, true) && asked() == "shmctl set placement upscaled\n", "after DLSS: " + asked());
  check(row("efx:nf:placement:").elegido == 2, "and the row follows what Neural Forge saved");
  check(apply("efx:nf:compare_mode:", 2, 0, true) && has("efx:nf:compare_split:") && has("efx:nf:compare_swap:"), "a wipe brings its divider");
  check(!apply("efx:nf:compare_split:", 0, 0.25f, false), "the divider waits for the release");
  check(apply("efx:nf:compare_split:", 0, 0.25f, true) && std::fabs(row("efx:nf:compare_split:").frac - 0.25f) < 1e-4f, "divider at a quarter");
  check(apply("efx:nf:compare_swap:", 0, 0, true) && row("efx:nf:compare_swap:").valor, "sides swapped");
  check(apply("efx:nf:strength:", 0, 0, true) && row("efx:nf:strength:").elegido == 0 &&
            std::fabs(row("efx:nf:intensity:").frac - 0.225f) < 1e-4f, "Light sets the four numbers");
  check(apply("efx:nf:scale:", 3, 0, true) && row("efx:nf:scale:").elegido == 3, "model resolution: performance");
  check(apply("efx:nf:enabled:", 0, 0, true) && !row("efx:nf:enabled:").valor &&
            row("plegar:efx-neural").nota == idioma::tr("apagado"), "the model off, and the header says so");
  const std::string sent = asked();
  for (const char *line : {"shmctl set compare_mode 2\n", "shmctl set compare_split 0.25\n", "shmctl set compare_swap 1\n", "shmctl set intensity 0.45\n",
                           "shmctl set local_tone 0.55\n", "shmctl set local_structure 0.25\n", "shmctl set skin_structure 0.15\n",
                           "shmctl set preupscale_scale 0.5\n", "shmctl set working_scale 0.5\n", "shmctl set enabled 0\n"})
    check(sent.find(line) != std::string::npos, std::string("sent to Neural Forge: ") + line + " in\n" + sent);
  check(!apply("efx:nf:passes:", 7, 0, true) && !apply("efx:nf:nonsense:", 0, 0, true), "nothing outside its options is sent");
  check(setenv("NFCTL_REFUSE", "1", 1) == 0 && !apply("efx:nf:style:", 2, 0, true) &&
            error == idioma::trf("Neural Forge no lo aceptó: {}", {"shmctl set: no"}), "its refusal reaches the notice: " + error);
  unsetenv("NFCTL_REFUSE");

  // a game's own page: the same rows, sent as that game's own settings
  check(apply("efx:abrir:730390", 0, 0, true) && has("efx:nf:placement:730390") && !has("efx:nf:placement:"), "a game's own page");
  check(!row("efx:nf:placement:730390").propio && row("efx:nf:placement:730390").elegido == 2, "it follows the settings for all games");
  check(apply("efx:nf:placement:730390", 3, 0, true) && asked().find("game-settings set 730390 placement present\n") != std::string::npos &&
            row("efx:nf:placement:730390").elegido == 3 && row("efx:nf:placement:730390").propio, "its own placement, marked as its own");
  check(apply("efx:abrir:*", 0, 0, true) && row("efx:nf:placement:").elegido == 2, "and everybody's is untouched");

  if (const char *png = std::getenv("NEURAL_SECTION_RENDER")) {
    apply("efx:nf:enabled:", 0, 0, true);
    const int width = 1920, height = 1080;
    for (int page = 0; page < 3; page++) {
      st.corrida = page * 900.0f;
      hud.begin(width, height);
      std::vector<float> pixels;
      hud.pintarCpu(0, 0, width, height, pixels);
      std::vector<uint8_t> rgba(pixels.size());
      for (size_t i = 0; i < pixels.size(); ++i) {
        const float a = pixels[(i / 4) * 4 + 3];
        const float value = (i % 4 == 3 || a < .0001f) ? pixels[i] : pixels[i] / a;
        rgba[i] = static_cast<uint8_t>(std::lround(255 * std::clamp(value, 0.0f, 1.0f)));
      }
      std::string path = png;
      if (page) path.insert(path.rfind('.'), "-" + std::to_string(page + 1));
      check(glPngSave(path.c_str(), width, height, rgba.data()), "save CPU render");
    }
  }
  std::puts("PASS neural rendering section");
  return 0;
}
