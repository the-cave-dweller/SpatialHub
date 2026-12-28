/* prueba_wallpaper.cpp — (v1.96) the desktop's wallpaper (src/wallpaper.h), without touching the system.
   g++ -std=c++17 -O1 -Isrc tools/prueba_wallpaper.cpp -o /tmp/wallpaper && /tmp/wallpaper
   For file reloads without a compositor, add -DWALLPAPER_FILE_TEST -ffunction-sections -Wl,--gc-sections -pthread
   and link src/linux/wallpaper.cpp and src/util.cpp. */
#include "wallpaper.h"

#ifdef WALLPAPER_FILE_TEST
#include "pantallas.h"
#include "wm.h"
#include <chrono>
#include <thread>
#endif

#include <cstdio>
#include <iterator>
#include <unistd.h>

static int failures = 0;
#define CHECK(c, what)                                      \
  do {                                                      \
    const bool ok_ = (c);                                   \
    if (!ok_) ++failures;                                   \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what); \
  } while (0)

using namespace wallpaper;

#ifdef WALLPAPER_FILE_TEST
// Keep file tests independent of the compositor.
struct WindowMonitor::Impl {};
WindowMonitor::WindowMonitor() = default;
WindowMonitor::~WindowMonitor() = default;
bool WindowMonitor::open(std::string *) { return false; }
void WindowMonitor::settle(int, int) {}
std::vector<WindowMonitor::Salida> WindowMonitor::outputs() const { return {}; }

static void aliasProfiles(const std::filesystem::path &path) {
  std::string edid(128, '\0');
  edid[8] = 0x4c;
  edid[9] = 0x2d;
  edid[10] = 0x60;
  edid[11] = 0x78;
  edid[12] = 5;
  edid[57] = char(0xfc);
  edid.replace(59, 13, "Odyssey G90XF");
  const auto first = pantallas::deEdid("DP-4", edid);
  edid[10] = 0x61;
  const auto second = pantallas::deEdid("DP-9", edid);
  const auto firstKeys = keysFor(first.conector, {first});
  const auto secondKeys = keysFor(second.conector, {second});
  const auto ambiguous = keysFor(first.conector, {first, second});
  const auto withoutEdid = keysFor(first.conector, {pantallas::deEdid(first.conector, "")});
  Choice reef;
  reef.on = true, reef.file = "/v/reef.mp4", reef.stereo = 2, reef.loop = false, reef.before = "org.kde.slideshow";
  Choice forest = reef;
  forest.file = "/v/forest.mp4";
  Choice off = reef;
  off.on = false;
  const std::string connectorRow = lineOf(withoutEdid.exact, off) + "\n";

  std::ofstream(path) << lineOf(firstKeys.exact, reef) << '\n' << connectorRow;
  const Choice fromFirst = of(secondKeys);
  CHECK(fromFirst.on && fromFirst.file == reef.file && isStereo(fromFirst) && !fromFirst.loop && fromFirst.before == reef.before,
        "the 7860 legacy video and its settings carry over to 7861");
  std::ofstream(path) << lineOf(secondKeys.exact, forest) << '\n' << connectorRow;
  CHECK(of(firstKeys).file == forest.file && !of(ambiguous).on && !of(withoutEdid).on && of(withoutEdid).file == off.file,
        "the 7861 legacy video carries over only with an unambiguous EDID");

  std::ofstream(path) << lineOf(firstKeys.exact, reef) << '\n' << lineOf(secondKeys.exact, forest) << '\n';
  CHECK(of(firstKeys).file == reef.file && of(secondKeys).file == forest.file,
        "when both legacy profiles are active, prefer the selection for the current EDID");
  for (const DisplayKeys &keys : {firstKeys, secondKeys}) {
    const std::string &connector = keys.exact == firstKeys.exact ? first.conector : second.conector;
    std::ofstream(path) << lineOf(keys.exact, off) << '\n' << lineOf(keys.alias, forest) << '\n' << connectorRow;
    CHECK(!of(firstKeys).on && !of(secondKeys).on, "a legacy explicit off on either ID wins over the active legacy row");
    CHECK(!choose(connector, keys, forest, nullptr) && !of(firstKeys).on && !of(secondKeys).on,
          "an edit that fails to reach the compositor leaves both legacy profiles intact");
    CHECK(choose(connector, keys, off, nullptr) && !of(firstKeys).on && !of(secondKeys).on &&
              of(keys.exact).file == off.file && of(keys.alias).file.empty() && of(withoutEdid).file == off.file,
          "saving off collapses the alias pair and preserves the connector profile");
  }
  std::ofstream(path) << lineOf(firstKeys.exact, off) << '\n' << lineOf(secondKeys.exact, forest) << '\n' << connectorRow;
  CHECK(choose(first.conector, ambiguous, off, nullptr) && of(secondKeys.exact).on && of(secondKeys.exact).file == forest.file,
        "saving with both IDs present preserves the other display's exact profile");
  CHECK(choose(first.conector, withoutEdid, off, nullptr) && of(withoutEdid).file == off.file && of(secondKeys.exact).on,
        "without EDID the connector profile can still be written independently");
}

static void changingInventory(const std::filesystem::path &path, const std::filesystem::path &drm) {
  namespace fs = std::filesystem;
  using Clock = std::chrono::steady_clock;
  using namespace std::chrono_literals;
  auto connect = [&](const std::string &name, const std::string &edid) {
    const fs::path connector = drm / ("card0-" + name);
    fs::create_directories(connector);
    std::ofstream(connector / "edid.next", std::ios::binary) << edid;
    fs::rename(connector / "edid.next", connector / "edid");
    std::ofstream(connector / "status.next") << "connected\n";
    fs::rename(connector / "status.next", connector / "status");
  };
  std::string edid(128, '\0');
  edid[8] = 0x4c;
  edid[9] = 0x2d;
  edid[10] = 0x61;
  edid[11] = 0x78;
  edid[12] = 5;
  edid[57] = char(0xfc);
  edid.replace(59, 13, "Odyssey G90XF");
  connect("DP-4", edid);
  std::string crt = edid;
  crt[8] = 0x4e;
  crt[9] = char(0xae);
  crt[10] = crt[11] = 0;
  crt[12] = 7;
  crt.replace(59, 13, "X7149A\n      ");
  connect("DP-7", crt);
  Choice legacy;
  legacy.on = true, legacy.file = "/v/legacy-sbs.mp4", legacy.stereo = 2;
  std::ofstream(path) << lineOf("SAM-7860-00000005", legacy) << '\n';

  DisplayWatch viewer("DP-4", drm.string()), saver("DP-4", drm.string()), rest("DP-7", drm.string());
  DisplayKeys viewerKeys, saverKeys, restKeys;
  auto matches = [&](const std::string &alias) {
    viewer.update(viewerKeys);
    saver.update(saverKeys);
    return viewerKeys.exact == "SAM-7861-00000005" && saverKeys.exact == viewerKeys.exact && viewerKeys.alias == alias && saverKeys.alias == alias;
  };
  auto waitUntil = [&](auto ready) {
    const auto deadline = Clock::now() + 3500ms;
    while (!ready() && Clock::now() < deadline) std::this_thread::sleep_for(20ms);
    return ready();
  };
  CHECK(matches("SAM-7860-00000005") && of(viewerKeys).on && of(saverKeys).on && rest.update(restKeys) && restKeys.exact == "SUN-0000-00000007",
        "running wallpaper readers start with the unambiguous legacy choice");

  edid[10] = 0x60;
  const auto attachedAt = Clock::now();
  connect("DP-9", edid);
  CHECK(waitUntil([&] { return matches(""); }) && !of(viewerKeys).on && !of(saverKeys).on,
        "connecting the second ID invalidates the legacy video in both live readers");
  const auto invalidatedAt = Clock::now();
  DisplayWatch startedAmbiguous("DP-4", drm.string());
  DisplayKeys ambiguousKeys;
  CHECK(startedAmbiguous.update(ambiguousKeys) && ambiguousKeys.alias.empty(), "a saver can start with an ambiguous inventory");

  const auto detachedAt = Clock::now();
  fs::remove(drm / "card0-DP-9" / "status");
  edid[12] = 6;
  connect("DP-7", edid);
  CHECK(waitUntil([&] { return matches("SAM-7860-00000005"); }) && of(viewerKeys).file == legacy.file && of(saverKeys).file == legacy.file,
        "disconnecting the competing display restores the video without recreating either reader");
  const auto restoredAt = Clock::now();
  CHECK(waitUntil([&] { startedAmbiguous.update(ambiguousKeys); return ambiguousKeys.alias == "SAM-7860-00000005"; }) && of(ambiguousKeys).on,
        "an initially ambiguous G90XF continues to watch for a unique inventory");
  CHECK(!rest.update(restKeys) && restKeys.exact == "SUN-0000-00000007", "a CRT reader does not start a DRM worker");
  std::printf("DRM fixture: invalidated in %lld ms, restored in %lld ms\n",
              (long long)std::chrono::duration_cast<std::chrono::milliseconds>(invalidatedAt - attachedAt).count(),
              (long long)std::chrono::duration_cast<std::chrono::milliseconds>(restoredAt - detachedAt).count());
}

static void fileReloads() {
  namespace fs = std::filesystem;
  std::string temp = (fs::temp_directory_path() / "wallpaper-file-test-XXXXXX").string();
  const char *home = ::mkdtemp(temp.data());
  CHECK(home != nullptr, "an isolated home for the wallpaper file");
  if (!home) return;
  ::setenv("HOME", home, 1);
  const fs::path path = keptFile();
  fs::create_directories(path.parent_path());
  const std::string key = "SAM-7860-00000005", other = "DP-4";
  const std::string original = "SAM-7860-00000005\t1\tvideo\t/v/first.mp4\t0\t2\torg.kde.image\n"
                               "DP-4\t0\tvideo\t/v/other.mp4\t1\t0\t\n";
  const std::string replacement = "SAM-7860-00000005\t0\tvideo\t/v/first.mp4\t0\t2\torg.kde.image\n"
                                  "DP-4\t1\tvideo\t/v/other.mp4\t1\t0\t\n";
  CHECK(!of(key).on, "a missing file returns the default choice");
  std::ofstream(path) << original;
  CHECK(of(key).on && !of(other).on && of(key).stereo == 2 && of(other).file == "/v/other.mp4",
        "the same file supplies each exact profile independently");

  const fs::path next = path.parent_path() / "wallpaper.next";
  const auto originalTime = fs::last_write_time(path);
  std::ofstream(next) << replacement;
  fs::last_write_time(next, originalTime);
  fs::rename(next, path);
  CHECK(!of(key).on && of(key).before == "org.kde.image" && of(other).on,
        "an atomic save with equal size and modification time reloads both profiles");

  std::ofstream(path, std::ios::app) << "DP-4\t1\tvideo\t/v/edited.mp4\t0\t1\t\n";
  CHECK(of(other).file == "/v/edited.mp4" && !of(key).on, "an in-place edit reloads the saved choices");
  fs::remove(path);
  CHECK(!of(other).on && of(other).file.empty(), "deleting the file drops the cached profiles");
  std::ofstream(path) << original;
  CHECK(of(key).on && !of(other).on, "recreating the file loads the current profiles");
  aliasProfiles(path);
  changingInventory(path, fs::path(home) / "fake-drm");
  fs::remove_all(home);
}
#endif

int main() {
  CHECK(!pauseBackgrounds(false, false, false, false), "idle desktop keeps its video wallpaper");
  CHECK(!pauseBackgrounds(false, true, true, true) && !pauseBackgrounds(false, true, false, true),
        "neither the Full 3D wallpaper nor a forced desktop is a foreground video");
  CHECK(pauseBackgrounds(false, true, false, false) && !pauseBackgrounds(false, true, true, true),
        "foreground playback suspends background work until the same viewer returns to Full 3D");
  CHECK(pauseBackgrounds(true, true, true, true) && pauseBackgrounds(true, false, false, false),
        "even a windowed game on another display takes priority until it leaves");
  CHECK(pauseBackgrounds(true, true, false, false) && pauseBackgrounds(false, true, false, false) &&
        !pauseBackgrounds(false, false, false, false), "last client leaving resumes backgrounds");
  CHECK(!Choice{}.on && Choice{}.loop, "off as it comes, and in a loop");
  {
    const std::string legacy = "DP-1\t1\tvideo\t/v.mp4\t1\t2\torg.kde.image";
    const Choice old = parse(legacy).at("DP-1");
    CHECK(!old.sound && old.volume == 50, "old wallpapers stay muted");
    auto enabled = old;
    enabled.sound = true;
    enabled.volume = 0;
    auto muted = old;
    muted.volume = 83;
    const auto rows = parse(lineOf("DP-1", enabled) + "\n" + lineOf("HDMI-1", muted));
    CHECK(rows.at("DP-1").sound && rows.at("DP-1").volume == 0 && !rows.at("HDMI-1").sound && rows.at("HDMI-1").volume == 83,
          "wallpapers keep a separate mute and level per output, including zero");
    CHECK(parse(legacy + "\t1\t133").at("DP-1").volume == 100 && parse(legacy + "\t1\t23x").at("DP-1").volume == 50,
          "invalid wallpaper volume falls back and high levels are capped");
    CHECK(saverActivityName("").empty() && saverActivityName("DP-7") == "org.spatialhub.ScreenSaver.o44502d37" &&
          saverActivityName("DP-7") != saverActivityName("DP-8"), "per-output activity uses valid, distinct bus names");
  }
  Choice c;
  c.on = true, c.mode = kVideo, c.file = "/v/My video\twith tab.mp4", c.loop = false, c.stereo = 2, c.before = "org.kde.slideshow";
  const auto back = parse(lineOf("IVM-1234", c) + "\n" + lineOf("SAM-1", Choice{}) + "\nrubbish\n");
  CHECK(back.size() == 2 && back.at("IVM-1234").on && back.at("IVM-1234").file == "/v/My video with tab.mp4" && !back.at("IVM-1234").loop && back.at("IVM-1234").stereo == 2 &&
            back.at("IVM-1234").before == "org.kde.slideshow" && !back.at("SAM-1").on,
        "each monitor's, there and back");
  CHECK(!parse("k\t1\tsnow\t\t1\t0\t").at("k").on, "what moves is not a wallpaper");
  CHECK(isVideo("a.MP4") && isVideo("b.webm") && !isVideo("c.jpg") && !isVideo(".mp4") && !isVideo("mp4"), "what is a video");
  /* (2.6.17) what the lists call a video: without the extension, and without the id yt-dlp leaves (eleven of its characters between brackets) */
  CHECK(title("/v/Wallpapers/Aurora boreal 4K [a1B2c3D4e5F].mp4") == "Aurora boreal 4K" && title("/v/Reef - 3D SBS [Qw3_r5-y7Ui].webm") == "Reef - 3D SBS", "a video's name, without the download's id");
  CHECK(title("/v/Lluvia.mkv") == "Lluvia" && title("Olas [2024].mp4") == "Olas [2024]" && title("/v/[a1B2c3D4e5F].mp4") == "[a1B2c3D4e5F]" &&
        title("/v/Tokio [a1B2c3D4e5!].mp4") == "Tokio [a1B2c3D4e5!]" && title("/v/.mp4") == ".mp4",
        "only the id is taken away, and a name is never left empty");
  CHECK(namedStereo("Deep sea 3D SBS.mp4") && namedStereo("x_HSBS_1080p.mkv") && namedStereo("Reef (side-by-side) 4K.webm") && !namedStereo("absbsolute.mp4") && !namedStereo("3D render.mp4"),
        "two images side by side, by its name");
  c.mode = kVideo, c.file = "/v/sbs folder/plain.mp4", c.stereo = 0;
  CHECK(!isStereo(c), "its folder says nothing");
  c.stereo = 1, c.file = "/v/x sbs.mp4";
  CHECK(!isStereo(c), "what is chosen rules over its name");
  const std::string y = "https://www.youtube.com/watch?v=dQw4w9WgXcQ";
  CHECK(youtube("https://youtu.be/dQw4w9WgXcQ?si=abc") == y && youtube("  https://www.youtube.com/watch?list=PL1&v=dQw4w9WgXcQ&t=4s\n") == y && youtube("https://m.youtube.com/shorts/dQw4w9WgXcQ") == y,
        "a YouTube link, clean");
  CHECK(youtube("https://example.com/watch?v=dQw4w9WgXcQ").empty() && youtube("https://youtu.be/short").empty() && youtube("--exec rm").empty() && youtube("").empty() &&
            youtube("https://youtube.com.evil.net/watch?v=dQw4w9WgXcQ").empty() && youtube("file:///etc/passwd").empty(),
        "and what is not one");
  const auto args = downloadArgs(y, "/v/Wallpapers");
  CHECK(args.front() == "yt-dlp" && args.back() == y && args[args.size() - 2] == "--", "the download's order");
  CHECK(args.at(6).find("+ba") != std::string::npos && downloadArgs(y, "/v/Wallpapers", false).at(6).find('+') == std::string::npos,
        "downloads keep audio with and without a muxer");
  CHECK(progress("[youtube] x\n[download]  43.2% of 10MiB\n").percent == 43 && !progress("[download] 5%\n").ended && progress("[download] 100%\n\ndone 0\n").good && progress("x\ndone 1\n").ended &&
            !progress("x\ndone 1\n").good && progress("").percent == -1,
        "how far it is");
  Choice s;
  s.on = true, s.mode = kVideo, s.file = "/v/it's \\ here.mp4";
  s.sound = true, s.volume = 28;
  const std::string script = applyScript(2560, 0, s);
  CHECK(script.find("writeConfig('Sound', true)") != std::string::npos && script.find("writeConfig('Volume', 28)") != std::string::npos,
        "both audio settings reach the wallpaper plugin");
  const std::string audio = audioScript(2560, 0, s);
  CHECK(audio.find("g.x != 2560 || g.y != 0") != std::string::npos && audio.find("writeConfig('Volume', 28)") != std::string::npos &&
        audio.find("writeConfig('File'") == std::string::npos && audio.find("d.wallpaperPlugin = '") == std::string::npos,
        "changing sound leaves the video source and wallpaper selection in place");
  CHECK(script.find("g.x != 2560 || g.y != 0") != std::string::npos && script.find("'/v/it\\'s \\\\ here.mp4'") != std::string::npos, "Plasma's script, with the path quoted");
  const std::string enterDepth = depthScript(5, 6, true);
  CHECK(script.find("writeConfig('Depth'") == std::string::npos && script.find("writeConfig('Full3D'") == std::string::npos &&
            enterDepth.find("g.x != 5 || g.y != 6") != std::string::npos &&
            enterDepth.find("writeConfig('Full3D', true); d.writeConfig('Depth', true); if") != std::string::npos &&
            depthScript(5, 6, false).find("writeConfig('Full3D', false); d.writeConfig('Depth', false); if") != std::string::npos,
        "the viewer owns both flags even when the plugin is inactive and applying a video preserves them");
  CHECK(depthScript(5, 6, true, false).find("writeConfig('Full3D', true); d.writeConfig('Depth', false); if") != std::string::npos,
        "Full 3D can keep Plasma's video playing while the left eye stays in Plasma");
  CHECK(lookScript(0, 0, "").find("'org.kde.image'") != std::string::npos, "the picture there was");
  CHECK(parse("k\t1\trelief\t\t1\t0\t").at("k").mode == kRelief, "Plasma's own, in relief");
  CHECK(restoreScript(0, 0, "").find("org.kde.image") != std::string::npos && restoreScript(0, 0, "org.kde.potd").find("'org.kde.potd'") != std::string::npos, "the one there was, back");
  {   /* (2.6.27) «Qué se ve»: the screen's own on the left, in relief in the middle, a video on the right */
    CHECK(kWhatScreen == 0 && kWhatRelief == 1 && kWhatVideo == 2 && kWhats == 3, "the options' order: the screen's, in relief, a video");
    /* lines as 2.6.25 and before wrote them, when «Un vídeo» was the second option and «En relieve» the third */
    const auto old = parse("V\t1\tvideo\t/v/a.mp4\t1\t0\torg.kde.image\nR\t1\trelief\t\t1\t0\torg.kde.image\nS\t0\tvideo\t/v/a.mp4\t1\t0\t\nT\t0\trelief\t\t1\t0\t\n");
    CHECK(whatOf(old.at("V")) == kWhatVideo && whatOf(old.at("R")) == kWhatRelief && whatOf(old.at("S")) == kWhatScreen && whatOf(old.at("T")) == kWhatScreen,
          "a saved choice keeps its meaning in the new order: it is kept by name, not by its place");
    CHECK(whatOf(Choice{}) == kWhatScreen, "nothing chosen is the screen's own");
    Choice w = old.at("V");
    CHECK(pickWhat(w, kWhatRelief) && w.on && w.mode == kRelief && w.file == "/v/a.mp4" && whatOf(w) == kWhatRelief, "the middle option is relief, and the video is remembered");
    CHECK(pickWhat(w, kWhatScreen) && !w.on && w.file == "/v/a.mp4" && w.before == "org.kde.image" && whatOf(w) == kWhatScreen, "the left one gives the screen's own back");
    CHECK(pickWhat(w, kWhatVideo) && w.on && w.mode == kVideo && w.file == "/v/a.mp4" && whatOf(w) == kWhatVideo, "the right one is the video it had");
    const Choice kept = w;
    CHECK(!pickWhat(w, kWhats) && !pickWhat(w, -1) && lineOf("k", w) == lineOf("k", kept), "what is not an option changes nothing");
    bool each = true;
    for (int what = 0; what < kWhats; ++what) {
      Choice one = old.at("V");
      pickWhat(one, what);
      each = each && whatOf(parse(lineOf("k", one)).at("k")) == what;
    }
    CHECK(each, "each option, written and read again, is the same option");
    Choice none;
    none.on = true, none.mode = kVideo;
    CHECK(videoOn(old.at("V")) && !videoOn(old.at("R")) && !videoOn(old.at("S")) && !videoOn(none), "a video is the wallpaper only when it is on and has its file");
  }
#ifdef WALLPAPER_FILE_TEST
  fileReloads();
#endif
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
