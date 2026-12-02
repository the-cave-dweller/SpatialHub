/* prueba_wallpaper.cpp — (v1.96) the desktop's wallpaper (src/wallpaper.h), without touching the system.
   g++ -std=c++17 -O1 -Isrc tools/prueba_wallpaper.cpp -o /tmp/wallpaper && /tmp/wallpaper   */
#include "wallpaper.h"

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
  CHECK(saverLeftOut("webcollage") && saverLeftOut("sonar") && saverLeftOut("xscreensaver-settings") && !saverLeftOut("flyingtoasters") && saverName("flyingtoasters") && !saverName("a b") &&
            !saverName("../x") && !saverName(""),
        "XScreenSaver's, those that are for this");
  CHECK(saverLabel("<?xml?>\n<screensaver name=\"flyingtoasters\" _label=\"FlyingToasters\" gl=\"yes\">", "flyingtoasters") == "FlyingToasters" && saverLabel("", "pipes") == "pipes", "its name");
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
  /* (2.0) XScreenSaver from the panel: its packages in each distribution, and the orders that put them and take them away */
  {
    bool each = true;
    for (const char *m : {"pacman", "apt", "dnf", "zypper"}) {
      const auto p = xPackages(m);
      const auto put = xPackageOrder(m, true, p), drop = xPackageOrder(m, false, {"x"});
      each = each && p.size() >= 3 && std::any_of(p.begin(), p.end(), [](const std::string &n) { return n.find("xscreensaver") != std::string::npos; }) &&
             std::any_of(p.begin(), p.end(), [](const std::string &n) { return n.find("vfb") != std::string::npos || n.find("Xvfb") != std::string::npos; }) &&
             std::any_of(p.begin(), p.end(), [](const std::string &n) { return n.rfind("ffmpeg", 0) == 0; }) && put.size() > p.size() + 2 && put[0] == "pkexec" &&
             put.back() == p.back() && drop[0] == "pkexec" && drop.back() == "x" && put != drop;
    }
    CHECK(each, "xscreensaver, its extras, Xvfb and ffmpeg, put and taken away with pkexec, in pacman, apt, dnf and zypper");
    const auto apt = xPackages("apt");
    CHECK(std::count(apt.begin(), apt.end(), "xscreensaver-gl-extra") == 1 && std::count(apt.begin(), apt.end(), "xscreensaver-data-extra") == 1,
          "in Debian and Ubuntu, with the extras, which come apart");
    CHECK(xPackages("").empty() && xPackageOrder("", true, {"x"}).empty() && xPackageOrder("emerge", true, {"x"}).empty(), "without a manager it knows, nothing");
    {   /* its entries, hidden for the user in folders of a test: one the user already has is not touched, nor others' */
      char tmpl[] = "/tmp/prueba-xhide.XXXXXX";
      const std::string t = ::mkdtemp(tmpl) ? tmpl : "";
      namespace fs = std::filesystem;
      fs::create_directories(t + "/sys"), fs::create_directories(t + "/user");
      for (const char *n : {"xscreensaver.desktop", "xscreensaver-settings.desktop", "org.kde.dolphin.desktop", "xscreensaver.txt"}) std::ofstream(t + "/sys/" + n) << "[Desktop Entry]\n";
      std::ofstream(t + "/user/xscreensaver-settings.desktop") << "mine\n";
      const auto w = xHideIn(t + "/sys", t + "/user");
      std::ifstream back(t + "/user/xscreensaver.desktop");
      const std::string got((std::istreambuf_iterator<char>(back)), std::istreambuf_iterator<char>());
      std::ifstream mine(t + "/user/xscreensaver-settings.desktop");
      std::string kept;
      std::getline(mine, kept);
      CHECK(!t.empty() && w.size() == 1 && w[0] == t + "/user/xscreensaver.desktop" && got == kXHidden && got.find("Hidden=true") != std::string::npos && kept == "mine" &&
                !fs::exists(t + "/user/org.kde.dolphin.desktop") && xHideIn(t + "/sys", t + "/user").empty(),
            "XScreenSaver's own entries hidden for the user, once, without touching the user's own");
      if (!t.empty()) fs::remove_all(t);
    }
    const XJob a = parseXJob("install 4242 1700000000\n"), b = parseXJob("remove 7 1\ndone\n"), c = parseXJob("install 7 1\nfailed\n"), d = parseXJob("rm -rf 1 2");
    CHECK(a.what == "install" && a.pid == 4242 && !a.ended && b.what == "remove" && b.ended && b.good && c.ended && !c.good && d.what.empty(), "what is being done, and how it ended");
  }
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
