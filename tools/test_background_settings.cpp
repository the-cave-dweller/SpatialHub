// Link in place of panel_main.cpp, then run: python3 tools/test_background_settings.py /path/to/test
// The runner generates /fixture/first.mp4 and /fixture/sample.mp4 in a private two-output KWin.
// Pass --clip /path/to/video.mp4 to supply the second clip and --render /path/to/column.png for the HUD image.
// Pass --render-dir /path/to/folder for a picture of each tab as the checks go through it, painted on the CPU.
#include "glutil.h"
#include "idioma.h"
#include "lockscreen.h"
#include "preferencias.h"
#include "saver_media.h"
#include "screensavers.h"
#include "wallpaper.h"

#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>
#include <sys/wait.h>
#include <unistd.h>

static void check(bool ok, const std::string &message) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", message.c_str());
    std::exit(1);
  }
}

int main(int argc, char **argv) {
  const bool missingPlayer = argc == 2 && std::string(argv[1]) == "--missing-multimedia";
  const char *display = std::getenv("WAYLAND_DISPLAY");
  check(display && std::string(display) == "background-ui-test", "requires the isolated KWin fixture");
  if (argc == 4 && std::string(argv[1]) == "--verify-muted-saver") {
    // A fresh process has no cached choices. Read the three persisted profiles.
    const auto wall = wallpaper::of(std::string(argv[2]));
    const auto saver = screensavers::of(argv[2]);
    const auto lock = lockscreen::read();
    check(wall.on && wall.file == argv[3] && wall.sound && wall.volume == 83, "wallpaper still audible at 83");
    check(saver.on && saver.mode == screensavers::kVideo && saver.file == argv[3] && !saver.sound && saver.volume == 100, "only saver muted, volume retained");
    check(lock.enabled && lock.source == lockscreen::Source::Video && lock.videoPath == argv[3] && lock.sound && lock.volume == 27, "lock still audible at 27");
    std::puts("Fresh process, same video on all three: wallpaper sound on at 83, saver muted at 100, lock sound on at 27.");
    return 0;
  }
  char home[] = "/tmp/spatialhub-background-ui-XXXXXX";
  check(mkdtemp(home), "create disposable test home");
  for (const char *var : {"HOME", "XDG_CONFIG_HOME", "XDG_STATE_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME"})
    setenv(var, home, 1);
  setenv("ODYSSEYVK_PANTALLAS_PRUEBA", "Virtual-0|SAM|Odyssey G90XF|800x600;Virtual-1|GSM|Flat|800x600", 1);
  // A desktop where Full 3D mode can run: the 3D screen offers its own options (relief, SBS), the flat one does not.
  setenv("ODYSSEYVK_ENTORNO_PRUEBA", "KDE|org_kde_plasma_window_management@20,zwlr_layer_shell_v1,zkde_screencast_unstable_v1||", 1);
  if (!missingPlayer) setenv("ODYSSEYVK_WALLPAPER_TEST", "1", 1);
  setenv("XDG_CURRENT_DESKTOP", "KDE", 1);

  idioma::cargar();
  std::string error;
  Hud hud;
  check(hud.buildAtlas(&error), error);
  hud.animaciones(false);
  auto &st = hud.state();
  st.panel = st.marco = st.pad = true;
  st.ask = false;
  st.pestana = 6;
  std::vector<std::string> ids;
  auto draw = [&] { hud.begin(1920, 1080); };
  auto fill = [&] {
    prefs::llenar(st, prefs::leer(), {}, ids);
    check(ids.size() == st.items.size(), "row IDs match");
    draw();
  };
  auto index = [&](const std::string &id) {
    check(std::count(ids.begin(), ids.end(), id) == 1, "expected one row: " + id);
    return static_cast<int>(std::find(ids.begin(), ids.end(), id) - ids.begin());
  };
  auto absent = [&](const char *id) { return std::find(ids.begin(), ids.end(), id) == ids.end(); };
  auto apply = [&](const std::string &id, int option, float fraction, bool released) {
    bool close = false;
    error.clear();
    const bool changed = prefs::aplicar(id, option, fraction, released, {}, &error, &close);
    check(error.empty(), id + " " + error);
    check(!close, "editing keeps the panel open");
    return changed;
  };
  auto select = [&](const char *id, int option) {
    check(apply(id, option, 0, true), id);
    fill();
  };
  auto reachable = [&](const char *id) {
    const int row = index(id);
    hud.padFocusRow(row);
    draw();
    Hud::PadTarget target;
    check(hud.padCurrent(&target) && target.item == row, std::string("controller focus: ") + id);
    const float y = (target.y + target.h * 0.5f) * hud.scale();
    for (float x = target.x; x < target.x + target.w; x += 3) {
      int hitRow = -1;
      if (hud.hitDetalle(x * hud.scale(), y, &hitRow, nullptr, nullptr) == Hud::HitPanelItem && hitRow == row) return;
    }
    check(false, std::string("pointer hit: ") + id);
  };

  // Going back to the system's wallpaper says so in the footer: a notice, not an error.
  auto backToSystem = [&] {
    bool close = false;
    error.clear();
    check(prefs::aplicar("wall:what", 0, 0, true, {}, &error, &close) && error == idioma::tr("De vuelta el fondo de Plasma que tenías"), "wall:what " + error);
    fill();
  };
  // Open a list of videos and choose one of its options, checking that the pointer and the controller reach it.
  auto pickVideo = [&](const char *id, int which) {
    const int row = index(id);
    reachable(id);
    st.desplegado = row;
    draw();
    for (const auto &target : hud.padTargets()) {
      if (target.item != row || target.sub != 100 + which) continue;
      int hit = -1, sub = -1;
      check(hud.hitDetalle((target.x + target.w / 2) * hud.scale(), (target.y + target.h / 2) * hud.scale(), &hit, &sub, nullptr)
                == Hud::HitPanelItem && hit == row && sub == target.sub, "video option works with the pointer and controller");
      st.desplegado = -1;
      select(id, sub - 100);
      return;
    }
    check(false, std::string("missing video option: ") + id);
  };
  auto frontVolume = [&](const char *id, bool capture = false) {
    st.corrida = 0;
    st.pad = false;
    constexpr int width = 960, height = 720;
    hud.begin(width, height);
    const int row = index(id);
    bool hit = false;
    int atY = -1;
    for (const auto &target : hud.padTargets()) {
      if (target.item != row || !target.slider) continue;
      atY = static_cast<int>((target.y + target.h / 2) * hud.scale());
      for (int x = 0; x < width && !hit; ++x) {
        int item = -1;
        hit = hud.hitDetalle(x, atY, &item, nullptr, nullptr) == Hud::HitPanelItem && item == row;
      }
    }
    check(hit && atY >= 0 && atY < height && st.corrida == 0, std::string("on-screen without scrolling: ") + id);
    std::printf("960x720 column, scroll=0, %s hits at y=%d\n", id, atY);
    if (capture) {
      if (const char *png = std::getenv("BACKGROUND_UI_RENDER")) {
        std::vector<float> pixels;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(6);
        int frames = 0;
        while (std::chrono::steady_clock::now() < deadline && frames < 2) {
          if (hud.videoPreviewsChanged()) {
            hud.begin(width, height);
            hud.pintarCpu(0, 0, width, height, pixels);
            ++frames;
          }
          std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        check(frames == 2, "selected preview renders two updates from the real local video");
        std::vector<uint8_t> rgba(pixels.size());
        for (size_t i = 0; i < pixels.size(); ++i) {
          const float a = pixels[(i / 4) * 4 + 3];
          const float value = (i % 4 == 3 || a < .0001f) ? pixels[i] : pixels[i] / a;
          rgba[i] = static_cast<uint8_t>(std::lround(255 * std::clamp(value, 0.0f, 1.0f)));
        }
        check(glPngSave(png, width, height, rgba.data()), "save CPU render");
      }
    }
    st.pad = true;
    draw();
  };
  // BACKGROUND_UI_RENDER_DIR: a picture of the tab in sight, once the previews of its videos have arrived. With `over`, the pointer rests on
  // that row so that its help is in the picture: on its option `option`, or (kBetween) halfway along the row, where a grey option is.
  constexpr int kBetween = -2;
  auto shot = [&](const char *name, const char *over = nullptr, int option = -1) {
    const char *dir = std::getenv("BACKGROUND_UI_RENDER_DIR");
    if (!dir) return;
    const bool pad = st.pad;
    st.corrida = 0;
    constexpr int width = 1920, height = 1080;
    float mouseX = -1, mouseY = -1;
    if (over) {
      st.pad = true;
      hud.begin(width, height);
      float first = -1, last = -1;
      for (const auto &target : hud.padTargets()) {
        if (target.item != index(over)) continue;
        const float x = (target.x + target.w / 2) * hud.scale();
        mouseY = (target.y + target.h / 2) * hud.scale();
        if (first < 0) first = x;
        last = x;
        if (option >= 0 && target.sub == option) mouseX = x;
      }
      if (option < 0) mouseX = option == kBetween ? (first + last) / 2 : first;
      check(mouseX >= 0 && mouseY >= 0, std::string("a place for the pointer over ") + over);
    }
    st.pad = false;
    hud.begin(width, height);
    if (over) hud.setMouse(mouseX, mouseY);
    hud.begin(width, height);
    int updates = 0;
    for (const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3); std::chrono::steady_clock::now() < deadline && updates < 2;) {
      if (hud.videoPreviewsChanged()) hud.begin(width, height), ++updates;
      std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    std::vector<float> pixels;
    hud.pintarCpu(0, 0, width, height, pixels);
    std::vector<uint8_t> rgba(pixels.size());
    for (size_t i = 0; i < pixels.size(); ++i) {
      const float alpha = pixels[(i / 4) * 4 + 3];
      const float value = (i % 4 == 3 || alpha < .0001f) ? pixels[i] : pixels[i] / alpha;
      rgba[i] = static_cast<uint8_t>(std::lround(255 * std::clamp(value, 0.0f, 1.0f)));
    }
    check(glPngSave(std::string(dir) + "/" + name + ".png", width, height, rgba.data()), std::string("save the picture of ") + name);
    if (over) hud.setMouse(-1, -1);
    st.pad = pad;
    draw();
  };
  const auto lockerConfig = std::filesystem::path(home) / "kscreenlockerrc";
  std::ofstream(lockerConfig) << "[Greeter]\nWallpaperPlugin=fixture.original\n";

  fill();
  check(st.pantallas.size() == 2, "two outputs");
  prefs::elegirPantalla(0);
  const auto a = prefs::keyOfScreen(0), b = prefs::keyOfScreen(1);
  check(!a.empty() && !b.empty() && a != b, "independent output keys");
  const std::string path = wallpaper::folder() + "/Clip A.mp4";
  const std::string second = wallpaper::folder() + "/Movimiento RGB [abcDEF12345].mp4";
  std::filesystem::create_directories(wallpaper::folder());
  std::filesystem::copy_file("/fixture/first.mp4", path);
  std::filesystem::copy_file("/fixture/sample.mp4", second);
  check(wallpaper::title(second) == "Movimiento RGB" && wallpaper::title(path) == "Clip A", "names without the extension or the download's id");
  wallpaper::Choice wall;
  wall.on = true;
  wall.file = path;
  wallpaper::Choice other = wall;
  other.volume = 19;
  std::ofstream(wallpaper::keptFile()) << wallpaper::lineOf(a, wall) << '\n' << wallpaper::lineOf(b, other) << '\n';
  screensavers::Choice saver;
  saver.on = true;
  saver.mode = screensavers::kWallpaper;
  check(screensavers::choose(a, saver, &error), error);
  const int scenes = static_cast<int>(screensavers::all().size());   // «Qué sale»: the scenes, the wallpaper's video, the folder's videos

  if (missingPlayer) {
    check(!wallpaper::canPlay() && lockscreen::available(), "only QtMultimedia is missing");
    st.vistaFondos = true;
    fill();
    select("wall:page", 2);
    const auto &what = st.items[index("wall:lock_what")];
    check(what.elegido == 0 && what.estadosOpc[1] == 2 && what.ayudas[1] == idioma::tr("Hace falta QtMultimedia (qt6-multimedia)") && what.estadosOpc[2] == 0,
          "a lock video is in grey with the dependency's help; scenes stay");
    auto lock = lockscreen::read();
    lock.enabled = true;
    lock.videoPath = path;
    setenv("ODYSSEYVK_WALLPAPER_TEST", "1", 1); // Simulate when the existing choice had its player.
    const bool seeded = lockscreen::apply(lock, &error);
    unsetenv("ODYSSEYVK_WALLPAPER_TEST");
    check(seeded && !wallpaper::canPlay(), "seed a prior active video, then remove its player: " + error);
    fill();
    check(st.items[index("wall:lock_what")].elegido == 1 && st.items[index("wall:lock_what")].estadosOpc[1] == 0, "the video in use stays shown");
    reachable("wall:lock_what");
    select("wall:lock_what", 0);
    check(!lockscreen::read().enabled, "going back to Plasma's succeeds without QtMultimedia");
    std::filesystem::remove_all(home);
    std::puts("Missing QtMultimedia blocks a new lock video and preserves going back.");
    return 0;
  }

  for (const bool column : {false, true}) {
    st.vistaFondos = column;
    fill();
    const int page = index("wall:page");
    check(st.items[page].tipo == Hud::ItemPanel::Opciones && st.items[page].tabs && st.items[page].opciones.size() == 3 && st.items[page].elegido == 0,
          "three tabs, the wallpaper's first");
    reachable("wall:page");
    int tabs = 0;
    for (const auto &target : hud.padTargets()) {
      if (target.item != page) continue;
      int hit = -1, sub = -1;
      check(hud.hitDetalle((target.x + target.w / 2) * hud.scale(), (target.y + target.h / 2) * hud.scale(), &hit, &sub, nullptr)
                == Hud::HitPanelItem && hit == page && sub == target.sub, "a tab can be clicked");
      ++tabs;
    }
    check(tabs == 3, "controller reaches all three tabs");
    check(absent("wall:monitor") == !column, "the column has its screens' chips; the window has the top bar");
    if (column) check(st.items[index("wall:monitor")].tabs && st.items[index("wall:monitor")].badges.size() == 2, "two chips");
    {   // «Qué se ve»: the screen's own, in relief, a video. Relief keeps the middle place, in grey with its reason, where it cannot be.
      const auto &what = st.items[index("wall:what")];
      check(what.opciones == std::vector<std::string>{idioma::tr("El de pantalla"), idioma::tr("En relieve"), idioma::tr("Un vídeo")},
            "the screen's own on the left, relief in the middle, a video on the right");
      check(what.elegido == wallpaper::kWhatVideo && what.estadosOpc == std::vector<int>{0, 2, 0} && what.ayudas.size() == 3 &&
            what.ayudas[1] == idioma::tr("Hace falta la red de profundidad (pestaña 3D)"),
            "the video in use is the right-hand option; on the 3D screen relief is grey until there is a depth network");
      check(what.ayudas[2].find(idioma::tr("un vídeo normal lleva relieve")) != std::string::npos && st.items[index("wall:video")].ayuda == what.ayudas[2],
            "on the 3D screen the video's help says it has relief as wallpaper and as screen saver, and is flat on the lock");
      // The grey place is drawn in the row but takes neither the controller nor a click; the other two take both.
      const int row = index("wall:what");
      std::vector<int> reached;
      float left = 0, right = 0, y = 0;
      for (const auto &target : hud.padTargets()) {
        if (target.item != row) continue;
        reached.push_back(target.sub);
        (target.sub == wallpaper::kWhatScreen ? left : right) = target.x + target.w / 2;
        y = target.y + target.h / 2;
        int hit = -1, sub = -1;
        check(hud.hitDetalle((target.x + target.w / 2) * hud.scale(), y * hud.scale(), &hit, &sub, nullptr) == Hud::HitPanelItem && hit == row && sub == target.sub,
              "an option that can be chosen takes the click where the controller's ring is");
      }
      check(reached == std::vector<int>{wallpaper::kWhatScreen, wallpaper::kWhatVideo} && left < right, "the controller reaches the screen's own on the left and the video on the right");
      int hit = -1, sub = -1;
      check(hud.hitDetalle((left + right) / 2 * hud.scale(), y * hud.scale(), &hit, &sub, nullptr) != Hud::HitPanelItem,
            "the grey middle place, halfway between them, takes no click");
      if (column) {
        prefs::elegirPantalla(1);
        fill();
        const auto &flat = st.items[index("wall:what")];
        check(flat.opciones.size() == 3 && flat.elegido == wallpaper::kWhatVideo && flat.estadosOpc == std::vector<int>{0, 2, 0} &&
              flat.ayudas[1] == idioma::tr("Solo en el monitor 3D, con el Full 3D mode"),
              "a screen without 3D keeps the three places, relief in grey saying why");
        check(flat.ayudas[2].empty() && st.items[index("wall:video")].ayuda.empty(), "and nothing about relief where there is none");
        shot("fondo-monitor-2d", "wall:what", kBetween);
        bool close = false;
        std::string said;
        check(!prefs::aplicar("wall:what", 3, 0, true, {}, &said, &close) && wallpaper::of(b).on, "a place that is not an option changes nothing");
        prefs::elegirPantalla(0);
        fill();
        shot("fondo-sin-red", "wall:what", kBetween);
        // With a depth network in its folder, relief can be chosen there. An empty file stands for it: nothing here opens it.
        const std::string network = std::string(home) + "/.local/share/odysseyvk/models/depth_anything_v2_small.onnx";
        std::filesystem::create_directories(std::filesystem::path(network).parent_path());
        std::ofstream(network) << "";
        fill();
        check(st.items[index("wall:what")].estadosOpc == std::vector<int>{0, 0, 0} &&
              st.items[index("wall:what")].ayudas[1].find("Full 3D mode") != std::string::npos, "with a depth network, relief can be chosen on the 3D screen");
        shot("fondo", "wall:what", wallpaper::kWhatVideo);
        std::filesystem::remove(network);
        fill();
      }
    }
    const auto &list = st.items[index("wall:video")];
    check(list.previewFiles == std::vector<std::string>{path, second} && list.elegido == 0 && list.valorTexto == "Clip A" &&
          list.opciones[1] == "Movimiento RGB", "the list is the library, with the video in use ticked");
    check(st.sidePreview == path && std::any_of(st.items.begin(), st.items.end(), [&](const auto &item) {
            return item.tipo == Hud::ItemPanel::VideoPreview && item.previewFile == path;
          }), "the video in use is the one previewed");
    reachable("wall:video");
    reachable("wall:sound");
    check(absent("wall:volume"), "silent to start with: the volume comes with the sound");
    check(!absent("wall:folder") && !absent("wall:youtube"), "folder and download at the tab's foot");
    check(absent("wall:saver_sound") && absent("wall:lock_sound") && absent("wall:saver_lock"), "only wallpaper controls on this tab");
  }
  select("wall:sound", 0);
  reachable("wall:volume");
  frontVolume("wall:volume");
  check(!apply("wall:volume", 0, .825f, false) && wallpaper::of(a).volume == 50, "no wallpaper write during drag");
  check(apply("wall:volume", 0, .825f, true) && wallpaper::of(a).volume == 83, "round and save on release");
  check(!apply("wall:volume", 0, .83f, true), "unchanged volume does not reapply the wallpaper");
  select("wall:sound", 0);
  check(!wallpaper::of(a).sound && wallpaper::of(a).volume == 83 && wallpaper::of(b).volume == 19 && absent("wall:volume"),
        "mute preserves monitor-specific level");
  prefs::elegirPantalla(1);
  fill();
  check(st.items[index("wall:monitor")].elegido == 1 && st.items[index("wall:video")].elegido == 0, "selected monitor shown in column");
  prefs::elegirPantalla(0);
  fill();

  // The screen saver: one list by groups, the wallpaper's video inherited to start with.
  select("wall:page", 1);
  {
    const auto &what = st.items[index("wall:saver_pick")];
    check(static_cast<int>(what.opciones.size()) == scenes + 3 && what.elegido == scenes && what.previewFiles[scenes] == path &&
          what.previewFiles[scenes + 2] == second && what.previewFiles[0].empty() && !what.captions[0].empty() && !what.captions[scenes].empty(),
          "scenes, then the wallpaper's video and the folder's, each group with its heading");
    check(st.sidePreview.empty(), "the screen saver has its own preview on the whole screen");
    check(what.opciones[scenes] == idioma::tr("Tu fondo (el vídeo)") && what.estadosOpc[scenes] == 0 &&
          what.ayuda.find(idioma::tr("sale con su relieve")) != std::string::npos,
          "the wallpaper, a video, is named as such, and as the screen saver its help says it keeps its relief");
    const auto own = screensavers::mediaOf(screensavers::of(a), wallpaper::of(a));
    check(own.own == path && own.backdrop.empty() && own.relief(), "what plays is the wallpaper's own video, with relief");
    shot("salvapantallas-video", "wall:saver_pick");
  }
  check(!absent("wall:saver_lock") && !absent("wall:saver_off"), "KDE's times, under their own heading");
  select("wall:saver_sound", 0);
  frontVolume("wall:saver_volume");
  reachable("wall:saver_sound");
  reachable("wall:saver_volume");
  float fraction = 0;
  check(hud.padSlide(1, &fraction) && apply("wall:saver_volume", 0, fraction, true), "controller adjusts inherited-video volume");
  check(screensavers::of(a).volume == 55 && screensavers::of(a).sound && wallpaper::of(a).volume == 83, "inherited video keeps independent saver audio");
  pickVideo("wall:saver_pick", scenes + 2);
  check(screensavers::of(a).mode == screensavers::kVideo && screensavers::of(a).file == second && wallpaper::of(a).file == path,
        "a video of its own, without touching the wallpaper");
  check(!apply("wall:saver_volume", 0, 0, false) && screensavers::of(a).volume == 55, "no saver write during drag");
  check(apply("wall:saver_volume", 0, 0, true) && screensavers::of(a).volume == 0, "lower volume endpoint");
  check(apply("wall:saver_volume", 0, 1, true) && screensavers::of(a).volume == 100, "upper volume endpoint");
  select("wall:saver_pick", 0);
  check(screensavers::of(a).on && screensavers::of(a).mode == screensavers::all().front().id, "from a video back to a scene, the screen saver stays on");
  check(absent("wall:saver_volume") && absent("wall:saver_sound") && !absent("wall:saver_behind"), "silent scenes keep their own controls");
  {   // Behind a scene, «the wallpaper» is the wallpaper's video: named as such, said in its help, and what the screen saver then plays.
    const auto &back = st.items[index("wall:saver_behind")];
    const int third = screensavers::kSystem - screensavers::kWindows;
    check(back.opciones.size() == 4 && back.opciones[third] == idioma::tr("Tu fondo (el vídeo)") && back.elegido == 0 && st.items[index("wall:saver_pick")].ayuda.empty(),
          "with a video as wallpaper, the wallpaper option behind a scene is that video");
    check(back.ayudas.size() == 4 && back.ayudas[third].find(idioma::tr("El mismo vídeo que tienes de fondo")) == 0 &&
          back.ayudas[third].find(idioma::tr("conserva su relieve")) != std::string::npos && back.ayudas[0].empty(),
          "its help says it is the same video and that on the 3D desktop it keeps its relief behind the figures");
    check(screensavers::mediaOf(screensavers::of(a), wallpaper::of(a)).video().empty(), "with your windows behind, nothing of the wallpaper is played");
    select("wall:saver_behind", third);
    const auto behind = screensavers::mediaOf(screensavers::of(a), wallpaper::of(a));
    check(screensavers::of(a).behind == screensavers::kSystem && st.items[index("wall:saver_behind")].elegido == third && behind.backdrop == path &&
          behind.own.empty() && behind.relief() && behind.loop == wallpaper::of(a).loop,
          "chosen, the scene has the wallpaper's video behind it, played as the wallpaper plays it and with its relief");
    shot("salvapantallas", "wall:saver_behind", screensavers::kSystem - screensavers::kWindows);
  }
  select("wall:saver_pick", scenes + 2);
  check(screensavers::of(a).sound && screensavers::of(a).volume == 100, "back on the video, its sound is as it was left");

  // The lock: the same on every screen, Plasma's until asked.
  select("wall:page", 2);
  check(!lockscreen::read().enabled && absent("wall:monitor") && absent("wall:lock_video"), "global, opt-in, and without the screens' chips");
  const auto beforeWall = wallpaper::lineOf(a, wallpaper::of(a));
  const auto beforeSaver = screensavers::lineOf(a, screensavers::of(a));
  reachable("wall:lock_what");
  select("wall:lock_what", 1);
  check(lockscreen::read().enabled && lockscreen::read().videoPath == path, "with none chosen yet, the wallpaper's video of the screen in sight");
  check(st.items[index("wall:lock_video")].previewFiles == std::vector<std::string>{path, second} && st.sidePreview == path,
        "list and preview refer to the lock's video");
  check(st.items[index("wall:lock_what")].ayudas[1] == idioma::tr("El bloqueo lo dibuja Plasma, no el visor 3D: ahí el vídeo se ve plano, sin relieve") &&
        st.items[index("wall:lock_video")].ayuda == st.items[index("wall:lock_what")].ayudas[1], "the lock's video says it is flat: Plasma draws it");
  shot("bloqueo", "wall:lock_what", 1);
  select("wall:lock_sound", 0);
  frontVolume("wall:lock_volume");
  reachable("wall:lock_sound");
  reachable("wall:lock_volume");
  const int before = lockscreen::read().volume;
  check(!apply("wall:lock_volume", 0, .27f, false) && lockscreen::read().volume == before, "no lock write during drag");
  check(apply("wall:lock_volume", 0, .27f, true) && lockscreen::read().volume == 27, "independent lock level");
  select("wall:lock_sound", 0);
  check(!lockscreen::read().sound && lockscreen::read().videoPath == path && lockscreen::read().enabled, "mute preserves lock source and level");
  pickVideo("wall:lock_video", 1);
  check(lockscreen::read().videoPath == second && beforeWall == wallpaper::lineOf(a, wallpaper::of(a)) &&
        beforeSaver == screensavers::lineOf(a, screensavers::of(a)), "the lock's video leaves the other two as they were");
  select("wall:lock_what", 2);
  check(absent("wall:lock_volume") && absent("wall:lock_sound") && absent("wall:lock_video") && !st.items[index("wall:lock_scene")].opciones.empty(),
        "only supported silent lock scenes");
  select("wall:lock_scene", 1);
  check(lockscreen::read().enabled && lockscreen::read().source == lockscreen::Source::Screensaver, "a supported lock scene keeps the opt-in");
  select("wall:lock_what", 0);
  check(!lockscreen::read().enabled && lockscreen::read().volume == 27 && screensavers::of(a).volume == 100 && wallpaper::of(a).volume == 83,
        "opt out retains distinct choices on all three tabs");
  select("wall:lock_what", 1);
  check(lockscreen::read().enabled && lockscreen::read().videoPath == second, "opting in again, the video it had");
  select("wall:lock_sound", 0);

  // The wallpaper: choosing in its list applies it, on this screen only.
  select("wall:page", 0);
  pickVideo("wall:video", 1);
  check(wallpaper::of(a).file == second && wallpaper::of(a).on && wallpaper::of(b).file == path &&
        screensavers::of(a).file == second && lockscreen::read().videoPath == second, "wallpaper B on this screen; the other one keeps A");
  select("wall:sound", 0);
  select("wall:page", 1);
  check(wallpaper::of(a).sound && screensavers::of(a).sound && lockscreen::read().sound, "all three initially audible");
  select("wall:saver_sound", 0);
  const pid_t child = fork();
  check(child >= 0, "spawn independent settings reader");
  if (child == 0) {
    execl("/proc/self/exe", "background-settings", "--verify-muted-saver", a.c_str(), second.c_str(), static_cast<char *>(nullptr));
    _exit(127);
  }
  int status = 0;
  check(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0, "disk readback after muting just saver");
  select("wall:page", 0);
  frontVolume("wall:volume", true);
  const auto fixedSaver = screensavers::lineOf(a, screensavers::of(a));
  backToSystem();
  check(!wallpaper::of(a).on && screensavers::lineOf(a, screensavers::of(a)) == fixedSaver && absent("wall:video") && absent("wall:sound") &&
        lockscreen::read().enabled && lockscreen::read().videoPath == second && wallpaper::of(b).on,
        "the system's wallpaper back: the screen saver's own video and the lock's stay");
  check(st.items[index("wall:what")].elegido == wallpaper::kWhatScreen, "the screen's own is the left-hand option");
  select("wall:what", wallpaper::kWhatVideo);
  check(wallpaper::of(a).on && wallpaper::of(a).mode == wallpaper::kVideo && wallpaper::of(a).file == second &&
        st.items[index("wall:video")].elegido == 1 && st.items[index("wall:what")].elegido == wallpaper::kWhatVideo, "a video again, on the right: the one it had");
  select("wall:what", wallpaper::kWhatRelief);
  {
    const auto &what = st.items[index("wall:what")];
    check(wallpaper::of(a).on && wallpaper::of(a).mode == wallpaper::kRelief && wallpaper::of(a).file == second && what.elegido == wallpaper::kWhatRelief &&
          what.estadosOpc[wallpaper::kWhatRelief] == 0 && absent("wall:video"), "relief is the middle option, shown as the one in use, and the video is remembered");
  }
  select("wall:what", wallpaper::kWhatVideo);
  check(wallpaper::of(a).mode == wallpaper::kVideo && wallpaper::of(a).file == second, "from relief back to the same video");
  backToSystem();
  select("wall:page", 1);
  {   // Without a video as wallpaper the same options are the system's again.
    const auto &what = st.items[index("wall:saver_pick")];
    check(what.opciones[scenes] == idioma::tr("El vídeo del fondo") && what.estadosOpc[scenes] == 2, "no video as wallpaper: its entry is grey");
    select("wall:saver_pick", 0);
    const auto &back = st.items[index("wall:saver_behind")];
    const int third = screensavers::kSystem - screensavers::kWindows;
    check(back.opciones[third] == idioma::tr("El fondo del sistema") && back.elegido == third && back.ayudas[third].empty() &&
          screensavers::mediaOf(screensavers::of(a), wallpaper::of(a)).video().empty(),
          "and behind the scene, kept as chosen, there is the system's picture");
  }
  select("wall:saver_on", 0);
  select("wall:page", 2);
  select("wall:lock_what", 0);
  check(!wallpaper::of(a).on && !screensavers::of(a).on && !lockscreen::read().enabled && wallpaper::of(b).on && wallpaper::of(b).volume == 19,
        "all three uses off on this screen; the other screen untouched");
  std::ifstream config(lockerConfig);
  const std::string contents{std::istreambuf_iterator<char>(config), {}};
  check(contents.find("WallpaperPlugin=fixture.original") != std::string::npos, "previous global lock wallpaper restored");
  prefs::elegirPantalla(1);
  prefs::panelClosed();
  select("wall:page", 0);
  check(st.items[index("wall:video")].elegido == 0 && st.sidePreview == path, "reopening shows the video in use, ticked in its list");
  std::filesystem::remove_all(home);
  std::puts("Three tabs, pointer and controller, one list per use, grouped screen saver list, independent audio, release-only writes, mute and lock opt-in passed.");
}
