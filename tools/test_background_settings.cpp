// Link in place of panel_main.cpp, then run: python3 tools/test_background_settings.py /path/to/test
// The runner generates /fixture/first.mp4 and /fixture/sample.mp4 in a private two-output KWin.
// Pass --clip /path/to/video.mp4 to supply the second clip and --render /path/to/column.png for the HUD image.
#include "glutil.h"
#include "idioma.h"
#include "lockscreen.h"
#include "preferencias.h"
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
  setenv("ODYSSEYVK_ENTORNO_PRUEBA", "KDE|org_kde_plasma_window_management@20,zwlr_layer_shell_v1||", 1);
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

  auto chooseClip = [&](int which) {
    const int row = index("wall:library");
    reachable("wall:library");
    st.desplegado = row;
    draw();
    for (const auto &target : hud.padTargets()) {
      if (target.item != row || target.sub != 100 + which) continue;
      int hit = -1, sub = -1;
      check(hud.hitDetalle((target.x + target.w / 2) * hud.scale(), (target.y + target.h / 2) * hud.scale(), &hit, &sub, nullptr)
                == Hud::HitPanelItem && hit == row && sub == target.sub, "video option works with the pointer and controller");
      st.desplegado = -1;
      select("wall:library", sub - 100);
      return;
    }
    check(false, "missing video option");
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
  const auto lockerConfig = std::filesystem::path(home) / "kscreenlockerrc";
  std::ofstream(lockerConfig) << "[Greeter]\nWallpaperPlugin=fixture.original\n";

  fill();
  check(st.pantallas.size() == 2, "two outputs");
  prefs::elegirPantalla(0);
  const auto a = prefs::keyOfScreen(0), b = prefs::keyOfScreen(1);
  check(!a.empty() && !b.empty() && a != b, "independent output keys");
  const std::string path = wallpaper::folder() + "/Clip A.mp4";
  const std::string second = wallpaper::folder() + "/Movimiento RGB.mp4";
  std::filesystem::create_directories(wallpaper::folder());
  std::filesystem::copy_file("/fixture/first.mp4", path);
  std::filesystem::copy_file("/fixture/sample.mp4", second);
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

  if (missingPlayer) {
    check(!wallpaper::canPlay() && lockscreen::available(), "only QtMultimedia is missing");
    st.vistaFondos = true;
    fill();
    chooseClip(0);
    const auto &disabled = st.items[index("wall:library_lock_assign")];
    check(disabled.apagado && disabled.ayuda == idioma::tr("Hace falta QtMultimedia (qt6-multimedia)"), "new lock assignment disabled with dependency help");
    auto lock = lockscreen::read();
    lock.enabled = true;
    lock.videoPath = path;
    setenv("ODYSSEYVK_WALLPAPER_TEST", "1", 1); // Simulate when the existing assignment had its player.
    const bool seeded = lockscreen::apply(lock, &error);
    unsetenv("ODYSSEYVK_WALLPAPER_TEST");
    check(seeded && !wallpaper::canPlay(), "seed a prior active video, then remove its player: " + error);
    fill();
    check(!st.items[index("wall:library_lock_remove")].apagado, "existing assignment may still be removed");
    reachable("wall:library_lock_remove");
    select("wall:library_lock_remove", 0);
    check(!lockscreen::read().enabled, "removal succeeds without QtMultimedia");
    std::filesystem::remove_all(home);
    std::puts("Missing QtMultimedia blocks assignment and preserves removal.");
    return 0;
  }

  for (const bool column : {false, true}) {
    st.vistaFondos = column;
    fill();
    const int page = index("wall:page");
    check(st.items[page].tipo == Hud::ItemPanel::Desplegable && st.items[page].opciones.size() == 3, "three pages in a dropdown");
    reachable("wall:page");
    st.desplegado = page;
    draw();
    int options = 0;
    for (const auto &target : hud.padTargets()) {
      if (target.item != page || target.sub < 100 || target.sub > 102) continue;
      int hit = -1, sub = -1;
      check(hud.hitDetalle((target.x + target.w / 2) * hud.scale(), (target.y + target.h / 2) * hud.scale(), &hit, &sub, nullptr)
                == Hud::HitPanelItem && hit == page && sub == target.sub, "dropdown option can be clicked");
      ++options;
    }
    check(options == 3, "controller reaches all three page choices");
    st.desplegado = -1;
    draw();
    reachable("wall:sound");
    reachable("wall:volume");
    if (column) frontVolume("wall:volume");
    check(!absent("wall:library") && !absent("wall:folder") && !absent("wall:youtube"), "one shared library, folder and download");
    check(absent("wall:library_wall_assign") && absent("wall:library_wall_remove"), "opening has no candidate or assignment");
    check(absent("wall:saver_sound") && absent("wall:lock_sound"), "only wallpaper controls on this page");
  }
  check(!apply("wall:volume", 0, .825f, false) && wallpaper::of(a).volume == 50, "no wallpaper write during drag");
  check(apply("wall:volume", 0, .825f, true) && wallpaper::of(a).volume == 83, "round and save on release while muted");
  check(!apply("wall:volume", 0, .83f, true), "unchanged volume does not reapply the wallpaper");
  select("wall:sound", 0);
  select("wall:sound", 0);
  check(!wallpaper::of(a).sound && wallpaper::of(a).volume == 83 && wallpaper::of(b).volume == 19, "mute preserves monitor-specific level");
  prefs::elegirPantalla(1);
  fill();
  check(st.items[index("wall:volume")].valorTexto == "19 %", "selected monitor shown in column");
  prefs::elegirPantalla(0);
  select("wall:page", 1);
  frontVolume("wall:saver_volume");
  reachable("wall:saver_sound");
  reachable("wall:saver_volume");
  float fraction = 0;
  check(hud.padSlide(1, &fraction) && apply("wall:saver_volume", 0, fraction, true), "controller adjusts inherited-video volume");
  check(screensavers::of(a).volume == 55 && !screensavers::of(a).sound && wallpaper::of(a).volume == 83, "inherited video keeps independent saver audio");
  select("wall:saver_kind", 2);
  check(!apply("wall:saver_volume", 0, 0, false) && screensavers::of(a).volume == 55, "no saver write during drag");
  check(apply("wall:saver_volume", 0, 0, true) && screensavers::of(a).volume == 0, "lower volume endpoint");
  check(apply("wall:saver_volume", 0, 1, true) && screensavers::of(a).volume == 100, "upper volume endpoint");
  select("wall:saver_sound", 0);
  check(screensavers::of(a).sound && screensavers::of(a).volume == 100, "own video has its own sound setting");
  select("wall:saver_kind", 0);
  check(absent("wall:saver_volume") && absent("wall:saver_sound") && !absent("wall:saver_scene"), "silent scenes keep their original controls");
  select("wall:page", 2);
  check(!lockscreen::read().enabled && !absent("wall:monitor"), "global lock opt-in and shared per-monitor targets");
  const auto beforeWall = wallpaper::lineOf(a, wallpaper::of(a));
  const auto beforeSaver = screensavers::lineOf(a, screensavers::of(a));
  chooseClip(0);
  check(st.items[index("wall:library")].previewFiles == std::vector<std::string>{path, second} &&
        std::any_of(st.items.begin(), st.items.end(), [&](const auto &item) {
          return item.tipo == Hud::ItemPanel::VideoPreview && item.previewFile == path;
        }), "picker and silent preview refer to the same clip");
  check(beforeWall == wallpaper::lineOf(a, wallpaper::of(a)) && beforeSaver == screensavers::lineOf(a, screensavers::of(a))
        && !lockscreen::read().enabled && lockscreen::read().videoPath.empty(), "preview updates zero profiles");
  select("wall:library_lock_assign", 0);
  frontVolume("wall:lock_volume");
  reachable("wall:lock_sound");
  reachable("wall:lock_volume");
  const int before = lockscreen::read().volume;
  check(!apply("wall:lock_volume", 0, .27f, false) && lockscreen::read().volume == before, "no lock write during drag");
  select("wall:lock_sound", 0);
  check(apply("wall:lock_volume", 0, .27f, true) && lockscreen::read().volume == 27, "independent lock level");
  select("wall:lock_sound", 0);
  check(!lockscreen::read().sound && lockscreen::read().videoPath == path && lockscreen::read().enabled, "mute preserves lock source and level");
  select("wall:lock_source", 1);
  check(absent("wall:lock_volume") && absent("wall:lock_sound") && !st.items[index("wall:lock_scene")].opciones.empty(), "only supported silent lock scenes");
  select("wall:lock_scene", 0);
  check(lockscreen::read().enabled, "switching to a supported lock scene preserves opt-in");
  select("wall:lock_on", 0);
  select("wall:lock_source", 0);
  check(!lockscreen::read().enabled && lockscreen::read().volume == 27 && screensavers::of(a).volume == 100 && wallpaper::of(a).volume == 83,
        "opt out retains distinct choices on all three pages");
  select("wall:page", 1);
  select("wall:saver_kind", 1);
  select("wall:library_lock_assign", 0);
  check(!absent("wall:library_wall_remove") && !absent("wall:library_saver_remove") && !absent("wall:library_lock_remove"),
        "all three destinations play A, including the inherited saver");
  chooseClip(1);
  for (const auto *id : {"wall:library_wall_assign", "wall:library_saver_assign", "wall:library_lock_assign"}) reachable(id);
  check(wallpaper::of(a).file == path && screensavers::of(a).mode == screensavers::kWallpaper &&
        lockscreen::read().videoPath == path, "inspecting B leaves A and its inheritance intact");
  const auto linkedSaver = screensavers::lineOf(a, screensavers::of(a));
  select("wall:library_wall_assign", 0);
  check(wallpaper::of(a).file == second && screensavers::lineOf(a, screensavers::of(a)) == linkedSaver &&
        !absent("wall:library_saver_remove") && lockscreen::read().videoPath == path && wallpaper::of(b).file == path,
        "historical use-wallpaper follows B without a saver write");
  select("wall:library_wall_remove", 0);
  check(!wallpaper::of(a).on && screensavers::lineOf(a, screensavers::of(a)) == linkedSaver && !absent("wall:library_saver_assign"),
        "removing wallpaper keeps the historical saver enabled and linked even without an effective video");
  select("wall:library_saver_assign", 0);
  select("wall:library_lock_assign", 0);
  select("wall:library_wall_assign", 0);
  select("wall:page", 0);
  select("wall:sound", 0);
  select("wall:page", 2);
  select("wall:lock_sound", 0);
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
  frontVolume("wall:saver_volume", true);
  const auto fixedSaver = screensavers::lineOf(a, screensavers::of(a));
  select("wall:library_wall_remove", 0);
  check(!wallpaper::of(a).on && screensavers::of(a).mode == screensavers::kVideo && screensavers::of(a).file == second &&
        screensavers::lineOf(a, screensavers::of(a)) == fixedSaver && !absent("wall:library_saver_remove") &&
        lockscreen::read().enabled && lockscreen::read().videoPath == second && wallpaper::of(b).on,
        "removing wallpaper B preserves explicitly assigned saver B and lock B");
  select("wall:library_saver_remove", 0);
  check(!screensavers::of(a).on && lockscreen::read().enabled && absent("wall:library_saver_remove"), "remove just saver B");
  prefs::elegirPantalla(1);
  fill();
  check(!absent("wall:library_wall_assign") && !absent("wall:library_lock_remove"), "global lock assignment follows the selected clip on another output");
  select("wall:library_lock_remove", 0);
  check(!lockscreen::read().enabled && wallpaper::of(b).on && wallpaper::of(b).volume == 19, "remove just lock B");
  prefs::elegirPantalla(0);
  fill();
  check(!wallpaper::of(a).on && !screensavers::of(a).on && !lockscreen::read().enabled, "all three uses off");
  reachable("wall:library");
  for (const auto *id : {"wall:library_wall_assign", "wall:library_saver_assign", "wall:library_lock_assign"}) reachable(id);
  std::ifstream config(lockerConfig);
  const std::string contents{std::istreambuf_iterator<char>(config), {}};
  check(contents.find("WallpaperPlugin=fixture.original") != std::string::npos, "previous global lock wallpaper restored");
  prefs::panelClosed();
  fill();
  check(st.items[index("wall:library")].elegido < 0, "reopening clears the transient preview only");
  std::filesystem::remove_all(home);
  std::puts("Three pages, pointer and controller, preview-only selection, independent assignments and audio, release-only writes, mute and lock opt-in passed.");
}
