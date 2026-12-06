/* prueba_screensavers.cpp — (2.0) the screen savers (src/screensavers.h) and what they take from the wallpaper (src/saver_media.h), without
   touching the system.
   g++ -std=c++17 -O1 -Isrc tools/prueba_screensavers.cpp -o /tmp/screensavers && /tmp/screensavers screensavers/2   */
#include "desk3d.h"
#include "saver_media.h"
#include "screensavers.h"

#include <cstdio>
#include <fstream>
#include <sstream>

static int failures = 0;
#define CHECK(c, what)                                      \
  do {                                                      \
    const bool ok_ = (c);                                   \
    if (!ok_) ++failures;                                   \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what); \
  } while (0)

using namespace screensavers;

static std::string readAll(const std::string &p) {
  std::ifstream f(p, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

int main(int argc, char **argv) {
  CHECK(!Choice{}.on && Choice{}.after == 5, "off as it comes, and at five minutes");
  {
    const std::string legacy = "DP-1\t1\t5\tvideo\t/v.mp4\t1\t100\t100\t0";
    const auto old = parse(legacy).at("DP-1");
    CHECK(!old.sound && old.volume == 50, "old screensaver settings stay muted");
    auto video = old;
    video.mode = kWallpaper;
    video.sound = true;
    video.volume = 77;
    const auto rows = parse(lineOf("DP-1", video) + "\n" + lineOf("DP-2", old));
    CHECK(rows.at("DP-1").sound && rows.at("DP-1").volume == 77 && !rows.at("DP-2").sound,
          "the screensaver can use wallpaper video with its own sound per monitor");
    CHECK(parse(legacy + "\t\t\t0\t0").at("DP-1").volume == 0 &&
          parse(legacy + "\t\t\t0\t-1").at("DP-1").volume == 0 &&
          parse(legacy + "\t\t\t1\tn/a").at("DP-1").volume == 50, "screensaver volume handles zero and invalid data");
  }
  Choice c;
  c.on = true, c.after = 10, c.mode = kVideo, c.file = "/v/one\ttwo.mp4", c.loop = false, c.many = 160, c.speed = 40, c.behind = kBlack;
  const auto back = parse(lineOf("IVM-1", c) + "\n" + lineOf("SAM-1", Choice{}) + "\nrubbish\n");
  CHECK(back.size() == 2 && back.at("IVM-1").on && back.at("IVM-1").after == 10 && back.at("IVM-1").mode == kVideo && back.at("IVM-1").file == "/v/one two.mp4" && !back.at("IVM-1").loop &&
            back.at("IVM-1").many == 160 && back.at("IVM-1").speed == 40 && back.at("IVM-1").behind == kBlack && !back.at("SAM-1").on,
        "each monitor's, there and back");
  const Choice bad = parse("k\t1\t9999\tnothing\t\t1\t5\t9000\t77").at("k");
  CHECK(bad.mode == "bubbles" && bad.after == 240 && bad.many == kLeast && bad.speed == kMost && bad.behind < kBehinds, "what is not valid, to its limits");
  CHECK(elegant() == 5 && find("cats") && !find("cats")->elegant && folkOf("cats") == 3 && folkOf("bubbles") == 0 && !find("../x"), "the elegant ones, and the others");
  CHECK(find("retro") && !find("retro")->elegant && !find("retro")->covers && folkOf("retro") == 0 && folkOf("toast") == 6,
        "the retro toasters: downloaded, over the windows, a drawing alone; XScreenSaver's stay as they were");
  {   /* (2.0) KDE's lock and screen, connected */
    const KdeIdle d = parseKdeIdle("", "", KdeIdle{});
    CHECK(d.lockOn && d.dimOn && d.offOn && sameMinutes(d.lock, 5) && sameMinutes(d.dim, 5) && sameMinutes(d.off, 10), "KDE as it comes: lock and dim at 5, screen off at 10");
    const KdeIdle k = parseKdeIdle("[Daemon]\nAutolock=false\nTimeout=78\n[Greeter]\nTimeout=1\n",
                                   "[AC][Display]\nTurnOffDisplayIdleTimeoutSec=900\nDimDisplayWhenIdle=false\n[Battery][Display]\nTurnOffDisplayIdleTimeoutSec=60\n", d);
    CHECK(!k.lockOn && sameMinutes(k.lock, 78) && sameMinutes(k.off, 15) && !k.dimOn && k.offOn, "read from its files: its group only, and on AC");
    const auto c78 = idleChoices(78), c15 = idleChoices(15);
    CHECK(c78.size() == idleMinutes().size() + 1 && std::find(c78.begin(), c78.end(), 78) == std::find(c78.begin(), c78.end(), 60) + 1 && c15 == idleMinutes(),
          "KDE's own minutes (78) shown as they are, in their place");
    const auto f = idleFixes(d, 5);
    CHECK(f.size() == 2 && f[0].what == "lock" && sameMinutes(f[0].minutes, 10) && f[1].what == "dim" && sameMinutes(f[1].minutes, 9) && idleFixes(d, 0).empty() &&
              idleFixes(d, 2).empty(),
          "with the screen saver at 5, KDE's lock goes to 10 and the dimming to 9, before the screen goes off; with none, nothing moves");
    KdeIdle off;
    off.off = 5.0, off.dim = 3.0;
    const auto g = idleFixes(off, 5);
    CHECK(g.size() == 3 && g[1].what == "off" && sameMinutes(g[1].minutes, 10) && sameMinutes(g[2].minutes, 9) && nextAfter(120) == 180, "the screen off too, and the dimming before it");
    const auto steps = idleSteps(78, 5);   /* the arrows: 10 15 30 60 78 120, never */
    CHECK(steps.front() == 10 && steps.back() == 0 && stepIn(steps, 78, 1) == 120 && stepIn(steps, 78, -1) == 60 && stepIn(steps, 120, 1) == 0 && stepIn(steps, 0, -1) == 120 &&
              stepIn(steps, 0, 1) == -1 && stepIn(steps, 10, -1) == -1,
          "the arrows: KDE's 78 among them, never after 2 h, and nothing below the screen saver");
    CHECK(stepIn(steps, 5, 1) == 10 && stepIn(steps, 5, -1) == -1 && stepIn(steps, 45, 1) == 60 && stepIn(steps, 45, -1) == 30 && stepIn({1, 2, 5}, 5, 1) == -1,
          "one that is not among them goes to the nearest on that side");
    Choice x, y, z;
    x.on = true, x.after = 10, y.on = true, y.after = 5, z.on = false, z.after = 1;
    CHECK(firstOn({x, y, z}) == 5 && firstOn({z}) == 0 && lastOn({x, y, z}) == 10 && lastOn({z}) == 0, "the first and the last screen saver that are on");
    KdeIdle lim;   /* lock at 10, screen off at 78: a screen saver may start before 10 */
    lim.lock = 10.0, lim.off = 78.0;
    const std::vector<int> after = minutes();
    CHECK(saverLimit(lim) == 10 && stepIn(after, 5, 1) == 10 && !(stepIn(after, 5, 1) < saverLimit(lim)) && stepIn(after, 2, 1) < saverLimit(lim),
          "«Empieza a los» does not go up to KDE's lock: from 5, its arrow up is blocked");
    lim.lockOn = false;
    CHECK(saverLimit(lim) == 78, "without a lock, up to the screen off");
    lim.offOn = false;
    CHECK(saverLimit(lim) == 0, "with neither, no limit");
  }
  Choice b;
  CHECK(behindOf(b) == kWindows, "(2.2) your windows behind, unless chosen: an elegant one too");
  b.behind = kOwn;
  CHECK(behindOf(b) == kOwn, "or with its own ground, chosen");
  b.behind = kAuto;
  b.mode = "cats";
  CHECK(behindOf(b) == kWindows, "the kittens go about on the windows");
  b.behind = kSystem;
  CHECK(behindOf(b) == kSystem, "or over the system's wallpaper");
  b.mode = "pipes";
  CHECK(behindOf(b) == kOwn && folkOf("pipes") == 5 && !find("pipes")->elegant && find("pipes")->covers, "the pipes cover the screen, though they are downloaded");
  {   /* (2.2) what was chosen behind each scene, kept apart; an old line, without it, is read as before */
    Choice k;
    k.behinds = {{"bubbles", kOwn}, {"toast", kBlack}, {kX, kBlack}};
    const Choice r = parse(lineOf("K", k)).at("K");
    CHECK(behindKept(r, "bubbles") == kOwn && behindKept(r, "toast") == kBlack && behindKept(r, kX) == kAuto && behindKept(r, "snow") == kAuto,
          "the scenes' own, there and back; XScreenSaver's (2.1) is forgotten");
    CHECK(parse("K\t1\t5\txsaver\tflyingtoasters\t1\t100\t100\t1").at("K").mode == "bubbles", "a recorded original of 2.1: the first scene");
    const Choice old = parse("K\t1\t5\tsnow\t\t1\t100\t100\t3").at("K");
    CHECK(old.behind == kSystem && old.behinds.empty(), "a line of 2.1, without them");
    const std::map<std::string, int> onlyCats = {{"cats", kBlack}};
    CHECK(parse("K\t1\t5\tsnow\t\t1\t100\t100\t0\tnothing=2,snow=99,cats=4,=,,stars").at("K").behinds == onlyCats, "only what makes sense");
  }
  {   /* (2.2) who gets out of whose way: the windows, unless what flies is chosen; the pipes always go around */
    Choice k;
    k.mode = "toast";
    CHECK(!goesAround(k), "the toasters: your windows get out of their way, as before");
    k.around = {"toast", "knots"};
    const Choice r = parse(lineOf("K", k)).at("K");
    const std::set<std::string> both = {"knots", "toast"};
    CHECK(r.around == both && goesAround(r), "or they go around them, kept for each scene");
    k.mode = "gears";
    CHECK(!goesAround(k), "each scene, its own");
    k.mode = "pipes", k.around.clear();
    CHECK(goesAround(k), "the pipes always go around");
    const std::set<std::string> onlySolids = {"gears"};
    CHECK(parse("K\t1\t5\tsnow\t\t1\t100\t100\t0\t\tsnow,gears,,nothing,pipes").at("K").around == onlySolids && parse("K\t1\t5\tsnow\t\t1\t100\t100\t0").at("K").around.empty(),
          "only the solids, and nothing in an older line");
  }
  {   /* (2.2) the downloaded ones that GitHub has changed: offered again */
    const std::vector<Entry> list = readIndex(std::string("skeletons 10 ") + std::string(64, 'a') + " x\ngears 10 " + std::string(64, 'b') + " x\ngears.mesh 20 " +
                                              std::string(64, 'c') + "\nbubbles 5 " + std::string(64, 'd') + " x\npipes 7 " + std::string(64, 'e') + " x\n");
    const std::map<std::string, std::string> here = {{"skeletons.spv", std::string(64, 'a')},          /* the same */
                                                     {"gears.spv", std::string(64, 'b')},              /* its drawing the same, */
                                                     {"gears.mesh", std::string(64, '0')},             /* its solids not */
                                                     {"bubbles.spv", std::string(64, '0')}};           /* inside the program: never */
    const std::set<std::string> got = changedOf(list, [&](const std::string &n) { const auto it = here.find(n); return it == here.end() ? std::string() : it->second; });
    CHECK(got == std::set<std::string>{"gears"}, "a changed one is offered again; the same, the not downloaded (pipes) and those inside the program are not");
  }
  {   /* (2.6.27) what a screen saver takes from its monitor's wallpaper: with a video as wallpaper, «the wallpaper» is that video */
    wallpaper::Choice video, sbs, relief, off, nameless;
    video.on = true, video.mode = wallpaper::kVideo, video.file = "/v/Reef.mp4", video.loop = false;
    sbs = video, sbs.file = "/v/Reef 3D SBS.mp4", sbs.loop = true;
    relief = video, relief.mode = wallpaper::kRelief;
    off = video, off.on = false;
    nameless = video, nameless.file.clear();
    Choice scene;
    scene.on = true, scene.mode = "bubbles", scene.behind = kSystem, scene.loop = true;
    const Media behind = mediaOf(scene, video);
    CHECK(behindShown(scene) == kSystem && behind.own.empty() && behind.backdrop == video.file && behind.video() == video.file,
          "a scene with the wallpaper behind it has the wallpaper's video there, not the picture Plasma had before it");
    CHECK(!behind.loop && !behind.stereo && behind.relief(), "that video plays as the wallpaper does (here, once) and, with one image, has its relief");
    CHECK(mediaOf(scene, off).video().empty() && mediaOf(scene, relief).video().empty() && mediaOf(scene, nameless).video().empty() &&
              mediaOf(scene, wallpaper::Choice{}).video().empty() && !mediaOf(scene, off).relief(),
          "with the screen's own wallpaper, or that one in relief, what is behind is the system's picture");
    const Media two = mediaOf(scene, sbs);
    CHECK(two.backdrop == sbs.file && two.stereo && two.loop && !two.relief(), "a video of two images goes behind as one image, without relief");
    bool onlyWallpaper = true;
    for (int b : {(int)kAuto, (int)kWindows, (int)kOwn, (int)kBlack}) {
      scene.behind = b;
      onlyWallpaper = onlyWallpaper && mediaOf(scene, video).video().empty();
    }
    CHECK(onlyWallpaper, "your windows, its own ground and black have nothing of the wallpaper");
    Choice solids;
    solids.on = true, solids.mode = "toast";
    CHECK(behindOf(solids) == kWindows && behindShown(solids) == kSystem && mediaOf(solids, video).backdrop == video.file,
          "solids that your windows get out of the way of fly over the wallpaper: its video too");
    solids.around = {"toast"};
    CHECK(behindShown(solids) == kWindows && mediaOf(solids, video).video().empty(), "going around your windows, the desktop itself is behind");
    Choice pipes;
    pipes.mode = "pipes", pipes.behind = kSystem;
    CHECK(behindShown(pipes) == kOwn && mediaOf(pipes, video).video().empty(), "the pipes keep the picture's place for themselves");
    Choice asWallpaper;
    asWallpaper.on = true, asWallpaper.mode = kWallpaper, asWallpaper.loop = true;
    const Media own = mediaOf(asWallpaper, video);
    CHECK(behindShown(asWallpaper) == kBlack && own.own == video.file && own.backdrop.empty() && own.loop && own.relief(),
          "«the wallpaper» as the screen saver is the wallpaper's video, with its relief; its loop is the screen saver's");
    CHECK(mediaOf(asWallpaper, sbs).stereo && !mediaOf(asWallpaper, sbs).relief() && mediaOf(asWallpaper, off).own.empty() && mediaOf(asWallpaper, relief).own.empty(),
          "two images are shown as two; without a video as wallpaper there is nothing to play");
    Choice folder;
    folder.on = true, folder.mode = kVideo, folder.file = "/v/Lluvia.mkv", folder.loop = false;
    const Media file = mediaOf(folder, sbs);
    CHECK(file.own == folder.file && !file.loop && !file.stereo && file.relief() && file.backdrop.empty(), "a video of the folder is itself, whatever the wallpaper is");
    folder.file = "/v/Deep sea HSBS.mp4";
    CHECK(mediaOf(folder, video).stereo && !mediaOf(folder, video).relief(), "and two images by its name");
    folder.file.clear();
    CHECK(mediaOf(folder, video).video().empty() && !mediaOf(folder, video).relief(), "none chosen yet: nothing");
    /* the left image of a frame of two, for behind a scene */
    auto frame = [](int w, int h) {
      std::vector<uint8_t> px((size_t)w * h * 4);
      for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) px[((size_t)y * w + x) * 4] = (uint8_t)(10 * y + x);
      return px;
    };
    std::vector<uint8_t> whole = frame(8, 2);
    int w = 8;
    leftImage(whole, w, 2);
    CHECK(w == 4 && whole.size() == 4 * 2 * 4 && whole[0] == 0 && whole[3 * 4] == 3 && whole[4 * 4] == 10 && whole[7 * 4] == 13,
          "two whole images side by side: the left half, as it is");
    std::vector<uint8_t> squeezed = frame(4, 4);
    w = 4;
    leftImage(squeezed, w, 4);
    CHECK(w == 4 && squeezed.size() == 4 * 4 * 4 && squeezed[0] == 0 && squeezed[1 * 4] == 0 && squeezed[2 * 4] == 1 && squeezed[3 * 4] == 1 &&
              squeezed[(3 * 4 + 2) * 4] == 31,
          "two images squeezed into one frame: the left half, stretched back to the frame's width");
    std::vector<uint8_t> tiny = frame(1, 1);
    w = 1;
    leftImage(tiny, w, 1);
    CHECK(w == 1 && tiny.size() == 4, "a frame too small to split is left alone");
    /* its relief behind a scene: in the band the wallpaper has on the desktop, and the scene's figures in front of that band. The solids and
       the layers of the drawings go from 0.05 to 0.93 by themselves (shaders/mesh.vert, head.glsl's layerAt) */
    CHECK(kBackdropNear == desk3d::kBackdropNear, "behind a scene the video keeps the wallpaper's band of depth: the same relief as on the desktop");
    CHECK(backdropDepth(0.0) == 0.0 && backdropDepth(1.0) == kBackdropNear && kBackdropNear < kFigureFar, "the video's nearest point is behind where the figures begin");
    bool inFront = true, inOrder = true;
    for (double d = 0.0; d <= 1.0001; d += 0.05) {
      inFront = inFront && figureDepth(d) > backdropDepth(1.0) && figureDepth(d) <= 1.0 + 1e-9;
      inOrder = inOrder && (d < 0.05 || figureDepth(d) > figureDepth(d - 0.05));
    }
    CHECK(inFront && inOrder && figureDepth(1.0) == 1.0, "every figure, from the farthest to the nearest, is in front of the video and keeps its order");
    CHECK(figureDepth(0.90) - figureDepth(0.05) > 0.5 && kBackdropNear > 0.3, "and both keep most of their depth: neither is squashed flat");
  }
  Choice on;
  on.on = true, on.after = 5;
  CHECK(!starts(on, {299, false, false}) && starts(on, {300, false, false}) && !starts(on, {900, true, false}) && !starts(on, {900, false, true}) && !starts(Choice{}, {900, false, false}), "when it comes out");
  const std::string sha(64, 'a');
  const auto ix = readIndex("cats 100 " + sha + " " + sha + "\n../etc 10 " + sha + "\ntoast 0 " + sha + "\nships 10 short\ngnomes 9999999 " + sha + "\nrodents 7 " + sha);
  CHECK(ix.size() == 2 && ix[0].name == "cats" && ix[0].bytes == 100 && ix[0].sha == sha && ix[1].name == "rodents", "the list of what can be downloaded, only what makes sense");
  CHECK(!isDrawing("") && !isDrawing("<html>not found</html>....") && isDrawing(std::string("\x03\x02\x23\x07", 4) + std::string(16, '\0')) && !isDrawing(std::string("\x03\x02\x23\x07", 4) + std::string(15, '\0')), "what is a drawing");
  if (argc > 1) {   /* those of the repository */
    const std::string dir = argv[1];
    const auto real = readIndex(readAll(dir + "/index"));
    bool whole = true;
    for (const One &o : all()) {
      const Entry *e = nullptr;
      for (const Entry &x : real)
        if (x.name == o.id) e = &x;
      const std::string bytes = readAll(dir + "/" + o.id + ".spv");
      whole = whole && e && bytes.size() == e->bytes && isDrawing(bytes);
      if (o.folk == 6) {   /* and its solids */
        const std::string m = readAll(dir + "/" + o.id + ".mesh");
        bool listed = false;
        for (const Entry &x : real) listed = listed || (x.name == std::string(o.id) + ".mesh" && x.bytes == m.size());
        whole = whole && listed;
      }
    }
    CHECK(whole, "every one is in the repository, as its list says");
    /* (2.6.27) the drawings' and the solids' numbers for a video's relief behind a scene are saver_media.h's */
    char numbers[96], solids[64];
    std::snprintf(numbers, sizeof numbers, "const float kBackdropNear = %.2f, kFigureFar = %.2f;", kBackdropNear, kFigureFar);
    std::snprintf(solids, sizeof solids, "mix(%.2f, 1.0, vNear)", kFigureFar);
    const std::string head = readAll(dir + "/../head.glsl");
    CHECK(head.find(numbers) != std::string::npos && head.find("bool deepBack() { return P.mode.y > 2.1 && P.mode.y < 2.5") != std::string::npos,
          "head.glsl draws the video's relief and the figures with the same numbers");
    CHECK(readAll(dir + "/../../shaders/mesh.vert").find(solids) != std::string::npos && readAll(dir + "/../../shaders/card.vert").find(solids) != std::string::npos,
          "and so do the solids and the windows' pictures");
  }
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
