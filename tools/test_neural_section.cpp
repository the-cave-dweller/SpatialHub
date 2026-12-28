// CPU-only panel test of Efectos → «Renderizado neuronal», the tab of its own it has since 2.7.0. Link with the spatialhub-panel objects in place of
// panel_main.cpp and run through tools/test_neural_section.sh, which gives it a temporary home, a stand-in
// neural-forge-cli and Neural Forge's two settings files. NEURAL_SECTION_RENDER=/path.png also writes the column.
#include "glutil.h"
#include "idioma.h"
#include "efectos.h"
#include "integraciones.h"
#include "neural_fovea.h"

#include "neural_forge_ctl.h"
#include "neural_models.h"
#include "neural_plugin_ctl.h"
#include "neural_profiles.h"
#include "neural_switch.h"
#include "neural_viewer_host.h"
#include "preferencias.h"
#include "vkui.h"
#include "pinned_tabs.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include <sys/stat.h>
#include <unistd.h>

// NEURAL_SECTION_KEEP_GOING=1: a failed check is told and the test goes on (for painting the column in other languages, where some checks
// compare Spanish sentences)
static void check(bool ok, const std::string &message) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", message.c_str());
    if (!std::getenv("NEURAL_SECTION_KEEP_GOING")) std::exit(1);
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
  {
    constexpr int width = 1280, height = 720;
    st.padLauncher.visible = st.padLauncher.game = st.padLauncher.recenterDot = true;
    for (bool acknowledged : {false, true}) {
      st.padLauncher.recenterDone = acknowledged;
      hud.begin(width, height, height);
      std::vector<float> pixels;
      hud.pintarCpu(0, 0, width, height, pixels);
      size_t visible = 0, outside = 0;
      for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
          if (pixels[4 * (y * width + x) + 3] <= 0.01f) continue;
          ++visible;
          if (std::abs(x - width / 2) > 9 || std::abs(y - height / 2) > 9) ++outside;
        }
      }
      const float *center = &pixels[4 * ((height / 2) * width + width / 2)];
      check(visible > 20 && outside == 0 && center[3] > 0.8f, "the recenter target is centered and the rest of the game stays clear");
      check(acknowledged ? center[1] > center[0] + 0.3f : std::fabs(center[1] - center[0]) < 0.05f,
            "the HUD acknowledges recentering by changing the dot from white to green");
    }
    st.padLauncher = {};
  }
  {
    Hud wallpapers;
    check(wallpapers.buildAtlas(&error), error);
    wallpapers.animaciones(false);
    auto &state = wallpapers.state();
    state.panel = state.marco = true;
    state.pestanas = {"3D", "Juegos", "Integraciones", "Ajustes", "", "Efectos", "Fondos"};
    state.ordenPestanas = {0, 1, 2, 3};
    wallpapers.begin(1920, 1080, 1080);
    const auto targets = wallpapers.padTargets();
    const auto open = std::find_if(targets.begin(), targets.end(), [](const auto &t) { return t.hit == Hud::HitPanelPestana && t.sub == 6; });
    check(open != targets.end(), "the hub shows the Wallpapers launcher");
    int item = -1, sub = -1;
    float value = 0;
    check(wallpapers.hitDetalle(open->x + open->w / 2, open->y + open->h / 2, &item, &sub, &value) == Hud::HitPanelPestana && sub == 6,
          "the real hub launcher dispatches the Wallpapers page");
    state.pageFrom = state.pestana, state.pestana = state.chipPage = sub;
    state.vistaFondos = true;
    const auto columnX = [&] {
      wallpapers.begin(1920, 1080, 1080);
      float x = 0;
      check(wallpapers.panelBounds(&x, nullptr, nullptr, nullptr) && wallpapers.floatingColumns(), "Wallpapers opens as a floating column");
      return x;
    };
    wallpapers.followColumnPointer(0.05f);
    const float left = columnX();
    check(left < 80 && !wallpapers.followColumnPointer(0.5f) && columnX() == left, "center motion leaves Wallpapers on the left");
    check(wallpapers.followColumnPointer(0.95f), "Wallpapers follows the mouse across the desktop");
    const float right = columnX();
    check(right > 1200 && !wallpapers.followColumnPointer(0.5f) && columnX() == right, "Wallpapers holds its right-hand position");
    state.arrastrandoRaya = true;
    check(!wallpapers.followColumnPointer(0.05f) && columnX() == right, "dragging the divider cannot switch sides");
    state.arrastrandoRaya = false;
    check(wallpapers.followColumnPointer(0.25f) && columnX() == left, "after dragging, Wallpapers follows the pointer back");
  }
  st.panel = st.marco = true;
  st.ask = false;
  st.pestana = 5;
  std::vector<std::string> ids;
  auto fill = [&] {
    prefs::llenar(st, prefs::leer(), {}, ids);
    check(ids.size() == st.items.size(), "row IDs match");
    hud.begin(1920, 1080);
  };
  const auto itemIndex = [&](const std::string &id, bool editor) {
    int found = -1;
    for (size_t i = 0; i < ids.size(); ++i) {
      if (ids[i] != id || st.items[i].passEditorRow != editor) continue;
      check(found < 0, "duplicate row in the same pane: " + id);
      found = (int)i;
    }
    return found;
  };
  const auto has = [&](const std::string &id) { return itemIndex(id, false) >= 0 || itemIndex(id, true) >= 0; };
  auto row = [&](const std::string &id) -> Hud::ItemPanel & {
    const int editor = itemIndex(id, true);
    const int index = editor >= 0 ? editor : itemIndex(id, false);
    check(index >= 0, "expected a row: " + id);
    return st.items[(size_t)index];
  };
  auto apply = [&](const std::string &id, int option, float fraction, bool released) {
    bool close = false;
    error.clear();
    const bool changed = prefs::aplicar(id, option, fraction, released, {}, &error, &close);
    fill();
    return changed;
  };

  // (2.7.0) the tab's header: «RENDERIZADO NEURONAL · …», whose note says who renders, where, and whether it is on
  auto header = [&]() -> Hud::ItemPanel & {
    const auto it = std::find_if(st.items.begin(), st.items.end(), [](const Hud::ItemPanel &r) {
      return r.tipo == Hud::ItemPanel::Seccion && r.rotulo.rfind(idioma::trf("RENDERIZADO NEURONAL · {}", {""}), 0) == 0;
    });
    check(it != st.items.end(), "the neural rendering tab's header");
    return *it;
  };
  auto nowRow = [&]() -> Hud::ItemPanel & {
    const auto it = std::find_if(st.items.begin(), st.items.end(), [](const Hud::ItemPanel &r) { return r.tipo == Hud::ItemPanel::Info && r.rotulo == idioma::tr("Ahora"); });
    check(it != st.items.end(), "the «Ahora» row");
    return *it;
  };
  const std::string nobody = idioma::tr("Ningún juego con Neural Forge abierto: lo que cambies se guarda para el siguiente.");
  const auto actsIn = [](const char *where) { return idioma::trf("El modelo actúa en: {}", {idioma::tr(where)}); };

  // (2.6.25) a game that closed: its values stay in the channel (frames counted, «holding before the upscaler»), and they are not «now»
  setenv("NFCTL_STILL", "1", 1);
  fill();
  // (2.7.0) Rodolfo: «me mezclaste todo en el panel de efectos y es demasiado», «no son lo mismo los efectos de shader que los
  // efectos neurales». Two tabs at the top of the page, and nothing of one kind in the other's
  check(!ids.empty() && ids[0] == "efx:tab" && row("efx:tab").tabs && row("efx:tab").opciones.size() == 2 && row("efx:tab").elegido == 0,
        "two tabs at the top of the page, the shader effects' first");
  check(has("efx:donde:") && has("efx:pagina") && !has("efx:nf:donde:") && !has("efx:nf:placement:") && !has("efx:nf:compare_mode:"),
        "the shader effects' tab has nothing of the neural rendering");
  check(apply("efx:tab", 1, 0, true) && row("efx:tab").elegido == 1 && st.subPage == 1, "the neural rendering tab");
  check(!has("efx:donde:") && !has("efx:pagina") && !has("efx:puestos") && has("efx:nf:donde:") && has("efx:nf:enabled:"),
        "and it has nothing of the shader effects");
  check(header().nota == std::string("Neural Forge · ") + idioma::tr("Antes de DLSS"), "its header says who renders and where: " + header().nota);
  {
    const std::string cli = std::getenv("ODYSSEYVK_NEURAL_FORGE_CLI");
    const auto hidden = [&]() {
      for (const auto &r : st.items) {
        auto namesForge = [](const std::string &s) {
          return s.find("Neural Forge") != std::string::npos || s.find("NEURAL_FORGE") != std::string::npos ||
                 s.find("neural-forge") != std::string::npos;
        };
        if (namesForge(r.rotulo) || namesForge(r.valorTexto) || namesForge(r.ayuda) || namesForge(r.nota)) return false;
        for (const auto &s : r.opciones) if (namesForge(s)) return false;
        for (const auto &s : r.ayudas) if (namesForge(s)) return false;
      }
      return true;
    };
    setenv("ODYSSEYVK_NEURAL_FORGE_CLI", "-", 1);
    fill();
    check(hidden() && has("efx:nf:donde_local:") && !has("efx:nf:enabled:") &&
          row("efx:nf:donde_local:").opciones.size() == 2, "local renderer only, no provider prompts");
    check(!apply("efx:nf:donde:", 0, 0, true) && !apply("efx:nf:donde_local:", 2, 0, true),
          "stale or out-of-bounds selection cannot select a missing provider");
    setenv("ODYSSEYVK_NEURAL_FORGE_CLI", cli.c_str(), 1);
    fill();
    check(has("efx:nf:donde:") && row("efx:nf:donde:").opciones.size() == 3 &&
          !apply("efx:nf:donde_local:", 0, 0, true), "reinstalled tool returns without remapping a queued local click");
  }
  check(apply("efx:tab_step", 1, 0, true) && row("efx:tab").elegido == 0 && apply("efx:tab_step", -1, 0, true) && row("efx:tab").elegido == 1,
        "the controller's LB and RB go round the two");
  // (3.1.2) Rodolfo: «que todo lo innecesario vaya al dropdown». Neural Forge's page in sight: where, on or off, the profiles, the look and
  // the passes; the rest under one fold at the foot, folded
  {
    const auto at = [&](const std::string &id) { return (int)(std::find(ids.begin(), ids.end(), id) - ids.begin()); };
    check(has("plegar:efx-nf-more") && row("plegar:efx-nf-more").plegable && !row("plegar:efx-nf-more").valor && at("plegar:efx-nf-more") == (int)ids.size() - 1,
          "«Más» is the last row, folded");
    // (3.2) «Dónde actúa» is set once: under «Más» too, and «Modelo cada» is gone
    for (const char *id : {"efx:nf:donde:", "efx:nf:enabled:", "integ:perfil_neural:", "efx:nf:strength:", "efx:nf:intensity:",
                           "efx:nf:style:", "efx:nf:passes:"})
      check(has(id) && at(id) < at("plegar:efx-nf-more"), std::string("in sight: ") + id);
    for (const char *id : {"efx:nf:network:", "efx:nf:local_tone:", "efx:nf:local_structure:", "efx:nf:sharpen_cas:", "efx:nf:clarity_strength:",
                           "efx:nf:scale:", "efx:nf:placement:", "plegar:efx-nf-masks", "efx:nf:line:", "efx:nf:model_interval:"})
      check(!has(id), std::string("under «Más» (or gone): ") + id);
    check(apply("plegar:efx-nf-more", 0, 0, true) && row("plegar:efx-nf-more").valor && has("efx:nf:network:") && has("plegar:efx-nf-masks") &&
              at("plegar:efx-nf-more") < at("efx:nf:network:") && at("efx:nf:passes:") < at("plegar:efx-nf-more"),
          "unfolded, they come after it; it stays open for the rest of this test");
    // (3.2) «Diagnóstico», the last fold under «Más»: «Ahora» and the preview's line; open for the rest of this test too
    check(!has("efx:nf:model_interval:") && has("plegar:efx-nf-diag") && !has("efx:nf:line:") && apply("plegar:efx-nf-diag", 0, 0, true) &&
              has("efx:nf:line:") && at("plegar:efx-nf-diag") < at("efx:nf:line:"),
          "no «Modelo cada»; «Diagnóstico» folded at the foot of «Más», with the preview's line in it");
  }
  check(!has("efx:nf:auto_mask:") && row("plegar:efx-nf-masks").plegable && apply("plegar:efx-nf-masks", 0, 0, true) && has("efx:nf:auto_mask:"),
        "the masks' seven switches come folded");
  fill();
  fill();
  check(nowRow().nota == nobody && row("efx:nf:placement:").nota.empty(), "a closed game's leftovers are not shown as now: " + nowRow().nota);
  unsetenv("NFCTL_STILL");
  fill();
  check(nowRow().nota == actsIn("Antes de DLSS") && row("efx:nf:placement:").nota.empty(), "a game runs, where it was chosen: " + nowRow().nota);
  for (const char *id : {"efx:nf:donde:", "efx:nf:enabled:", "efx:nf:placement:", "efx:nf:network:", "efx:nf:strength:", "efx:nf:intensity:",
                         "efx:nf:local_tone:", "efx:nf:local_structure:", "efx:nf:style:", "efx:nf:scale:", "efx:nf:passes:",
                         "efx:nf:auto_mask:", "efx:nf:mask_sky:", "efx:nf:mask_dark:", "efx:nf:mask_motion:",
                         "efx:nf:hud_detect:", "efx:nf:ghost_guard:", "efx:nf:hold_frame:", "efx:nf:sharpen_cas:", "efx:nf:clarity_strength:"})
    check(has(id), std::string("row: ") + id);
  // (2.7.0) Rodolfo: «no veo ninguna opción que no sea Neural Forge, no veo nuestro modelo». SpatialHub's own renderer is always
  // among the places: in grey while its plugin is not installed, with how to install it under the row
  // A detected card adds its name and, for a planned route, the profile marker.
  const auto routeLabel = [&](size_t index, const std::string &label) {
    const auto &options = row("efx:nf:donde:").opciones;
    const std::string prefix = label + " · ";
    return index < options.size() && (options[index] == label || (options[index].size() > prefix.size() && options[index].rfind(prefix, 0) == 0));
  };
  check(row("efx:nf:donde:").opciones.size() == 3 && routeLabel(0, idioma::tr("En el juego · Neural Forge")) && routeLabel(1, idioma::tr("En el juego · SpatialHub")) &&
            row("efx:nf:donde:").estadosOpc == std::vector<int>({0, 2, 2}) && row("efx:nf:donde:").elegido == 0,
        "three places to run: SpatialHub's in grey without its plugin, and the viewer's in grey");
  check(has("efx:nf:copy_install:") && row("efx:nf:copy_install:").tipo == Hud::ItemPanel::Linea &&
            row("efx:nf:copy_install:").valorTexto.find("spatialhub-neural/main/install.sh | SPATIALHUB_PLUGIN_HOST_QUERY=1 sh") != std::string::npos &&
            row("efx:nf:copy_install:").valorTexto.find("sudo") == std::string::npos,
        "and how to install it: its repository's one-line installer, for one user");
  check(!apply("efx:nf:donde:", 1, 0, true) && error == idioma::tr("Falta el complemento de SpatialHub: instálalo con la orden de abajo") && asked().empty() &&
            !neuralown::read("").enabled,
        "choosing it without the plugin says what is missing and changes nothing: " + error);
  // (2.7.5) «En el visor» is the plugin's viewer module: in grey while that is not installed, and choosing it says so
  check(!apply("efx:nf:donde:", 2, 0, true) && asked().empty() && error == idioma::trf("No se puede encender en el visor: {}", {idioma::tr("sin el módulo")}),
        "the viewer's place without its module says what is missing and changes nothing: " + error);
  {
    const auto &where = row("efx:nf:donde:");
    check(routeLabel(2, idioma::tr("En el visor")) && where.ayudas.size() == 3 &&
              (where.tipo == Hud::ItemPanel::Desplegable ? where.ayudas[2] == idioma::tr("sin el módulo") : where.ayudas[2].find("DLSS") != std::string::npos),
          "the viewer's drop-down explains the missing module and the full row explains the viewer's role");
  }
  check(row("efx:nf:placement:").opciones.size() == 4 && row("efx:nf:placement:").ayudas.size() == 4 && row("efx:nf:placement:").elegido == 1,
        "four placements with their help, the saved one chosen");
  check(row("efx:nf:strength:").elegido == 3 && row("efx:nf:enabled:").valor && row("efx:nf:network:").estadosOpc == std::vector<int>({0, 2}),
        "Overdrive recognised, the model on, no small network extracted");
  // (2.7.1) Rodolfo: «no debe haber un slider aparte … ni para neural forge ni para nuestro plugin»: the only compare is the preview's line
  check(!has("efx:nf:compare_mode:") && !has("efx:nf:compare_split:") && !has("efx:nf:compare_swap:") && has("efx:nf:line:"),
        "no compare, divider or swap of its own: the preview's line is the only one");

  check(apply("efx:nf:placement:", 2, 0, true) && asked() == "shmctl set placement upscaled\n", "after DLSS: " + asked());
  check(row("efx:nf:placement:").elegido == 2, "and the row follows what Neural Forge saved");
  check(nowRow().nota == actsIn("Después de DLSS") && row("efx:nf:placement:").nota.empty(), "«Ahora» follows it too: " + nowRow().nota);
  // what the game that runs does when it is not what the page has chosen
  check(apply("efx:nf:placement:", 0, 0, true) && row("efx:nf:placement:").elegido == 0 &&
            row("efx:nf:placement:").nota == idioma::trf("Auto eligió: {}", {idioma::tr("Antes de DLSS")}), "Auto says where it landed: " + row("efx:nf:placement:").nota);
  setenv("NFCTL_STATE", "5 (DLSS input identified, not holding)", 1);
  setenv("NFCTL_REASON", "the DLSS submit waits on a timeline value not reached yet", 1);
  check(apply("efx:nf:placement:", 1, 0, true) && row("efx:nf:placement:").elegido == 1 &&
            row("efx:nf:placement:").nota == idioma::trf("Neural Forge no lo corre ahí, sino en: {}", {idioma::tr("Fotograma terminado")}) +
                                                 " · the DLSS submit waits on a timeline value not reached yet",
        "before DLSS chosen, the finished frame used: said, with Neural Forge's why: " + row("efx:nf:placement:").nota);
  check(nowRow().nota == actsIn("Fotograma terminado") + " · the DLSS submit waits on a timeline value not reached yet", "and «Ahora» the same: " + nowRow().nota);
  unsetenv("NFCTL_STATE");
  unsetenv("NFCTL_REASON");
  setenv("NFCTL_GAME_PLACEMENT", "3", 1);
  fill();
  check(row("efx:nf:placement:").elegido == 1 &&
            row("efx:nf:placement:").nota == idioma::trf("El juego abierto usa «{}», no lo de esta página", {idioma::tr("Fotograma terminado")}) &&
            nowRow().nota == actsIn("Fotograma terminado"),
        "a game with a Placement of its own: the page keeps its choice and says what that game uses: " + row("efx:nf:placement:").nota);
  unsetenv("NFCTL_GAME_PLACEMENT");
  check(apply("efx:nf:placement:", 2, 0, true) && row("efx:nf:placement:").nota.empty(), "back after DLSS");
  {
    const std::string before = asked();
    check(!apply("efx:nf:compare_mode:", 2, 0, true) && !apply("efx:nf:compare_split:", 0, 0.25f, true) && !apply("efx:nf:compare_swap:", 0, 0, true) && asked() == before,
          "what is gone is not taken from outside either, and nothing is sent to Neural Forge");
  }
  check(apply("efx:nf:strength:", 0, 0, true) && row("efx:nf:strength:").elegido == 0 &&
            std::fabs(row("efx:nf:intensity:").frac - 0.225f) < 1e-4f, "Light sets the four numbers");
  check(apply("efx:nf:scale:", 3, 0, true) && row("efx:nf:scale:").elegido == 3, "model resolution: performance");
  check(apply("efx:nf:enabled:", 0, 0, true) && !row("efx:nf:enabled:").valor &&
            header().nota == std::string("Neural Forge · ") + idioma::tr("apagado"), "the model off, and the header says so: " + header().nota);
  const std::string sent = asked();
  for (const char *line : {"shmctl set intensity 0.45\n",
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

  // (2.6.31) Rodolfo: «encender no hacía nada en Neural Forge desde el menú de Efectos». The panel open over the game whose
  // page it is: its switch is saved as the game's own and goes to the channel of the game that runs as well, by itself
  // (Neural Forge only puts a game's own change there when the game was opened with settings of its own)
  prefs::juegoDelPanel("730390");
  check(apply("efx:abrir:730390", 0, 0, true) && has("efx:nf:enabled:730390"), "the game's page, over the game");
  const bool wasOn = row("efx:nf:enabled:730390").valor;
  check(apply("efx:nf:enabled:730390", 0, 0, true) && row("efx:nf:enabled:730390").valor != wasOn && row("efx:nf:enabled:730390").propio && error.empty() &&
            asked().find(std::string("game-settings set 730390 enabled ") + (wasOn ? "0" : "1") + "\nalone: shmctl set enabled " + (wasOn ? "0" : "1") + "\n") !=
                std::string::npos,
        "the game's switch: saved as its own, then the running game's channel alone: " + asked());
  check(setenv("NFCTL_LIVE_FAILS", "1", 1) == 0 && apply("efx:nf:hold_frame:730390", 0, 0, true) &&
            error == idioma::tr("Guardado para este juego. El juego abierto lo toma al volver a abrirlo."),
        "when the channel cannot be reached it is saved all the same, and the notice says when it will count: " + error);
  unsetenv("NFCTL_LIVE_FAILS");
  prefs::juegoDelPanel("");
  check(apply("efx:nf:mask_dark:730390", 0, 0, true) && error.empty() && asked().find("alone: shmctl set mask_dark") == std::string::npos,
        "a game's page without that game under the panel: saved for its next start, nothing sent to the channel");
  check(apply("efx:abrir:*", 0, 0, true), "back to everybody's");

  // (2.6.25) Integraciones › TARJETA GRÁFICA › «Neural Forge procesa en», with cards and layers this machine need not have
  {
    using namespace launchdecision;
    NfLayer newer, older, none;
    newer.known = newer.offload = newer.afterDlss = newer.trial = newer.pacing = newer.secondPresent = true;
    older.known = older.offload = true;   // main's 4.6.0: a second card, no trial, no present of its own
    none.known = true;                    // before 4.2.0
    prefs::NfSecondCard c;
    c.gameCard = "RTX 4090", c.secondCard = "RTX 5080", c.link = "PCIe 4.0 x4";
    Hud::ItemPanel choice, comes;
    const auto rows = [&] { prefs::nfSecondCardRows(c, choice, comes); };
    const auto starts = [](const std::string &text, const std::string &with) { return text.rfind(with, 0) == 0; };
    const std::string faster = idioma::tr("Neural Forge la compara con la del juego y deja el modelo en la más rápida");

    c.in.layer = newer;   // nothing chosen: Automatic
    rows();
    check(choice.opciones == std::vector<std::string>({idioma::tr("Automática"), "RTX 4090", idioma::trf("{} · ida y vuelta", {"RTX 5080"}),
                                                       idioma::trf("{} · la muestra ella", {"RTX 5080"})}) &&
              choice.ayudas.size() == 4 && choice.elegido == 0 && choice.estadosOpc == std::vector<int>({0, 0, 0, 0}),
          "four choices, Automatic first and chosen as it comes");
    check(comes.nota.find(faster) != std::string::npos && comes.rotulo == idioma::trf("Con «{}»", {idioma::tr("Auto")}), "Automatic says Neural Forge compares the cards: " + comes.nota);
    c.in.layer = older;
    rows();
    check(choice.elegido == 0 && choice.estadosOpc == std::vector<int>({0, 0, 0, 2}) &&
              comes.nota == idioma::tr("Este Neural Forge no compara las tarjetas: el modelo se queda en la del juego") &&
              choice.ayudas[0].find("4.7.0") != std::string::npos && choice.ayudas[3].find("Second GPU shows the frame") != std::string::npos,
          "a layer without the trial: Automatic says there is none and keeps the game's card; «shows it itself» in grey: " + comes.nota);
    c.in.layer = NfLayer();
    rows();
    check(choice.elegido == 0 && choice.estadosOpc == std::vector<int>({0, 0, 0, 0}) &&
              comes.nota == idioma::tr("No se sabe si este Neural Forge compara las tarjetas: el modelo se queda en la del juego"),
          "a layer that was not found: nothing in grey, and the game's card: " + comes.nota);
    c.in.layer = none, c.in.mode = NfMode::GameCard;
    rows();
    check(choice.elegido == 1 && choice.estadosOpc == std::vector<int>({0, 0, 2, 2}), "a layer without a second card: both ways of using one in grey");

    // a saved `nf_offload = 1`: the card named by hand, its trial on
    c.in.mode = NfMode::RoundTrip, c.in.layer = newer;
    rows();
    check(choice.elegido == 0, "where the layer compares, that is Automatic");
    c.in.layer = older;
    rows();
    check(choice.elegido == 2 && comes.nota.find(faster) == std::string::npos, "and where it does not, the round trip");
    c.in.layer = newer, c.in.keepOnSecond = true, c.in.placement = NfPlacement::FinishedFrame;
    rows();
    check(choice.elegido == 2 && comes.nota == idioma::trf("{}: cada cuadro va y vuelve, y se muestra un cuadro más tarde", {"RTX 5080"}) &&
              comes.rotulo == idioma::trf("Con «{}»", {idioma::tr("Fotograma terminado")}), "kept on the second card, on the finished frame: " + comes.nota);
    c.in.placement = NfPlacement::BeforeDlss;
    rows();
    check(comes.nota == idioma::trf("{}: el retoque se aplica al cuadro siguiente; nada se muestra más tarde", {"RTX 5080"}), "before DLSS: the edit a frame late: " + comes.nota);
    c.in.placement = NfPlacement::AfterDlss, c.in.layer = older;
    rows();
    check(comes.nota == idioma::tr("Después de DLSS, este Neural Forge deja el modelo en la tarjeta del juego"), "an older layer after DLSS: " + comes.nota);

    // the second card shows the frame
    c.in = NfInput();
    c.in.mode = NfMode::SecondShows, c.in.layer = newer, c.in.placement = NfPlacement::FinishedFrame, c.in.desktopOnSecond = Tri::Yes;
    rows();
    check(choice.elegido == 3 && comes.nota == idioma::trf("{} corre el modelo y muestra el cuadro: un solo cruce, nada vuelve", {"RTX 5080"}), "it shows it: " + comes.nota);
    c.in.desktopOnSecond = Tri::No, c.desktopCard = "RTX 4090";
    rows();
    check(starts(comes.nota, idioma::trf("El escritorio dibuja en la {}: la {} no puede mostrar la ventana", {"RTX 4090", "RTX 5080"})) &&
              comes.ayuda.find(idioma::tr("Tarjeta del juego")) != std::string::npos && comes.nota.find(faster) != std::string::npos,
          "the desktop on the other card: why, what to try, and the round trip meanwhile: " + comes.nota);
    c.in.desktopOnSecond = Tri::Yes, c.in.placement = NfPlacement::Auto;
    rows();
    check(starts(comes.nota, idioma::tr("Para que la muestre ella hace falta «Fotograma terminado»")), "the model elsewhere than the finished frame: " + comes.nota);
    c.in.placement = NfPlacement::FinishedFrame, c.in.insideGamescope = true;
    c.live = "second GPU shows the frames: RTX 5080; 900 shown, 12 skipped (1%), copy 4.1 ms";
    rows();
    check(starts(comes.nota, idioma::trf("Ahora: {}", {c.live})) && comes.nota.find(idioma::tr("dentro de gamescope no está medido")) != std::string::npos,
          "with a game running, Neural Forge's own line first; inside gamescope, said: " + comes.nota);
    c.in.layer = older, c.live.clear();
    rows();
    check(choice.elegido == 3 && choice.estadosOpc[3] == 0 && starts(comes.nota, idioma::tr("Este Neural Forge no trae ese modo")),
          "chosen on a layer that has not got it: it stays in sight, and the row says so: " + comes.nota);
    c.in = NfInput(), c.in.layer = newer, c.steamGame = false, c.own = true;
    rows();
    check(choice.estadosOpc == std::vector<int>({0, 0, 0, 2}) && choice.propio, "another store's game: «shows it itself» in grey, the rest as its own");
  }

  // (2.7.0) named profiles of what the page shows (neural_profiles.h): typed into the section's field, loaded with a click,
  // deleted with the cross twice. With Neural Forge they are a snapshot of its settings, put back through its command line
  {
    const auto type = [&](const std::string &field, const std::string &text) {
      std::string said;
      check(apply(field, 0, 0, true) && prefs::editandoTexto(), "the field takes the keyboard: " + field);
      prefs::teclaTexto("", text, {}, &said);
      prefs::teclaTexto("Return", "", {}, &said);
      fill();
      return said;
    };
    using namespace neuralprofiles;
    check(has("integ:perfil_neural:") && list(kForge, kEveryone).empty(), "the section has a field to keep what is set, and nothing saved yet");
    check(type("integ:perfil_neural:", "a/b") == idioma::tr("ese nombre no vale: hasta 40 letras, sin / : ni puntos") && list(kForge, kEveryone).empty(),
          "a name that will not do is said, and nothing is saved");
    apply("efx:nf:strength:", 0, 0, true);   // Light: 0.45, 0.55, 0.25, 0.15
    check(type("integ:perfil_neural:", "Suave") == idioma::trf("perfil «{}» guardado", {"Suave"}) && list(kForge, kEveryone) == std::vector<std::string>({"Suave"}),
          "what the page shows, kept under a name");
    Values kept;
    check(load(kForge, kEveryone, "Suave", &kept), "the profile's file");
    const auto valueOf = [&](const char *k) {
      for (const auto &[key, v] : kept)
        if (key == k) return v;
      return std::string("(none)");
    };
    check(std::fabs(std::atof(valueOf("intensity").c_str()) - 0.45) < 1e-6 && std::fabs(std::atof(valueOf("local_tone").c_str()) - 0.55) < 1e-6 &&
              valueOf("enabled") == "(none)",
          "it carries the section's settings and not the model's switch: intensity " + valueOf("intensity"));
    // (3.1.2) the picker in sight says it is the one the page shows; under «Más», its row to rename it, with its cross
    const std::string button = "efx:nf:perfil||default|Suave";
    check(has("efx:nf:perfil_elegir|") && row("efx:nf:perfil_elegir|").opciones == std::vector<std::string>({"Suave"}) && row("efx:nf:perfil_elegir|").elegido == 0 &&
              has("efx:nf:perfil_ren||default|Suave") && row("efx:nf:perfil_ren||default|Suave").borrable && !has(button),
          "the picker shows it as what is set; under «Más» its own row, with its cross");
    apply("efx:nf:strength:", 3, 0, true);   // Overdrive
    check(row("efx:nf:perfil_elegir|").elegido == -1 && row("efx:nf:perfil_elegir|").valorTexto == std::string(idioma::tr("Perfil")) + ": " + idioma::tr("sin guardar"),
          "moved away from it, the picker says nothing is chosen: " + row("efx:nf:perfil_elegir|").valorTexto);
    std::ofstream(std::getenv("NFCTL_FIXTURE"), std::ios::trunc).close();
    check(apply(button, 0, 0, true) && error == idioma::trf("perfil «{}» puesto", {"Suave"}), "loading it: " + error);
    const std::string sent = asked();
    check(sent.find("intensity 0.45") != std::string::npos && sent.find("local_tone 0.55") != std::string::npos && sent.find("placement") == std::string::npos &&
              sent.find("enabled") == std::string::npos,
          "only what differs is sent to Neural Forge:\n" + sent);
    check(std::fabs(nfctl::number(nfctl::saved("").value("local_structure"), -1.0f) - 0.25f) < 0.006f, "and Neural Forge has it");
    std::ofstream(std::getenv("NFCTL_FIXTURE"), std::ios::trunc).close();
    check(apply(button, 0, 0, true) && asked().empty(), "loading it again sends nothing");
    // a game's page: its own profiles, and the ones for all games to load, which are not deleted from there
    prefs::efectosDe("730390");
    fill();
    check(has("integ:perfil_neural:730390") && row("efx:nf:perfil_elegir|730390").opciones ==
                                                     std::vector<std::string>({std::string("Suave · ") + idioma::tr("todos los juegos")}) &&
              !has("efx:nf:perfil_ren|730390|default|Suave"),
          "a game's page offers the general ones in its picker, and nothing to rename or delete them");
    check(!apply("efx:nf:perfil|730390|default|Suave", 3, 0, true) && list(kForge, kEveryone).size() == 1, "and does not delete them");
    check(type("integ:perfil_neural:730390", "Raji de noche").find("Raji de noche") != std::string::npos && list(kForge, "730390") == std::vector<std::string>({"Raji de noche"}),
          "a game's own profile");
    check(row("efx:nf:perfil_elegir|730390").opciones.size() == 2 && row("efx:nf:perfil_elegir|730390").opciones[0] == "Raji de noche",
          "the game's own first in its picker");
    // (3.1.2) renamed under «Más»: its button opens the field in its place, with its name marked
    check(apply("efx:nf:perfil_ren|730390|730390|Raji de noche", 0, 0, true) && prefs::editandoTexto() &&
              has("integ:perfil_neural_ren:730390|730390|Raji de noche") && !has("efx:nf:perfil_ren|730390|730390|Raji de noche"),
          "renaming: the field takes the row's place");
    check(type("integ:perfil_neural_ren:730390|730390|Raji de noche", "Raji/mal") == idioma::tr("ese nombre no vale: hasta 40 letras, sin / : ni puntos") &&
              list(kForge, "730390") == std::vector<std::string>({"Raji de noche"}),
          "a name that will not do keeps the old one");
    apply("efx:nf:perfil_ren|730390|730390|Raji de noche", 0, 0, true);
    check(type("integ:perfil_neural_ren:730390|730390|Raji de noche", "Raji oscuro") == idioma::trf("perfil «{}» ahora se llama «{}»", {"Raji de noche", "Raji oscuro"}) &&
              list(kForge, "730390") == std::vector<std::string>({"Raji oscuro"}) && has("efx:nf:perfil_ren|730390|730390|Raji oscuro"),
          "renamed: " + error);
    check(apply("efx:nf:perfil_ren|730390|730390|Raji oscuro", 3, 0, true) && list(kForge, "730390").size() == 1, "the cross once only asks");
    check(apply("efx:nf:perfil_ren|730390|730390|Raji oscuro", 3, 0, true) && list(kForge, "730390").empty(), "the cross twice deletes it");
    // the panel over a running game is this same tab as a column: the section and its profiles are there for that game
    prefs::juegoDelPanel("730390");
    st.vistaEfectos = true;
    fill();
    check(has("efx:nf:donde:730390") && !has("efx:nf:compare_mode:730390") && has("efx:nf:line:730390") && has("integ:perfil_neural:730390") &&
              has("efx:nf:perfil_elegir|730390"),
          "over a game: the same rows and its profiles, and the preview's line as its only compare");
    // (2.7.0) in the column a row of many options did not fit beside its label: a drop-down that says what is chosen
    check(ids[0] == "efx:tab" && row("efx:nf:placement:730390").tipo == Hud::ItemPanel::Desplegable && row("efx:nf:donde:730390").tipo == Hud::ItemPanel::Desplegable &&
              row("efx:nf:placement:730390").valorTexto.rfind(std::string(idioma::tr("Dónde actúa")) + ": ", 0) == 0 &&
              row("efx:nf:donde:730390").ayudas == std::vector<std::string>({"", idioma::tr("sin instalar"), idioma::tr("sin el módulo")}),
          "in the column over a game: the tabs, and drop-downs for the rows of many options: " + row("efx:nf:placement:730390").valorTexto);
    st.vistaEfectos = false;
    prefs::juegoDelPanel("");
    prefs::efectosDe("*");
    fill();
    check(apply(button, 3, 0, true) && apply(button, 3, 0, true) && list(kForge, kEveryone).empty(), "the general one deleted on its own page");
    apply("efx:nf:strength:", 3, 0, true);   // as the checks below expect it
    std::ofstream(std::getenv("NFCTL_FIXTURE"), std::ios::trunc).close();
  }

  // (2.7.0) one line for everything. Rodolfo: «revisa que funcione y que esté enlazada con los gatillos, para que se aplique junto
  // con nuestros efectos». With the panel over a game that runs with Neural Forge, the preview's line puts Neural Forge's wipe at
  // its own place in that game's channel ALONE (never saved), moves it with the line, and gives back what is saved when it goes
  {
    const auto lines = [](const std::string &text) { return std::count(text.begin(), text.end(), '\n'); };
    check(has("efx:nf:line:") && row("efx:nf:line:").valor, "the preview's line divides the model too, unless switched off");
    // what 2.7.0's menu may have left saved for all games, a wipe with its divider: the line must not save its own over it
    check(nfctl::set("", "compare_mode", "2") && nfctl::set("", "compare_split", "0.25"), "a wipe saved for all games, as 2.7.0 could leave it");
    std::ofstream(std::getenv("NFCTL_FIXTURE"), std::ios::trunc).close();
    prefs::neuralPreviewLine(true, 0.4f);
    check(asked().empty(), "without a game under the panel the line asks nothing of Neural Forge: " + asked());
    prefs::juegoDelPanel("730390");
    fill();
    fill();   // two looks: a game is there
    prefs::neuralPreviewLine(true, 0.4f);
    const std::string put = "alone: shmctl set compare_mode 2\nalone: shmctl set compare_split 0.4\nalone: shmctl set compare_swap 0\n";
    check(asked() == put, "the wipe at the line's place, in the channel alone:\n" + asked());
    prefs::neuralPreviewLine(true, 0.4f);
    check(asked() == put, "a line that stands still is not sent again");
    usleep(200000);
    prefs::neuralPreviewLine(true, 0.625f);
    check(asked() == put + "alone: shmctl set compare_split 0.625\n", "a line that moves sends its place alone:\n" + asked());
    // a change for all games meanwhile: the wipe is taken off the channel around it, so that it is not saved as everybody's
    check(apply("efx:nf:mask_dark:", 0, 0, true), "a change for all games with the line in sight");
    check(nfctl::number(nfctl::saved("").value("compare_mode"), -1.0f) == 2.0f && std::fabs(nfctl::number(nfctl::saved("").value("compare_split"), -1.0f) - 0.25f) < 1e-4f,
          "what is saved for all games is not the line's: compare_split " + nfctl::saved("").value("compare_split"));
    const nfctl::Saved kept = nfctl::saved("730390");
    const long before = lines(asked());
    prefs::neuralPreviewLine(false, 0.5f);
    const std::string back = "alone: shmctl set compare_mode " + kept.value("compare_mode") + "\nalone: shmctl set compare_split " + kept.value("compare_split") +
                             "\nalone: shmctl set compare_swap " + kept.value("compare_swap") + "\n";
    check(lines(asked()) == before + 3 && asked().size() >= back.size() && asked().compare(asked().size() - back.size(), back.size(), back) == 0,
          "the line gone, what is saved is back in the channel:\n" + asked());
    prefs::neuralPreviewLine(false, 0.5f);
    check(lines(asked()) == before + 3, "and nothing more is sent");
    // switched off in the tab, the line only divides the effects
    check(apply("efx:nf:line:", 0, 0, true) && !row("efx:nf:line:").valor, "switched off");
    prefs::neuralPreviewLine(true, 0.4f);
    check(lines(asked()) == before + 3, "then the line asks nothing of Neural Forge");
    check(apply("efx:nf:line:", 0, 0, true) && row("efx:nf:line:").valor, "and on again");
    prefs::juegoDelPanel("");
    fill();
    std::ofstream(std::getenv("NFCTL_FIXTURE"), std::ios::trunc).close();
  }

  // (2.6.31) SpatialHub's own renderer inside the game (neural_plugin_ctl.h): a third place to run, only where its plugin is
  // installed. Its rows write the settings file the layer reads, and ask nothing of Neural Forge
  {
    check(row("efx:nf:donde:").estadosOpc == std::vector<int>({0, 2, 2}) && has("efx:nf:copy_install:"), "without the plugin: its place in grey, and how to install it");
    setenv("SPATIALHUB_NEURAL_PLUGIN", std::getenv("ODYSSEYVK_NEURAL_FORGE_CLI"), 1);   // any readable file stands in for the library
    fill();
    check(row("efx:nf:donde:").opciones.size() == 3 && row("efx:nf:donde:").estadosOpc == std::vector<int>({0, 0, 2}) && row("efx:nf:donde:").elegido == 0 &&
              routeLabel(1, idioma::tr("En el juego · SpatialHub")) && row("efx:nf:donde:").ayudas.size() == 3 && !has("efx:nf:copy_install:"),
          "with the plugin: its place can be chosen, and the install line is gone");
    check(!apply("efx:nf:donde:", 2, 0, true), "«En el visor» is still grey");
    const std::string before = asked();
    check(apply("efx:nf:donde:", 1, 0, true) && error.empty(), "choosing SpatialHub: " + error);
    check(asked() == before, "nothing is asked of Neural Forge");
    check(neuralown::read("").enabled && neuralown::read("730390").enabled && !neuralown::read("730390").own, "saved for every game");
    check(row("efx:nf:donde:").elegido == 1 && has("efx:nf:own_placement:") && has("efx:nf:own_preset:") && has("efx:nf:own_intensity:") &&
              has("efx:nf:own_style:") && !has("efx:nf:own_compare:") &&
              !has("efx:nf:own_split:") && !has("efx:nf:compare_mode:") && !has("efx:nf:placement:") && !has("efx:nf:enabled:"),
          "its own rows, and none of Neural Forge's, and no compare of its own either");
    check(row("efx:nf:own_placement:").opciones.size() == 4 && row("efx:nf:own_placement:").elegido == 1 &&
              row("efx:nf:own_placement:").opciones[0] == idioma::tr("Auto") && neuralown::read("").placement == 0,
          "four places, Auto first, and «before DLSS» the one a section that never was written has");
    check(row("efx:nf:own_placement:").ayudas.size() == 4 && row("efx:nf:own_placement:").ayudas[0].find("Ray Reconstruction") != std::string::npos,
          "and Auto says it goes after DLSS by itself where before is not possible");
    check(apply("efx:nf:own_placement:", 1, 0, true) && neuralown::read("").placement == 0 && row("efx:nf:own_placement:").elegido == 1, "before DLSS");
    check(apply("efx:nf:own_placement:", 2, 0, true) && neuralown::read("").placement == 1 && row("efx:nf:own_placement:").elegido == 2, "after DLSS");
    check(apply("efx:nf:own_placement:", 3, 0, true) && neuralown::read("").placement == 2 && row("efx:nf:own_placement:").elegido == 3, "before and after");
    check(header().nota == std::string("SpatialHub · ") + idioma::tr("Antes y después de DLSS"), "the header says so: " + header().nota);
    // (2.7.3) its network is real now: nothing calls it a preview or a test pass, and «Ahora» says there is no game of it open
    {
      const auto said = [&](const std::string &part) {
        return std::any_of(st.items.begin(), st.items.end(), [&](const Hud::ItemPanel &r) {
          return r.rotulo.find(part) != std::string::npos || r.nota.find(part) != std::string::npos || r.ayuda.find(part) != std::string::npos;
        });
      };
      check(!said("Vista previa:") && !said("pase de prueba") && !said("sin red") && !said("hito 2") && !said(idioma::tr("Complemento de SpatialHub")),
            "ours is not called a preview or a test pass any more");
      check(nowRow().nota == idioma::tr("Ningún juego con el complemento abierto: lo que cambies se guarda para el siguiente."), "«Ahora»: no game of it is open: " + nowRow().nota);
      // (3.2) no «Historial» (always on), no «La red corre» (every frame) and no «Cambiar en vivo entre los dos»
      check(has("efx:nf:own_resolution:") && has("efx:nf:own_passes:") && !has("efx:nf:own_history:") && !has("efx:nf:own_interval:") && !has("efx:nf:own_pass2_scale:") &&
                !has("efx:nf:own_pass3_scale:") && !has("efx:nf:own_pass2_intensity:") && !has("efx:nf:alternar:") && !has("efx:nf:live_switch:"),
            "the network's own rows: the resolution and the passes; the other passes' only when there are other passes; no A/B without a game; no history, interval or live switch");
      check(row("efx:nf:own_resolution:").opciones == std::vector<std::string>({idioma::tr("Completa"), idioma::tr("Calidad"), idioma::tr("Equilibrada"), idioma::tr("Rendimiento"),
                                                                                  idioma::tr("Ultra rendimiento")}) &&
                row("efx:nf:own_resolution:").elegido == 0 && row("efx:nf:own_passes:").opciones.size() == 3 && row("efx:nf:own_passes:").rotulo == idioma::tr("Pases del modelo") &&
                neuralown::read("").history,
            "Neural Forge's names for the resolution and the passes, the history on");
      const auto info = [&](const std::string &title) {
        return std::any_of(st.items.begin(), st.items.end(), [&](const Hud::ItemPanel &r) { return r.tipo == Hud::ItemPanel::Info && r.rotulo == title; });
      };
      check(!info(idioma::tr("Se mide con el juego abierto")) && !info(idioma::tr("Todo el retoque en la tarjeta")) && !info(idioma::tr("El modelo es de NVIDIA")) &&
                !info(idioma::tr("Bajo tu responsabilidad")) && !has("plegar:efx-models"),
            "(3.2) without a game no cost line, and no NVIDIA notices or MODELOS list");
      for (const std::string &tag : row("efx:nf:own_resolution:").ayudas) check(tag.empty(), "and no estimate without a measure");
    }
    check(row("efx:nf:own_preset:").opciones.size() == 5 && row("efx:nf:own_preset:").elegido == -1 && row("efx:nf:own_style:").opciones.size() == 3,
          "Neural Forge's five strengths, none marked by default (Remix, its intensity moved to 2), and its three styles");
    check(apply("efx:nf:own_preset:", 3, 0, true) && neuralown::read("").preset == 3 && std::fabs(neuralown::read("").intensity - 1.30f) < 0.011f,
          "Overdrive brings its intensity");
    check(!apply("efx:nf:own_intensity:", 0, 0.2f, false) && std::fabs(neuralown::read("").intensity - 1.30f) < 0.011f, "a slider waits for the release");
    check(apply("efx:nf:own_intensity:", 0, 0.2f, true) && std::fabs(neuralown::read("").intensity - 0.4f) < 0.011f && neuralown::read("").preset == 3,
          "the intensity alone, over the preset's");
    // (2.7.5) every value of the look on the page: the local tone and structure beside the intensity, as Neural Forge's page has them;
    // «Fuerza» marks a preset only while its four values are there, and sets them back; TONO Y COLOR comes folded. The file as it was after
    {
      const std::string settingsBefore = nfctl::fileText(neuralown::configPath());
      check(has("efx:nf:own_local_tone:") && has("efx:nf:own_local_structure:") && row("efx:nf:own_local_tone:").rotulo == idioma::tr("Tono local") &&
                row("efx:nf:own_local_structure:").rotulo == idioma::tr("Estructura local") &&
                row("efx:nf:own_local_tone:").ayuda == idioma::tr("Cuánto cambia el modelo la luz y el contraste de cada zona.") &&
                row("efx:nf:own_local_structure:").ayuda == idioma::tr("Cuánto detalle y relieve añade el modelo.") &&
                row("efx:nf:own_intensity:").ayuda == idioma::tr("Cuánto del cambio del modelo llega a la imagen. Por encima de 1 lo exagera.") &&
                row("efx:nf:own_local_tone:").tipo == Hud::ItemPanel::Deslizador && std::fabs(row("efx:nf:own_local_tone:").frac - 1.25f / 2.0f) < 1e-4f &&
                row("efx:nf:own_local_tone:").fracDefecto == 0.5f,
            "the local tone and structure, with Neural Forge's names and help, at Overdrive's values");
      const auto rowAt = [&](const std::string &id) { return std::find(ids.begin(), ids.end(), id) - ids.begin(); };
      // Before the catalog loads, the comparison switch alone follows the color controls.
      const auto compareAfter = [&](const std::string &lastColor) {
        return has("efx:nf:line:") && row("efx:nf:line:").startsGroup && row("efx:nf:line:").tipo == Hud::ItemPanel::Interruptor &&
               row("efx:nf:line:").rotulo == idioma::tr("Comparar modelos") &&
               rowAt(lastColor) + 1 == rowAt("efx:nf:line:") && rowAt("efx:nf:line:") + 1 == rowAt("plegar:efx-nf-more");
      };
      check(rowAt("efx:nf:own_intensity:") + 1 == rowAt("efx:nf:own_style:") && rowAt("plegar:efx-nf-more") < rowAt("efx:nf:own_local_tone:") &&
                rowAt("efx:nf:own_local_tone:") + 1 == rowAt("efx:nf:own_local_structure:") && compareAfter("plegar:efx-own-grade") &&
                rowAt("efx:nf:own_style:") < rowAt("plegar:efx-nf-more"),
            "the intensity and style in sight, the grade fold and comparison above «Más», the tone and structure under it");
      check(row("efx:nf:own_preset:").elegido == -1, "the intensity moved on its own: no preset is marked");
      check(!apply("efx:nf:own_local_tone:", 0, 0.3f, false) && std::fabs(neuralown::read("").tone - 1.25f) < 1e-4f, "a slider waits for the release");
      check(apply("efx:nf:own_local_tone:", 0, 0.3f, true) && std::fabs(neuralown::read("").tone - 0.6f) < 1e-4f && neuralown::read("").preset == 3 &&
                nfctl::fileText(neuralown::configPath()).find("local_tone = 0.60\n") != std::string::npos,
            "the local tone written, and the preset as it was: " + nfctl::fileText(neuralown::configPath()));
      check(apply("efx:nf:own_local_structure:", 0, 0.8f, true) && std::fabs(neuralown::read("").structure - 1.6f) < 1e-4f && neuralown::read("").preset == 3 &&
                std::fabs(row("efx:nf:own_local_structure:").frac - 0.8f) < 1e-4f && row("efx:nf:own_local_structure:").valorTexto == "1.6",
            "the local structure written: " + row("efx:nf:own_local_structure:").valorTexto);
      check(apply("efx:nf:own_preset:", 4, 0, true) && neuralown::read("").preset == 4 && neuralown::read("").intensity == 1.0f &&
                std::fabs(neuralown::read("").tone - 0.30f) < 1e-4f && std::fabs(neuralown::read("").structure - 0.70f) < 1e-4f &&
                std::fabs(neuralown::read("").skin - 0.50f) < 1e-4f && row("efx:nf:own_preset:").elegido == 4,
            "«Fuerza» sets the intensity, the tone, the structure and the skin back to Remix's, and marks it");
      check(apply("efx:nf:own_preset:", 2, 0, true) && neuralown::read("").skin == -1.0f && row("efx:nf:own_preset:").elegido == 2 &&
                nfctl::fileText(neuralown::configPath()).find("skin_structure = -1\n") != std::string::npos,
            "Reference: the skin follows the structure again");
      // TONO Y COLOR, folded until asked for
      check(row("plegar:efx-own-grade").plegable && !row("plegar:efx-own-grade").valor && row("plegar:efx-own-grade").nota == "0 / 5" &&
                row("plegar:efx-own-grade").rotulo == idioma::tr("TONO Y COLOR") && !has("efx:nf:own_grade_shadows:"),
            "TONO Y COLOR comes folded, none of the five moved");
      check(apply("plegar:efx-own-grade", 0, 0, true) && row("plegar:efx-own-grade").valor && has("efx:nf:own_grade_shadows:") && has("efx:nf:own_grade_contrast:") &&
                has("efx:nf:own_grade_saturation:") && has("efx:nf:own_grade_warmth:") && rowAt("efx:nf:own_grade_warmth:") + 1 == rowAt("efx:nf:own_color_strength:") &&
                compareAfter("efx:nf:own_color_strength:"),
            "opened, the four grade sliders and the model's colour precede comparison and «Más»");
      check(row("efx:nf:own_color_strength:").rotulo == idioma::tr("Color del modelo") && row("efx:nf:own_color_strength:").tipo == Hud::ItemPanel::Deslizador &&
                row("efx:nf:own_color_strength:").ayuda == idioma::tr("Cuánto del color que pone el modelo llega a la imagen. En 0 queda el color del juego y solo cambia la luz.") &&
                row("efx:nf:own_color_strength:").frac == 1.0f && row("efx:nf:own_color_strength:").fracDefecto == 1.0f && row("efx:nf:own_color_strength:").valorTexto == "1",
            "the model's colour, all of it by default: " + row("efx:nf:own_color_strength:").valorTexto);
      check(row("efx:nf:own_grade_shadows:").rotulo == idioma::tr("Sombras") && row("efx:nf:own_grade_warmth:").rotulo == idioma::tr("Calidez") &&
                row("efx:nf:own_grade_saturation:").ayuda == idioma::tr("Más o menos color en la imagen que deja el modelo.") &&
                row("efx:nf:own_grade_shadows:").frac == 0.5f && row("efx:nf:own_grade_shadows:").fracDefecto == 0.5f && row("efx:nf:own_grade_shadows:").valorTexto == "0",
            "at their centre, which is their default: " + row("efx:nf:own_grade_shadows:").valorTexto);
      check(!apply("efx:nf:own_grade_contrast:", 0, 0.675f, false) && neuralown::read("").gradeContrast == 0.0f, "a grade waits for the release");
      check(apply("efx:nf:own_grade_contrast:", 0, 0.675f, true) && std::fabs(neuralown::read("").gradeContrast - 0.35f) < 1e-4f &&
                row("efx:nf:own_grade_contrast:").valorTexto == "+0.35" && row("plegar:efx-own-grade").nota == "1 / 5" &&
                nfctl::fileText(neuralown::configPath()).find("grade_contrast = 0.35\n") != std::string::npos && neuralown::read("").preset == 2,
            "the contrast written, with its sign, and counted in the header: " + row("efx:nf:own_grade_contrast:").valorTexto);
      check(apply("efx:nf:own_grade_warmth:", 0, 0.4f, true) && std::fabs(neuralown::read("").gradeWarmth + 0.2f) < 1e-4f &&
                row("efx:nf:own_grade_warmth:").valorTexto == "-0.20" && row("plegar:efx-own-grade").nota == "2 / 5",
            "a cooler picture: " + row("efx:nf:own_grade_warmth:").valorTexto);
      check(!apply("efx:nf:own_color_strength:", 0, 0.4f, false) && neuralown::read("").colorStrength == 1.0f, "the model's colour waits for the release");
      check(apply("efx:nf:own_color_strength:", 0, 0.42f, true) && std::fabs(neuralown::read("").colorStrength - 0.4f) < 1e-4f &&
                nfctl::fileText(neuralown::configPath()).find("color_strength = 0.40\n") != std::string::npos &&
                row("efx:nf:own_color_strength:").valorTexto == "0.4" && row("plegar:efx-own-grade").nota == "3 / 5",
            "less of the model's colour written, in steps of 0.05, and counted in the header: " + row("efx:nf:own_color_strength:").valorTexto);
      check(apply("efx:nf:own_grade_contrast:", 0, 0.49f, true) && neuralown::read("").gradeContrast == 0.0f &&
                nfctl::fileText(neuralown::configPath()).find("grade_contrast = 0.00\n") != std::string::npos && row("plegar:efx-own-grade").nota == "2 / 5",
            "back to the centre, written as 0.00");
      check(apply("efx:nf:own_color_strength:", 0, 1.0f, true) && neuralown::read("").colorStrength == 1.0f && row("plegar:efx-own-grade").nota == "1 / 5",
            "all of the model's colour again: not counted");
      check(apply("plegar:efx-own-grade", 0, 0, true) && !has("efx:nf:own_grade_warmth:") && !has("efx:nf:own_color_strength:") &&
                row("plegar:efx-own-grade").nota == "1 / 5",
            "folded again, the count stays");
      check(neuralown::writeWhole(settingsBefore), "the settings as they were");
      fill();
      check(row("efx:nf:own_preset:").elegido == -1 && std::fabs(neuralown::read("").intensity - 0.4f) < 0.011f, "and the page with them");
    }
    check(apply("efx:nf:own_style:", 2, 0, true) && neuralown::read("").style == 2 && !apply("efx:nf:own_style:", 3, 0, true), "cinematic");
    check(!apply("efx:nf:own_compare:", 1, 0, true) && !apply("efx:nf:own_split:", 0, 0.25f, true) && !neuralown::read("").compare,
          "a compare or a divider of its own is not taken from outside");
    // (2.7.1) a compare that 2.7.0 left in a section would split that game for good, with no row left to turn it off: the panel
    // reads it as off, a section it writes says off, and opening the page takes it off the whole file
    {
      const std::string mine = nfctl::fileText(neuralown::configPath());
      const auto sectionOf = [&](const std::string &app) {
        for (const auto &sec : neuralown::sections(nfctl::fileText(neuralown::configPath())))
          if (sec.name == (app.empty() ? "default" : app)) return sec.lines;
        return neuralown::Lines();
      };
      const auto said = [&](const neuralown::Lines &lines, const std::string &key) {
        for (const auto &[k, v] : lines)
          if (k == key) return v;
        return std::string("(none)");
      };
      check(neuralown::writeWhole("[default]\nenabled = 1\nplacement = both\ncompare = split\n\n[730390]\nenabled = 1\ncompare = split\ncompare_split = 0.25\nunknown = 3\n") &&
                neuralown::read("730390").compare,
            "a game's section with the compare 2.7.0 could leave");
      bool close = false;
      check(prefs::aplicar("efx:nf:own_style:730390", 1, 0, true, {}, &error, &close) && said(sectionOf("730390"), "compare") == "off" &&
                said(sectionOf("730390"), "style") == "natural" && said(sectionOf("730390"), "unknown") == "3" && said(sectionOf(""), "compare") == "split",
            "the section a change writes says off, and keeps what the panel does not know; the other is not touched yet");
      fill();   // the page is opened
      const std::string opened = nfctl::fileText(neuralown::configPath());
      check(!neuralown::holdsPermanentCompare(opened) && said(sectionOf(""), "compare") == "off" && said(sectionOf("730390"), "unknown") == "3" &&
                !neuralown::read("").compare && !neuralown::read("730390").compare,
            "opening the page takes it off every section");
      struct stat before {}, after {};
      check(::stat(neuralown::configPath().c_str(), &before) == 0, "the file");
      usleep(20000);
      fill();
      check(::stat(neuralown::configPath().c_str(), &after) == 0 && before.st_mtim.tv_nsec == after.st_mtim.tv_nsec && before.st_mtim.tv_sec == after.st_mtim.tv_sec,
            "and the page does not write the file again when there is nothing to take off");
      // a profile saved with it does not bring it back
      neuralprofiles::Values legacy = {{"style", "cinematic"}, {"compare", "split"}, {"compare_split", "0.3"}};
      check(neuralprofiles::save(neuralprofiles::kOurs, "default", "Con raya", legacy) && apply("efx:nf:perfil||default|Con raya", 0, 0, true) &&
                !neuralown::read("").compare && neuralown::read("").style == 2,
            "a profile that carries a compare keeps its look and does not bring the split back: " + error);
      check(neuralprofiles::remove(neuralprofiles::kOurs, "default", "Con raya") && neuralown::writeWhole(mine), "back as it was");
      fill();
    }
    check(!apply("efx:nf:own_placement:", 4, 0, true) && !apply("efx:nf:own_nothing:", 0, 0, true), "what is not there is refused");
    // (2.7.0) the preview's line over a game that runs with ours: where it is goes to the file the layer in the game looks at, and
    // nothing to Neural Forge nor to the settings file; the line gone, so is the file
    {
      const std::string path = neuralown::linePath(), settings = nfctl::fileText(neuralown::configPath()), sentBefore = asked();
      check(path == std::getenv("SPATIALHUB_NEURAL_LINE"), "the test's own line file");
      prefs::juegoDelPanel("730390");
      fill();
      check(st.vistaNeural, "the preview's signs say the line divides the model too");
      prefs::neuralPreviewLine(true, 0.3f);
      float at = -1.0f;
      check(neuralown::parseLine(nfctl::fileText(path), &at) && std::fabs(at - 0.3f) < 1e-3f, "the line's place, for the layer in the game: " + nfctl::fileText(path));
      prefs::neuralPreviewLine(true, 0.71f);
      check(neuralown::parseLine(nfctl::fileText(path), &at) && std::fabs(at - 0.71f) < 1e-3f, "and it follows the line");
      check(asked() == sentBefore && nfctl::fileText(neuralown::configPath()) == settings, "nothing is asked of Neural Forge, and the settings file is not written");
      prefs::neuralPreviewLine(false, 0.5f);
      check(::access(path.c_str(), F_OK) != 0, "the line gone, its file goes");
      prefs::juegoDelPanel("");
      fill();
      check(!st.vistaNeural, "and without a game under the panel the signs are the effects' alone");
    }
    // its profiles are its own settings, kept apart from Neural Forge's, and never switch it on or off
    {
      using namespace neuralprofiles;
      std::string said;
      check(apply("integ:perfil_neural:", 0, 0, true) && prefs::editandoTexto(), "the field, with ours");
      prefs::teclaTexto("", "Cine", {}, &said);
      prefs::teclaTexto("Return", "", {}, &said);
      fill();
      check(list(kOurs, kEveryone) == std::vector<std::string>({"Cine"}) && list(kForge, kEveryone).empty(), "kept with ours, not with Neural Forge's: " + said);
      check(apply("efx:nf:own_style:", 0, 0, true) && apply("efx:nf:own_placement:", 0, 0, true) && neuralown::read("").style == 0, "changed since");
      check(apply("efx:nf:perfil||default|Cine", 0, 0, true) && neuralown::read("").style == 2 && neuralown::read("").placement == 2 &&
                std::fabs(neuralown::read("").intensity - 0.4f) < 0.011f && neuralown::read("").enabled,
            "loaded: its look is back, and it is still on");
      // (3.1.2) a preset keeps «Detalle donde miras» and the passes too, and the picker puts it back whole
      const bool areaBefore = row("efx:nf:fov_on:").valor;
      if (!areaBefore) apply("efx:nf:fov_on:", 0, 0, true);
      apply("efx:nf:own_passes:", 1, 0, true);
      check(row("efx:nf:fov_on:").valor && neuralown::read("").passes == 2, "the area on, two passes");
      check(apply("integ:perfil_neural:", 0, 0, true), "the field again");
      prefs::teclaTexto("", "Dos pases", {}, &said);
      prefs::teclaTexto("Return", "", {}, &said);
      fill();
      Values two;
      check(load(kOurs, kEveryone, "Dos pases", &two) && neuralfovea::inProfile(two), "kept with the area's lines: " + said);
      const auto at = [&](const std::string &n) {
        const std::vector<std::string> &o = row("efx:nf:perfil_elegir|").opciones;
        return (int)(std::find(o.begin(), o.end(), n) - o.begin());
      };
      check(row("efx:nf:perfil_elegir|").elegido == at("Dos pases"), "the picker shows the one just saved");
      apply("efx:nf:fov_on:", 0, 0, true);
      apply("efx:nf:own_passes:", 0, 0, true);
      check(!row("efx:nf:fov_on:").valor && neuralown::read("").passes == 1 && row("efx:nf:perfil_elegir|").elegido != at("Dos pases"), "changed: not that one");
      check(apply("efx:nf:perfil_elegir|", at("Dos pases"), 0, true) && row("efx:nf:fov_on:").valor && neuralown::read("").passes == 2 &&
                row("efx:nf:perfil_elegir|").elegido == at("Dos pases") && neuralown::read("").enabled,
            "picked: the area and the passes back, still on: " + error);
      neuralown::Settings oneLook = neuralown::read("");
      oneLook.passes = 1;
      check(save(kOurs, kEveryone, "Viejo", neuralown::look(oneLook)), "one as 3.1 kept them, without the area");
      fill();
      check(apply("efx:nf:perfil_elegir|", at("Viejo"), 0, true) && row("efx:nf:fov_on:").valor && neuralown::read("").passes == 1,
            "one saved before 3.1.2 leaves the area as it is");
      check(!apply("efx:nf:perfil_elegir|", 7, 0, true) && !apply("efx:nf:perfil_elegir|", -1, 0, true), "an option it does not have");
      check(remove(kOurs, kEveryone, "Dos pases") && remove(kOurs, kEveryone, "Viejo"), "out again");
      if (!areaBefore) apply("efx:nf:fov_on:", 0, 0, true);
      fill();
    }
    // (2.7.5) the profiles the plugin comes with, in `profiles` beside its module (neural_profiles.h, builtins): after the user's general
    // ones, hidden by one of the user's of the same name, loaded as the others, and never deleted from here. A profile is worn over the
    // defaults: the user's «SpatialHub» after one with a grade leaves no grade
    {
      using namespace neuralprofiles;
      const std::string settingsBefore = nfctl::fileText(neuralown::configPath());
      Values cine;
      check(load(kOurs, kEveryone, "Cine", &cine), "the user's general profile");
      const std::string plugin = std::string(std::getenv("XDG_RUNTIME_DIR")) + "/neural plugin", module = plugin + "/layer.so";
      check(system(("mkdir -p '" + plugin + "/profiles'").c_str()) == 0, "the stand-in plugin's folder");
      std::ofstream(module, std::ios::binary) << "";
      std::ofstream(plugin + "/profiles/Fiel.conf", std::ios::binary)
          << "# comes with the plugin\norder = 10\npreset = reference\nlocal_tone = 0.85\nstyle = natural\ngrade_contrast = 0.40\ngrade_warmth = -0.25\n";
      std::ofstream(plugin + "/profiles/SpatialHub.conf", std::ios::binary) << "order = 20\npreset = overdrive\nstyle = cinematic\n";
      setenv("SPATIALHUB_NEURAL_PLUGIN", module.c_str(), 1);
      fill();
      check(neuralown::installedLibrary() == module && neuralown::profilesDir() == plugin + "/profiles", "the plugin's own folder: " + neuralown::profilesDir());
      const auto header = [&](const char *label) -> const Hud::ItemPanel * {
        for (const Hud::ItemPanel &r : st.items)
          if (r.tipo == Hud::ItemPanel::Seccion && r.rotulo == idioma::tr(label)) return &r;
        return nullptr;
      };
      const auto rowAt = [&](const std::string &id) { return std::find(ids.begin(), ids.end(), id) - ids.begin(); };
      // The main picker offers user and plugin profiles. Advanced controls stay under More.
      const std::string fiel = "efx:nf:perfil||builtin|Fiel", shipped = "efx:nf:perfil||builtin|SpatialHub", mine = "efx:nf:perfil_ren||default|SpatialHub";
      check(has(fiel) && has(shipped) && has("efx:nf:perfil_ren||default|Cine") && rowAt("efx:nf:perfil_ren||default|Cine") < rowAt(fiel) && rowAt(fiel) < rowAt(shipped) &&
                rowAt("integ:perfil_neural:") < rowAt("plegar:efx-nf-more") && rowAt("plegar:efx-nf-more") < rowAt(fiel) &&
                row("efx:nf:perfil_elegir|").opciones.size() == 3 && row("efx:nf:perfil_elegir|").opciones[0] == "Cine" &&
                row("efx:nf:perfil_elegir|").opciones[1].find(idioma::tr("Fiel")) == 0,
            "the picker shows personal profiles first, then the plugin's in their order");
      check(row(fiel).tipo == Hud::ItemPanel::Boton && row(fiel).rotulo == idioma::tr("Fiel") && row(shipped).rotulo == "SpatialHub" &&
                row(fiel).nota == idioma::tr("Incluido con el complemento") && !row(fiel).borrable && row("efx:nf:perfil_ren||default|Cine").borrable,
            "named in the interface's language, said to come with the plugin, without a cross");
      check(header("Perfiles del complemento") && header("Perfiles del complemento")->nota == "2" && header("Tus perfiles")->nota == "1",
            "each list counts its rows");
      // (3.2) Rodolfo: «que los perfiles descargados no originales estén ocultos en un dropdown»: a file in the plugin's folder that is not one
      // of SpatialHub's own looks goes under «Perfiles descargados (N)», folded
      {
        std::ofstream(plugin + "/profiles/De la comunidad.conf", std::ios::binary) << "preset = light\n";
        fill();
        const std::string community = "efx:nf:perfil||builtin|De la comunidad";
        check(has("plegar:efx-nf-downloaded") && !has(community) && header("Perfiles del complemento")->nota == "2" &&
                  row("plegar:efx-nf-downloaded").rotulo == idioma::trf("Perfiles descargados ({})", {"1"}) && row("plegar:efx-nf-downloaded").plegable &&
                  !row("plegar:efx-nf-downloaded").valor && rowAt(shipped) < rowAt("plegar:efx-nf-downloaded"),
              "a downloaded look is folded apart, after SpatialHub's own");
        check(apply("plegar:efx-nf-downloaded", 0, 0, true) && has(community) && row(community).nested && row(community).nota == idioma::tr("Descargado") &&
                  apply("plegar:efx-nf-downloaded", 0, 0, true) && !has(community),
              "opened, it is there to load; folded again");
        check(::unlink((plugin + "/profiles/De la comunidad.conf").c_str()) == 0, "that one out");
        fill();
        check(!has("plegar:efx-nf-downloaded"), "with none, no fold");
      }
      // a built-in loads, as any other
      check(apply(fiel, 0, 0, true) && error == idioma::trf("perfil «{}» puesto", {idioma::tr("Fiel")}), "the plugin's «Fiel» loaded: " + error);
      check(neuralown::read("").enabled && neuralown::read("").preset == 2 && std::fabs(neuralown::read("").tone - 0.85f) < 1e-4f && neuralown::read("").style == 1 &&
                std::fabs(neuralown::read("").gradeContrast - 0.40f) < 1e-4f && std::fabs(neuralown::read("").gradeWarmth + 0.25f) < 1e-4f &&
                nfctl::fileText(neuralown::configPath()).find("grade_warmth = -0.25\n") != std::string::npos &&
                nfctl::fileText(neuralown::configPath()).find("order") == std::string::npos && row("efx:nf:own_preset:").elegido == -1,
            "its values in the file, without its `order`, and still on: " + nfctl::fileText(neuralown::configPath()));
      // and is not the panel's to delete
      check(!apply(fiel, 3, 0, true) && !apply(fiel, 3, 0, true) && ::access((plugin + "/profiles/Fiel.conf").c_str(), F_OK) == 0 && has(fiel),
            "the cross does nothing to it, twice");
      check(!apply("efx:nf:perfil||builtin|Nada", 0, 0, true) && !apply("efx:nf:perfil||builtin|../Fiel", 0, 0, true), "a name it does not come with is not loaded");
      // the user's «SpatialHub», as it is kept on Rodolfo's machine, hides the plugin's of that name
      const Values liked = {{"placement", "before"}, {"preset", "remix"}, {"intensity", "1.00"}, {"style", "natural"}, {"compare", "off"},
                            {"compare_split", "0.50"}, {"debug", "tint"}, {"model_resolution", "1"}, {"passes", "1"}, {"history", "1"}, {"exposure", "1.00"}};
      check(save(kOurs, kEveryone, "SpatialHub", liked), "the user's «SpatialHub»");
      fill();
      check(has(mine) && !has(shipped) && has(fiel) && rowAt(mine) < rowAt(fiel) && header("Perfiles del complemento")->nota == "1", "the user's hides the plugin's of the same name");
      // loaded after one with a grade: every grade back at 0
      const int likedAt = (int)(std::find(row("efx:nf:perfil_elegir|").opciones.begin(), row("efx:nf:perfil_elegir|").opciones.end(), "SpatialHub") -
                                row("efx:nf:perfil_elegir|").opciones.begin());
      check(apply("efx:nf:perfil_elegir|", likedAt, 0, true) && error == idioma::trf("perfil «{}» puesto", {"SpatialHub"}) &&
                row("efx:nf:perfil_elegir|").elegido == likedAt,
            "the user's «SpatialHub» loaded from the picker, which then shows it: " + error);
      {
        neuralown::Lines lines;
        for (const auto &sec : neuralown::sections(nfctl::fileText(neuralown::configPath())))
          if (sec.name == "default") lines = sec.lines;
        const auto said = [&](const std::string &key) {
          for (const auto &[k, v] : lines)
            if (k == key) return v;
          return std::string("(none)");
        };
        check(said("grade_shadows") == "0.00" && said("grade_contrast") == "0.00" && said("grade_saturation") == "0.00" && said("grade_warmth") == "0.00" &&
                  said("local_tone") == "0.30" && said("local_structure") == "0.70" && said("skin_structure") == "0.50" && said("style") == "natural" &&
                  said("exposure") == "1.00" && said("auto_mask") == "1" && said("placement") == "before" && said("enabled") == "1",
              "the grade at 0 and Remix's values, as when it is loaded first: " + nfctl::fileText(neuralown::configPath()));
        const neuralown::Settings afterFiel = neuralown::read("");
        check(neuralown::writeWhole("[default]\nenabled = 1\n") && apply("efx:nf:perfil||default|SpatialHub", 0, 0, true) &&
                  neuralown::look(neuralown::read("")) == neuralown::look(afterFiel),
              "the same look whatever was loaded before");
      }
      // a game's page lists them too, under «Perfiles generales», even when the user has saved none
      check(remove(kOurs, kEveryone, "SpatialHub") && remove(kOurs, kEveryone, "Cine") && list(kOurs, kEveryone).empty(), "the user's general profiles out");
      fill();
      check(header("Perfiles del complemento") && header("Perfiles del complemento")->nota == "2" && has(fiel) && has(shipped) && !header("Tus perfiles") &&
                row("efx:nf:perfil_elegir|").opciones.size() == 2 && row("integ:perfil_neural:").tipo == Hud::ItemPanel::Texto,
            "all games' page: the picker works with only the included profiles");
      prefs::efectosDe("730390");
      fill();
      check(header("Perfiles del complemento") && header("Perfiles del complemento")->nota == "2" &&
                has("efx:nf:perfil|730390|builtin|Fiel") && has("efx:nf:perfil|730390|builtin|SpatialHub") && !row("efx:nf:perfil|730390|builtin|Fiel").borrable &&
                rowAt("integ:perfil_neural:730390") < rowAt("efx:nf:perfil|730390|builtin|Fiel"),
            "a game's page: its own field, then the plugin's under «Más»");
      check(!apply("efx:nf:perfil|730390|builtin|Fiel", 3, 0, true) && apply("efx:nf:perfil|730390|builtin|Fiel", 0, 0, true) && neuralown::read("730390").own &&
                std::fabs(neuralown::read("730390").gradeContrast - 0.40f) < 1e-4f && neuralown::read("").gradeContrast == 0.0f,
            "loaded there, into the game's own section");
      prefs::efectosDe("*");
      // without a plugin, none
      setenv("SPATIALHUB_NEURAL_PLUGIN", std::getenv("ODYSSEYVK_NEURAL_FORGE_CLI"), 1);
      fill();
      check(!has(fiel) && !has(shipped) && neuralown::profilesDir().find("/profiles") != std::string::npos && !apply(fiel, 0, 0, true),
            "another plugin's module without that folder: none listed, none loaded");
      check(save(kOurs, kEveryone, "Cine", cine) && neuralown::writeWhole(settingsBefore) && system(("rm -rf '" + plugin + "'").c_str()) == 0, "as it was");
      fill();
    }
    // (2.7.9) «Detalle donde miras» and «Caras con detalle» in it: the switch, the follow option's name, and where it lands:
    // the panel's screen's own section of foveated.conf and every game's lines on that monitor ([default@KEY]; [default]
    // where the screen has no key)
    {
      if (!has("efx:nf:fov_on:")) apply("plegar:efx-fovea", 0, 0, true);
      check(has("efx:nf:fov_on:"), "the group opens");
      if (!row("efx:nf:fov_on:").valor) apply("efx:nf:fov_on:", 0, 0, true);
      // (3.1.2) the switch is in sight; its details, once on, under «Más» in their own fold
      check(has("plegar:efx-fovea") && (int)(std::find(ids.begin(), ids.end(), "plegar:efx-fovea") - ids.begin()) >
                                         (int)(std::find(ids.begin(), ids.end(), "plegar:efx-nf-more") - ids.begin()),
            "on: its details' fold under «Más»");
      // (3.2) Rodolfo: «hay un dropdown también llamado "Detalle donde miras", no sirve». It is named for what it holds, nested in «Más», with
      // its choices as drop-downs and without the zones' tint
      check(row("plegar:efx-fovea").rotulo == idioma::tr("Ajustes del detalle donde miras") && row("plegar:efx-fovea").nested && row("plegar:efx-fovea").nota.empty(),
            "«Ajustes del detalle donde miras», nested under «Más»");
      if (!has("efx:nf:fov_follow2:") && !has("efx:nf:fov_follow3:")) apply("plegar:efx-fovea", 0, 0, true);
      check(row("efx:nf:fov_on:").valor && !has("efx:nf:fov_faces:") && !has("efx:nf:fov_overlay:"),
            "face protection is automatic and has no independent switch");
      {
        const Hud::ItemPanel &chosen = has("efx:nf:fov_follow3:") ? row("efx:nf:fov_follow3:") : row("efx:nf:fov_follow2:");
        check(neuralfovea::initialFor(16.0 / 9.0).follow == neuralfovea::Depth, "fresh screens start on Depth");
        const auto saved = neuralfovea::read(prefs::keyOfScreen(st.pantalla));
        const std::vector<std::string> labels = {idioma::tr("Profundidad y caras"),
                                                  idioma::tr("Centro"), idioma::tr("Tu cabeza")};
        const std::vector<int> modes = {neuralfovea::Depth, neuralfovea::Middle, neuralfovea::Head};
        const bool camera = has("efx:nf:fov_follow3:");
        check(chosen.opciones == std::vector<std::string>(labels.begin(), labels.end() - (camera ? 0 : 1)) &&
                  chosen.elegido >= 0 && size_t(chosen.elegido) < chosen.opciones.size() &&
                  modes[size_t(chosen.elegido)] == neuralfovea::followOf(saved, camera),
              "the reordered selector shows the saved mode on the general page");
      }
      check(!apply("efx:nf:fov_faces:", 0, 0, true), "the retired face switch cannot disable face protection");
      if (const char *png = std::getenv("NEURAL_SECTION_RENDER"))
        for (float scroll : {900.0f, 1300.0f}) {
          st.corrida = scroll;
          hud.begin(1920, 1080);
          std::vector<float> pixels;
          hud.pintarCpu(0, 0, 1920, 1080, pixels);
          std::vector<uint8_t> rgba(pixels.size());
          for (size_t i = 0; i < pixels.size(); ++i) {
            const float a = pixels[(i / 4) * 4 + 3];
            const float value = (i % 4 == 3 || a < .0001f) ? pixels[i] : pixels[i] / a;
            rgba[i] = static_cast<uint8_t>(std::lround(255 * std::clamp(value, 0.0f, 1.0f)));
          }
          std::string path = png;
          path.insert(path.rfind('.'), "-fovea-faces-" + std::to_string((int)scroll));
          check(glPngSave(path.c_str(), 1920, 1080, rgba.data()), "save CPU render of «Detalle donde miras» with faces");
        }
      st.corrida = 0.0f;
    }
    if (const char *png = std::getenv("NEURAL_SECTION_RENDER")) {
      const int width = 1920, height = 1080;
      st.corrida = 0.0f;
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
      path.insert(path.rfind('.'), "-own");
      check(glPngSave(path.c_str(), width, height, rgba.data()), "save CPU render of SpatialHub's own rows");
    }
    // a game's own page writes that game's section, and leaves the default one alone
    {
      neuralown::Settings game = neuralown::read("");
      game.placement = 1;
      check(neuralown::write("730390", game) && neuralown::read("730390").own && neuralown::read("730390").placement == 1 && neuralown::read("").placement == 2,
            "a game's own section");
      // (2.7.5) and its rows of the look are the game's: the grade and the local tone write its section, marked as its own
      prefs::efectosDe("730390");
      check(apply("plegar:efx-own-grade", 0, 0, true) && has("efx:nf:own_grade_warmth:730390") && has("efx:nf:own_local_tone:730390") &&
                has("efx:nf:own_color_strength:730390") && row("efx:nf:own_grade_warmth:730390").propio && row("efx:nf:own_local_tone:730390").propio &&
                row("efx:nf:own_color_strength:730390").propio,
            "a game's page: the grade and the tone, as its own");
      check(apply("efx:nf:own_grade_warmth:730390", 0, 0.75f, true) && std::fabs(neuralown::read("730390").gradeWarmth - 0.5f) < 1e-4f &&
                neuralown::read("").gradeWarmth == 0.0f && apply("efx:nf:own_local_tone:730390", 0, 0.25f, true) &&
                std::fabs(neuralown::read("730390").tone - 0.5f) < 1e-4f && std::fabs(neuralown::read("").tone - 1.25f) < 1e-4f,
            "written in the game's section, the default one alone");
      // Exercise both historical action IDs on the game's page with deterministic display capabilities.
      {
        const char *previous = std::getenv("ODYSSEYVK_PANTALLAS_PRUEBA");
        const bool hadDisplays = previous != nullptr;
        const std::string savedDisplays = previous ? previous : "";
        const auto savedModes = st.modes;
        const std::string scope = "app:730390";
        for (bool camera : {false, true}) {
          const std::string connector = camera ? "Virtual-head" : "Virtual-flat";
          const std::string fixture = connector + (camera ? "|SAM|Odyssey G90XF|1920x1080" : "|GSM|Flat|1920x1080");
          setenv("ODYSSEYVK_PANTALLAS_PRUEBA", fixture.c_str(), 1);
          st.modes = {{connector, {1920, 1080}}};
          fill();
          const std::string screen = prefs::keyOfScreen(st.pantalla);
          neuralfovea::Settings area;
          area.on = true;
          area.follow = neuralfovea::Middle;
          auto fixtureMonitor = neuralfovea::read(screen);
          fixtureMonitor.panelCm[0] = 70.8f;
          fixtureMonitor.panelCm[1] = 39.8f;
          check(neuralfovea::write(fixtureMonitor, screen), "fix the size of the simulated monitor");
          check(neuralfovea::writeScope(scope, area, camera, screen), "seed this game's own selector");
          fill();
          const std::string id = (camera ? "efx:nf:fov_follow3:" : "efx:nf:fov_follow2:") + scope;
          const std::string other = (camera ? "efx:nf:fov_follow2:" : "efx:nf:fov_follow3:") + scope;
          if (!has(id) && has("plegar:efx-fovea") && !row("plegar:efx-fovea").valor) apply("plegar:efx-fovea", 0, 0, true);
          std::vector<std::string> labels = {idioma::tr("Profundidad y caras"), idioma::tr("Centro")};
          if (camera) labels.push_back(idioma::tr("Tu cabeza"));
          check(has(id) && !has(other) && row(id).opciones == labels && row(id).elegido == 1 &&
                    row(id).ayudas.size() == labels.size(), "game follow options and help in order: " + id);
          const int modes[] = {neuralfovea::Depth, neuralfovea::Middle, neuralfovea::Head};
          for (size_t i = 0; i < labels.size(); ++i) {
            check(apply(id, int(i), 0, true) && row(id).elegido == int(i) &&
                      neuralfovea::readScope(scope, screen).follow == modes[i], "saved game selection: " + labels[i]);
            const bool head = modes[i] == neuralfovea::Head;
            const std::string size = "efx:nf:fov_size:" + scope;
            const std::string slider = "efx:nf:fov_scale:" + scope;
            check(has(size) == head, "saving choices follow the head selection");
            if (head) check(row(size).tipo == Hud::ItemPanel::Desplegable && apply(size, 2, 0, true) &&
                            row(size).elegido == 2, "the game saves its own head-follow strength");
            check(has(slider) && row(slider).textoFraccion(0) == "50 %" && row(slider).textoFraccion(1) == "200 %",
                  "the size slider reports only its size at both ends");
            if (head) {
              const std::string switchId = "efx:nf:fov_on:" + scope;
              auto whole = neuralfovea::readScope(scope, screen);
              double panelCm[2] = {whole.panelCm[0], whole.panelCm[1]};
              if (panelCm[0] <= 0.0) neuralfovea::panelGuess(16.0 / 9.0, panelCm);
              const int percent = neuralfovea::savingPercent(whole.size, whole.scale, whole.contour, panelCm, true);
              check(row(switchId).nota == idioma::trf("Pase 1 · {} % menos de píxeles (estimado)", {std::to_string(percent)}),
                    "first-pass reduction on this monitor: expected " + std::to_string(percent) + "%, saw " + row(switchId).nota);
              whole.passArea[0] = false;
              check(neuralfovea::writeScope(scope, whole, camera, screen), "use whole picture for just the first pass");
              fill();
              check(!has(size) && row(switchId).nota.find('%') == std::string::npos && row(slider).textoFraccion(1) == "200 %",
                    "whole first pass claims no pixel saving and preserves the size control");
              whole.passArea[0] = true;
              check(neuralfovea::writeScope(scope, whole, camera, screen), "restore first pass by area");
              fill();
            }
          }
          check(apply(id, 0, 0, true) &&
                    row(id).ayuda == idioma::tr("El visor usa profundidad y caras. En la capa del juego se conservan el centro y las caras."),
                "the selected Depth option explains the game-layer fallback");
          check(!apply(id, int(labels.size()), 0, true) && !apply(id, -1, 0, true), "reject indices outside this selector: " + id);
        }
        if (hadDisplays) setenv("ODYSSEYVK_PANTALLAS_PRUEBA", savedDisplays.c_str(), 1);
        else unsetenv("ODYSSEYVK_PANTALLAS_PRUEBA");
        st.modes = savedModes;
        fill();
      }
      prefs::efectosDe("*");
      fill();
    }
    check(apply("efx:nf:donde:", 0, 0, true) && !neuralown::read("").enabled && has("efx:nf:placement:") && !has("efx:nf:own_placement:"),
          "back to Neural Forge: its rows return");
    // (2.7.5) Neural Forge's page keeps its own rows: none of ours, TONO Y COLOR open or not
    check(!has("efx:nf:own_local_tone:") && !has("efx:nf:own_local_structure:") && !has("plegar:efx-own-grade") && !has("efx:nf:own_grade_shadows:") &&
              !has("efx:nf:own_color_strength:") &&
              has("efx:nf:local_tone:") && has("plegar:efx-nf-masks"),
          "Neural Forge's page has none of the new rows of ours, with that section open");
    check(apply("plegar:efx-own-grade", 0, 0, true) && !has("plegar:efx-own-grade"), "and folded again");
    check(neuralown::read("").placement == 2, "and what was set for ours is kept");
    unsetenv("SPATIALHUB_NEURAL_PLUGIN");
    fill();
    check(row("efx:nf:donde:").estadosOpc == std::vector<int>({0, 2, 2}), "the plugin gone, its place is in grey again");
  }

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
    // (2.6.25) and «Neural Forge procesa en» as Integraciones shows it, in four situations, in COLUMN-cards.png
    {
      using namespace launchdecision;
      NfLayer newer, older;
      newer.known = newer.offload = newer.afterDlss = newer.trial = newer.pacing = newer.secondPresent = true;
      older.known = older.offload = true;
      st.items.clear(), ids.clear();
      const auto put = [&](const char *title, NfMode mode, bool keep, NfPlacement placement, const NfLayer &layer, Tri desktop) {
        Hud::ItemPanel section, choice, comes;
        section.tipo = Hud::ItemPanel::Seccion, section.rotulo = title, section.talCual = true;
        prefs::NfSecondCard c;
        c.gameCard = "RTX 4090", c.secondCard = "RTX 5080", c.link = "PCIe 4.0 x4", c.desktopCard = desktop == Tri::No ? "RTX 4090" : "";
        c.in.mode = mode, c.in.keepOnSecond = keep, c.in.placement = placement, c.in.layer = layer, c.in.desktopOnSecond = desktop;
        prefs::nfSecondCardRows(c, choice, comes);
        for (const Hud::ItemPanel &r : {section, choice, comes}) st.items.push_back(r), ids.push_back("");
      };
      put("4.7.0 · nothing chosen", NfMode::Auto, false, NfPlacement::Auto, newer, Tri::No);
      put("4.6.0 · nothing chosen", NfMode::Auto, false, NfPlacement::BeforeDlss, older, Tri::No);
      put("4.7.0 · kept on the second card, finished frame", NfMode::RoundTrip, true, NfPlacement::FinishedFrame, newer, Tri::No);
      put("4.7.0 · the second card shows it, the desktop on the other card", NfMode::SecondShows, false, NfPlacement::FinishedFrame, newer, Tri::No);
      put("4.7.0 · the second card shows it, the desktop on it", NfMode::SecondShows, false, NfPlacement::FinishedFrame, newer, Tri::Yes);
      st.corrida = 0.0f;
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
      path.insert(path.rfind('.'), "-cards");
      check(glPngSave(path.c_str(), width, height, rgba.data()), "save CPU render of the cards' rows");
    }
  }
  // (2.7.1) Rodolfo turned Neural Forge on from the column in a game opened with only SpatialHub's renderer: nothing happened, and
  // nothing said why. What the game's own process has loaded (neural_in_game.h) decides: a choice of a place it does not have
  // is saved, and the page says it counts when the game is opened again. A folder stands in for the process
  {
    const std::string proc = std::string(std::getenv("XDG_RUNTIME_DIR")) + "/game-proc";
    ::mkdir(proc.c_str(), 0700);
    const std::string came = "[neural-plugin] SpatialHub Neural 0.1.0 loaded from /x/layer.so (interface 1)\n";
    const auto game = [&](std::string environment, const char *log) {   // `\n` stands for the NUL between variables
      for (char &c : environment)
        if (c == '\n') c = '\0';
      std::ofstream(proc + "/environ", std::ios::binary | std::ios::trunc) << environment;
      if (log) std::ofstream(proc + "/log", std::ios::trunc) << log;
      else ::unlink((proc + "/log").c_str());
    };
    const std::string reopen = idioma::tr("Se aplica al volver a abrir el juego");
    const auto note = [&](const std::string &title) {   // the row under «Dónde corre»: Info with that title
      return std::any_of(st.items.begin(), st.items.end(), [&](const Hud::ItemPanel &r) { return r.tipo == Hud::ItemPanel::Info && r.rotulo == title && r.nota == reopen; });
    };
    const std::string withoutForge = idioma::tr("Este juego se abrió sin Neural Forge"), withoutOurs = idioma::tr("Este juego se abrió sin el complemento de SpatialHub");
    setenv("SPATIALHUB_NEURAL_GAME_PROC", proc.c_str(), 1);
    setenv("SPATIALHUB_NEURAL_PLUGIN", std::getenv("ODYSSEYVK_NEURAL_FORGE_CLI"), 1);
    const std::string configBefore = nfctl::fileText(neuralown::configPath());
    check(neuralown::writeWhole("[default]\nenabled = 0\n"), "a settings file with no section of the game's own");
    prefs::juegoDelPanel("730390");
    prefs::efectosDe("*");
    st.vistaEfectos = st.vistaEnVivo = true;
    apply("efx:nf:donde:", 0, 0, true);

    // as Raji ran: only ours in the game. Neural Forge chosen on the page: said, and not presented as live
    game("SteamAppId=730390\nODYSSEYVK=1\nSPATIALHUB_NEURAL=1\n", came.c_str());
    fill();
    check(note(withoutForge) && !note(withoutOurs) && row("efx:nf:enabled:").nota == reopen && ids[0] == "efx:tab",
          "Neural Forge chosen, the game opened with only ours: the row under «Dónde corre» and the switch say it counts at the next opening");
    {
      const auto where = std::find(ids.begin(), ids.end(), "efx:nf:donde:") - ids.begin();
      const auto said = std::find_if(st.items.begin(), st.items.end(), [&](const Hud::ItemPanel &r) { return r.rotulo == withoutForge; }) - st.items.begin();
      check(where + 1 == said, "right under «Dónde corre»");
    }
    std::ofstream(std::getenv("NFCTL_FIXTURE"), std::ios::trunc).close();
    const bool on = row("efx:nf:enabled:").valor;
    check(apply("efx:nf:enabled:", 0, 0, true) && row("efx:nf:enabled:").valor != on && error == reopen && asked() == std::string("shmctl set enabled ") + (on ? "0" : "1") + "\n",
          "the switch is saved for the next opening, and the notice says so: " + error + " / " + asked());
    // a game's own page: saved as the game's own, and nothing is put in the running game's channel (there is no Neural Forge in it)
    apply("efx:abrir:730390", 0, 0, true);
    std::ofstream(std::getenv("NFCTL_FIXTURE"), std::ios::trunc).close();
    check(note(withoutForge) && apply("efx:nf:hold_frame:730390", 0, 0, true) && error == reopen && asked().find("game-settings set 730390 hold_frame") != std::string::npos &&
              asked().find("alone:") == std::string::npos,
          "a game's page: saved as its own, nothing in the channel alone: " + asked());
    // another game's page, from the hub: it says nothing of this game
    apply("efx:abrir:1091500", 0, 0, true);
    check(!note(withoutForge), "a page that is not this game's has no such row");
    apply("efx:abrir:*", 0, 0, true);
    // the same game opened with Neural Forge: it takes the change live, and there is nothing to say
    game("SteamAppId=730390\nODYSSEYVK=1\nNEURAL_FORGE_ENABLE=1\n", nullptr);
    apply("efx:abrir:730390", 0, 0, true);
    std::ofstream(std::getenv("NFCTL_FIXTURE"), std::ios::trunc).close();
    check(!note(withoutForge) && row("efx:nf:hold_frame:730390").nota.empty() && apply("efx:nf:hold_frame:730390", 0, 0, true) && error.empty() &&
              asked().find("alone: shmctl set hold_frame") != std::string::npos,
          "opened with Neural Forge: nothing to say, and the change goes live in its channel: " + asked());
    apply("efx:abrir:*", 0, 0, true);
    // ours chosen, and the game opened with Neural Forge only: the other way round
    check(apply("efx:nf:donde:", 1, 0, true) && error == reopen && note(withoutOurs) && !note(withoutForge) && row("efx:nf:donde:").elegido == 1,
          "ours chosen, the game opened with Neural Forge only: saved, said, and the notice says when: " + error);
    check(apply("efx:nf:own_style:", 1, 0, true) && error == reopen && neuralown::read("").style == 1, "and its own rows are saved for the next opening too");
    // the plugin was asked for and did not come in (its folder was not there, or the game has an anticheat)
    game("SteamAppId=730390\nODYSSEYVK=1\nSPATIALHUB_NEURAL=1\n", "[neural-plugin] SPATIALHUB_NEURAL=1 but no «neural» plugin is installed (/x): the game runs as without it\n");
    fill();
    check(note(withoutOurs), "asked for and not loaded: the layer's log says so");
    // ours in the game: nothing to say, and nothing in the notice
    game("SteamAppId=730390\nODYSSEYVK=1\nSPATIALHUB_NEURAL=1\n", came.c_str());
    check(apply("efx:nf:own_style:", 2, 0, true) && error.empty() && !note(withoutOurs) && !note(withoutForge), "ours chosen and in the game: live, nothing to say");
    // the process cannot be read, or it is another game's: nothing is claimed
    ::unlink((proc + "/environ").c_str());
    fill();
    check(!note(withoutOurs) && !note(withoutForge), "a game whose process says nothing: nothing is claimed");
    // a game of its own for ours (its section): everybody's page does not speak for it
    game("SteamAppId=730390\nODYSSEYVK=1\nNEURAL_FORGE_ENABLE=1\n", nullptr);
    {
      neuralown::Settings mine = neuralown::read("");
      check(neuralown::write("730390", mine) && neuralown::read("730390").own, "the game has a section of its own for ours");
      fill();
      check(!note(withoutOurs), "everybody's page does not speak for a game that has its own: no row on it");
      check(apply("efx:abrir:730390", 0, 0, true) && note(withoutOurs), "its own page does");
      apply("efx:abrir:*", 0, 0, true);
    }
    check(apply("efx:nf:donde:", 0, 0, true) && neuralown::writeWhole(configBefore), "back to Neural Forge, the file as it was");

    // the preview's line: where ours is chosen and is not in the game, it is not ours it divides
    {
      const std::string path = neuralown::linePath();
      check(apply("efx:nf:donde:", 1, 0, true), "ours chosen again");
      setenv("NFCTL_STILL", "1", 1);   // no Neural Forge running either
      game("SteamAppId=730390\nODYSSEYVK=1\nNEURAL_FORGE_ENABLE=1\n", nullptr);
      fill();
      fill();
      prefs::neuralPreviewLine(true, 0.3f);
      check(!st.vistaNeural && ::access(path.c_str(), F_OK) != 0, "ours chosen, not in the game: the line does not write ours, and the signs are the effects' alone");
      game("SteamAppId=730390\nODYSSEYVK=1\nSPATIALHUB_NEURAL=1\n", came.c_str());
      fill();
      prefs::neuralPreviewLine(true, 0.3f);
      check(st.vistaNeural && ::access(path.c_str(), F_OK) == 0, "in the game: it writes it, and the signs say so");
      prefs::neuralPreviewLine(false, 0.5f);
      unsetenv("NFCTL_STILL");
      check(apply("efx:nf:donde:", 0, 0, true) && neuralown::writeWhole(configBefore), "back to Neural Forge, the file as it was");
    }
    unsetenv("SPATIALHUB_NEURAL_GAME_PROC");
    unsetenv("SPATIALHUB_NEURAL_PLUGIN");
    ::unlink((proc + "/environ").c_str()), ::unlink((proc + "/log").c_str()), ::rmdir(proc.c_str());
    st.vistaEfectos = st.vistaEnVivo = false;
    prefs::juegoDelPanel("");
    prefs::efectosDe("*");
    fill();
  }

  // (2.7.3) THE NETWORK IS REAL, AND TWO RENDERERS CAN BE IN ONE GAME. What SpatialHub's plugin says of the game that runs (its status file, in a
  // folder of the test's own) shows in «Ahora» and in COSTE; a game opened with both loaded hands over from one to the other without a freeze
  // (a thread of its own, «Cambiando…», then the notice); a game opened with one keeps saying it counts at the next opening
  {
    namespace sw = neuralswitch;
    const std::string proc = std::string(std::getenv("XDG_RUNTIME_DIR")) + "/game-proc-both", state = std::getenv("SPATIALHUB_NEURAL_STATE");
    ::mkdir(proc.c_str(), 0700);
    ::mkdir(state.c_str(), 0700);
    const auto game = [&](std::string environment) {   // `\n` stands for the NUL between variables
      for (char &c : environment)
        if (c == '\n') c = '\0';
      std::ofstream(proc + "/environ", std::ios::binary | std::ios::trunc) << environment;
    };
    // what the plugin of game 730390, process 4242, writes once a second (neural_switch.h parsePlugin); written now, so it is fresh
    const auto plugin = [&](const std::string &fields) {
      std::ofstream(state + "/neural-status-4242", std::ios::trunc) << "pid = 4242\napp = 730390\ndevice = RTX 5080\nversion = 0.3.0\nclosing = 0\nenabled = 1\n" << fields;
    };
    const std::string ready = "holding = 1\npass = network\nnetwork = ready\nreason = \nnetwork_size = 1920x1080\nnetwork_ms = 9.900\nhold_ms = 11.300\nplacement = auto\n"
                              "placement_now = before\nplacement_reason = \nhistory = 1\npasses = 1\npass_ms = 9.900,0.000,0.000\nmodel_resolution = 1.000\n";
    const std::string both = "SteamAppId=730390\nODYSSEYVK=1\nNEURAL_FORGE_ENABLE=1\nSPATIALHUB_NEURAL=1\nSPATIALHUB_NEURAL_SWITCH=1\n";
    const std::string reopen = idioma::tr("Se aplica al volver a abrir el juego");
    const auto noteBelow = [&](const std::string &title) {
      return std::any_of(st.items.begin(), st.items.end(), [&](const Hud::ItemPanel &r) { return r.tipo == Hud::ItemPanel::Info && r.rotulo == title && r.nota == reopen; });
    };
    const auto info = [&](const std::string &title) -> const Hud::ItemPanel * {
      const auto it = std::find_if(st.items.begin(), st.items.end(), [&](const Hud::ItemPanel &r) { return r.tipo == Hud::ItemPanel::Info && r.rotulo == title; });
      return it == st.items.end() ? nullptr : &*it;
    };
    // the painted page (CPU): `column` is the one over a running game, else the hub's own page with its two halves
    const auto snap = [&](const std::string &suffix, float scroll, bool column) {
      const char *png = std::getenv("NEURAL_SECTION_RENDER");
      if (!png) return;
      const bool wasColumn = st.vistaEfectos;
      st.vistaEfectos = st.vistaEnVivo = column;
      fill();
      const int width = 1920, height = 1080;
      st.corrida = scroll;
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
      path.insert(path.rfind('.'), suffix);
      check(glPngSave(path.c_str(), width, height, rgba.data()), "save CPU render " + suffix);
      st.corrida = 0.0f;
      st.vistaEfectos = st.vistaEnVivo = wasColumn;
      fill();
    };
    const std::string dec(1, idioma::decimal());
    const auto ms = [&](const char *whole, const char *tenth) { return std::string(whole) + dec + tenth + " ms"; };
    const auto wait = [&] {
      for (int i = 0; i < 300 && prefs::neuralSwitching(); i++) usleep(20000);
      check(!prefs::neuralSwitching(), "the hand-over ended");
    };
    const auto ended = [&] {   // wait, and take its notice
      wait();
      std::string said;
      check(prefs::takeNeuralNotice(&said), "the hand-over left a notice");
      check(!prefs::takeNeuralNotice(&said) || said.empty(), "once");
      return said;
    };
    setenv("SPATIALHUB_NEURAL_GAME_PROC", proc.c_str(), 1);
    setenv("SPATIALHUB_NEURAL_PLUGIN", std::getenv("ODYSSEYVK_NEURAL_FORGE_CLI"), 1);
    setenv("NFCTL_LIVE_FOLLOW", "1", 1);
    const std::string configBefore = nfctl::fileText(neuralown::configPath());
    check(neuralown::writeWhole("[default]\nenabled = 1\nplacement = auto\n"), "ours chosen for all games");
    prefs::juegoDelPanel("730390");
    prefs::efectosDe("*");
    st.vistaEfectos = st.vistaEnVivo = true;
    check(apply("efx:tab", 1, 0, true) && st.subPage == 1, "the neural tab");

    // «Ahora», in its states, from the plugin's own status
    game("SteamAppId=730390\nODYSSEYVK=1\nSPATIALHUB_NEURAL=1\n");
    plugin(ready);
    fill();
    check(nowRow().nota == std::string(idioma::tr("Antes de DLSS")) + " · 1920×1080 · " + ms("9", "9"), "«Ahora»: where it acts, the size, the time on the card: " + nowRow().nota);
    snap("-ours-before", 0.0f, true);
    snap("-ours-before-hub", 0.0f, false);
    check(nowRow().ayuda.find(neuralown::installedLibrary()) != std::string::npos, "and the plugin's file in its help");
    plugin("holding = 1\nnetwork = ready\nnetwork_size = 3840x2160\nnetwork_ms = 12.040\nhold_ms = 13.000\nplacement = auto\nplacement_now = after\n"
           "placement_reason = Ray Reconstruction takes the upscaler's colour away\npasses = 1\npass_ms = 12.040,0,0\nmodel_resolution = 1\n");
    fill();
    check(nowRow().nota == std::string(idioma::tr("Después de DLSS: este modo no permite antes")) + " · 3840×2160 · " + ms("12", "0") &&
              nowRow().ayuda.find("Ray Reconstruction takes the upscaler's colour away") != std::string::npos,
          "after DLSS by itself, with the reason in the help: " + nowRow().nota);
    snap("-ours-after-reason", 0.0f, true);
    plugin("holding = 0\nnetwork = loading\nnetwork_size = 0x0\nplacement_now = before\n");
    fill();
    check(nowRow().nota == idioma::tr("La red se está cargando"), "the network is loading: " + nowRow().nota);
    snap("-ours-loading", 0.0f, true);
    plugin("holding = 0\nnetwork = failed\nreason = no model at /x/stage0.bin\nplacement_now = before\n");
    fill();
    check(nowRow().nota == idioma::tr("La red falló") && nowRow().ayuda.find("no model at /x/stage0.bin") != std::string::npos, "failed, with its reason: " + nowRow().nota);
    plugin("holding = 0\nnetwork = unavailable\nreason = the device refused the network's features\nplacement_now = before\n");
    fill();
    check(nowRow().nota == idioma::tr("La red no está disponible") && nowRow().ayuda.find("the device refused") != std::string::npos, "unavailable, with its reason: " + nowRow().nota);
    ::unlink((state + "/neural-status-4242").c_str());
    fill();
    check(nowRow().nota == idioma::tr("Ningún juego con el complemento abierto: lo que cambies se guarda para el siguiente."), "without a status the game is not there: " + nowRow().nota);
    snap("-ours-no-game", 0.0f, true);
    snap("-ours-no-game-cost", 650.0f, true);

    // COSTE: each pass and the whole hold, measured; the other resolutions, estimated with «≈»
    plugin(ready);
    fill();
    check(info(idioma::tr("Tiempo de cada pase en la tarjeta")) && info(idioma::tr("Tiempo de cada pase en la tarjeta"))->nota == ms("9", "9") &&
              info(idioma::tr("Todo el retoque en la tarjeta")) && info(idioma::tr("Todo el retoque en la tarjeta"))->nota == ms("11", "3") &&
              !info(idioma::tr("Se mide con el juego abierto")),
          "COSTE: the pass and the whole hold, measured");
    {
      const auto &tags = row("efx:nf:own_resolution:").ayudas;   // Completa (the one in use), Calidad .667, Equilibrada .58, Rendimiento .5, Ultra .333
      check(tags.size() == 5 && tags[0].empty() && tags[1] == "≈ " + ms("4", "4") && tags[2] == "≈ " + ms("3", "3") && tags[3] == "≈ " + ms("2", "5") &&
                tags[4] == "≈ " + ms("1", "1"),
            "the options that are not in use say what they would take, with «≈»: " + tags[1] + " " + tags[2] + " " + tags[3] + " " + tags[4]);
    }
    // the list of resolutions open, with what each would take
    st.desplegado = (int)(std::find(ids.begin(), ids.end(), "efx:nf:own_resolution:") - ids.begin());
    snap("-ours-resolution-open", 650.0f, true);
    st.desplegado = -1;
    check(apply("efx:nf:own_resolution:", 3, 0, true) && neuralown::read("").modelResolution == 0.5f && row("efx:nf:own_resolution:").elegido == 3, "the model's resolution: performance");
    plugin(std::string(ready).replace(ready.find("model_resolution = 1.000"), 24, "model_resolution = 0.500").replace(ready.find("9.900,0.000"), 11, "2.500,0.000"));
    fill();
    {
      const auto &tags = row("efx:nf:own_resolution:").ayudas;   // measured at half: 2.5 ms
      check(tags[3].empty() && tags[0] == "≈ " + ms("10", "0") && tags[4] == "≈ " + ms("1", "1"), "measured at another resolution, the estimates scale from it: " + tags[0] + " " + tags[4]);
    }
    check(apply("efx:nf:own_resolution:", 0, 0, true) && neuralown::read("").modelResolution == 1.0f, "back to the whole picture");
    plugin(ready);
    // the passes. (3.1) Rodolfo: «pase 2 y 3 no dejan editar, dicen como el primero». A later pass's line has an «Editar» that can
    // be clicked (a Boton without `valor` is grey and its hit test ignores it) and opens the pass's own page in place of the tab's rows
    const auto configText = [] {
      std::string text;
      neuralown::readFile(neuralown::configPath(), &text);
      return text;
    };
    check(apply("efx:nf:own_passes:", 1, 0, true) && neuralown::read("").passes == 2 && row("efx:nf:own_passes:").elegido == 1 && has("efx:nf:own_pass_page2:") &&
              has("efx:nf:own_pass_page1:") && !has("efx:nf:own_pass2_scale:") && row("efx:nf:own_pass_page2:").valorTexto == idioma::tr("Editar") &&
              row("efx:nf:own_pass_page2:").valor && row("efx:nf:own_pass_page2:").rowAction &&
              row("efx:nf:own_pass_page2:").rotulo == idioma::trf("Pase {}", {"2"}) && row("efx:nf:own_pass_page2:").nota == idioma::tr("Igual que el pase 1"),
          "two passes: the second one's line, clickable, and a separate first pass editor even without the area");
    check(apply("efx:nf:own_pass_page2:", 0, 0, true) && has("efx:tab") && has("efx:nf:own_passes:") && itemIndex("efx:nf:own_resolution:", true) < 0 && !has("efx:nf:own_history:") &&
              has("efx:nf:own_pass_page0:") && row("efx:nf:own_pass_page0:").valor && has("efx:nf:own_pass2_follow:") &&
              row("efx:nf:own_shared_model:").opciones == row("efx:nf:own_model:").opciones &&
              row("efx:nf:own_pass2_follow:").elegido == 0 && !has("efx:nf:own_pass2_scale:"),
          "the second pass editor opens beside the pass list with its own back action");
    snap("-ours-pass2-page-follows", 0.0f, true);
    {
      const neuralown::Settings before = neuralown::read("");
      check(apply("efx:nf:own_pass2_follow:", 1, 0, true) && row("efx:nf:own_pass2_follow:").elegido == 1 && has("efx:nf:own_pass2_scale:") &&
                has("efx:nf:own_pass2_preset:") && has("efx:nf:own_pass2_style:") && has("efx:nf:own_pass2_intensity:") && has("efx:nf:own_pass2_local_tone:") &&
                has("efx:nf:own_pass2_local_structure:") && !has("efx:nf:own_pass3_scale:"),
            "«Propios» shows its rows");
      const neuralown::Settings after = neuralown::read("");
      check(after.pass2Preset == before.preset && std::fabs(after.pass2Scale - before.modelResolution) < 1e-4f && after.passStyle[1] == before.style &&
                std::fabs(after.passTone[1] - before.tone) < 1e-3f && std::fabs(after.passStructure[1] - before.structure) < 1e-3f && std::fabs(after.pass2Intensity - before.intensity / neuralown::kPresets[before.preset].intensity) < 1e-3f,
            "it starts as a copy of the first: nothing moves on the screen");
      check(row("efx:nf:own_pass2_scale:").opciones.size() == 5 && row("efx:nf:own_pass2_preset:").opciones.size() == 5 &&
                row("efx:nf:own_pass2_style:").opciones.size() == 3 && row("efx:nf:own_pass2_preset:").elegido == before.preset,
            "its own options, none of them «as the first»");
    }
    snap("-ours-pass2-page-own", 0.0f, true);
    check(apply("efx:nf:own_pass2_preset:", 4, 0, true) && neuralown::read("").pass2Preset == 4 && row("efx:nf:own_pass2_preset:").elegido == 4 &&
              std::fabs(neuralown::read("").passTone[1] - neuralown::kPresets[4].tone) < 1e-3f,
          "the second pass's own look, its tone with it");
    check(apply("efx:nf:own_pass2_local_tone:", 0, 0.6f, true) && std::fabs(neuralown::read("").passTone[1] - 1.2f) < 1e-4f &&
              row("efx:nf:own_pass2_preset:").elegido == -1 && neuralown::read("").pass2Preset == 4,
          "its tone moved: no look marked, its preset kept under it");
    check(apply("efx:nf:own_pass2_style:", 2, 0, true) && neuralown::read("").passStyle[1] == 2 && row("efx:nf:own_pass2_style:").elegido == 2, "its own style");
    check(apply("efx:nf:own_pass2_scale:", 3, 0, true) && std::fabs(neuralown::read("").pass2Scale - 0.5f) < 1e-4f && row("efx:nf:own_pass2_scale:").elegido == 3,
          "its own resolution");
    check(!apply("efx:nf:own_pass2_intensity:", 0, 0.3f, false) && neuralown::read("").pass2Intensity == 2.0f &&
              apply("efx:nf:own_pass2_intensity:", 0, 0.3f, true) && std::fabs(neuralown::read("").pass2Intensity - 0.6f) < 1e-4f, "its strength waits for the release");
    {
      const std::string text = configText();
      const size_t preset = text.find("pass2_preset = remix"), tone = text.find("pass2_local_tone = 1.20"), style = text.find("pass2_style = cinematic");
      check(preset != std::string::npos && tone != std::string::npos && style != std::string::npos && preset < tone && preset < style &&
                text.find("pass2_scale = 0.5") != std::string::npos && text.find("pass2_intensity = 0.60") != std::string::npos,
            "the plugin's lines: the preset before what changes it\n" + text);
    }
    check(apply("efx:nf:own_pass_page0:", 0, 0, true) && has("efx:nf:own_passes:") && !has("efx:nf:own_pass2_follow:"), "«Atrás»: the tab again");
    check(row("efx:nf:own_pass_page2:").nota == idioma::tr("Rendimiento") + std::string(" · ") + idioma::tr("Aspecto propio") + " · " + nfctl::decimal(0.6f),
          "and the line says what the pass has: " + row("efx:nf:own_pass_page2:").nota);
    check(!prefs::closeNeuralPassPage(), "no page left open");
    // back to the first's: the file says so, and the tone and structure the plugin cannot leave unsaid are the first's
    check(apply("efx:nf:own_pass_page2:", 0, 0, true) && apply("efx:nf:own_pass2_follow:", 0, 0, true) && neuralown::read("").pass2Preset == -1 &&
              neuralown::read("").pass2Scale == 0.0f && neuralown::read("").pass2Intensity == 1.0f && !has("efx:nf:own_pass2_scale:"),
          "«Igual que el pase 1» again");
    {
      const std::string text = configText();
      const neuralown::Settings now = neuralown::read("");
      check(text.find("pass2_preset = first") != std::string::npos && text.find("pass2_style = first") != std::string::npos &&
                text.find("pass2_local_tone = " + neuralown::twoDecimals(now.tone)) != std::string::npos &&
                text.find("pass2_local_structure = " + neuralown::twoDecimals(now.structure)) != std::string::npos,
            "following the first: «first» where the plugin has the word, the first's values where it has not\n" + text);
    }
    check(prefs::closeNeuralPassPage() && (fill(), has("efx:nf:own_passes:")), "B or Esc leaves the page as «Atrás» does");
    // three passes; a page whose pass goes away closes by itself
    check(apply("efx:nf:own_passes:", 2, 0, true) && has("efx:nf:own_pass_page3:") && apply("efx:nf:own_pass_page3:", 0, 0, true) &&
              apply("efx:nf:own_pass3_follow:", 1, 0, true) && apply("efx:nf:own_pass3_scale:", 4, 0, true) &&
              std::fabs(neuralown::read("").pass3Scale - 0.333f) < 1e-4f && apply("efx:nf:own_pass3_intensity:", 0, 1.0f, true) &&
              neuralown::read("").pass3Intensity == 2.0f && neuralown::read("").passes == 3 && neuralown::read("").pass2Preset == -1,
          "three passes, the third one's own, the second still the first's");
    check(apply("efx:nf:own_passes:", 1, 0, true) && has("efx:nf:own_passes:") && !has("efx:nf:own_pass_page3:") && !has("efx:nf:own_pass3_follow:") &&
              !prefs::closeNeuralPassPage(),
          "two passes again: the third's page is gone, and the tab is back");
    check(!apply("efx:nf:own_passes:", 3, 0, true) && !apply("efx:nf:own_pass2_scale:", 5, 0, true) && !apply("efx:nf:own_pass2_style:", 3, 0, true) &&
              !apply("efx:nf:own_pass2_follow:", 2, 0, true) && !apply("efx:nf:own_resolution:", 5, 0, true) && !apply("efx:nf:own_pass_page4:", 0, 0, true),
          "nothing outside the options is written");
    // (2.7.23, plugin 0.4.7) with «Detalle donde miras» on, each pass says whether it covers the area or the whole picture, the first too;
    // kept with the area (per monitor and game), and only with a plugin that knows it. (3.1) A later pass's on its page
    if (!has("efx:nf:fov_on:")) apply("plegar:efx-fovea", 0, 0, true);
    const bool fovWasOn = row("efx:nf:fov_on:").valor;
    if (!fovWasOn) apply("efx:nf:fov_on:", 0, 0, true);
    check(row("efx:nf:fov_on:").valor && has("efx:nf:own_pass_page1:") && !has("efx:nf:fov_cover2:"), "an older plugin still has the first pass editor");
    setenv("SPATIALHUB_NEURAL_PASS_AREAS", "1", 1);
    fill();
    check(has("efx:nf:own_pass_page1:") && row("efx:nf:own_pass_page1:").valor && row("efx:nf:own_pass_page2:").nota.rfind(idioma::tr("Por área"), 0) == 0 &&
              !has("efx:nf:fov_cover2:"),
          "the first pass gets its line, clickable, and each line says «Por área»: " + row("efx:nf:own_pass_page2:").nota);
    check(apply("efx:nf:own_pass_page2:", 0, 0, true) && has("efx:nf:fov_cover2:") && row("efx:nf:fov_cover2:").elegido == 0 &&
              row("efx:nf:fov_cover2:").opciones.size() == 2 && apply("efx:nf:fov_cover2:", 1, 0, true) && row("efx:nf:fov_cover2:").elegido == 1 &&
              [&] {
                const std::string text = configText();
                return text.find("pass2_coverage = whole") != std::string::npos && text.find("pass1_coverage = area") != std::string::npos;
              }(),
          "the second pass on the whole picture, on its page, kept with the area");
    snap("-ours-pass2-page-area", 0.0f, true);
    check(apply("efx:nf:own_pass_page0:", 0, 0, true) && row("efx:nf:own_pass_page2:").nota.rfind(idioma::tr("Completo"), 0) == 0, "its line says «Completo»");
    snap("-ours-passes-closed", 650.0f, true);
    check(apply("efx:nf:own_passes:", 2, 0, true) && apply("efx:nf:own_pass_page1:", 0, 0, true) && st.neuralPassEditor && has("efx:nf:fov_cover1:") &&
              itemIndex("efx:nf:own_intensity:", true) >= 0 && itemIndex("efx:nf:own_resolution:", true) >= 0 && has("efx:nf:own_passes:") && !has("efx:nf:fov_cover2:"),
          "the first pass opens in its own editor with real controls");
    const float originalIntensity = neuralown::read("").intensity;
    check(!apply("efx:nf:own_intensity:", 0, 0.175f, false) && neuralown::read("").intensity == originalIntensity &&
              apply("efx:nf:own_intensity:", 0, 0.175f, true) && std::fabs(neuralown::read("").intensity - 0.35f) < 1e-5f &&
              std::fabs(row("efx:nf:own_intensity:").frac - 0.175f) < 1e-5f, "the first pass saves its actual intensity on release");
    {
      const bool window = st.marcoVentana, preview = st.vistaEfectos, live = st.vistaEnVivo;
      const int initialSide = st.tabsSide, chip = st.chipPage;
      st.marcoVentana = false;
      st.vistaEfectos = st.vistaEnVivo = true;
      st.chipPage = st.pestana;
      const int kind = hud.vistaClase();
      check(kind >= 0 && kind < 3, "the editor has a preview divider");
      const float split = st.vistaRaya[kind];
      const float beforeScroll = st.corrida;
      const auto target = [&](const std::vector<Hud::PadTarget> &targets, const std::string &id, bool editor) -> const Hud::PadTarget * {
        const int item = itemIndex(id, editor);
        const auto it = std::find_if(targets.begin(), targets.end(), [&](const auto &t) { return t.hit == Hud::HitPanelItem && t.item == item && item >= 0; });
        return it == targets.end() ? nullptr : &*it;
      };
      for (const auto side : {pinnedtabs::Side::Left, pinnedtabs::Side::Right}) {
        st.tabsSide = (int)side;
        hud.followColumnPointer(side == pinnedtabs::Side::Left ? 0.15f : 0.85f);
        st.vistaRaya[kind] = side == pinnedtabs::Side::Left ? 0.97f : 0.03f;
        bool verified = false;
        for (int step = 0; step <= 70 && !verified; ++step) {
          st.corrida = (float)(step * 50);
          hud.begin(1920, 1080, 1080);
          const auto targets = hud.padTargets();
          const auto a = target(targets, "efx:nf:own_pass_page1:", false);
          const auto b = target(targets, "efx:nf:own_pass_page2:", false);
          const auto c = target(targets, "efx:nf:own_pass_page3:", false);
          const auto strength = target(targets, "efx:nf:own_intensity:", true);
          if (!a || !b || !c || !strength) continue;
          float mainX, mainY, mainW, mainH, editX, editY, editW, editH;
          check(hud.panelBounds(&mainX, &mainY, &mainW, &mainH) && hud.passEditorBounds(&editX, &editY, &editW, &editH),
                "both windows have screen bounds");
          const float gap = editX - (mainX + mainW);
          check(gap >= 0 && gap <= 20 && mainX >= 0 && editX + editW <= 1920 && editY >= 0 && editY + editH <= 1080 &&
                    ((side == pinnedtabs::Side::Left) ? mainX < 80 : mainX > 960) && !hud.fondoVelado(),
                "both columns remain adjacent and inside the screen on the requested side");
          check(a->y < b->y && b->y < c->y && b->x + b->w <= editX && strength->x >= editX && strength->x + strength->w <= editX + editW,
                "all Edit actions are in the primary column and the strength slider is in the adjacent editor");
          int item = -1, sub = -1;
          float value = 0;
          check(hud.hitDetalle(b->x + b->w * 0.5f, b->y + b->h * 0.5f, &item, &sub, &value) == Hud::HitPanelItem &&
                    item == itemIndex("efx:nf:own_pass_page2:", false), "the actual second Edit button receives input while editing the first");
          snap(side == pinnedtabs::Side::Left ? "-ours-pass1-adjacent-left" : "-ours-pass1-adjacent-right", st.corrida, true);
          const float farSplit = st.vistaRaya[kind];
          st.arrastrandoRaya = true;
          st.vistaRaya[kind] = side == pinnedtabs::Side::Left ? 0.1f : 0.9f;
          hud.begin(1920, 1080, 1080);
          float hiddenMain = 0, hiddenEditor = 0;
          check(hud.panelBounds(&hiddenMain, nullptr, nullptr, nullptr) && hud.passEditorBounds(&hiddenEditor, nullptr, nullptr, nullptr) &&
                    std::fabs((hiddenMain - mainX) - (hiddenEditor - editX)) < 1.0f &&
                    (side == pinnedtabs::Side::Left ? hiddenMain < mainX - 100 : hiddenMain > mainX + 100),
                "moving the divider near both columns displaces them together away from the picture");
          st.vistaRaya[kind] = farSplit;
          hud.begin(1920, 1080, 1080);
          st.arrastrandoRaya = false;
          float restoredMain = 0, restoredEditor = 0;
          check(hud.panelBounds(&restoredMain, nullptr, nullptr, nullptr) && hud.passEditorBounds(&restoredEditor, nullptr, nullptr, nullptr) &&
                    std::fabs(restoredMain - mainX) < 1.0f && std::fabs(restoredEditor - editX) < 1.0f,
                "the editor and its primary column return together when the divider moves away");
          verified = true;
        }
        check(verified, "all three Edit buttons and the first intensity control must be reachable together");
      }
      st.corrida = beforeScroll;
      st.tabsSide = initialSide, st.chipPage = chip, st.vistaRaya[kind] = split;
      st.marcoVentana = window, st.vistaEfectos = preview, st.vistaEnVivo = live;
    }
    check(apply("efx:nf:own_pass_page2:", 0, 0, true) && st.neuralPassEditor && itemIndex("efx:nf:own_pass2_follow:", true) >= 0 &&
              itemIndex("efx:nf:own_intensity:", true) < 0 && itemIndex("efx:nf:own_pass_page1:", false) >= 0,
          "the main list switches directly from the first editor to the second");
    check(apply("efx:nf:own_pass_page0:", 0, 0, true) && !st.neuralPassEditor && has("efx:nf:own_passes:") &&
              apply("efx:nf:fov_cover2:", 0, 0, true) && apply("efx:nf:fov_on:", 0, 0, true) &&
              !has("efx:nf:fov_cover1:") && has("efx:nf:own_pass_page1:"), "the editor returns to the list and stays available when the area is off");
    if (fovWasOn) apply("efx:nf:fov_on:", 0, 0, true);
    unsetenv("SPATIALHUB_NEURAL_PASS_AREAS");
    // two passes of 6 and 4 ms: the estimates add each one's, and a pass with a resolution of its own does not move with the model's
    check(apply("efx:nf:own_passes:", 1, 0, true) && apply("efx:nf:own_pass2_follow:", 0, 0, true), "two passes again, both the first's");
    plugin("holding = 1\nnetwork = ready\nnetwork_size = 1920x1080\nnetwork_ms = 10.000\nhold_ms = 12.000\nplacement_now = before\nhistory = 1\npasses = 2\n"
           "pass_ms = 6.000,4.000,0.000\nmodel_resolution = 1.000\n");
    fill();
    snap("-ours-two-passes-cost", 650.0f, true);
    check(info(idioma::tr("Tiempo de cada pase en la tarjeta"))->nota == ms("6", "0").substr(0, ms("6", "0").size() - 3) + " · " + ms("4", "0") &&
              row("efx:nf:own_resolution:").ayudas[1] == "≈ " + ms("4", "4"),
          "each pass is listed, and the estimate adds both: " + info(idioma::tr("Tiempo de cada pase en la tarjeta"))->nota + " / " + row("efx:nf:own_resolution:").ayudas[1]);
    check(apply("efx:nf:own_pass2_scale:", 3, 0, true), "the second pass at half");
    plugin("holding = 1\nnetwork = ready\nnetwork_size = 1920x1080\nnetwork_ms = 8.000\nhold_ms = 10.000\nplacement_now = before\nhistory = 1\npasses = 2\n"
           "pass_ms = 6.000,2.000,0.000\nmodel_resolution = 1.000\n");
    fill();
    check(row("efx:nf:own_resolution:").ayudas[1] == "≈ " + ms("4", "7"), "that one stays where it is when the model's resolution changes: " + row("efx:nf:own_resolution:").ayudas[1]);
    check(apply("efx:nf:own_pass_page2:", 0, 0, true), "its page");
    check(row("efx:nf:own_pass2_scale:").ayudas[0] == "≈ " + ms("8", "0"), "its page says what the whole picture would take: " + row("efx:nf:own_pass2_scale:").ayudas[0]);
    check(apply("efx:nf:own_pass_page0:", 0, 0, true), "back from it");
    // a profile that carries all of it. (3.2) The history is always on: no row turns it off
    check(!has("efx:nf:own_history:") && neuralown::read("").history, "no history row, and the history on");
    check(apply("integ:perfil_neural:", 0, 0, true) && prefs::editandoTexto(), "the field for a profile");
    {
      std::string said;
      prefs::teclaTexto("", "Dos pases", {}, &said);
      prefs::teclaTexto("Return", "", {}, &said);
      fill();
    }
    check(apply("efx:nf:own_passes:", 0, 0, true) && apply("efx:nf:own_resolution:", 2, 0, true) &&
              neuralown::read("").passes == 1 && neuralown::read("").history && neuralown::read("").modelResolution < 0.6f,
          "changed since");
    check(apply("efx:nf:perfil||default|Dos pases", 0, 0, true) && neuralown::read("").passes == 2 && neuralown::read("").history && neuralown::read("").enabled &&
              std::fabs(neuralown::read("").intensity - 0.35f) < 1e-5f && std::fabs(neuralown::read("").pass2Scale - 0.5f) < 1e-4f && neuralown::read("").modelResolution == 1.0f,
          "a profile brings back the passes, their resolutions and the history: " + error);
    check(neuralprofiles::remove(neuralprofiles::kOurs, "default", "Dos pases"), "that profile out");
    check(neuralown::writeWhole("[default]\nenabled = 1\nplacement = auto\n"), "the settings as they were");
    plugin(ready);
    fill();

    // a game opened with ours only: nothing to switch
    check(!has("efx:nf:alternar:") && !prefs::neuralToggle(&error), "ours only in the game: no A/B row, and the shortcut is not for it");
    // choosing a place where the game has only one: saved as before, and with the flag that makes the next launch load both, the chosen one acting
    check(apply("efx:nf:donde:", 0, 0, true) && error == reopen && neuralown::read("").forge && !neuralown::read("").enabled && !neuralown::read("730390").own &&
              noteBelow(idioma::tr("Este juego se abrió sin Neural Forge")),
          "Neural Forge chosen in a game opened with only ours: saved with its flag, and the page says it counts at the next opening: " + error);
    check(apply("efx:nf:donde:", 1, 0, true) && error.empty() && !neuralown::read("").forge && neuralown::read("").enabled && !noteBelow(idioma::tr("Este juego se abrió sin Neural Forge")),
          "and ours chosen: its flag off, nothing to wait for: " + error);
    check(nfctl::fileText(neuralown::configPath()).find("neural_forge = 0") != std::string::npos, "the flag is written off where it was on");
    check(neuralown::writeWhole("[default]\nenabled = 1\nplacement = auto\n"), "the settings as they were");

    // a game opened with both: the live switch
    game(both);
    ::unlink((state + "/neural-switch").c_str());
    check(sw::writeFile(4242, true), "the switch file names the game: SpatialHub acts");
    fill();
    check(has("efx:nf:alternar:") && row("efx:nf:alternar:").tipo == Hud::ItemPanel::Boton && row("efx:nf:alternar:").rowAction && row("efx:nf:alternar:").valor &&
              row("efx:nf:alternar:").nota == idioma::trf("Teclado: {} · Mando: {}", {"F9", "X"}) && row("efx:nf:alternar:").rotulo == idioma::tr("Alternar Neural Forge ↔ SpatialHub"),
          "the A/B row, with its keys on it");
    snap("-both-ours-acts", 0.0f, true);
    snap("-both-ours-acts-hub", 0.0f, false);
    check(row("efx:nf:donde:").elegido == 1 && row("efx:nf:donde:").nota.empty() && !noteBelow(idioma::tr("Este juego se abrió sin Neural Forge")) &&
              !noteBelow(idioma::tr("Este juego se abrió sin el complemento de SpatialHub")),
          "«Dónde corre» says SpatialHub acts, and nothing says the choice waits for the next opening");
    // (3.2) «Cambiar en vivo entre los dos» is no longer offered: what was chosen stays
    check(!has("efx:nf:live_switch:"), "no live switch row");
    std::ofstream(std::getenv("NFCTL_FIXTURE"), std::ios::trunc).close();

    // to Neural Forge: on a thread of its own, «Cambiando…» meanwhile, then a notice. The plugin says at once that it holds nothing
    plugin("holding = 0\nnetwork = ready\nnetwork_size = 1920x1080\nnetwork_ms = 0.000\nplacement_now = before\npasses = 1\n");
    check(apply("efx:nf:donde:", 0, 0, true) && error == idioma::tr("Cambiando…") && prefs::neuralSwitching(), "choosing Neural Forge starts the hand-over and does not wait for it: " + error);
    check(row("efx:nf:donde:").elegido == 0 && row("efx:nf:donde:").nota == idioma::tr("Cambiando…") && row("efx:nf:donde:").valorTexto.find(idioma::tr("Cambiando…")) != std::string::npos &&
              row("efx:nf:alternar:").valorTexto == idioma::tr("Cambiando…") &&
              !row("efx:nf:alternar:").valor,
          "meanwhile the row says where it goes, and the A/B button waits");
    check(!apply("efx:nf:strength:", 0, 0, true) && error == idioma::tr("Se está cambiando entre Neural Forge y SpatialHub: espera un momento"),
          "nothing is sent to Neural Forge while it runs: " + error);
    check(ended() == idioma::tr("Ahora corre en Neural Forge"), "the notice says where it runs now");
    prefs::juegoDelPanel("730390");
    fill();
    check(!sw::fileSaysOurs(4242) && neuralown::read("").forge && !neuralown::read("").enabled && !neuralown::read("730390").own,
          "chosen on everybody's page: kept for all games, and the game gets no section of its own");
    check(asked().find("game-settings set 730390 enabled 1\n") != std::string::npos && asked().find("alone: shmctl set enabled 1\n") != std::string::npos,
          "Neural Forge's model was switched on through its command line: " + asked());
    check(row("efx:nf:donde:").elegido == 0 && row("efx:nf:donde:").nota.empty() && has("efx:nf:placement:") && !has("efx:nf:own_placement:") && !noteBelow(idioma::tr("Este juego se abrió sin Neural Forge")),
          "the row shows who acts, and Neural Forge's rows are the page's");
    check(apply("efx:nf:donde:", 0, 0, true) && !prefs::neuralSwitching(), "choosing the one that acts does nothing");

    // and back to SpatialHub's from the same page: Neural Forge stands aside first (its model off, and its status says so)
    std::ofstream(std::getenv("NFCTL_FIXTURE"), std::ios::trunc).close();
    check(apply("efx:nf:donde:", 1, 0, true) && prefs::neuralSwitching(), "SpatialHub chosen");
    check(ended() == idioma::tr("Ahora corre en SpatialHub"), "to SpatialHub");
    check(asked().find("alone: shmctl set enabled 0\n") != std::string::npos && sw::fileSaysOurs(4242) && neuralown::read("").enabled && !neuralown::read("").forge &&
              !neuralown::read("730390").own,
          "its model off, ours on, kept for all games");
    fill();
    check(row("efx:nf:donde:").elegido == 1 && has("efx:nf:own_placement:") && !has("efx:nf:placement:"), "and the page follows");

    // the A/B row: for the game, not for all games. A section of its own comes with it
    plugin("holding = 0\nnetwork = ready\nplacement_now = before\npasses = 1\n");
    check(apply("efx:nf:alternar:", 0, 0, true) && prefs::neuralSwitching(), "the A/B row starts the other way");
    check(ended() == idioma::tr("Ahora corre en Neural Forge") && !sw::fileSaysOurs(4242) && neuralown::read("730390").own && neuralown::read("730390").forge &&
              !neuralown::read("730390").enabled && neuralown::read("").enabled,
          "to Neural Forge, kept for that game alone");
    fill();
    check(has("efx:nf:alternar:") && nowRow().nota != "", "everybody's page does not speak for that game now, and the row stays on it");

    // the keyboard's and the controller's shortcut run the same thing
    check(prefs::neuralToggle(&error) && error == idioma::tr("Cambiando…") && prefs::neuralSwitching(), "the shortcut alternates: " + error);
    check(ended() == idioma::tr("Ahora corre en SpatialHub") && sw::fileSaysOurs(4242) && neuralown::read("730390").enabled, "to SpatialHub again");
    plugin("holding = 0\nnetwork = ready\nplacement_now = before\npasses = 1\n");

    // a game's own page speaks for that game: the choice is made there, live, and everybody's is left as it was
    check(apply("efx:abrir:730390", 0, 0, true) && has("efx:nf:donde:730390") && row("efx:nf:donde:730390").elegido == 1, "the game's own page");
    check(apply("efx:nf:donde:730390", 0, 0, true) && prefs::neuralSwitching(), "Neural Forge chosen on the game's page");
    check(ended() == idioma::tr("Ahora corre en Neural Forge") && neuralown::read("730390").forge && !neuralown::read("730390").enabled && neuralown::read("").enabled,
          "kept for that game, and everybody's left as it was");
    check(apply("efx:abrir:*", 0, 0, true), "back to everybody's page");

    // what can go wrong says why. Neural Forge refuses the change: nothing is touched
    check(neuralown::writeWhole("[default]\nenabled = 1\nplacement = auto\n"), "all games: SpatialHub");
    plugin(ready);
    check(sw::writeFile(4242, false), "Neural Forge acts");
    std::ofstream(std::getenv("NFCTL_FIXTURE"), std::ios::trunc).close();
    setenv("NFCTL_REFUSE", "1", 1);
    check(apply("efx:nf:donde:", 1, 0, true) && prefs::neuralSwitching(), "SpatialHub chosen, Neural Forge refuses");
    check(ended() == idioma::trf("No se pudo cambiar: {}", {"Neural Forge did not take the change: shmctl set: no"}) && !sw::fileSaysOurs(4242),
          "its own words in the notice, and ours stays off");
    unsetenv("NFCTL_REFUSE");
    // the plugin never says it stood aside: Neural Forge stays off, and it is said in the language of the panel
    check(sw::writeFile(4242, true) && neuralown::writeWhole("[default]\nenabled = 1\nplacement = auto\n"), "SpatialHub acts");
    plugin(ready);   // holding = 1, and nobody changes it
    check(apply("efx:nf:donde:", 0, 0, true) && prefs::neuralSwitching(), "Neural Forge chosen, and the plugin keeps holding");
    snap("-both-switching", 0.0f, true);
    check(ended() == idioma::trf("No se pudo cambiar: {}", {idioma::tr("el renderizado de SpatialHub no dijo que dejó de actuar: Neural Forge sigue apagado")}) && !sw::fileSaysOurs(4242),
          "the fixed outcome is said in our words");
    // neither acts: Neural Forge's model off through its channel, and no switch file for ours
    ::unlink((state + "/neural-switch").c_str());
    std::ofstream(std::string(std::getenv("XDG_RUNTIME_DIR")) + "/nf-live-enabled", std::ios::trunc) << "0\n";
    plugin("holding = 0\nnetwork = ready\nplacement_now = before\npasses = 1\n");
    fill();
    check(info(idioma::tr("Ninguno de los dos actúa ahora")) != nullptr, "neither acts: said");
    // a game that closed: the status says so
    check(sw::writeFile(4242, true), "ours again");
    std::ofstream(state + "/neural-status-4242", std::ios::trunc) << "pid = 4242\napp = 730390\nclosing = 1\nholding = 0\n";
    fill();
    check(!has("efx:nf:alternar:") && nowRow().nota == idioma::tr("Ningún juego con el complemento abierto: lo que cambies se guarda para el siguiente."), "a game that closed leaves nothing to switch");
    check(!prefs::neuralToggle(&error), "and the shortcut is not for it");

    ::unlink((state + "/neural-status-4242").c_str()), ::unlink((state + "/neural-switch").c_str());
    ::unlink((proc + "/environ").c_str()), ::rmdir(proc.c_str());
    std::ofstream(std::string(std::getenv("XDG_RUNTIME_DIR")) + "/nf-live-enabled", std::ios::trunc) << "1\n";
    unsetenv("NFCTL_LIVE_FOLLOW"), unsetenv("SPATIALHUB_NEURAL_GAME_PROC"), unsetenv("SPATIALHUB_NEURAL_PLUGIN");
    check(neuralown::writeWhole(configBefore), "the settings file as it was");
    st.vistaEfectos = st.vistaEnVivo = false;
    prefs::juegoDelPanel("");
    prefs::efectosDe("*");
    fill();
  }

  // (2.7.1) ONE LINE ONLY. Rodolfo: «no debe haber un slider aparte … moverla con los gatillos, y con el mouse con la misma pastilla».
  // With the neural tab in sight in the column over a game, the effects preview's line is there: it is the Hud's, and it does not
  // depend on the tab. Its handle is grabbed with the mouse (Hud::hit… HitPanelRaya, then arrastraRaya), the triggers move it
  // (movePreviewSplit), and where it is goes to the model through prefs::neuralPreviewLine, as the panel's loop does it
  {
    prefs::juegoDelPanel("730390");
    prefs::efectosDe("*");
    st.vistaEfectos = st.vistaEnVivo = true;
    check(st.pestana == 5 && apply("efx:tab", 1, 0, true) && st.subPage == 1 && has("efx:nf:donde:"), "the neural tab, in the column over a game");
    const auto lay = [&] {   // the line is laid out by the drawing
      st.corrida = 0.0f;
      hud.begin(1920, 1080);
      std::vector<float> pixels;
      hud.pintarCpu(0, 0, 1920, 1080, pixels);
    };
    lay();
    float x = 0, y = 0, w = 0, h = 0, cut = 0, bx = 0, by = 0, bw = 0, bh = 0;
    check(hud.vistaClase() == 0 && hud.vistaPantalla(&x, &y, &w, &h, &cut) && w > 0.0f && hud.rayaBounds(&bx, &by, &bw, &bh),
          "the effects preview is on with the neural tab in sight: its line and its handle are there");
    const auto place = [&] {
      check(hud.vistaPantalla(&x, &y, &w, &h, &cut), "the preview's rectangle");
      return std::clamp((cut - x) / w, 0.0f, 1.0f);   // what panel_ajustes.cpp hands neuralPreviewLine
    };
    const float rest = place();
    check(std::fabs(rest - (bx + bw * 0.5f) / 1920.0f) < 0.01f && rest > 0.3f && rest < 0.9f, "the line at rest, where its handle is, in the game's picture: " + std::to_string(rest));
    // the triggers (panel_ajustes.cpp: pestana 5 and vistaClase() >= 0, then movePreviewSplit)
    check(hud.movePreviewSplit(0.2f), "the triggers move the line");
    lay();
    check(place() > rest + 0.1f, "to the right");
    check(hud.movePreviewSplit(-0.4f), "and back");
    lay();
    check(place() < rest - 0.1f, "to the left");
    // the mouse (overlay.cpp: the click on the handle hits HitPanelRaya, then arrastraRaya follows the pointer)
    hud.begin(1920, 1080);
    check(hud.rayaBounds(&bx, &by, &bw, &bh), "the handle's place");
    int item = -1, sub = 0;
    float fr = 0.0f;
    check(hud.hitDetalle(bx + bw * 0.5f, by + bh * 0.5f, &item, &sub, &fr) == Hud::HitPanelRaya, "the pointer on the handle grabs the line");
    st.arrastrandoRaya = true;
    hud.arrastraRaya(1500.0f);
    st.arrastrandoRaya = false;
    lay();
    check(place() > 0.7f, "dragged with the mouse, the line follows it");
    // and where it is goes to the model: ours writes the file the layer in the game looks at
    {
      const std::string path = neuralown::linePath();
      setenv("SPATIALHUB_NEURAL_PLUGIN", std::getenv("ODYSSEYVK_NEURAL_FORGE_CLI"), 1);
      check(apply("efx:nf:donde:", 1, 0, true), "ours chosen");
      const float at = place();
      prefs::neuralPreviewLine(true, at);
      float written = -1.0f;
      check(neuralown::parseLine(nfctl::fileText(path), &written) && std::fabs(written - at) < 1e-3f, "the line's place reaches the plugin: " + nfctl::fileText(path));
      prefs::neuralPreviewLine(false, 0.5f);
      check(apply("efx:nf:donde:", 0, 0, true), "back to Neural Forge");
      unsetenv("SPATIALHUB_NEURAL_PLUGIN");
    }
    st.vistaEfectos = st.vistaEnVivo = false;
    prefs::juegoDelPanel("");
    check(apply("efx:tab", 1, 0, true) && st.subPage == 1, "the page as it was");
  }

  // (2.7.3) THE DEPTH SOURCE'S LABELS say where neural rendering acts when it does (vkui.cpp, neuralSourceLabel; neural_where.h finds out):
  // the pill's capsule («DLSS», «Nativa») and the FPS box's title and the word under it. The pill grows to hold the label and stays on
  // the screen; with it off, today's words
  {
    Hud shell;
    check(shell.buildAtlas(&error), error);
    shell.animaciones(false);
    const int width = 1920, height = 1080;
    const auto look = [&](Hud &h, const std::string &suffix) {
      const char *png = std::getenv("NEURAL_SECTION_RENDER");
      if (!png) return;
      h.begin(width, height);
      std::vector<float> pixels;
      h.pintarCpu(0, 0, width, height, pixels);
      std::vector<uint8_t> rgba(pixels.size());
      for (size_t i = 0; i < pixels.size(); ++i) {
        const float a = pixels[(i / 4) * 4 + 3];
        const float value = (i % 4 == 3 || a < .0001f) ? pixels[i] : pixels[i] / a;
        rgba[i] = static_cast<uint8_t>(std::lround(255 * std::clamp(value, 0.0f, 1.0f)));
      }
      std::string path = png;
      path.insert(path.rfind('.'), suffix);
      check(glPngSave(path.c_str(), width, height, rgba.data()), "save CPU render " + suffix);
    };
    auto &ss = shell.state();
    // Match the viewer's expanded row with both mode keys and settings visible.
    shell.showOverlay(Hud::PillEntry::Direct);
    ss.modoVisible = ss.engranaje = true;
    ss.weaveOn = true, ss.depthSource = 1, ss.dlssLive = true;
    const auto pillWidth = [&](int source, int at) {
      ss.depthSource = source, ss.neuralAt = at;
      shell.begin(width, height);
      return shell.panelW();
    };
    for (const int source : {1, 3}) {
      const float plain = pillWidth(source, 0);
      check(plain > 300.0f, "the pill is drawn: " + std::to_string(plain));
      for (const int at : {1, 2, 3}) {
        const float wide = pillWidth(source, at);
        check(wide > plain && wide <= (float)width - 48.0f, std::string("the pill holds the label of ") + (source == 1 ? "DLSS" : "the native depth") + " with neural rendering " +
                                                                  std::to_string(at) + ": " + std::to_string(plain) + " → " + std::to_string(wide));
      }
    }
    check(pillWidth(1, 0) == pillWidth(1, 0) && pillWidth(2, 1) == pillWidth(2, 0), "off, or the depth of the network, nothing changes: Neural | Rendimiento's own words");
    // the capsule, in the four cases that are the ones asked for
    ss.depthSource = 1, ss.neuralAt = 1, look(shell, "-label-pill-dlss-before");
    ss.depthSource = 1, ss.neuralAt = 2, look(shell, "-label-pill-dlss-after");
    ss.depthSource = 3, ss.neuralAt = 1, look(shell, "-label-pill-native-before");
    ss.depthSource = 3, ss.neuralAt = 2, look(shell, "-label-pill-native-after");
    ss.depthSource = 1, ss.neuralAt = 0, look(shell, "-label-pill-dlss-plain");
    // the FPS box, with the pill hidden: its title and the word under it
    ss.overlayOn = false, ss.fpsModo = 1, ss.fpsJuego = 118.0f, ss.fpsCapa = 59.0f, ss.dlssLive = true, ss.depthSource = 1;
    ss.neuralAt = 0, look(shell, "-label-fps-plain");
    ss.neuralAt = 1, look(shell, "-label-fps-before");
    ss.neuralAt = 2, look(shell, "-label-fps-after");
  }

  // (2.7.1) the column over a running game, each place to run in it: the rows, and the preview's line with its handle
  if (const char *png = std::getenv("NEURAL_SECTION_RENDER")) {
    const int width = 1920, height = 1080;
    const auto paint = [&](const std::string &suffix, float scroll) {
      st.corrida = scroll;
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
      path.insert(path.rfind('.'), suffix);
      check(glPngSave(path.c_str(), width, height, rgba.data()), "save CPU render of the column");
    };
    prefs::juegoDelPanel("730390");
    prefs::efectosDe("*");
    st.vistaEfectos = st.vistaEnVivo = true;
    st.vistaRaya[0] = 0.5f;   // the line in the middle, as it opens
    st.corrida = 0.0f;
    unsetenv("SPATIALHUB_NEURAL_PLUGIN");
    apply("efx:nf:donde:", 0, 0, true);
    for (float scroll : {0.0f, 700.0f, 1400.0f}) paint("-column-forge-" + std::to_string((int)scroll), scroll);
    setenv("SPATIALHUB_NEURAL_PLUGIN", std::getenv("ODYSSEYVK_NEURAL_FORGE_CLI"), 1);
    apply("efx:nf:donde:", 1, 0, true);
    for (float scroll : {0.0f, 700.0f, 1400.0f}) paint("-column-own-" + std::to_string((int)scroll), scroll);
    // and a choice that the game under the panel does not have loaded (neural_in_game.h): the row under «Dónde corre» says it counts at the next opening
    {
      const std::string proc = std::string(std::getenv("XDG_RUNTIME_DIR")) + "/game-proc";
      ::mkdir(proc.c_str(), 0700);
      check(neuralown::writeWhole("[default]\nenabled = 0\n"), "a settings file with no section of the game's own");
      const auto game = [&](std::string environment) {
        for (char &c : environment)
          if (c == '\n') c = '\0';
        std::ofstream(proc + "/environ", std::ios::binary | std::ios::trunc) << environment;
      };
      setenv("SPATIALHUB_NEURAL_GAME_PROC", proc.c_str(), 1);
      game("SteamAppId=730390\nODYSSEYVK=1\nNEURAL_FORGE_ENABLE=1\n");
      apply("efx:nf:donde:", 1, 0, true);   // ours chosen, the game opened with Neural Forge
      paint("-column-own-reopen", 0.0f);
      game("SteamAppId=730390\nODYSSEYVK=1\nSPATIALHUB_NEURAL=1\n");
      apply("efx:nf:donde:", 0, 0, true);   // Neural Forge chosen, the game opened with only ours: Rodolfo's case in Raji
      paint("-column-forge-reopen", 0.0f);
      unsetenv("SPATIALHUB_NEURAL_GAME_PROC");
      ::unlink((proc + "/environ").c_str()), ::rmdir(proc.c_str());
    }
    // (2.7.5) the viewer's own pass: the column over a game that runs through it, the same standing aside for a renderer inside the
    // game, and the desktop's own page
    {
      const std::string state = std::getenv("SPATIALHUB_NEURAL_STATE");
      ::mkdir(state.c_str(), 0700);
      const auto says = [&](const std::string &text) { std::ofstream(state + "/neural-viewer-status-4242", std::ios::trunc) << text; };
      setenv("SPATIALHUB_NEURAL_VIEWER", std::getenv("ODYSSEYVK_NEURAL_FORGE_CLI"), 1);
      says("pid = 4242\ndevice = NVIDIA GeForce RTX 4090\ncapable = 1\ncontent = game\nenabled = 1\naside = \nnetwork = ready\nnetwork_size = 1920x1080\n"
           "network_ms = 8.2\npass_ms = 8.9\nhistory = flow\nmodel_resolution = 0.5\nran = 40\n");
      apply("efx:nf:donde:", 2, 0, true);
      for (float scroll : {0.0f, 700.0f}) paint("-column-viewer-" + std::to_string((int)scroll), scroll);
      says("pid = 4242\ndevice = NVIDIA GeForce RTX 4090\ncapable = 1\ncontent = game\nenabled = 1\naside = ours:730390\nnetwork = ready\n");
      fill();
      paint("-column-viewer-aside", 0.0f);
      says("pid = 4242\ndevice = NVIDIA GeForce RTX 4090\ncapable = 1\ncontent = desktop\nenabled = 1\naside = \nnetwork = ready\nnetwork_size = 1920x1080\n"
           "network_ms = 9.1\npass_ms = 9.8\nhistory = still\nmodel_resolution = 0.5\nran = 12\n");
      apply("efx:abrir:desktop", 0, 0, true);
      if (!neuralviewer::read("desktop").enabled) apply("efx:nf:nv_enabled:desktop", 0, 0, true);
      paint("-desktop-page", 0.0f);
      // (3.0.32) two models on the line: each sign is only its model's name (Rodolfo: «no debe decir "sin efectos", solo el nombre del modelo»)
      {
        check(st.vistaIzq.empty() && st.vistaDer.empty(), "no compare model: the usual signs");
        neuralviewer::Settings v = neuralviewer::read("desktop");
        const neuralviewer::Settings before = v;
        v.model = "official", v.compareModel = "neural-re-detailer";
        check(neuralviewer::write("desktop", v), "the Re-Detailer on the line's other side");
        fill();
        check(st.vistaIzq == "Neural Re-Detailer" && st.vistaDer == idioma::tr("Oficial (DLSS)"), "the signs: " + st.vistaIzq + " | " + st.vistaDer);
        paint("-desktop-compare-signs", 0.0f);
        v.compareSwap = true;
        check(neuralviewer::write("desktop", v), "the sides swapped");
        fill();
        check(st.vistaIzq == idioma::tr("Oficial (DLSS)") && st.vistaDer == "Neural Re-Detailer", "swapped: " + st.vistaIzq + " | " + st.vistaDer);
        paint("-desktop-compare-swapped", 0.0f);
        v.compareSwap = false, v.compareModel = "official";
        check(neuralviewer::write("desktop", v), "the page's own model on the other side");
        fill();
        check(st.vistaIzq.empty() && st.vistaDer.empty(), "is no compare: the usual signs");
        check(neuralviewer::write("desktop", before), "the desktop's page as it was");
      }
      apply("efx:abrir:*", 0, 0, true);
      ::unlink((state + "/neural-viewer-status-4242").c_str());
      unsetenv("SPATIALHUB_NEURAL_VIEWER");
    }
    apply("efx:nf:donde:", 0, 0, true);
    unsetenv("SPATIALHUB_NEURAL_PLUGIN");
    st.vistaEfectos = st.vistaEnVivo = false;
    prefs::juegoDelPanel("");
  }
  // (2.7.5) THE VIEWER'S OWN PASS (neural_viewer_host.h): «En el visor» for the games, and pages of their own for the desktop and the
  // videos. Rodolfo's two rules: their settings and profiles are their own, never a game's; and never two neural passes on one picture
  {
    const auto type = [&](const std::string &field, const std::string &text) {
      std::string said;
      check(apply(field, 0, 0, true) && prefs::editandoTexto(), "the field takes the keyboard: " + field);
      prefs::teclaTexto("", text, {}, &said);
      prefs::teclaTexto("Return", "", {}, &said);
      fill();
      return said;
    };
    const auto nowNote = [&] {
      for (const Hud::ItemPanel &it : st.items)
        if (it.tipo == Hud::ItemPanel::Info && it.rotulo == idioma::tr("Ahora")) return it.nota;
      return std::string("(no row)");
    };
    apply("efx:abrir:*", 0, 0, true);
    apply("efx:tab", 1, 0, true);
    check(neuralown::writeWhole("[default]\nenabled = 0\npreset = overdrive\n\n[730390]\nenabled = 1\nstyle = cinematic\n"), "a settings file with the games' in-game sections");
    fill();
    check(row("efx:nf:donde:").estadosOpc[2] == 2, "without the viewer's module its place is in grey");
    check(apply("efx:abrir:desktop", 0, 0, true) && !has("efx:tab") && !has("efx:nf:nv_enabled:desktop"), "and the desktop's page has no neural tab");
    apply("efx:abrir:*", 0, 0, true);
    setenv("SPATIALHUB_NEURAL_VIEWER", std::getenv("ODYSSEYVK_NEURAL_FORGE_CLI"), 1);   // any readable file stands in for the module
    fill();
    check(row("efx:nf:donde:").estadosOpc[2] == 0 && row("efx:nf:donde:").elegido != 2, "with the module it can be chosen");
    check(apply("efx:nf:donde:", 2, 0, true) && row("efx:nf:donde:").elegido == 2, "the viewer chosen for every game: " + error);
    check(neuralviewer::read("viewer").enabled && std::fabs(neuralviewer::read("viewer").modelResolution - 0.5f) < 1e-6f,
          "its own section, starting on half the picture");
    check(neuralown::read("730390").style == 2 && neuralown::read("730390").enabled && !neuralown::read("").enabled && neuralown::read("").preset == 3,
          "the in-game sections are as they were");
    check(has("efx:nf:nv_preset:viewer") && has("efx:nf:nv_resolution:viewer") && !has("efx:nf:nv_history:viewer") && !has("efx:nf:nv_interval:viewer") && has("efx:nf:nv_far:viewer") &&
              !has("efx:nf:nv_enabled:viewer") && !has("efx:nf:own_preset:") && !has("efx:nf:placement:"),
          "the viewer's own rows, and none of the in-game ones");
    check(apply("efx:nf:nv_resolution:viewer", 4, 0, true) && std::fabs(neuralviewer::read("viewer").modelResolution - 0.333f) < 1e-6f, "its resolution");
    check(apply("efx:nf:nv_preset:viewer", 4, 0, true) && neuralviewer::read("viewer").preset == 4 && neuralown::read("").preset == 3,
          "its strength, not the games' in-game one");
    check(neuralviewer::read("viewer").history >= 1, "(3.2) its history always on");
    const std::string reuse = "efx:nf:nv_reuse_edits:viewer";
    const std::string more = "plegar:efx-nf-more";
    const bool moreWasOpen = row(more).valor;
    if (moreWasOpen) check(apply(more, 0, 0, true), "fold the viewer's advanced rows");
    check(!has(reuse), "the reuse switch is hidden while More is folded");
    check(apply(more, 0, 0, true) && has(reuse) && std::find(ids.begin(), ids.end(), reuse) > std::find(ids.begin(), ids.end(), more) &&
              row(reuse).tipo == Hud::ItemPanel::Interruptor && !row(reuse).valor,
          "the reuse switch starts off under More");
    check(apply(reuse, 0, 0, true) && row(reuse).valor && neuralviewer::read("viewer").reuseEdits &&
              neuralviewer::read("viewer").preset == 4 && !neuralviewer::read("desktop").reuseEdits,
          "the viewer saves the choice without changing the look or the desktop");
    check(apply(reuse, 0, 0, true) && !row(reuse).valor && !neuralviewer::read("viewer").reuseEdits, "the viewer can turn reuse off again");
    {
      std::string originalConfig;
      check(neuralown::readFile(neuralown::configPath(), &originalConfig), "save the viewer fixture");
      const std::string state = std::getenv("XDG_RUNTIME_DIR");
      const std::string module = state + "/contrast-viewer.so";
      std::ofstream(module) << "fixture";
      setenv("SPATIALHUB_NEURAL_VIEWER", module.c_str(), 1);
      const auto manifest = [&](const char *version) {
        std::ofstream(state + "/plugin.conf") << "id = neural\nviewer = contrast-viewer.so\nversion = " << version << "\n";
        fill();
      };
      const std::string depthConfig = originalConfig + "\n[viewer]\nfoveated = 1\nfoveated_follow = depth\nfoveated_faces = 0\n";
      check(neuralown::writeWhole(depthConfig), "open an older Depth profile with an explicit face opt-out");
      manifest("0.5.21");
      const std::string details = "plegar:efx-fovea";
      const std::string contrast = "efx:nf:fov_contrast:sec:viewer";
      check(!has(contrast), "contrast has no duplicate on the neural page");
      const bool detailsWereOpen = row(details).valor;
      if (!detailsWereOpen) check(apply(details, 0, 0, true), "open the viewer's foveation details");
      check(!has("efx:nf:fov_faces:sec:viewer") && !has(contrast), "contrast has no duplicate in the foveation details");
      if (!detailsWereOpen) check(apply(details, 0, 0, true), "restore the viewer's detail fold");

      check(apply("efx:tab", 0, 0, true) && apply("efx:pagina", 0, 0, true) && !has(contrast), "the ReShade page does not carry contrast");
      check(apply("efx:pagina", 1, 0, true) && row("efx:pagina").opciones[1] == idioma::tr("Otros efectos") &&
                has("haz:puesto") && has(contrast) && std::find(ids.begin(), ids.end(), "haz:puesto") < std::find(ids.begin(), ids.end(), contrast) &&
                !row(contrast).nested && !row(contrast).valor && !row(contrast).apagado && !has(reuse),
            "Other effects has one visible contrast switch after ShaderBeam, off and usable with the legacy profile");
      manifest("0.5.20");
      check(row(contrast).apagado && row(contrast).nota == idioma::tr("Requiere SpatialHub Neural 0.5.21 o posterior.") && !apply(contrast, 0, 0, true),
            "an old module leaves the switch visible and disabled with the version requirement");
      manifest("0.5.21");
      check(apply(contrast, 0, 0, true) && row(contrast).valor && neuralviewer::read("viewer").contrast, "the viewer can opt in");

      const std::string middle = "\n[viewer]\nfoveated_follow = middle\nfoveated_near = 0\n";
      std::string optedIn;
      check(neuralown::readFile(neuralown::configPath(), &optedIn) && neuralown::writeWhole(optedIn + middle), "choose Middle while opted in");
      fill();
      check(row(contrast).valor && !row(contrast).apagado &&
                row(contrast).nota == idioma::tr("Activa «Detalle donde miras» en el modo de profundidad.") &&
                apply(contrast, 0, 0, true) && !row(contrast).valor && row(contrast).apagado && !apply(contrast, 0, 0, true),
            "Middle suspends contrast and allows switching it off, and blocks opting in again");

      const std::string neuralOff = "\n[viewer]\nenabled = 0\n";
      check(neuralown::writeWhole(depthConfig + neuralOff), "turn the viewer's neural model off");
      fill();
      check(row(contrast).apagado && row(contrast).nota == idioma::tr("Activa el renderizado neuronal en el visor.") &&
                !apply(contrast, 0, 0, true) && !neuralviewer::read("viewer").enabled && !neuralviewer::read("viewer").contrast,
            "the contrast action never starts the neural model");
      check(neuralown::writeWhole(optedIn + neuralOff), "restore an opted-in preference while the model is off");
      manifest("0.5.20");
      check(row(contrast).valor && !row(contrast).apagado && apply(contrast, 0, 0, true) && !row(contrast).valor && row(contrast).apagado &&
                !neuralviewer::read("viewer").enabled, "the effect can be turned off even without the model and a compatible plugin");

      check(apply("efx:pagina", 0, 0, true) && apply("efx:tab", 1, 0, true), "restore the original effect page");
      check(neuralown::writeWhole(originalConfig), "restore the viewer fixture");
      setenv("SPATIALHUB_NEURAL_VIEWER", std::getenv("ODYSSEYVK_NEURAL_FORGE_CLI"), 1);
      fill();
    }
    if (!moreWasOpen) check(apply(more, 0, 0, true), "restore the viewer's More fold");
    // «Ahora», from the module's own status file
    const std::string state = std::getenv("SPATIALHUB_NEURAL_STATE");
    ::mkdir(state.c_str(), 0700);
    const auto says = [&](const std::string &text) {
      std::ofstream(state + "/neural-viewer-status-4242", std::ios::trunc) << text;
      fill();
    };
    check(nowNote() == idioma::tr("El visor no está abierto: lo que cambies se guarda para cuando lo esté."), "no viewer open: " + nowNote());
    says("pid = 4242\ncapable = 1\ncontent = game\nenabled = 1\naside = \nnetwork = ready\nnetwork_size = 1920x1080\nnetwork_ms = 8.2\npass_ms = 8.9\nhistory = flow\n"
         "model_resolution = 0.5\nran = 40\n");
    check(nowNote().find(idioma::tr("Actúa en el visor")) == 0 && nowNote().find("1920×1080") != std::string::npos, "acting, with its size and time: " + nowNote());
    says("pid = 4242\ncapable = 1\ncontent = desktop\nenabled = 1\naside = \nnetwork = ready\n");
    check(nowNote() == idioma::tr("El visor muestra ahora el escritorio"), "the viewer is over something else: " + nowNote());
    // never two neural passes on one picture: the viewer's stands aside, and the row says for whom
    says("pid = 4242\ncapable = 1\ncontent = game\nenabled = 1\naside = ours:730390\nnetwork = ready\n");
    check(nowNote() == idioma::tr("En pausa: ya actúa el renderizado de SpatialHub dentro del juego"), "the hand-off to ours inside the game: " + nowNote());
    says("pid = 4242\ncapable = 1\ncontent = game\nenabled = 1\naside = neural-forge\nnetwork = ready\n");
    check(nowNote() == idioma::tr("En pausa: ya actúa Neural Forge dentro del juego"), "the hand-off to Neural Forge: " + nowNote());
    says("pid = 4242\ncapable = 0\nnetwork = unavailable\nreason = this card has no VK_NV_cuda_kernel_launch\n");
    check(nowNote() == idioma::tr("La tarjeta del visor no puede correr la red"), "a card that cannot: " + nowNote());
    check(apply("efx:nf:donde:", 0, 0, true) && !neuralviewer::read("viewer").enabled && row("efx:nf:donde:").elegido == 0, "a place inside the game takes the viewer's off");
    check(!has(reuse) && !apply("efx:nf:nv_reuse_edits:730390", 0, 0, true), "the game layer has no viewer cache control");
    check(row("efx:nf:donde:").estadosOpc[2] == 2 && !apply("efx:nf:donde:", 2, 0, true) &&
              error == idioma::trf("No se puede encender en el visor: {}", {idioma::tr("la tarjeta no puede")}),
          "and on a card that cannot it is in grey, with why: " + error);
    ::unlink((state + "/neural-viewer-status-4242").c_str());
    // a game's own: [viewer:<id>], over [viewer]
    check(apply("efx:abrir:730390", 0, 0, true) && apply("efx:nf:donde:730390", 2, 0, true) && neuralviewer::read("viewer:730390").own &&
              neuralviewer::read("viewer:730390").enabled && !neuralviewer::read("viewer").enabled && !neuralown::read("730390").enabled,
          "a game's own page: its own viewer section on, ours inside that game off: " + error);
    check(has("efx:nf:nv_style:viewer:730390") && has("integ:perfil_neural:@viewer:730390"), "its rows and its profiles' field");
    check(!apply("efx:nf:donde:730390", 1, 0, true) && neuralviewer::read("viewer:730390").enabled, "a place that cannot be chosen leaves the viewer's on");
    apply("efx:nf:donde:730390", 0, 0, true);
    check(!neuralviewer::read("viewer:730390").enabled && row("efx:nf:donde:730390").elegido == 0, "back inside the game, with Neural Forge");
    // the desktop's and the videos' pages: their own settings and profiles
    check(apply("efx:abrir:desktop", 0, 0, true) && has("efx:tab") && has("efx:nf:nv_enabled:desktop") && !row("efx:nf:nv_enabled:desktop").valor,
          "the desktop's own page, off");
    check(apply("efx:nf:nv_enabled:desktop", 0, 0, true) && neuralviewer::read("desktop").enabled && neuralviewer::read("desktop").history == 2 &&
              neuralviewer::read("desktop").preset == 1 && std::fabs(neuralviewer::read("desktop").modelResolution - 0.5f) < 1e-6f,
          "switched on, from the desktop's own start: " + error);
    check(!neuralviewer::read("video").enabled && !neuralviewer::read("viewer").enabled && neuralown::read("730390").style == 2, "and nothing else moved");
    check(apply("efx:nf:nv_resolution:desktop", 1, 0, true) && apply("efx:tab", 0, 0, true) &&
              has("efx:nf:nv_enabled:desktop") && row("efx:nf:nv_enabled:desktop").valor,
          "the desktop switch is also available on the shader tab");
    check(apply("efx:nf:nv_enabled:desktop", 0, 0, true) && !neuralviewer::read("desktop").enabled &&
              apply("efx:nf:nv_enabled:desktop", 0, 0, true) && neuralviewer::read("desktop").enabled &&
              std::fabs(neuralviewer::read("desktop").modelResolution - neuralown::kResolutions[1]) < 1e-6f,
          "turning the desktop pass off and on keeps the chosen resolution");
    check(apply("efx:tab", 1, 0, true), "return to desktop neural settings");
    setenv("SPATIALHUB_NEURAL_VIEWER_PASSES", "1", 1);
    fill();
    const int previousPasses = neuralviewer::read("desktop").passes;
    const float previousIntensity = neuralviewer::read("desktop").intensity;
    check(apply("efx:nf:nv_passes:desktop", 2, 0, true), "three viewer passes");
    for (int pass = 1; pass <= 3; ++pass) {
      const std::string page = "efx:nf:nv_pass_page" + std::to_string(pass) + ":desktop";
      check(has(page) && apply(page, 0, 0, true) && st.neuralPassEditor && has("efx:nf:nv_pass_page0:desktop") && has("efx:nf:nv_passes:desktop"),
            "the viewer opens each editor separately");
      if (pass == 1) {
        check(has("efx:nf:nv_intensity:desktop") && apply("efx:nf:nv_intensity:desktop", 0, 0.725f, true) &&
                  std::fabs(neuralviewer::read("desktop").intensity - 1.45f) < 1e-5f, "the first viewer pass saves its input strength");
      } else check(has("efx:nf:nv_pass" + std::to_string(pass) + "_follow:desktop"), "later passes offer their own settings");
      check(apply("efx:nf:nv_pass_page0:desktop", 0, 0, true) && !st.neuralPassEditor, "back to the complete viewer pass list");
    }
    check(apply("efx:nf:nv_intensity:desktop", 0, previousIntensity / 2.0f, true) &&
              apply("efx:nf:nv_passes:desktop", previousPasses - 1, 0, true), "restore the desktop's original pass settings");
    unsetenv("SPATIALHUB_NEURAL_VIEWER_PASSES");
    fill();
    check(apply("efx:nf:nv_style:desktop", 1, 0, true) && neuralviewer::read("desktop").style == 1, "the desktop's style");
    check(type("integ:perfil_neural:@desktop", "Suave de día") == idioma::trf("perfil «{}» guardado", {"Suave de día"}) &&
              neuralprofiles::list(neuralprofiles::kViewer, "desktop") == std::vector<std::string>({"Suave de día"}) &&
              neuralprofiles::list(neuralprofiles::kViewer, neuralprofiles::kEveryone).empty() && neuralprofiles::list(neuralprofiles::kViewer, "video").empty() &&
              !neuralprofiles::load(neuralprofiles::kOurs, neuralprofiles::kEveryone, "Suave de día", nullptr) &&
              !neuralprofiles::load(neuralprofiles::kForge, neuralprofiles::kEveryone, "Suave de día", nullptr),
          "a profile of the desktop's is the desktop's, not the games'");
    check(apply("efx:nf:nv_style:desktop", 2, 0, true) && apply("efx:nf:perfil|@desktop|desktop|Suave de día", 0, 0, true) && neuralviewer::read("desktop").style == 1 &&
              neuralviewer::read("desktop").enabled,
          "and it is put back: " + error);
    // (3.1.2) the desktop's page has its picker and field in sight and the rest under «Más», as the games' page
    {
      const auto at = [&](const std::string &id) { return (int)(std::find(ids.begin(), ids.end(), id) - ids.begin()); };
      check(has("efx:nf:perfil_elegir|@desktop") && row("efx:nf:perfil_elegir|@desktop").opciones == std::vector<std::string>({"Suave de día"}) &&
                row("efx:nf:perfil_elegir|@desktop").elegido == 0 && at("efx:nf:perfil_elegir|@desktop") < at("plegar:efx-nf-more") &&
                has("efx:nf:nv_model_tabs:desktop") && row("efx:nf:nv_model_tabs:desktop").tabs && at("efx:nf:nv_model_tabs:desktop") < at("plegar:efx-nf-more") &&
                has("efx:nf:nv_model:desktop") && at("plegar:efx-nf-more") < at("efx:nf:nv_model:desktop") &&
                (!has("efx:nf:nv_passes:desktop") || at("efx:nf:nv_passes:desktop") < at("plegar:efx-nf-more")) &&
                at("efx:nf:fov_on:sec:desktop") < at("plegar:efx-nf-more") && at("plegar:efx-nf-more") < at("efx:nf:nv_local_tone:desktop") &&
                at("plegar:efx-nf-more") < at("efx:nf:nv_resolution:desktop") && at("plegar:efx-nf-more") < at("efx:nf:perfil_ren|@desktop|desktop|Suave de día"),
            "the desktop shows the picker, model tabs, passes and area switch, with the model catalog, fine sliders, cost and renaming under «Más»");
      check(apply("efx:nf:nv_style:desktop", 2, 0, true) && row("efx:nf:perfil_elegir|@desktop").elegido == -1 &&
                apply("efx:nf:perfil_elegir|@desktop", 0, 0, true) && neuralviewer::read("desktop").style == 1 && row("efx:nf:perfil_elegir|@desktop").elegido == 0,
            "picked from the drop-down: " + error);
    }
    check(apply("efx:abrir:video", 0, 0, true) && has("efx:tab") && has("efx:nf:nv_enabled:video") && !has("efx:nf:perfil|@video|video|Suave de día") &&
              !row("efx:nf:nv_enabled:video").valor,
          "the videos' own page, off, without the desktop's profiles");
    check(apply("efx:nf:nv_enabled:video", 0, 0, true) && neuralviewer::read("video").enabled && neuralviewer::read("video").history == 1, "the videos' own, on: " + error);
    check(apply("efx:nf:nv_enabled:video", 0, 0, true) && !neuralviewer::read("video").enabled && neuralviewer::read("desktop").enabled, "and off again, alone");
    // (2.7.5) the look on the viewer's pages: local values, TONO Y COLOR folded, the plugin's shipped looks in the profiles
    {
      const std::string plugin = std::string(std::getenv("XDG_RUNTIME_DIR")) + "/nv plugin", module = plugin + "/layer.so";
      check(system(("mkdir -p '" + plugin + "/profiles'").c_str()) == 0, "the stand-in plugin's folder");
      std::ofstream(module, std::ios::binary) << "";
      std::ofstream(plugin + "/profiles/Fiel.conf", std::ios::binary)
          << "order = 10\npreset = remix\nstyle = natural\ngrade_contrast = 0.40\nmodel_resolution = 1\nhistory = 0\npasses = 3\n";
      setenv("SPATIALHUB_NEURAL_PLUGIN", module.c_str(), 1);
      check(apply("efx:abrir:desktop", 0, 0, true) && has("efx:nf:nv_local_tone:desktop") && has("efx:nf:nv_local_structure:desktop") &&
                !has("efx:nf:nv_grade_shadows:desktop") && row("plegar:efx-nv-grade").plegable && row("plegar:efx-nv-grade").nota == "0 / 5",
            "the desktop's local values and its folded TONO Y COLOR");
      check(apply("plegar:efx-nv-grade", 0, 0, true) && has("efx:nf:nv_grade_shadows:desktop") && has("efx:nf:nv_grade_warmth:desktop") &&
                has("efx:nf:nv_color_strength:desktop") && !has("efx:nf:own_grade_shadows:desktop"),
            "opened");
      check(apply("efx:nf:nv_grade_warmth:desktop", 0, 0.75f, true) && std::fabs(neuralviewer::read("desktop").gradeWarmth - 0.5f) < 1e-4f &&
                apply("efx:nf:nv_local_tone:desktop", 0, 0.25f, true) && std::fabs(neuralviewer::read("desktop").tone - 0.5f) < 1e-4f &&
                apply("efx:nf:nv_color_strength:desktop", 0, 0.5f, true) && std::fabs(neuralviewer::read("desktop").colorStrength - 0.5f) < 1e-4f &&
                row("plegar:efx-nv-grade").nota == "2 / 5" && row("efx:nf:nv_preset:desktop").elegido == -1,
            "the sliders write the desktop's section, and the strength is no preset any more: " + error);
      check(apply("efx:nf:nv_preset:desktop", 3, 0, true) && neuralviewer::presetOf(neuralviewer::read("desktop")) == 3 && row("efx:nf:nv_preset:desktop").elegido == 3,
            "a preset sets the four values");
      check(neuralown::read("").gradeWarmth == 0.0f && neuralviewer::read("video").gradeWarmth == 0.0f, "the games' and the videos' sections did not move");
      const std::string shipped = "efx:nf:perfil|@desktop|builtin|Fiel";
      check(has(shipped) && !row(shipped).borrable && row(shipped).nota == idioma::tr("Incluido con el complemento") &&
                row(shipped).ayuda == idioma::tr("Pone su aspecto; la resolución y el historial de esta página se quedan como están."),
            "the plugin's look on the desktop's page");
      check(apply("efx:nf:nv_resolution:desktop", 2, 0, true) && apply("efx:nf:nv_history:desktop", 2, 0, true), "a resolution and a history of the page's own");
      const float resolution = neuralviewer::read("desktop").modelResolution;
      check(apply(shipped, 0, 0, true) && neuralviewer::read("desktop").preset == 4 && std::fabs(neuralviewer::read("desktop").gradeContrast - 0.40f) < 1e-4f &&
                neuralviewer::read("desktop").gradeWarmth == 0.0f && neuralviewer::read("desktop").modelResolution == resolution &&
                neuralviewer::read("desktop").history == 2 && neuralviewer::read("desktop").enabled,
            "worn over the defaults, the page keeps its resolution and history: " + error);
      check(!apply("efx:nf:perfil|@desktop|builtin|Fiel", 3, 0, true), "and it is not deleted from here");
      check(apply("efx:abrir:video", 0, 0, true) && has("efx:nf:perfil|@video|builtin|Fiel"), "the videos' page lists it too");
      check(apply("efx:abrir:730390", 0, 0, true) && apply("efx:nf:donde:730390", 2, 0, true) && has("efx:nf:perfil|@viewer:730390|builtin|Fiel") &&
                !has("efx:nf:perfil|@viewer:730390|730390|Fiel"),
            "a game's page through the viewer, under the general ones");
      apply("efx:nf:donde:730390", 0, 0, true);
      unsetenv("SPATIALHUB_NEURAL_PLUGIN");
    }
    apply("efx:abrir:*", 0, 0, true);
    unsetenv("SPATIALHUB_NEURAL_VIEWER");
    fill();
  }
  // (2.7.5) THE NETWORK'S MODELS (neural_models.h): the «Modelo» choice, «MODELOS» (folded: nothing runs), import from Descargas, the curated list, the
  // two-click removal, the model per page and per profile, the compare model and the edit cache. The plugin's `neural-models` is a script of the test's own
  {
    const std::string run = std::getenv("XDG_RUNTIME_DIR"), home = std::getenv("HOME"), fake = run + "/fake-neural-models", log = run + "/models-log";
    std::ofstream(fake, std::ios::trunc) << R"SH(#!/bin/sh
echo "$*" >> "$XDG_RUNTIME_DIR/models-log"
case "$1" in
list) cat <<'EOT'
model = official
installed = 1
folder = /plugin/nr
bytes = 52000000
source = nvngx_dlssnr.dll 310.8.0.0
format = extraction
training = temporal
nvidia_weights = yes
removable = 0

model = alpha
installed = 1
folder = /models/alpha
bytes = 6400000
format = lora
source = imported from alpha.safetensors
author = Someone
licence = CC-BY-4.0
training = single-frame
nvidia_weights = yes
usable = 1
refusal =
removable = 1

model = broken
installed = 1
folder = /models/broken
bytes = 1000
format = extraction
usable = 0
refusal = the folder has no model.conf
removable = 1
EOT
;;
index) cat <<'EOT'
entry = free-lora
name = Free LoRA
author = Somebody
page = https://example.org/free
licence = MIT
kind = lora
nvidia_weights = no
download = auto
note = A small adapter
fetchable = 1

entry = full-tune
name = Full tune
author = Another
page = https://example.org/full
licence = the author's own words
kind = full
nvidia_weights = yes
download = manual
note = A full fine-tune
fetchable = 0

entry = re-detailer
name = neural-re-detailer
author = bambushu
page = https://civitai.com/models/2925631
licence = Civitai: use, derivatives and commercial use allowed, no credit required; the author: «The weights carry the vendor's original terms, so don't redistribute them»
kind = full
nvidia_weights = yes
download = notice
url = https://huggingface.co/bambushu/neural-re-detailer/resolve/634a922e/dlssnr-ft-real-v2.safetensors
bytes = 291576218
note = A full fine-tune published by its author
fetchable = 1
notice = 1
EOT
;;
import) case "$2" in *dll) echo "error = a .dll is not read"; exit 1 ;; esac; echo "imported = $(basename "$2" .safetensors)" ;;
remove) echo "removed = $2" ;;
download) echo "imported = $2" ;;
*) echo "error = unknown command"; exit 1 ;;
esac
)SH";
    ::chmod(fake.c_str(), 0755);
    check(system(("mkdir -p '" + home + "/Descargas/ext' && : > '" + home + "/Descargas/lora.safetensors' && : > '" + home + "/Descargas/old.dll' && : > '" + home +
                  "/Descargas/ext/manifest.json' && : > '" + home + "/Descargas/notes.txt'").c_str()) == 0,
          "a downloads folder with a LoRA, a .dll, an extraction folder and a stray file");
    setenv("SPATIALHUB_NEURAL_MODELS_BIN", fake.c_str(), 1);
    setenv("SPATIALHUB_NEURAL_PLUGIN", std::getenv("ODYSSEYVK_NEURAL_FORGE_CLI"), 1);
    setenv("SPATIALHUB_NEURAL_VIEWER", std::getenv("ODYSSEYVK_NEURAL_FORGE_CLI"), 1);
    ::unlink(log.c_str());
    const auto logged = [&] {
      std::ifstream f(log);
      std::stringstream t;
      t << f.rdbuf();
      return t.str();
    };
    // the loop of the panel: a job that ended and the list read, until it is quiet
    const auto settle = [&](bool listToo) {
      std::string notice, one;
      for (int i = 0; i < 300; i++) {
        if (prefs::neuralModelsTick(true, &one) && !one.empty()) notice = one;
        const neuralmodels::State &m = neuralmodels::state();
        if (m.job.pid <= 0 && m.listing.pid <= 0 && (!listToo || (m.loaded && m.indexLoaded && !m.dirty))) break;
        usleep(20000);
      }
      fill();
      return notice;
    };
    const auto paint = [&](const std::string &suffix, bool column, float scroll) {
      const char *png = std::getenv("NEURAL_SECTION_RENDER");
      if (!png) return;
      const bool was = st.vistaEfectos;
      st.vistaEfectos = st.vistaEnVivo = column;
      fill();
      const int width = 1920, height = 1080;
      st.corrida = scroll;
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
      path.insert(path.rfind('.'), suffix);
      check(glPngSave(path.c_str(), width, height, rgba.data()), "save CPU render " + suffix);
      st.corrida = 0.0f;
      st.vistaEfectos = st.vistaEnVivo = was;
      fill();
    };
    const auto optionIndex = [&](const std::string &id, const std::string &name) {
      const Hud::ItemPanel &r = row(id);
      const auto it = std::find(r.opciones.begin(), r.opciones.end(), name);
      check(it != r.opciones.end(), "option «" + name + "» in " + id);
      return (int)(it - r.opciones.begin());
    };

    // ---- the in-game page of SpatialHub's renderer. (3.2) Rodolfo: «que no sea confuso el menú de reconstruction»: no MODELOS list, no
    // NVIDIA notices, no tags beside the models; the list of models is read once on the neural tab, so the «Modelo» row greys what the
    // plugin refuses, and a chosen model that cannot be used says so in one line
    check(neuralown::writeWhole("[default]\nenabled = 1\n"), "ours on for every game");
    apply("efx:abrir:*", 0, 0, true);
    apply("efx:tab", 1, 0, true);
    fill();
    const auto info = [&](const std::string &title) {
      return std::any_of(st.items.begin(), st.items.end(), [&](const Hud::ItemPanel &r) { return r.tipo == Hud::ItemPanel::Info && r.rotulo == title; });
    };
    const auto note = [&](const std::string &text) {
      return std::any_of(st.items.begin(), st.items.end(), [&](const Hud::ItemPanel &r) { return r.tipo == Hud::ItemPanel::Nota && r.rotulo == text; });
    };
    check(!has("plegar:efx-models") && !info(idioma::tr("El modelo es de NVIDIA")) && !info(idioma::tr("Bajo tu responsabilidad")) &&
              !std::any_of(ids.begin(), ids.end(), [](const std::string &id) { return id.rfind("efx:nf:model_", 0) == 0; }),
          "no MODELOS list, no import, download or delete rows, no NVIDIA notices, «Más» open or not");
    check(has("efx:nf:own_model_tabs:") && row("efx:nf:own_model_tabs:").tabs &&
              row("efx:nf:own_model_tabs:").opciones == std::vector<std::string>{"Neural Re-Detailer",idioma::tr("Oficial (NVIDIA)")} &&
              row("efx:nf:own_model_tabs:").elegido == 0, "model tabs have a stable order before catalog discovery");
    if (!row("plegar:efx-nf-more").valor) apply("plegar:efx-nf-more",0,0,true);
    check(row("efx:nf:own_model:").rotulo == idioma::tr("Modelo por defecto") && row("efx:nf:own_model:").prominentChoice &&
              row("efx:nf:own_model:").elegido == optionIndex("efx:nf:own_model:", std::string(idioma::tr("Automático")) + " · Neural Re-Detailer"),
          "the factory selector shows the current automatic fallback before loading the model catalog");
    settle(false);
    const std::string once = logged();
    check(once.find("list\n") == 0 && neuralmodels::state().loaded, "on the neural tab the list was read (and the curated index, for the models' names): " + once);
    for (int i = 0; i < 5; i++) prefs::neuralModelsTick(true, nullptr);
    usleep(50000);
    check(logged() == once && neuralmodels::state().listing.pid <= 0, "and not again: " + logged());
    {
      const int alpha = optionIndex("efx:nf:own_model:", "alpha"), broken = optionIndex("efx:nf:own_model:", "broken");
      for (const std::string &tag : row("efx:nf:own_model:").ayudas) check(tag.empty(), "no notes beside the models");
      check(row("efx:nf:own_model:").estadosOpc[(size_t)broken] == 2 && row("efx:nf:own_model:").estadosOpc[(size_t)alpha] == 0,
            "«Modelo»: the model the plugin refuses in grey");
      check(apply("efx:nf:own_model:", alpha, 0, true) && neuralown::read("").model == "alpha" && row("efx:nf:own_model:").elegido == alpha &&
                !note(idioma::tr("Modelo no instalado · elige otro")),
            "the model written to the default section, and no line: " + error);
      check(!apply("efx:nf:own_model:", broken, 0, true) && neuralown::read("").model == "alpha" && error.find("no model.conf") != std::string::npos, "one the plugin refuses is not chosen: " + error);
      check(apply("efx:abrir:730390", 0, 0, true) && apply("efx:nf:own_model:730390", alpha, 0, true) && neuralown::read("730390").model == "alpha" && neuralown::read("730390").own,
            "a game's page");
      check(has("efx:nf:own_model_tabs:730390") && row("efx:nf:own_model_tabs:730390").estadosOpc[0]==2 &&
                !apply("efx:nf:own_model_tabs:730390",0,0,true) && neuralown::read("730390").model=="alpha",
            "a missing left tab cannot replace the custom model");
      check(apply("efx:nf:own_model_tabs:730390", 1, 0, true) && row("efx:nf:own_model_tabs:730390").elegido==1 &&
            neuralown::read("730390").model == "official" && neuralown::read("").model == "alpha", "the game's own, the default untouched");
      apply("efx:abrir:*", 0, 0, true);
      // Compare is available without entering diagnostics.
      if (row("plegar:efx-nf-more").valor) apply("plegar:efx-nf-more",0,0,true);
      check(has("efx:nf:own_compare_with:") && has("efx:nf:own_compare_swap:") && !has("plegar:efx-nf-diag"),
            "compare and swap remain accessible while advanced options are folded");
      check(has("efx:nf:line:") && row("efx:nf:line:").startsGroup, "the comparison switch starts outside the color fold");
      paint("-models-compare-column", true, 280.0f);
      if (!row("plegar:efx-nf-more").valor) apply("plegar:efx-nf-more", 0, 0, true);
      if (!row("plegar:efx-nf-diag").valor) apply("plegar:efx-nf-diag", 0, 0, true);
      check(has("efx:nf:own_compare_with:") && has("efx:nf:own_compare_swap:") && row("efx:nf:own_compare_with:").opciones[0] == idioma::tr("Original") &&
                row("efx:nf:own_compare_with:").elegido == 0 && !row("efx:nf:own_compare_swap:").valor && row("efx:nf:own_compare_with:").nested,
            "COMPARAR in «Diagnóstico»: «Original» by default, the sides as they were");
      const int official = optionIndex("efx:nf:own_compare_with:", idioma::tr("Oficial (DLSS)"));
      check(official > 0 && apply("efx:nf:own_compare_with:", official, 0, true) && neuralown::read("").compareModel == "official", "a model on the line's other side");
      check(apply("efx:nf:own_compare_swap:", 0, 0, true) && neuralown::read("").compareSwap && apply("efx:nf:own_compare_swap:", 0, 0, true) && !neuralown::read("").compareSwap,
            "the sides swapped, and back");
      check(apply("efx:nf:own_compare_with:", 0, 0, true) && neuralown::read("").compareModel.empty(), "and «Original» again");
      // a profile carries the model; the interval is always every frame
      neuralown::Settings d = neuralown::read("");
      d.modelInterval = 3, d.compareModel = "alpha";
      check(neuralown::write("", d) && neuralown::read("").modelInterval == 1, "(3.2) the interval is written as every frame, whatever was set");
      const neuralown::Lines look = neuralown::look(neuralown::read(""));
      const auto said = [&](const char *k) {
        for (const auto &kv : look)
          if (kv.first == k) return kv.second;
        return std::string("(none)");
      };
      check(said("model") == "alpha" && said("model_interval") == "1" && said("history") == "1" && said("compare_model") == "alpha",
            "the look carries the model, every frame, the history and the compare model");
      neuralown::Settings plain = neuralown::read("");
      plain.model = "alpha", plain.compareModel = "stay";
      neuralown::wear(plain, {{"preset", "light"}});
      check(plain.model == neuralviewer::Settings{}.model && plain.modelInterval == 1 && plain.compareModel == "stay", "a profile that says nothing of them: the default model, every frame, the page's compare model");
      d = neuralown::read("");
      d.compareModel.clear();
      neuralown::write("", d);
    }
    // (3.2) importing from Descargas and deleting a model: in Complementos, the neural plugin's card's details, the one place for them
    {
      const std::string data = std::getenv("XDG_DATA_HOME"), folder = data + "/spatialhub/plugins/neural";
      check(system(("mkdir -p '" + folder + "'").c_str()) == 0, "the neural plugin's folder");
      std::ofstream(folder + "/plugin.conf") << "id = neural\nname = SpatialHub Neural\nversion = 0.5.11\nabi = 1\nlayer = layer.so\nviewer = viewer.so\nrequires = layer\n";
      std::ofstream(folder + "/layer.so") << "";
      std::ofstream(folder + "/viewer.so") << "";
      st.pestana = 0;
      fill();
      check(has("plugin:card:neural") && !has("efx:nf:model_import:" + home + "/Descargas/lora.safetensors"), "Complementos: the neural card, its details closed");
      if (row("plugin:card:neural").valorTexto.find(idioma::tr("Necesita una tarjeta NVIDIA RTX 40 o más nueva")) == std::string::npos) {
        check(apply("plugin:card:neural", (int)row("plugin:card:neural").opciones.size() - 1, 0, true), "its details open");
        settle(false);
        const std::string lora = home + "/Descargas/lora.safetensors", ext = home + "/Descargas/ext";
        check(has("efx:nf:model_import:" + lora) && has("efx:nf:model_import:" + ext) && !has("efx:nf:model_import:" + home + "/Descargas/old.dll") &&
                  has("efx:nf:model_remove:alpha") && !has("efx:nf:model_remove:official") && row("efx:nf:model_remove:alpha").valorTexto == idioma::tr("Borrar"),
              "its models with «Borrar», and «Importar» for what Descargas holds");
        check(apply("efx:nf:model_import:" + lora, 0, 0, true) && error == idioma::tr("Importando…"), "importing: " + error);
        const std::string notice = settle(false);
        check(notice == idioma::trf("modelo «{}» importado", {"lora"}) && logged().find("import " + lora + "\n") != std::string::npos, "imported: " + notice);
        check(apply("efx:nf:model_remove:alpha", 0, 0, true) && row("efx:nf:model_remove:alpha").valorTexto == idioma::tr("¿Seguro? Pica otra vez") &&
                  logged().find("remove alpha") == std::string::npos,
              "the first click only asks");
        check(apply("efx:nf:model_remove:alpha", 0, 0, true) && settle(false) == idioma::trf("modelo «{}» borrado", {"alpha"}) && logged().find("remove alpha\n") != std::string::npos,
              "the second deletes it");
        apply("plugin:card:neural", (int)row("plugin:card:neural").opciones.size() - 1, 0, true);
      } else {
        std::puts("(this machine has no RTX 40 or newer: the neural card's models are not checked)");
      }
      st.pestana = 5;
      apply("efx:abrir:*", 0, 0, true);
      apply("efx:tab", 1, 0, true);
      check(system(("rm -rf '" + folder + "'").c_str()) == 0, "that folder out");
      neuralmodels::opened();
      settle(false);
    }
    // the plugin's status: the reason a model cannot run, in one line in sight and in «Ahora»
    {
      const std::string state = std::getenv("SPATIALHUB_NEURAL_STATE");
      ::mkdir(state.c_str(), 0700);
      prefs::juegoDelPanel("730390");
      std::ofstream(state + "/neural-status-4242", std::ios::trunc)
          << "pid = 4242\napp = 730390\nclosing = 0\nenabled = 1\nholding = 1\nnetwork = ready\nnetwork_size = 1920x1080\nnetwork_ms = 5.0\nhold_ms = 6.0\n"
             "passes = 1\npass_ms = 5.0,0,0\nmodel_resolution = 1\nmodel = alpha\nmodel_reason = the folder has no model.conf\nmodel_interval = 2\ncached = 120\ncache_ms = 0.9\ncache_dropped = 0.07\n";
      fill();
      const auto it = std::find_if(st.items.begin(), st.items.end(), [](const Hud::ItemPanel &r) { return r.tipo == Hud::ItemPanel::Info && r.rotulo == idioma::tr("Ahora"); });
      check(it != st.items.end() && it->nota == idioma::trf("El modelo «{}» no puede correr", {"alpha"}) && it->ayuda.find("no model.conf") != std::string::npos && it->nested,
            "«Ahora», in «Diagnóstico», says why the chosen model does not run");
      const size_t at = size_t(std::find(ids.begin(), ids.end(), "efx:nf:own_model:") - ids.begin());
      check(at + 1 < st.items.size() && st.items[at + 1].tipo == Hud::ItemPanel::Nota && st.items[at + 1].rotulo == idioma::tr("Este modelo no se puede usar · elige otro"),
            "and one line under «Modelo»");
      std::ofstream(state + "/neural-status-4242", std::ios::trunc) << "pid = 4242\nclosing = 1\n";
      ::unlink((state + "/neural-status-4242").c_str());
      prefs::juegoDelPanel("");
    }

    // ---- the viewer's pages: their own sections
    {
      check(apply("efx:abrir:desktop", 0, 0, true) && has("efx:nf:nv_model:desktop") && !has("plegar:efx-models") && !has("efx:nf:nv_interval:desktop") &&
                !has("efx:nf:nv_history:desktop"),
            "the desktop's page has «Modelo», and no MODELOS, interval or history");
      const int alpha = optionIndex("efx:nf:nv_model:desktop", "alpha");
      check(apply("efx:nf:nv_model:desktop", alpha, 0, true) && neuralviewer::read("desktop").model == "alpha" && neuralviewer::read("video").model == neuralown::kDefaultModel &&
                neuralviewer::read("viewer").model == neuralown::kDefaultModel && neuralown::read("").model == "alpha",
            "the desktop's section got it, no other did: " + error);
      check(neuralown::read("730390").model == "official", "(and the game's own in-game section is as it was)");
      check(!apply("efx:nf:nv_model:desktop", optionIndex("efx:nf:nv_model:desktop", "broken"), 0, true) && neuralviewer::read("desktop").model == "alpha", "a refused model is not chosen here either");
      std::string text;
      neuralown::readFile(neuralown::configPath(), &text);
      check(text.find("[desktop]") != std::string::npos && neuralviewer::look(neuralviewer::read("desktop")).size() > 14 && !neuralviewer::read("desktop").reuseEdits &&
                neuralviewer::read("desktop").history >= 1,
            "the section is written: every frame, and a history");
      paint("-models-desktop", false, 0.0f);
      paint("-models-desktop-column", true, 0.0f);
    }
    // The switch next to the pass count must pause this game without losing its selected renderer or pass profile.
    {
      const std::string saved = nfctl::fileText(neuralown::configPath());
      const std::string app = "730390", viewerSection = "viewer:" + app;
      const bool wasColumn = st.vistaEfectos;
      const std::string previousViewerModule = std::getenv("SPATIALHUB_NEURAL_VIEWER");
      const std::string moduleDir = std::string(std::getenv("XDG_RUNTIME_DIR")) + "/multi-pass-viewer";
      ::mkdir(moduleDir.c_str(), 0700);
      std::ofstream(moduleDir + "/viewer.so") << "UI fixture";
      std::ofstream(moduleDir + "/plugin.conf") << "id = neural\nversion = 0.5.25\nviewer = viewer.so\n";
      setenv("SPATIALHUB_NEURAL_VIEWER", (moduleDir + "/viewer.so").c_str(), 1);
      check(neuralviewer::modulePasses(), "the isolated viewer module advertises multiple passes");
      auto integrations = integ::cargar();
      auto gameIntegrations = integrations;
      integ::fijar(gameIntegrations, app, "odysseyvk", "1");
      check(integ::guardar(gameIntegrations), "allow the game's own layer to resume");
      prefs::juegoDelPanel(app);
      st.vistaEfectos = st.vistaEnVivo = true;
      for (bool viewerRoute : {false, true}) {
        const std::string settings = "model = alpha\npasses = 3\npass2_intensity = 1.34\npass3_intensity = 0.72\npass_feedback = 0.38\n";
        const std::string base = "[default]\nenabled = 0\nmodel = official\n[viewer]\nenabled = 0\npasses = 1\n"
                                 "[95001]\nenabled = 1\nmodel = official\npasses = 2\n[viewer:95001]\nenabled = 0\npasses = 2\n";
        const std::string fixture = base + "[" + app + "]\nenabled = " + (viewerRoute ? "0" : "1") + "\n" + settings +
                                    "[" + viewerSection + "]\nenabled = " + (viewerRoute ? "1" : "0") + "\n" + settings;
        check(neuralown::writeWhole(fixture), "set up distinct game and viewer pass profiles");
        check(apply("efx:abrir:" + app, 0, 0, true) && apply("efx:tab", 1, 0, true), "open the selected game's live neural column");
        const std::string toggle = std::string("efx:nf:game_render_") + (viewerRoute ? "viewer:" : "ours:") + app;
        const std::string count = viewerRoute ? "efx:nf:nv_passes:" + viewerSection : "efx:nf:own_passes:" + app;
        const auto ours = neuralown::look(neuralown::read(app));
        const auto visor = neuralviewer::look(neuralviewer::read(viewerSection));
        const auto checkRoute = [&](bool enabled) {
          const auto it = std::find(ids.begin(), ids.end(), toggle);
          check(it != ids.end() && it + 1 != ids.end() && it[1] == count && row(toggle).tipo == Hud::ItemPanel::Interruptor &&
                row(toggle).valor == enabled && row(count).elegido == 2 && row(toggle).rotulo == idioma::tr("Renderizado neuronal"),
                "the visible game switch immediately precedes the three passes on the chosen route: " + toggle);
          check(row("efx:nf:donde:" + app).elegido == (viewerRoute ? 2 : 1), "the place stays selected while the effect is paused");
          const auto own = neuralown::read(app);
          const auto view = neuralviewer::read(viewerSection);
          check(own.enabled == (!viewerRoute && enabled) && view.enabled == (viewerRoute && enabled) &&
                own.pausedRoute == (enabled ? "" : viewerRoute ? "viewer" : "game") && own.model == "alpha" && view.model == "alpha" &&
                own.passes == 3 && view.passes == 3 && neuralown::look(own) == ours && neuralviewer::look(view) == visor,
                "the setting, both models and all pass parameters survive the switch");
          const auto after = nfctl::fileText(neuralown::configPath());
          for (const std::string &section : {std::string("default"), std::string("viewer"), std::string("95001"), std::string("viewer:95001")})
            check(neuralviewer::linesOf(after, section) == neuralviewer::linesOf(fixture, section), "the switch leaves profile " + section + " intact");
        };
        checkRoute(true);
        const std::string passPage = viewerRoute ? "efx:nf:nv_pass_page" : "efx:nf:own_pass_page";
        const std::string passTail = ":" + (viewerRoute ? viewerSection : app);
        check(apply(passPage + "2" + passTail, 0, 0, true) && st.neuralPassEditor &&
              itemIndex(toggle, false) >= 0 && itemIndex(toggle, true) < 0 && has(passPage + "0" + passTail),
              "while editing pass two the render switch remains in the primary column");
        check(apply(toggle, 0, 0, true), "pause neural rendering from the game's pass column");
        checkRoute(false);
        paint(viewerRoute ? "-switch-viewer-off" : "-switch-game-off", true, 310.0f);
        check(apply(toggle, 0, 0, true), "the button stays actionable and resumes the same route");
        checkRoute(true);
        paint(viewerRoute ? "-switch-viewer-on" : "-switch-game-on", true, 310.0f);
        check(apply(passPage + "0" + passTail, 0, 0, true), "return from this game's pass editor");
      }
      setenv("SPATIALHUB_NEURAL_VIEWER", previousViewerModule.c_str(), 1);
      check(!neuralviewer::modulePasses(), "the legacy viewer does not advertise extra passes");
      fill();
      const std::string legacySwitch = "efx:nf:game_render_viewer:" + app;
      check(has(legacySwitch) && row(legacySwitch).valor && !has("efx:nf:nv_passes:" + viewerSection),
            "the legacy viewer has an actionable game switch without a pass count");
      check(apply(legacySwitch, 0, 0, true) && has(legacySwitch) && !row(legacySwitch).valor &&
            apply(legacySwitch, 0, 0, true) && row(legacySwitch).valor && neuralviewer::read(viewerSection).enabled,
            "the single-pass viewer can be paused and resumed on its original game profile");
      check(integ::guardar(integrations), "restore the fixture's integrations");
      check(neuralown::writeWhole(saved), "restore previous fixture profiles");
      st.vistaEfectos = st.vistaEnVivo = wasColumn;
      prefs::juegoDelPanel("");
    }
    apply("efx:abrir:*", 0, 0, true);
    unsetenv("SPATIALHUB_NEURAL_MODELS_BIN"), unsetenv("SPATIALHUB_NEURAL_PLUGIN"), unsetenv("SPATIALHUB_NEURAL_VIEWER");
    fill();
  }
  // (3.0.6) options that break each other (option_conflicts.h): «En el juego · SpatialHub» needs our layer in the game. In a game
  // without it: in grey with the reason in a line under the row, and refused with that reason; with the layer on, free again
  {
    setenv("SPATIALHUB_NEURAL_PLUGIN", std::getenv("ODYSSEYVK_NEURAL_FORGE_CLI"), 1);
    apply("efx:abrir:*", 0, 0, true);
    apply("efx:nf:donde:", 0, 0, true);   // everybody's: Neural Forge
    integ::Estado e = integ::cargar();
    integ::fijar(e, "4100", "odysseyvk", "0");
    check(integ::guardar(e), "a game without our layer");
    check(apply("efx:abrir:4100", 0, 0, true) && has("efx:nf:donde:4100"), "its page");
    const std::string why = idioma::tr("SpatialHub en el juego necesita su capa: enciende ODYSSEYVK=1 en las Integraciones de este juego");
    const size_t at = size_t(std::find(ids.begin(), ids.end(), "efx:nf:donde:4100") - ids.begin());
    check(row("efx:nf:donde:4100").estadosOpc.size() == 3 && row("efx:nf:donde:4100").estadosOpc[1] == 2 && at + 1 < st.items.size() &&
              st.items[at + 1].tipo == Hud::ItemPanel::Nota && st.items[at + 1].rotulo == why,
          "SpatialHub's renderer in grey, with why under it");
    check(!apply("efx:nf:donde:4100", 1, 0, true) && error == why && !neuralown::read("4100").enabled, "and refused with the reason: " + error);
    integ::fijar(e, "4100", "odysseyvk", "1");
    integ::guardar(e);
    fill();
    check(row("efx:nf:donde:4100").estadosOpc[1] == 0 && apply("efx:nf:donde:4100", 1, 0, true) && neuralown::read("4100").enabled, "with the layer on it can be chosen");
    apply("efx:nf:donde:4100", 0, 0, true);
    apply("efx:abrir:*", 0, 0, true);
    unsetenv("SPATIALHUB_NEURAL_PLUGIN");
    fill();
  }
  // (3.2) Efectos' own profile library: the ones this panel wrote in sight, any other (downloaded, copied in) under one fold of its own
  {
    efectos::Ajustes a;
    check(efectos::guardarPerfil("", "Mio", a), "a profile of the user's, written by the panel");
    const std::string dir = std::string(std::getenv("XDG_CONFIG_HOME")) + "/spatialhub/effects/perfiles/juegos";
    std::ofstream(dir + "/Pack de un foro.conf") << "# from a forum\npuestos = si\n";
    check(efectos::perfilDelPanel("", "Mio") && !efectos::perfilDelPanel("", "Pack de un foro") && !efectos::perfilDelPanel("", "Nada"),
          "whose each one is, by its first line");
    apply("efx:abrir:*", 0, 0, true);
    apply("efx:tab", 0, 0, true);
    if (!has("efx:perfil:Mio")) apply("plegar:efx-perfiles", 0, 0, true);
    const std::string fold = "plegar:efx-perfiles-bajados:comun";
    check(has("efx:perfil:Mio") && !has("efx:perfil:Pack de un foro") && has(fold) && row(fold).plegable && !row(fold).valor && row(fold).nested &&
              row(fold).rotulo == idioma::trf("Perfiles descargados ({})", {"1"}),
          "the user's in sight, the downloaded one folded apart");
    check(apply(fold, 0, 0, true) && has("efx:perfil:Pack de un foro") && row("efx:perfil:Pack de un foro").nested &&
              row("efx:perfil:Pack de un foro").nota == idioma::tr("Descargado"),
          "opened, it is there to load");
    apply(fold, 0, 0, true);
    check(efectos::borrarPerfil("", "Mio") && efectos::borrarPerfil("", "Pack de un foro"), "both out");
  }
  std::puts("PASS neural rendering section");
  return 0;
}
