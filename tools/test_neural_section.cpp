// CPU-only panel test of Efectos → «Renderizado neuronal», the tab of its own it has since 2.7.0. Link with the spatialhub-panel objects in place of
// panel_main.cpp and run through tools/test_neural_section.sh, which gives it a temporary home, a stand-in
// neural-forge-cli and Neural Forge's two settings files. NEURAL_SECTION_RENDER=/path.png also writes the column.
#include "glutil.h"
#include "idioma.h"
#include "neural_forge_ctl.h"
#include "neural_plugin_ctl.h"
#include "neural_profiles.h"
#include "preferencias.h"
#include "vkui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include <sys/stat.h>
#include <unistd.h>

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
  check(!has("efx:donde:") && !has("efx:pagina") && !has("efx:puestos") && has("efx:nf:donde:") && has("efx:nf:placement:"),
        "and it has nothing of the shader effects");
  check(header().nota == std::string("Neural Forge · ") + idioma::tr("Antes de DLSS"), "its header says who renders and where: " + header().nota);
  check(apply("efx:tab_step", 1, 0, true) && row("efx:tab").elegido == 0 && apply("efx:tab_step", -1, 0, true) && row("efx:tab").elegido == 1,
        "the controller's LB and RB go round the two");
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
                         "efx:nf:model_interval:", "efx:nf:auto_mask:", "efx:nf:mask_sky:", "efx:nf:mask_dark:", "efx:nf:mask_motion:",
                         "efx:nf:hud_detect:", "efx:nf:ghost_guard:", "efx:nf:hold_frame:", "efx:nf:sharpen_cas:", "efx:nf:clarity_strength:"})
    check(has(id), std::string("row: ") + id);
  // (2.7.0) Rodolfo: «no veo ninguna opción que no sea Neural Forge, no veo nuestro modelo». SpatialHub's own renderer is always
  // among the places: in grey while its plugin is not installed, with how to install it under the row
  check(row("efx:nf:donde:").opciones.size() == 3 && row("efx:nf:donde:").opciones[1] == idioma::tr("En el juego · SpatialHub") &&
            row("efx:nf:donde:").estadosOpc == std::vector<int>({0, 2, 2}) && row("efx:nf:donde:").elegido == 0,
        "three places to run: SpatialHub's in grey without its plugin, and the viewer's in grey");
  check(has("efx:nf:copy_install:") && row("efx:nf:copy_install:").tipo == Hud::ItemPanel::Linea &&
            row("efx:nf:copy_install:").valorTexto.find("tools/install-user.sh") != std::string::npos &&
            row("efx:nf:copy_install:").valorTexto.find("sudo") == std::string::npos,
        "and how to install it: its own script, for one user");
  check(!apply("efx:nf:donde:", 1, 0, true) && error == idioma::tr("Falta el complemento de SpatialHub: instálalo con la orden de abajo") && asked().empty() &&
            !neuralown::read("").enabled,
        "choosing it without the plugin says what is missing and changes nothing: " + error);
  check(!apply("efx:nf:donde:", 2, 0, true) && asked().empty(), "and the viewer's does nothing");
  check(row("efx:nf:donde:").ayudas[2].find("13–16 ms") != std::string::npos && row("efx:nf:donde:").ayudas[2].find(idioma::tr("Fotograma terminado")) != std::string::npos,
        "the viewer's help says what it needs, what was measured, and where Neural Forge's finished frame is");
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
    const std::string button = "efx:nf:perfil||default|Suave";
    check(has(button) && row(button).tipo == Hud::ItemPanel::Boton && row(button).borrable, "a button to load it, with its cross");
    apply("efx:nf:strength:", 3, 0, true);   // Overdrive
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
    check(has("integ:perfil_neural:730390") && has("efx:nf:perfil|730390|default|Suave") && !row("efx:nf:perfil|730390|default|Suave").borrable,
          "a game's page offers the general ones, without a cross");
    check(!apply("efx:nf:perfil|730390|default|Suave", 3, 0, true) && list(kForge, kEveryone).size() == 1, "and does not delete them");
    check(type("integ:perfil_neural:730390", "Raji de noche").find("Raji de noche") != std::string::npos && list(kForge, "730390") == std::vector<std::string>({"Raji de noche"}),
          "a game's own profile");
    check(apply("efx:nf:perfil|730390|730390|Raji de noche", 3, 0, true) && list(kForge, "730390").size() == 1, "the cross once only asks");
    check(apply("efx:nf:perfil|730390|730390|Raji de noche", 3, 0, true) && list(kForge, "730390").empty(), "the cross twice deletes it");
    // the panel over a running game is this same tab as a column: the section and its profiles are there for that game
    prefs::juegoDelPanel("730390");
    st.vistaEfectos = true;
    fill();
    check(has("efx:nf:donde:730390") && !has("efx:nf:compare_mode:730390") && has("efx:nf:line:730390") && has("integ:perfil_neural:730390") &&
              has("efx:nf:perfil|730390|default|Suave"),
          "over a game: the same rows and its profiles, and the preview's line as its only compare");
    // (2.7.0) in the column a row of many options did not fit beside its label: a drop-down that says what is chosen
    check(ids[0] == "efx:tab" && row("efx:nf:placement:730390").tipo == Hud::ItemPanel::Desplegable && row("efx:nf:donde:730390").tipo == Hud::ItemPanel::Desplegable &&
              row("efx:nf:placement:730390").valorTexto.rfind(std::string(idioma::tr("Dónde actúa")) + ": ", 0) == 0 &&
              row("efx:nf:donde:730390").ayudas == std::vector<std::string>({"", idioma::tr("sin instalar"), idioma::tr("aún no")}),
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
              row("efx:nf:donde:").opciones[1] == idioma::tr("En el juego · SpatialHub") && row("efx:nf:donde:").ayudas.size() == 3 && !has("efx:nf:copy_install:"),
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
    check(row("efx:nf:own_placement:").opciones.size() == 4 && row("efx:nf:own_placement:").elegido == 0 &&
              row("efx:nf:own_placement:").opciones[0] == idioma::tr("Auto") && neuralown::read("").placement == 3,
          "four places, Auto first and the one a section that never was written has");
    check(row("efx:nf:own_placement:").ayudas.size() == 4 && row("efx:nf:own_placement:").ayudas[0].find("Ray Reconstruction") != std::string::npos,
          "and Auto says it goes after DLSS by itself where before is not possible");
    check(apply("efx:nf:own_placement:", 1, 0, true) && neuralown::read("").placement == 0 && row("efx:nf:own_placement:").elegido == 1, "before DLSS");
    check(apply("efx:nf:own_placement:", 2, 0, true) && neuralown::read("").placement == 1 && row("efx:nf:own_placement:").elegido == 2, "after DLSS");
    check(apply("efx:nf:own_placement:", 3, 0, true) && neuralown::read("").placement == 2 && row("efx:nf:own_placement:").elegido == 3, "before and after");
    check(header().nota == std::string("SpatialHub · ") + idioma::tr("Antes y después de DLSS"), "the header says so: " + header().nota);
    // (2.7.0) said as it is: until its network is there, a test pass
    check(std::any_of(st.items.begin(), st.items.end(), [](const Hud::ItemPanel &r) { return r.tipo == Hud::ItemPanel::Info && r.rotulo == idioma::tr("Vista previa: pase de prueba, todavía sin red"); }),
          "ours says it is a preview: a test pass, no network yet");
    check(row("efx:nf:own_preset:").opciones.size() == 5 && row("efx:nf:own_preset:").elegido == 2 && row("efx:nf:own_style:").opciones.size() == 3,
          "Neural Forge's five strengths, Reference by default, and its three styles");
    check(apply("efx:nf:own_preset:", 3, 0, true) && neuralown::read("").preset == 3 && std::fabs(neuralown::read("").intensity - 1.30f) < 0.011f,
          "Overdrive brings its intensity");
    check(!apply("efx:nf:own_intensity:", 0, 0.2f, false) && std::fabs(neuralown::read("").intensity - 1.30f) < 0.011f, "a slider waits for the release");
    check(apply("efx:nf:own_intensity:", 0, 0.2f, true) && std::fabs(neuralown::read("").intensity - 0.4f) < 0.011f && neuralown::read("").preset == 3,
          "the intensity alone, over the preset's");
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
    }
    check(apply("efx:nf:donde:", 0, 0, true) && !neuralown::read("").enabled && has("efx:nf:placement:") && !has("efx:nf:own_placement:"),
          "back to Neural Forge: its rows return");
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
    apply("efx:nf:donde:", 0, 0, true);
    unsetenv("SPATIALHUB_NEURAL_PLUGIN");
    st.vistaEfectos = st.vistaEnVivo = false;
    prefs::juegoDelPanel("");
  }
  std::puts("PASS neural rendering section");
  return 0;
}
