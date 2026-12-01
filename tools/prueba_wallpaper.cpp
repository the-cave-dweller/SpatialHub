/* prueba_wallpaper.cpp — (v1.96) the desktop's wallpaper (src/wallpaper.h), without touching the system.
   g++ -std=c++17 -O1 -Isrc tools/prueba_wallpaper.cpp -o /tmp/wallpaper && /tmp/wallpaper   */
#include "wallpaper.h"

#include <cstdio>

static int failures = 0;
#define CHECK(c, what)                                      \
  do {                                                      \
    const bool ok_ = (c);                                   \
    if (!ok_) ++failures;                                   \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what); \
  } while (0)

using namespace wallpaper;

int main() {
  CHECK(!Choice{}.on && Choice{}.loop, "off as it comes, and in a loop");
  Choice c;
  c.on = true, c.mode = kVideo, c.file = "/v/My video\twith tab.mp4", c.loop = false, c.stereo = 2, c.before = "org.kde.slideshow";
  const auto back = parse(lineOf("IVM-1234", c) + "\n" + lineOf("SAM-1", Choice{}) + "\nrubbish\n");
  CHECK(back.size() == 2 && back.at("IVM-1234").on && back.at("IVM-1234").file == "/v/My video with tab.mp4" && !back.at("IVM-1234").loop && back.at("IVM-1234").stereo == 2 &&
            back.at("IVM-1234").before == "org.kde.slideshow" && !back.at("SAM-1").on,
        "each monitor's, there and back");
  Choice mn;
  mn.many = 160, mn.speed = 40;
  CHECK(parse(lineOf("k", mn)).at("k").many == 160 && parse(lineOf("k", mn)).at("k").speed == 40 && parse("k\t1\tsnow\t\t1\t0\t").at("k").many == 100 && parse("k\t1\tsnow\t\t1\t0\t\t9000\t1").at("k").many == kMostOf &&
            parse("k\t1\tsnow\t\t1\t0\t\t9000\t1").at("k").speed == kLeastOf,
        "how many and how fast; a line of before, as it comes");
  CHECK(parse("k\t1\tnothing\t\t1\t0\t").at("k").mode == "bubbles", "a scene that is not there");
  CHECK(isVideo("a.MP4") && isVideo("b.webm") && !isVideo("c.jpg") && !isVideo(".mp4") && !isVideo("mp4"), "what is a video");
  CHECK(namedStereo("Deep sea 3D SBS.mp4") && namedStereo("x_HSBS_1080p.mkv") && namedStereo("Reef (side-by-side) 4K.webm") && !namedStereo("absbsolute.mp4") && !namedStereo("3D render.mp4"),
        "two images side by side, by its name");
  c.mode = kVideo, c.file = "/v/sbs folder/plain.mp4", c.stereo = 0;
  CHECK(!isStereo(c), "its folder says nothing");
  c.stereo = 1, c.file = "/v/x sbs.mp4";
  CHECK(!isStereo(c), "what is chosen rules over its name");
  CHECK(saverLeftOut("webcollage") && saverLeftOut("sonar") && saverLeftOut("xscreensaver-settings") && !saverLeftOut("flyingtoasters") && saverName("flyingtoasters") && !saverName("a b") &&
            !saverName("../x") && !saverName(""),
        "XScreenSaver's, those that are for this");
  CHECK(saverLabel("<?xml?>\n<screensaver name=\"flyingtoasters\" _label=\"FlyingToasters\" gl=\"yes\">", "flyingtoasters") == "FlyingToasters" && saverLabel("", "pipes") == "pipes", "its name");
  Choice sv;
  sv.on = true, sv.mode = kSaver, sv.file = "/d/flyingtoasters.mp4";
  CHECK(applyScript(0, 0, sv).find("'Mode', 'video'") != std::string::npos && applyScript(0, 0, sv).find("'Key', true") != std::string::npos && applyScript(0, 0, sv).find("flyingtoasters.mp4") != std::string::npos,
        "for Plasma it is a video without its black");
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
  CHECK(sceneOf("bubbles") == 0 && sceneOf("gnomes") == kElegant && sceneOf("toast") == 11 && sceneOf("ball") == 4 && sceneOf("video") == -1 && scenes().size() == 12, "the elegant ones first, and the others");
  CHECK(lookScript(0, 0, "").find("'org.kde.image'") != std::string::npos && applyScript(0, 0, c, false, "/a/b.png").find("'Behind', '/a/b.png'") != std::string::npos, "the picture there was");
  CHECK(parse("k\t1\trelief\t\t1\t0\t").at("k").mode == kRelief, "Plasma's own, in relief");
  CHECK(restoreScript(0, 0, "").find("org.kde.image") != std::string::npos && restoreScript(0, 0, "org.kde.potd").find("'org.kde.potd'") != std::string::npos, "the one there was, back");
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
