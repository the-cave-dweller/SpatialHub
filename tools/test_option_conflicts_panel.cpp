// CPU-only panel test of (3.0.6) the options that break each other (src/option_conflicts.h) in the hub: a game's Integraciones
// with MAKO, Weft, gamescope's HDR and the FPS limit; Efectos › Renderizado neuronal with our layer off; Full 3D's head motion.
// Each blocked value is in grey with its reason on the row, clicking it is refused with the same reason, a file that already has a
// conflicting pair shows the inactive side off with «Inactiva: …» and says it once in the footer.
// Run through tools/test_option_conflicts_panel.sh, which gives it a temporary home. OPTION_CONFLICTS_RENDER=/dir paints the pages.
#include "ajuste.h"
#include "efectos.h"
#include "fg_next_launch_state.h"
#include "glutil.h"
#include "idioma.h"
#include "integraciones.h"
#include "mako.h"
#include "option_conflicts.h"
#include "option_conflicts_state.h"
#include "preferencias.h"
#include "util.h"
#include "vkui.h"
#include "weft_profile.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

static int failures = 0;
static void check(bool ok, const std::string &message) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", message.c_str());
  if (!ok) failures++;
}

int main() {
  const std::string home = std::getenv("HOME") ? std::getenv("HOME") : "";
  if (home.empty() || home.find("/tmp") == std::string::npos) {
    std::fprintf(stderr, "run through tools/test_option_conflicts_panel.sh (a throwaway HOME)\n");
    return 2;
  }
  // MAKO «installed» in this home (its layer's manifest), and game 4000 with its executable known
  std::filesystem::create_directories(home + "/.local/share/vulkan/implicit_layer.d");
  std::ofstream(home + "/.local/share/vulkan/implicit_layer.d/VkLayer_MAKO_render.json") << "{}\n";
  const std::string app = "4000", exe = "Game-Win64-Shipping.exe";
  std::filesystem::create_directories(std::filesystem::path(rutaEstadoOdyssey("juegos-exe")).parent_path());
  std::ofstream(rutaEstadoOdyssey("juegos-exe")) << app << " = " << exe << "\n";
  check(mako::instalado(true), "MAKO counts as installed in the test's home");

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
  std::vector<prefs::Juego> games(1);
  games[0].id = app, games[0].nombre = "Test Game";
  auto fill = [&] {
    prefs::llenar(st, prefs::leer(), games, ids);
    hud.begin(1920, 1080);
  };
  auto has = [&](const std::string &id) { return std::count(ids.begin(), ids.end(), id) == 1; };
  auto row = [&](const std::string &id) -> Hud::ItemPanel & {
    static Hud::ItemPanel none;
    if (!has(id)) {
      check(false, "expected one row: " + id);
      return none;
    }
    return st.items[size_t(std::find(ids.begin(), ids.end(), id) - ids.begin())];
  };
  auto apply = [&](const std::string &id, int option) {
    bool close = false;
    error.clear();
    const bool changed = prefs::aplicar(id, option, 0.0f, true, games, &error, &close);
    fill();
    return changed;
  };
  auto noteBelow = [&](const std::string &id) -> std::string {   // the Nota row right under `id`, if any
    const auto it = std::find(ids.begin(), ids.end(), id);
    if (it == ids.end()) return std::string();
    const size_t k = size_t(it - ids.begin()) + 1;
    return k < st.items.size() && st.items[k].tipo == Hud::ItemPanel::Nota ? st.items[k].rotulo : std::string();
  };
  const char *renderDir = std::getenv("OPTION_CONFLICTS_RENDER");
  // paints the page with `id` near the top
  const auto paint = [&](const std::string &name, const std::string &id) {
    if (!renderDir) return;
    const int width = 1920, height = 1080;
    st.corrida = 0.0f;
    std::vector<float> pixels;
    hud.begin(width, height);
    hud.pintarCpu(0, 0, width, height, pixels);   // laid out once, so that the row can be brought into view
    if (has(id)) {
      hud.padFocusRow(int(std::find(ids.begin(), ids.end(), id) - ids.begin()));   // as the controller does: in the middle, with its ring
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
  const std::string mult = "fgj:multiplicador:" + exe;
  const std::string reasonWeft = idioma::tr("Necesita apagar Weft en este juego: en el menú FG del visor, «En el juego»");

  // A renderer layer without its model or DLL is not a second generator.
  unsetenv("MAKO_FG_HOST");
  if (!mako::generadorInstalado() && mako::dllLossless().empty()) {
    st.pestana = 3;
    prefs::settingsSection("smoothness");
    fill();
    check(!has("fgdef:games:model") && has("fgdef:games:present"), "Weft game defaults without a picker");
    check(!has("fg:install_layer") && !has("fg:instalar"), "no game downloads for Weft alone");
    check(!has("fgdef:videos:model"), "no video picker for Weft alone");
    check(!has("fg:install_layer") && !has("fg:instalar"), "no download offers when only Weft is available");
    check(has("fgdef:videos:target") && has("fg:video"), "Weft video defaults are editable");
    check(ajuste::fijarEnServeConf({{"fg_video_modelo", "mako"}, {"fg_video_activo", "si"}, {"fg_video", "3"}}, &error),
          "save video configuration for a removed host");
    const auto savedVideo = ajuste::leerServeConf();
    fill();
    check(!row("fg:video").valor && ajuste::leerServeConf() == savedVideo,
          "opening the clean view leaves a missing video host saved but inactive");
    check(apply("fg:video", 5), "explicitly select x6 for video");
    const auto changed = ajuste::leerServeConf();
    check(changed.at("fg_video_modelo") == "weft" && changed.at("fg_video") == "6" && changed.at("fg_video_activo") == "si",
          "video x6 explicitly activates Weft");
    const auto dll = std::filesystem::path(home) / ".local/share/Steam/steamapps/common/Lossless Scaling/Lossless.dll";
    std::filesystem::create_directories(dll.parent_path());
    const auto cleanSignature = prefs::firmaIntegraciones();
    std::ofstream(dll) << "fixture";
    check(prefs::firmaIntegraciones() != cleanSignature, "game page notices a newly installed Lossless.dll");
    fill();
    check(!has("fgdef:videos:model"), "LSFG does not add a video choice");
    check(has("fgdef:games:model"), "LSFG adds a game choice");
    check(!has("fg:install_layer") && !has("fg:instalar"), "no MAKO download alongside LSFG");
    std::filesystem::remove(dll);
    check(prefs::firmaIntegraciones() == cleanSignature, "game page notices an external removal");
    fill();
    check(!has("fgdef:games:model"), "removal returns to the clean view");
    prefs::settingsSection("");
    st.pestana = 2;
    prefs::integracionesDe(app);
    auto stale = weftprofile::byDefault();
    stale.selected = false;
    stale.on = true;
    check(weftprofile::store(exe, stale), "save a stale in-game selection");
    fill();
    check(!has("fgw:model:" + exe) && !has(mult) && has("fgw:mult:" + exe), "only Weft for the game");
    check(!row("fgw:mult:" + exe).valor && !weftprofile::of(exe).selected, "opening does not activate or replace a stale preset");
    check(apply("fgw:mult:" + exe, 5) && weftprofile::of(exe).selected && weftprofile::of(exe).multiplier == 6,
          "an explicit x6 action selects Weft");
  }
  // The conflict cases below require a usable host, not just a manifest.
  setenv("MAKO_FG_HOST", "/usr/bin/true", 1);
  st.pestana = 3;
  prefs::settingsSection("smoothness");
  fill();
  check(has("fgdef:games:model"), "MAKO FG restores the game selector");
  check(has("fgdef:videos:model"), "MAKO FG restores the video selector");
  prefs::settingsSection("");

  // ---- Integraciones of game 4000: Weft is its model, so MAKO's generation is in grey with why, and refused ----
  {
    weftprofile::Game w = weftprofile::byDefault();
    w.selected = true, w.stored = true, w.on = true, w.multiplier = 3;
    check(weftprofile::store(exe, w), "Weft written as the game's model");
    std::string err;
    check(mako::fijar(exe, {{"frame_generation_enabled", "false"}, {"multiplier", "2"}, {"frame_generation_model", "'mako-fg'"}}, &err), "MAKO's profile, off: " + err);
    integ::Estado e = integ::cargar();
    integ::fijar(e, app, "odysseyvk", "1");
    check(integ::guardar(e), "the game's layer on");
    st.pestana = 2;
    prefs::integracionesDe(app);
    fill();
    // (3.0.12) with Weft as the model the page shows the model first and Weft's own rows; MAKO's rows are not there to be turned on
    const std::string model = "fgw:model:" + exe;
    check(row(model).elegido == 1 && row(model).nota.find(idioma::tr("propio")) == 0, "the model row says Weft, its own: " + row(model).valorTexto);
    check(has("fgw:mult:" + exe) && row("fgw:mult:" + exe).valor && row("fgw:mult:" + exe).elegido == 2, "Weft's row, on at x3");
    check(!has(mult), "MAKO's generation row is not offered while Weft is the model");
    paint("integ-weft-model", model);
    // Weft no longer the model: MAKO's row is free
    w.selected = false;
    weftprofile::store(exe, w);
    fill();
    check(row(mult).estadosOpc == std::vector<int>({0, 0, 0, 0, 2, 2}) && noteBelow(mult) != reasonWeft, "with MAKO as the model again, only x5 and x6 in grey");
    check(apply(mult, 1) && mako::leer(exe).puesta, "and x2 turns it on");
  }

  // ---- MAKO generating inside gamescope: gamescope's HDR in grey, and refused ----
  const bool gamescope = integ::instalado("hdr_gamescope");
  if (gamescope) {
    integ::Estado e = integ::cargar();
    integ::fijar(e, app, "gamescope", "1");
    integ::guardar(e);
    check(apply("plegar:integ-gamescope", 0) || true, "gamescope's section");
    if (!has("integ:hdr_gamescope")) apply("integ:hdr", 1);   // open the HDR fold
    fill();
    const std::string why = idioma::tr("No funciona con la generación de MAKO: dentro de gamescope va por Xwayland, sin HDR");
    check(row("integ:hdr_gamescope").apagado && row("integ:hdr_gamescope").nota == why, "gamescope's HDR in grey: " + row("integ:hdr_gamescope").nota);
    check(!apply("integ:hdr_gamescope", 0) && error == why && integ::efectivo(integ::cargar(), app)["hdr_gamescope"] == "0", "and refused: " + error);
    paint("integ-mako-blocks-hdr", "integ:hdr_gamescope");

    // a file written before 3.0.6 with both: MAKO stays, the HDR shows off and inactive, and the footer says it once
    e = integ::cargar();
    integ::fijar(e, app, "hdr_gamescope", "1");
    integ::guardar(e);
    fill();
    std::string footer;
    check(prefs::conflictNotice(footer) && footer.find(idioma::tr("El HDR de gamescope")) != std::string::npos, "the notice, once: " + footer);
    fill();
    footer.clear();
    check(!prefs::conflictNotice(footer), "and not again");
    Hud::ItemPanel &h = row("integ:hdr_gamescope");
    check(!h.valor && h.apagado && h.nota.rfind(idioma::trf("Inactiva: {}", {""}), 0) == 0, "the HDR shows off and inactive: " + h.nota);
    check(row(mult).valor && row(mult).estadosOpc[1] == 0, "MAKO stays on");
    st.pie = idioma::trf("Opción inactiva: {}. {}", {idioma::tr("El HDR de gamescope"), why});
    paint("integ-file-with-both", "integ:hdr_gamescope");
    st.pie.clear();
    e = integ::cargar();
    // (3.0.6) the game's own ENABLE_GAMESCOPE_WSI=1 keeps MAKO out inside gamescope: MAKO is the inactive side, and the HDR no longer clashes
    integ::fijar(e, app, "otros", "ENABLE_GAMESCOPE_WSI=1");
    integ::fijar(e, app, "hdr_gamescope", "1");
    integ::guardar(e);
    optconflict::State ow = optconflict::gameState(integ::cargar(), app);
    check(ow[optconflict::kOwnWsi] && ow[optconflict::kMakoFg] && ow[optconflict::kHdrGamescope], "the game's own WSI is read from its parameters");
    const std::vector<optconflict::Clash> owc = optconflict::resolve(ow);
    check(owc.size() == 1 && owc[0].inactive == optconflict::kMakoFg && ow[optconflict::kHdrGamescope], "MAKO inactive, the HDR stays");
    // (3.2.18) the other way round: HDR on and Weft the model. MAKO FG on the game's page is no longer refused for the HDR: the HDR goes
    // off for it, the page says so under the model, and it comes back when Weft is the model again (fg_next_launch_state.h)
    integ::fijar(e, app, "otros", "");
    integ::fijar(e, app, "hdr_gamescope", "1");
    integ::fijar(e, app, "hdr_juego", "1");
    integ::guardar(e);
    const bool hadHost = std::getenv("MAKO_FG_HOST") != nullptr;
    if (!hadHost) ::setenv("MAKO_FG_HOST", "/bin/true", 1);   // MAKO FG counts as installed for this case: a program is there
    if (mako::generadorInstalado()) {
      weftprofile::Game w = weftprofile::of(exe);
      w.selected = true, w.stored = true, w.on = true;
      weftprofile::store(exe, w);
      std::string err;
      mako::fijar(exe, {{"frame_generation_enabled", "false"}, {"frame_generation_model", "'mako-fg'"}}, &err);
      fgmem::store(exe, true);
      fill();
      const std::string model = "fgw:model:" + exe;
      const std::string held = idioma::tr("El HDR queda apagado en este juego mientras MAKO genere en él, y vuelve solo después.");
      check(row(model).elegido == 1 && row(model).estadosOpc[2] == 0, "with the HDR on, MAKO FG can be chosen: " + row(model).ayudas[2]);
      check(apply(model, 2) && !weftprofile::of(exe).selected, "MAKO FG chosen from the model row");
      check(error.find(held) != std::string::npos, "and the page says the HDR goes off for it");
      check(integ::efectivo(integ::cargar(), app)["hdr_gamescope"] == "0" && integ::efectivo(integ::cargar(), app)["hdr_juego"] == "0", "the game's HDR is off");
      check(fgnext::holds(app, optconflict::kHdrGamescope) && noteBelow(model) == held, "held, and said under the model: " + noteBelow(model));
      paint("integ-mako-holds-hdr", model);
      check(apply(model, 1) && weftprofile::of(exe).selected, "Weft chosen again");
      check(integ::efectivo(integ::cargar(), app)["hdr_gamescope"] == "1" && integ::efectivo(integ::cargar(), app)["hdr_juego"] == "1", "and the HDR is back as it was");
      check(!fgnext::holds(app, optconflict::kHdrGamescope) && noteBelow(model) != held, "nothing held any more");
      // a 32-bit game, MAKO's 64-bit layer: MAKO FG and LSFG in grey with why, and refused
      fgnext::noteBits(exe, 32);
      ::setenv("ODYSSEYVK_MAKO_32", "0", 1);
      fill();
      const std::string never = idioma::tr(fgnext::reason(fgnext::Why::Game32));
      check(row(model).estadosOpc[2] == 2 && row(model).ayudas[2] == never, "a 32-bit game: MAKO FG in grey: " + row(model).ayudas[2]);
      apply(model, 2);
      check(weftprofile::of(exe).selected && error == never, "and refused: " + error);
      paint("integ-mako-never-32bit", model);
      fgnext::noteBits(exe, 64);
      mako::fijar(exe, {{"frame_generation_enabled", "true"}}, &err);
      w = weftprofile::of(exe), w.selected = false;
      weftprofile::store(exe, w);
      e = integ::cargar();
    } else {
      std::printf("skip: MAKO FG is not installed here, so the model row does not offer it\n");
    }
    if (!hadHost) ::unsetenv("MAKO_FG_HOST");
    integ::fijar(e, app, "otros", "");
    integ::fijar(e, app, "hdr_gamescope", "0");
    integ::fijar(e, app, "hdr_juego", "0");
    integ::fijar(e, app, "gamescope", "0");
    integ::guardar(e);
  } else {
    std::printf("skip: gamescope is not installed here, so its HDR row is not shown\n");
  }

  // ---- LSFG on: the FPS limit's «Pantalla» in grey ----
  {
    std::string err;
    mako::fijar(exe, {{"frame_generation_enabled", "true"}, {"frame_generation_model", "'lossless-scaling'"}}, &err);
    fill();
    Hud::ItemPanel &f = row("integ:fps");
    const std::string why = idioma::tr("«Pantalla» no funciona con LSFG: LSFG presenta en Mailbox, no en FIFO");
    check(f.estadosOpc.size() > 1 && f.estadosOpc[1] == 2 && noteBelow("integ:fps") == why, "«Pantalla» in grey with LSFG: " + noteBelow("integ:fps"));
    check(!apply("integ:fps", 1) && error == why, "and refused: " + error);
    paint("integ-lsfg-blocks-pantalla", "integ:fps");
    mako::fijar(exe, {{"frame_generation_enabled", "false"}, {"frame_generation_model", "'mako-fg'"}}, &err);
  }

  // ---- Efectos › Renderizado neuronal of a game whose layer is off: «En el juego · SpatialHub» in grey ----
  if (std::getenv("SPATIALHUB_NEURAL_PLUGIN")) {
    integ::Estado e = integ::cargar();
    integ::fijar(e, app, "odysseyvk", "0");
    integ::guardar(e);
    st.pestana = 5;
    prefs::efectosDe(app);
    fill();
    if (has("efx:tab")) apply("efx:tab", 1);
    const std::string id = "efx:nf:donde:" + app;
    const std::string why = idioma::tr("SpatialHub en el juego necesita su capa: enciende ODYSSEYVK=1 en las Integraciones de este juego");
    if (has(id) && row(id).elegido != 1) {
      check(row(id).estadosOpc.size() == 3 && row(id).estadosOpc[1] == 2 && noteBelow(id) == why, "SpatialHub's renderer in grey without our layer: " + noteBelow(id));
      check(!apply(id, 1) && error == why, "and refused: " + error);
      paint("neural-needs-layer", id);
      integ::Estado on = integ::cargar();
      integ::fijar(on, app, "odysseyvk", "1");
      integ::guardar(on);
      fill();
      check(row(id).estadosOpc[1] == 0 && noteBelow(id).empty(), "with the layer on it can be chosen");
    } else {
      std::printf("skip: the game's neural page has no «Dónde corre» with Neural Forge chosen\n");
    }
  }

  // ---- Full 3D's head motion without following the head ----
  {
    st.pestana = 0;   // the 3D tab, with Full 3D on here (the .sh fakes a KWin that can do it)
    std::string err;
    ajuste::fijarEnServeConf("full3d", "si", &err);
    ajuste::fijarEnServeConf("rastreo", "no", &err);
    fill();
    if (has("full3d_cabeza")) {
      Hud::ItemPanel &hd = row("full3d_cabeza");
      const std::string why = idioma::tr("Necesita encender «Seguir la cabeza con la cámara» en Ajustes");
      check(hd.estadosOpc == std::vector<int>({0, 2, 2, 2}) && hd.elegido == 0 && noteBelow("full3d_cabeza") == why, "head motion in grey without tracking: " + noteBelow("full3d_cabeza"));
      check(!apply("full3d_cabeza", 2) && error == why, "and refused: " + error);
      paint("full3d-head-needs-tracking", "full3d_cabeza");
    } else {
      std::printf("skip: no Full 3D section on this desktop\n");
    }
  }

  // ---- legacy mode wins over the weave's two numbers (3D tab, PANTALLA) ----
  {
    std::string err;
    ajuste::fijarEnServeConf("legado", "si", &err);
    st.pestana = 0;
    fill();
    const std::string why = idioma::tr("El modo heredado está encendido: solo usa relieve y apoyo");
    if (has("filtro") && has("crosstalk_base")) {
      check(row("filtro").apagado && row("crosstalk_base").apagado && noteBelow("filtro") == why, "the weave's numbers in grey under legacy: " + noteBelow("filtro"));
      check(!apply("filtro", 0) && error == why && !apply("crosstalk_base", 0) && error == why, "and refused: " + error);
      paint("legacy-holds-weave-numbers", "filtro");
      ajuste::fijarEnServeConf("legado", "no", &err);
      fill();
      check(!row("filtro").apagado && noteBelow("filtro").empty(), "legacy off: free again");
    } else {
      std::printf("skip: the 3D tab shows no weave rows here\n");
    }
    ajuste::fijarEnServeConf("legado", "no", &err);
  }

  // ---- ShaderBeam on the game's effects page while its Weft presents in Mailbox ----
  {
    weftprofile::Game w = weftprofile::byDefault();
    w.selected = true, w.stored = true, w.on = true, w.multiplier = 2, w.mailbox = true, w.justInTime = false;   // (3.0.12) the default is just in time
    check(weftprofile::store(exe, w), "Weft in Mailbox for the game");
    // This conflict requires manual BFI. Automatic BFI follows the output.
    auto effects = efectos::cargar(app);
    effects.haz.bfiAuto = false;
    check(efectos::guardar(app, effects), "manual BFI conflict fixture");
    st.pestana = 5;
    prefs::efectosDe(app);
    fill();
    if (has("efx:tab")) apply("efx:tab", 0);
    if (has("efx:pagina")) apply("efx:pagina", 1);
    const std::string why = idioma::tr("Necesita apagar Mailbox en Weft: ShaderBeam presenta en FIFO");
    if (has("haz:puesto")) {
      if (!row("haz:puesto").valor && !row("haz:puesto").apagado) apply("haz:puesto", 0);   // automatic CRT: one refresh a frame, allowed
      if (has("haz:modo")) {
        check(row("haz:modo").estadosOpc == std::vector<int>({0, 2}) && noteBelow("haz:modo") == why, "BFI in grey with Weft's Mailbox: " + noteBelow("haz:modo"));
        check(!apply("haz:modo", 1) && error == why, "and refused: " + error);
        check(row("haz:auto").apagado && row("haz:auto").nota == why, "Automático held on: " + row("haz:auto").nota);
        check(!apply("haz:auto", 0) && error == why, "turning it off refused: " + error);
        paint("beam-held-by-weft-mailbox", "haz:modo");
      } else {
        std::printf("skip: ShaderBeam could not be turned on here (Adaptive Sync?)\n");
      }
      w.mailbox = false;
      weftprofile::store(exe, w);
      fill();
      if (has("haz:modo")) check(row("haz:modo").estadosOpc.empty() || row("haz:modo").estadosOpc[1] == 0, "Weft in FIFO: BFI free again");
    } else {
      std::printf("skip: no ShaderBeam row on this page\n");
    }
  }

  std::printf("%s\n", failures ? "FAILED" : "all right");
  return failures ? 1 : 0;
}
