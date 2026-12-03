/* prueba_wallpaper.cpp — (v1.96) the desktop's wallpaper (src/wallpaper.h), without touching the system.
   g++ -std=c++17 -O1 -Isrc tools/prueba_wallpaper.cpp -o /tmp/wallpaper && /tmp/wallpaper
   For file reloads without a compositor, add -DWALLPAPER_FILE_TEST -ffunction-sections -Wl,--gc-sections -pthread
   and link src/linux/wallpaper.cpp and src/util.cpp. */
#include "wallpaper.h"

#ifdef WALLPAPER_FILE_TEST
#include "pantallas.h"
#include "wm.h"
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
  fs::remove_all(home);
}
#endif

int main() {
  CHECK(!Choice{}.on && Choice{}.loop, "off as it comes, and in a loop");
  Choice c;
  c.on = true, c.mode = kVideo, c.file = "/v/My video\twith tab.mp4", c.loop = false, c.stereo = 2, c.before = "org.kde.slideshow";
  const auto back = parse(lineOf("IVM-1234", c) + "\n" + lineOf("SAM-1", Choice{}) + "\nrubbish\n");
  CHECK(back.size() == 2 && back.at("IVM-1234").on && back.at("IVM-1234").file == "/v/My video with tab.mp4" && !back.at("IVM-1234").loop && back.at("IVM-1234").stereo == 2 &&
            back.at("IVM-1234").before == "org.kde.slideshow" && !back.at("SAM-1").on,
        "each monitor's, there and back");
  CHECK(!parse("k\t1\tsnow\t\t1\t0\t").at("k").on, "what moves is not a wallpaper");
  CHECK(isVideo("a.MP4") && isVideo("b.webm") && !isVideo("c.jpg") && !isVideo(".mp4") && !isVideo("mp4"), "what is a video");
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
  CHECK(progress("[youtube] x\n[download]  43.2% of 10MiB\n").percent == 43 && !progress("[download] 5%\n").ended && progress("[download] 100%\n\ndone 0\n").good && progress("x\ndone 1\n").ended &&
            !progress("x\ndone 1\n").good && progress("").percent == -1,
        "how far it is");
  Choice s;
  s.on = true, s.mode = kVideo, s.file = "/v/it's \\ here.mp4";
  const std::string script = applyScript(2560, 0, s);
  CHECK(script.find("g.x != 2560 || g.y != 0") != std::string::npos && script.find("'/v/it\\'s \\\\ here.mp4'") != std::string::npos, "Plasma's script, with the path quoted");
  CHECK(applyScript(0, 0, s, true).find("'Depth', true") != std::string::npos && script.find("'Depth', false") != std::string::npos && depthScript(5, 6, true).find("g.x != 5 || g.y != 6") != std::string::npos,
        "in 3D or in 2D, as Full 3D mode is on or off");
  CHECK(lookScript(0, 0, "").find("'org.kde.image'") != std::string::npos, "the picture there was");
  CHECK(parse("k\t1\trelief\t\t1\t0\t").at("k").mode == kRelief, "Plasma's own, in relief");
  CHECK(restoreScript(0, 0, "").find("org.kde.image") != std::string::npos && restoreScript(0, 0, "org.kde.potd").find("'org.kde.potd'") != std::string::npos, "the one there was, back");
#ifdef WALLPAPER_FILE_TEST
  fileReloads();
#endif
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
