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
                         "efx:nf:hud_detect:", "efx:nf:ghost_guard:", "efx:nf:hold_frame:", "efx:nf:sharpen_cas:", "efx:nf:clarity_strength:",
                         "efx:nf:compare_mode:"})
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
  check(!has("efx:nf:compare_split:") && !has("efx:nf:compare_swap:"), "no divider while nothing is compared");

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
  check(apply("efx:nf:compare_mode:", 2, 0, true) && has("efx:nf:compare_split:") && has("efx:nf:compare_swap:"), "a wipe brings its divider");
  check(!apply("efx:nf:compare_split:", 0, 0.25f, false), "the divider waits for the release");
  check(apply("efx:nf:compare_split:", 0, 0.25f, true) && std::fabs(row("efx:nf:compare_split:").frac - 0.25f) < 1e-4f, "divider at a quarter");
  check(apply("efx:nf:compare_swap:", 0, 0, true) && row("efx:nf:compare_swap:").valor, "sides swapped");
  check(apply("efx:nf:strength:", 0, 0, true) && row("efx:nf:strength:").elegido == 0 &&
            std::fabs(row("efx:nf:intensity:").frac - 0.225f) < 1e-4f, "Light sets the four numbers");
  check(apply("efx:nf:scale:", 3, 0, true) && row("efx:nf:scale:").elegido == 3, "model resolution: performance");
  check(apply("efx:nf:enabled:", 0, 0, true) && !row("efx:nf:enabled:").valor &&
            header().nota == std::string("Neural Forge · ") + idioma::tr("apagado"), "the model off, and the header says so: " + header().nota);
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
    check(has("efx:nf:donde:730390") && has("efx:nf:compare_mode:730390") && has("integ:perfil_neural:730390") && has("efx:nf:perfil|730390|default|Suave"),
          "over a game: the same rows, its compare and its profiles");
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
              has("efx:nf:own_style:") && has("efx:nf:own_compare:") &&
              !has("efx:nf:own_split:") && !has("efx:nf:placement:") && !has("efx:nf:enabled:"),
          "its own rows, and none of Neural Forge's");
    check(row("efx:nf:own_placement:").opciones.size() == 3 && row("efx:nf:own_placement:").elegido == 0, "before DLSS by default");
    check(apply("efx:nf:own_placement:", 2, 0, true) && neuralown::read("").placement == 2, "before and after");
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
    check(apply("efx:nf:own_compare:", 1, 0, true) && neuralown::read("").compare && has("efx:nf:own_split:"), "the wipe brings its divider");
    check(apply("efx:nf:own_split:", 0, 0.25f, true) && std::fabs(neuralown::read("").split - 0.25f) < 0.011f, "divider");
    check(!apply("efx:nf:own_placement:", 3, 0, true) && !apply("efx:nf:own_nothing:", 0, 0, true), "what is not there is refused");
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
  std::puts("PASS neural rendering section");
  return 0;
}
