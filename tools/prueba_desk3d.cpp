/* prueba_desk3d.cpp — Full 3D mode (src/desk3d.h), without windows or card: where each window goes, how it travels and the map of depth.
   g++ -std=c++17 -O1 -Isrc tools/prueba_desk3d.cpp -o /tmp/desk3d && /tmp/desk3d   */
#include "desk3d.h"
#include "desk_reveal.h"
#include "video_regions.h"

#include <cstdio>
#include <functional>

static int failures = 0;
#define CHECK(c, what)                                         \
  do {                                                         \
    const bool ok_ = (c);                                      \
    if (!ok_) ++failures;                                      \
    std::printf("%s  %s\n", ok_ ? "ok   " : "FAIL ", what);    \
  } while (0)

using namespace desk3d;

int main() {
  {
    const Display screen{"DP-4", true, 90, 50, 400, 300};
    const Window rear{"rear", 105, 90, 200, 210}, front{"front", 60, 100, 170, 190, true};
    const Window third{"third", 180, 0, 150, 200}, panel{"panel", 90, 300, 400, 30, false, true};
    Depths depths;
    depths.now = places({third, rear, front, panel});
    const auto target = revealTarget({third, rear, front, panel}, screen, depths, 1.5);
    CHECK(target && target->rear.uuid == "rear" && target->front.uuid == "front",
          "one rear stream follows the top pair and skips panels");
    CHECK(target && revealTargetForBackdrop({third, rear, front, panel}, screen, depths, 1.5, kMoving) == target,
          "ordinary video keeps a usable top pair");
    if (target) {
      CHECK(target->strips[0] == (std::array<int, 4>{}) && target->strips[1] == (std::array<int, 4>{182, 96, 242, 294}),
            "the right edge includes a small visible reference and the left edge does not cross");
      CHECK(target->strips[2] == (std::array<int, 4>{105, 90, 234, 148}) && target->strips[3] == (std::array<int, 4>{105, 242, 234, 300}),
            "the same capture covers both the top and bottom edges for vertical parallax");
      RevealTarget large = *target;
      large.rear.w = 2560, large.rear.h = 1440;
      CHECK(target->captureHz() == kRevealHz && large.captureHz() == 2, "a 4K window has a lower capture rate than a small window");
      std::vector<uint8_t> bgra(300u * 315 * 4, 0);
      const auto at = [&](int x, int y) { return bgra.data() + ((size_t)y * 300 + x) * 4; };
      at(115, 9)[0] = 9, at(115, 9)[2] = 76, at(115, 9)[3] = 255;
      at(0, 0)[2] = 32, at(0, 0)[3] = 255;
      at(0, 228)[2] = 191, at(0, 228)[3] = 255;
      RevealFrame frame;
      const bool copied = copyReveal(*target, bgra.data(), 300, 315, 1200, 0x34325241u, frame);
      CHECK(copied && frame.strips[1].width == 297 && frame.strips[1].height == 91 &&
                frame.rgba[0] == 76 && frame.rgba[2] == 9 && frame.rgba[3] == 255,
            "the side strip is aligned at fractional scale, transposed and converted from BGRA");
      CHECK(copied && frame.strips[2].width == 194 && frame.strips[2].height == 87 &&
                frame.rgba[frame.strips[2].offset] == 32 && frame.rgba[frame.strips[3].offset] == 191,
            "upper and lower strips preserve distinct original pixels and do not share storage");
      CHECK(copied && frame.rgba[7] == 0 && !copyReveal(*target, bgra.data(), 300, 330, 1200, 0x34325241u, frame),
            "transparent pixels are retained and a popup or unmatched resize invalidates the frame");
      Window moved = front;
      moved.y += 4;
      const auto next = revealTarget({rear, moved}, screen, depths, 1.5);
      CHECK(next && next != target, "moving a window invalidates the capture request even when the rear UUID stays the same");
    }
    const Window wide{"front", 90, 100, 400, 190, true};
    const auto onlyVertical = revealTarget({rear, wide}, screen, depths, 1.5);
    CHECK(onlyVertical && onlyVertical->strips[0][2] == 0 && onlyVertical->strips[1][2] == 0 &&
              onlyVertical->strips[2][2] > 0 && onlyVertical->strips[3][2] > 0,
          "a purely vertical reveal can open a stream without side edges");
    const Window covers{"front", 90, 55, 305, 290, true};
    CHECK(!revealTarget({rear, covers}, screen, depths, 1.5) && !revealTarget({rear}, screen, depths, 1.5),
          "no capture is opened when there is no visible edge of the rear window");
    const Window separate{"separate", 410, 58, 68, 100, true};
    const std::vector<Window> separated{rear, front, separate};
    depths.now = {{"rear", 0.30}, {"front", 0.62}, {"separate", 0.86}};
    const auto deeper = revealTargetForBackdrop(separated, screen, depths, 1.5, kRelief3d);
    CHECK(deeper && deeper->rear.uuid == "rear" && deeper->front.uuid == "front",
          "an unrelated window on top does not stop recovery farther down the stack");
    CHECK(deeper && revealTargetForBackdrop(separated, screen, depths, 1.5, kMoving) == deeper,
          "ordinary video recovers an overlap below an unrelated front window");
    CHECK(!revealTargetForBackdrop({rear, separate}, screen, depths, 1.5, kMoving) &&
              !revealTargetForBackdrop(separated, screen, depths, 1.5, kStereo),
          "disjoint windows need no stream and SBS keeps the top-pair policy");
  }
  {
    desk3d::Wallpaper wall;
    const int side = 32;
    std::vector<uint8_t> reference(side * side * 4, 255);
    for (int y = 0; y < side; ++y)
      for (int x = 0; x < side; ++x) reference[(y * side + x) * 4] = 40 + y * 2;
    std::vector<uint8_t> capture = reference;
    for (int y = 2; y < 9; ++y)
      for (int x = 2; x < 9; ++x) capture[(y * side + x) * 4] = 240;
    wall.look(capture, side, [](int, int) { return true; });
    CHECK(wall.whole(1.0, reference) == reference, "the matched wallpaper reaches the network without the desktop icon");
    std::vector<uint8_t> wrong(side * side * 4, 245);
    CHECK(wall.whole(2.0, wrong) == capture, "a mismatched wallpaper leaves the original capture as the fallback");
    desk3d::WallpaperReference landscape{std::vector<uint8_t>(8 * 4 * 4, 50), 8, 4};
    landscape.rgba[2 * 4] = 128;
    CHECK(landscape.cover(4, 400, 400)[0] == 128, "the reference crops the source to the display's aspect ratio");
  }
  const std::vector<Window> three = {{"a", 0, 0, 800, 600, false, false}, {"b", 400, 200, 800, 600, false, false}, {"c", 900, 100, 600, 500, true, false}};
  auto p = places(three);
  CHECK(p["c"] == kPlane && p["b"] == kFirstBehind && p["a"] < p["b"] && p["a"] > kWallpaper, "the focused one on the plane, the others behind in their order, the wallpaper last");
  const auto both = places(three, false, true);
  CHECK(both.at("c") > kPlane && both.at("b") == kPlane && both.at("a") < kPlane,
        "windows can move in opposite directions around an intermediate screen plane");
  auto five = three;
  five[2].active = false;
  five.push_back({"d", 30, 60, 800, 600});
  five.push_back({"e", 50, 80, 800, 600, true});
  const auto layered = places(five, false, true);
  CHECK(layered.at("e") > layered.at("d") && layered.at("d") > layered.at("c") && layered.at("c") == kPlane &&
        layered.at("c") > layered.at("b") && layered.at("b") > layered.at("a"),
        "five windows use two near layers, one stationary layer and two rear layers in stack order");
  auto excluded = three;
  excluded.back().flat = true;
  const auto withExclusion = places(excluded, false, true);
  CHECK(withExclusion.at("c") == kPlane && withExclusion.at("b") < kPlane && withExclusion.at("a") < withExclusion.at("b"),
        "an excluded active application stays flat and background stacking still holds");
  std::vector<Window> other = three;
  other[0].active = true, other[2].active = false;
  p = places(other);
  CHECK(p["a"] == kPlane && p["c"] == kFirstBehind && p["b"] < p["c"], "the focus rules over the stacking: the raised one without it goes behind");
  std::vector<Window> none = three;
  none[2].active = false;
  CHECK(places(none)["c"] == kPlane, "with nothing focused, the top one stays on the plane");
  std::vector<Window> over = three;
  over.push_back({"tip", 0, 0, 100, 50, false, true});
  p = places(over);
  CHECK(p["tip"] == kPlane && p["c"] == kPlane && p["b"] == kFirstBehind, "what is always on top stays on the plane and pushes nobody");
  CHECK(places({}).empty(), "an empty desktop");
  bool falls = true;
  for (int k = 1; k < 30; k++) falls = falls && behind(k + 1) < behind(k) && behind(k) > kLast - 1e-9;
  CHECK(falls && behind(1) == kFirstBehind && behind(0) == kPlane, "thirty windows: each one behind the one before, all in front of the wallpaper");

  Depths d;
  d.step(places(three), 10.0);
  CHECK(std::fabs(d.now["c"] - kPlane) < 1e-9 && std::fabs(d.now["b"] - kFirstBehind) < 1e-9, "they arrive at their places");
  const auto to = places(other);
  double last = d.now["a"], most = 0.0, time = 0.0;
  bool moving = true, back = false;
  while (moving && time < 3.0) {
    moving = d.step(to, 1.0 / 165.0);
    time += 1.0 / 165.0;
    back = back || d.now["a"] < last - 1e-12, most = std::max(most, d.now["a"] - last), last = d.now["a"];
  }
  char t[160];
  std::snprintf(t, sizeof t, "a change of focus travels: %.2f s, %.3f at most in a frame at 165 Hz, without going back", time, most);
  CHECK(!moving && !back && time > 0.15 && time < 0.8 && most < 0.12 && d.now["a"] == kPlane, t);
  auto more = to;
  more["new"] = kPlane;
  d.step(more, 0.0);
  CHECK(d.now["new"] > kFirstBehind && d.now["new"] < kPlane, "a new one comes from just behind its place");
  more.erase("new"), more.erase("b");
  d.step(more, 0.01);
  CHECK(!d.now.count("new") && !d.now.count("b"), "those that were closed are forgotten");

  Depths at;
  at.step(places(three), 10.0);
  std::vector<uint8_t> m;
  paint(three, at, 0, 0, 1920, 1080, 192, 108, m);
  auto px = [&](int x, int y) { return (int)m[(size_t)(y / 10) * 192 + (size_t)(x / 10)]; };
  CHECK(m.size() == 192u * 108u && px(1000, 300) == (int)std::lround(255 * kPlane) && px(700, 400) == (int)std::lround(255 * kFirstBehind) && px(100, 100) == (int)std::lround(255 * behind(2)) && px(1800, 1000) == 0,
        "the map: each one's depth where it is seen, the top one over the others, the wallpaper around");
  paint(three, at, 1920, 0, 1920, 1080, 192, 108, m);
  CHECK(std::all_of(m.begin(), m.end(), [](uint8_t v) { return v == 0; }), "those of another screen are not in this one's");
  const std::vector<Window> out = {{"x", -500, -300, 900, 600, true, false}};
  Depths o;
  o.step(places(out), 10.0);
  paint(out, o, 0, 0, 1920, 1080, 192, 108, m);
  CHECK(px(100, 100) == (int)std::lround(255 * kPlane) && px(600, 100) == 0 && px(100, 400) == 0, "one that leaves the screen is cut");
  paint(out, o, 0, 0, 0, 0, 0, 0, m);
  CHECK(m.empty(), "without a screen, nothing");
  {
    const Display screen{"DP-4", true, 0, 0, 1920, 1080};
    const Window panel{"panel bottom", 700, 1040, 500, 40, false, true, true};
    const Window window{"behind", 440, 940, 440, 140};
    Depths depth;
    depth.now = {{window.uuid, kFirstBehind}, {panel.uuid, kPlane}};
    const int plane = (int)std::lround(255 * kPlane), behind = (int)std::lround(255 * kFirstBehind);
    std::vector<uint8_t> owners;
    auto ownerAt = [&](int x, int y) { return owners[(size_t)(y / 10) * 192 + (size_t)(x / 10)]; };
    paint({window}, depth, 0, 0, 1920, 1080, 192, 108, m, &owners);
    stabilizeDodgePanels({panel}, screen, 192, 108, m, &owners);
    CHECK(ownerAt(720, 1060) == 255 && ownerAt(1100, 1060) == 0,
          "with the dodge panel omitted, its footprint preserves the window versus wallpaper mask for the next capture");
    CHECK(ownerAt(720, 1020) == 255 && ownerAt(1100, 1020) == 0 && ownerAt(720, 1000) == 1,
          "the panel transition suppresses window gaze, preserves wallpaper and leaves the owner intact beyond its reach");
    CHECK(px(720, 1060) == plane && px(1100, 1060) == plane, "a dodge panel has one depth across a window and the wallpaper");
    CHECK(px(720, 1020) > behind && px(720, 1020) < plane && px(720, 1000) == behind && px(1300, 1060) == 0,
          "a dodge panel eases into the nearby window within 24 logical pixels");
    CHECK(px(875, 1000) == behind && px(900, 1000) == 0 && px(875, 970) == behind && px(900, 970) == 0,
          "a vertical window edge crossing a bottom dodge panel keeps its full depth above the transition");
    const auto overlap = m;
    paint({window, panel}, depth, 0, 0, 1920, 1080, 192, 108, m, &owners);
    stabilizeDodgePanels({panel}, screen, 192, 108, m, &owners);
    CHECK(ownerAt(720, 1060) == 255 && ownerAt(1100, 1060) == 255 && ownerAt(1300, 1060) == 0,
          "a visible dodge panel stays foreground across both underlying surfaces and keeps wallpaper outside its bounds");
    CHECK(m == overlap, "the dodge panel depth stays steady when the visibility estimate changes");
  }
  /* ---- only the 3D monitor ---- */
  {
    const Display flat{"DP-7", false, 1920, 0, 1600, 1200}, deep{"DP-4", true, 0, 0, 1920, 1080};
    CHECK(only3D({flat, deep}) == 1 && only3D({deep, flat}) == 0, "with two monitors, only the 3D one");
    CHECK(select3DDisplay({flat, deep}, flat.connector, true) == 1,
          "a saved connector reused by a 2D display recovers the only compatible output");
    CHECK(select3DDisplay({flat, deep}, flat.connector, false) < 0,
          "an explicit output restricts Full 3D to that output");
    Display second = deep;
    second.connector = "DP-8";
    CHECK(select3DDisplay({flat, deep, second}, flat.connector, true) < 0 &&
          select3DDisplay({flat, deep, second}, second.connector, true) == 2,
          "multiple compatible outputs require the saved selection to identify one");
    const std::vector<Display> onlyFlat{flat}, noSize{Display{"DP-4", true, 0, 0, 0, 0}};
    CHECK(only3D(onlyFlat) < 0 && only3D({}) < 0 && only3D(noSize) < 0, "without a 3D monitor it waits");
    std::vector<Window> all = {{"mail", 2000, 100, 800, 600, false, false}, {"code", 100, 100, 900, 700, true, false}, {"term", 800, 300, 700, 500, false, false}};
    Focus f;
    auto on = f.on(all, deep);
    auto depth = [&](const std::vector<Window> &s, const char *u) { return places(s)[u]; };
    CHECK(on.size() == 2 && depth(on, "code") == kPlane && depth(on, "term") == kFirstBehind, "what is on the 2D one is not counted");
    all[1].active = false, all[0].active = true;
    on = f.on(all, deep);
    CHECK(on.size() == 2 && depth(on, "code") == kPlane && depth(on, "term") == kFirstBehind, "working on the 2D one moves nothing on the 3D one");
    all[0].active = false;
    on = f.on(all, deep);
    CHECK(depth(on, "code") == kPlane, "nor does clicking on the wallpaper");
    all[2].active = true;
    on = f.on(all, deep);
    CHECK(depth(on, "term") == kPlane && depth(on, "code") == kFirstBehind, "coming back to the 3D one, the one that takes the focus");
    all[2].active = false, all[0].active = true, all.erase(all.begin() + 2);
    on = f.on(all, deep);
    CHECK(on.size() == 1 && depth(on, "code") == kPlane && f.last.empty(), "the one that had it was closed: the top one");
    all[1].x = 1700;   /* 220 of its 900 stay on the 3D one */
    all[1].active = true, all[0].active = false;
    on = f.on(all, deep);
    CHECK(on.size() == 1 && f.last.empty(), "one that went to the 2D one is seen on the edge, but its focus is the other's");
    const std::vector<Window> games = {{"game2d", 1920, 0, 1600, 1200, true, false}, {"code", 100, 100, 900, 700, false, false}};
    const std::vector<GameWindow> playing{{"game2d", true, Source::Native}};
    Focus g;
    CHECK(!screenOf(g.on(games, deep), playing).game, "a game at full screen on the 2D one does not take the 3D one");
    std::vector<Window> both = {{"game3d", 0, 0, 1920, 1080, true, false}, {"mail", 2000, 100, 800, 600, false, false}};
    const std::vector<GameWindow> here{{"game3d", true, Source::Dlss}};
    Focus b;
    CHECK(screenOf(b.on(both, deep), here).game, "one on the 3D one does");
    both[0].active = false, both[1].active = true;
    CHECK(screenOf(b.on(both, deep), here).game && screenOf(b.on(both, deep), here).source == Source::Dlss, "and goes on having it while one works on the 2D one");
  }

  /* ---- what is chosen in the 3D tab ---- */
  {
    Options o = options({});
    CHECK(o.depth == 100 && o.head == 200 && o.videos && o.bothSides && headLevel(o.head) == 3, "strong movement is the default");
    o = options({{"full3d_profundidad", "150"}, {"full3d_cabeza", "0"}, {"full3d_videos", "no"}});
    CHECK(o.depth == 150 && o.head == 0 && !o.videos, "what serve.conf says");
    CHECK(options({{"full3d_profundidad", "900"}}).depth == kMost && options({{"full3d_profundidad", "x"}}).depth == 100, "out of range and what is not a number");
    CHECK(options({{"full3d_cabeza", "900"}}).head == kMostHead && !options({{"full3d_capas_ambos_lados", "no"}}).bothSides &&
          headLimit(200) == 1.5 && headLimit(250) == 1.8, "new head range keeps old limits and honors an explicit layer preference");
    CHECK(headLevel(0) == 0 && headLevel(50) == 1 && headLevel(100) == 2 && headLevel(250) == 3 &&
          options({{"full3d_cabeza", "137"}}).head == 137, "stored head motion remains exact and its label uses the nearest level");
    CHECK(options({}).headLeadMs == 16 && options({{"exp_anticipacion", "49"}}).headLeadMs == 16,
          "Full 3D defaults to 16 ms regardless of the media anticipation setting");
    CHECK(options({{"full3d_anticipacion", "0"}}).headLeadMs == 0 && options({{"full3d_anticipacion", "21"}}).headLeadMs == 21,
          "Full 3D preserves an explicit off or custom adjustment");
    CHECK(options({{"full3d_anticipacion", "100"}}).headLeadMs == kHeadLeadMax &&
          options({{"full3d_anticipacion", "bad"}}).headLeadMs == 16, "the Full 3D lead respects the supported range");
    Options back;
    CHECK(backdropOf(true, "relief") == kRelief3d && backdropOf(false, "relief") == kPlain && backdropOf(true, "video") == kMoving && backdropOf(true, "x") == kPlain,
          "the wallpaper: the system's, in relief, or a video");
    CHECK(readOrder(order(o), back) && back.depth == 150 && back.head == 0 && !back.videos && !readOrder("nothing", back), "the order there and back");
    o.bothSides = true;
    CHECK(readOrder(order(o), back) && back.bothSides && readOrder("150,0,0", back) && back.bothSides,
          "the layer option can change live and older slider messages keep the current layout");
    o.headLeadMs = 0;
    CHECK(readOrder(order(o), back) && back.headLeadMs == 0 && readOrder("100,200,1,0", back) &&
          !back.bothSides && back.headLeadMs == 0 && readOrder("100,200,1", back) && back.headLeadMs == 0,
          "older live messages leave the current lead unchanged and the new format carries an explicit zero");
    CHECK(!options({}).angularMotion && options({{"full3d_inclinacion", "si"}}).angularMotion,
          "angular motion is a saved opt-in");
    o.angularMotion = true;
    CHECK(readOrder(order(o), back) && back.angularMotion &&
          readOrder("100,200,1,1,16", back) && back.angularMotion &&
          readOrder("100,200,1,1,16,0", back) && !back.angularMotion,
          "live angular motion round-trips and survives orders from older panels");
    CHECK(gain(0.0) == 0.0f && std::fabs(gain(1.0) * kPlane * 3840.0 - 9.98) < 0.01, "as it comes, the wallpaper is at the panel's limit");
  }

  /* ---- the wallpaper in 3D ---- */
  {
    bool over = true;
    for (int k = 1; k < 30; k++) over = over && behind(k, true) > kBackdropNear && behind(k + 1, true) < behind(k, true);
    CHECK(over && behind(0, true) == kPlane && places(three, true)["b"] == kFirstOver, "with one, the windows leave it room behind them");
    Wallpaper wp;
    const int N = 40;
    std::vector<uint8_t> scr((size_t)N * N * 4, 0);
    for (int y = 0; y < N; y++)
      for (int x = 0; x < N; x++) scr[((size_t)y * N + x) * 4] = (uint8_t)(x * 5), scr[((size_t)y * N + x) * 4 + 1] = (uint8_t)(y * 5), scr[((size_t)y * N + x) * 4 + 3] = 255;
    auto window = [&](int x0, int x1) { return [=](int x, int) { return x < x0 || x >= x1; }; };
    wp.look(scr, N, window(4, 39));
    CHECK(!wp.due(10.0), "almost all covered: not yet");
    wp.look(scr, N, window(16, 40));
    CHECK(wp.due(10.0), "with enough of it seen, it is due");
    const std::vector<uint8_t> w1 = wp.whole(10.0);
    bool filled = true, kept = true;
    for (int y = 0; y < N; y++)
      for (int x = 0; x < N; x++) {
        const uint8_t *p = &w1[((size_t)y * N + x) * 4];
        filled = filled && p[3] == 255;
        if (x < 4) kept = kept && p[0] == x * 5 && p[1] == y * 5;
      }
    CHECK(filled && kept, "what is seen as it is, and what is not filled with what is around");
    CHECK(!wp.due(11.0) && !wp.due(30.0), "the same one is not asked for again");
    CHECK(!wp.due(10.05, true) && wp.due(10.2, true), "a video's, ten times per second");
    {   /* (2.6.17) a video wallpaper's relief follows the video: each map comes in from what is drawn, over about one map's time */
      CHECK(reliefFadeFor(kMoving) < 0.2 && reliefFadeFor(kRelief3d) == kReliefFade, "a video's maps blend in quickly, a picture's slowly");
      CHECK(performanceDepth("si") && performanceDepth("imagen") && performanceDepth("suelo") && !performanceDepth("no") && !performanceDepth(""),
            "only performance mode goes without the network");
      auto lagAfter = [](double seconds) {
        ReliefFade r;
        int target = 0;
        double worst = 0.0, last = 0.0;
        bool changed = true;
        for (int map = 0; map < 30; map++) {
          target = std::min(255, map * 8);   /* what the video shows moves on */
          std::vector<uint8_t> m(16, (uint8_t)target);
          r.arrive(m);
          bool moved = false;
          for (int tick = 0; tick < 5; tick++) moved = r.advance(0.02, seconds) || moved;
          if (map > 2) changed = changed && moved;
          last = target - r.shown()[0];
          if (map > 10 && map < 25) worst = std::max(worst, last);
        }
        return std::make_pair(worst, changed);
      };
      const auto video = lagAfter(reliefFadeFor(kMoving)), still = lagAfter(reliefFadeFor(kRelief3d));
      CHECK(video.second && video.first < 8.0, "a moving wallpaper's relief is less than one map behind the video");
      CHECK(still.first >= 8.0, "with a picture's fade it would stay a map or more behind");
      ReliefFade r;
      std::vector<uint8_t> a(4, 0), b(4, 200), c(4, 100);
      r.arrive(a);
      CHECK(r.fade == 1.0 && r.shown() == std::vector<uint8_t>(4, 0), "the first map at once");
      r.arrive(b);
      r.advance(0.075, 0.15);
      const int half = r.shown()[0];
      r.arrive(c);
      CHECK(half > 80 && half < 120 && r.shown()[0] == half, "a new map starts from what is drawn, not from the last target");
      for (int k = 0; k < 10; k++) r.advance(0.02, 0.15);
      CHECK(r.shown() == std::vector<uint8_t>(4, 100), "and ends on it");
      {   /* (2.6.17) a mono video screen saver's frame, for the network */
        const int fw = 8, fh = 4;
        std::vector<uint8_t> frame((size_t)fw * fh * 4, 0);
        for (int y = 0; y < fh; y++)
          for (int x = 0; x < fw; x++) frame[((size_t)y * fw + x) * 4] = (uint8_t)(x * 30), frame[((size_t)y * fw + x) * 4 + 1] = (uint8_t)(y * 60);
        std::vector<uint8_t> sq;
        sampleSquare(frame.data(), fw, fh, 4, sq);
        bool right = sq.size() == 4 * 4 * 4;
        for (int y = 0; y < 4 && right; y++)
          for (int x = 0; x < 4; x++) {
            const uint8_t *p = &sq[((size_t)y * 4 + x) * 4];
            right = right && p[0] == (2 * x + 1) * 8 / 8 * 30 && p[1] == y * 60 && p[3] == 255;
          }
        CHECK(right, "a screen saver's frame goes to the network as a square, every point from its place, opaque");
        CHECK(kSaverVideoEvery <= 0.1 && kSaverVideoHold > kSaverVideoEvery && kSaverPart < 0 && kSaverPart != -1,
              "the screen saver's video asks ten times per second, and the network stays its own between maps");
      }
      std::vector<uint8_t> other(9, 50);
      r.arrive(other);
      CHECK(r.fade == 1.0 && r.shown().size() == 9, "a map of another size, at once");
    }
    wp.look(scr, N, window(0, 0));
    CHECK(wp.due(30.0), "with much more of it seen, again");
    wp.whole(30.0);
    for (uint8_t &c : scr) c = (uint8_t)(c + 90);
    wp.look(scr, N, window(0, 0));
    CHECK(wp.due(40.0), "another picture, again");
    {   /* (2.0) made with most of it in sight: a little more seen, or a little changed, is not another map */
      Wallpaper w2;
      std::vector<uint8_t> pic = scr;
      w2.look(pic, N, window(30, 40));
      CHECK(w2.due(10.0), "three quarters in sight: due");
      w2.whole(10.0);
      w2.look(pic, N, window(36, 40));
      CHECK(!w2.due(20.0) && !w2.due(60.0), "a tenth more seen: not again");
      for (int k = 0; k < 40; k++) pic[(size_t)k * 4] = (uint8_t)(pic[(size_t)k * 4] + 60);
      w2.look(pic, N, window(36, 40));
      CHECK(!w2.due(60.0), "an icon that changes: not again");
      for (uint8_t &c : pic) c = (uint8_t)(c + 90);
      w2.look(pic, N, window(36, 40));
      CHECK(w2.due(60.0), "another wallpaper: again");
    }
    {   /* (2.0) the special views: a card that turns towards the head */
      std::vector<uint8_t> m((size_t)40 * 10, 30), still = m;
      turnTowards(still, 40, 10, 0.0, 1.0);
      CHECK(still == m, "without the effect, nothing");
      std::vector<uint8_t> mid = m;
      turnTowards(mid, 40, 10, 1.0, 0.0);
      const uint8_t plane = (uint8_t)std::lround(255.0 * kPlane);
      CHECK(std::abs(mid[0] - plane) <= 1 && std::abs(mid[39] - plane) <= 1, "the head in the middle: flat, on the plane");
      turnTowards(m, 40, 10, 1.0, 1.0);
      CHECK(m[0] > plane + 40 && m[39] < plane - 40 && m[400 - 1] == m[39], "the head to the right: its side goes back, the other comes forward");
    }
    std::vector<uint8_t> netMap(16 * 16), gr;
    for (int k = 0; k < 256; k++) netMap[(size_t)k] = (uint8_t)(k % 16 * 17);
    groundOf(netMap, 16, 64, 36, 1.0, gr);
    CHECK(gr[0] == 0 && gr[63] == (uint8_t)std::lround(255 * kBackdropNear) && gr[40] > gr[20], "its relief, from the wallpaper's depth to where the windows begin");
    Depths dg;
    dg.step(places(three, true), 10.0);
    std::vector<uint8_t> mg;
    paint(three, dg, 0, 0, 1920, 1080, 64, 36, mg, nullptr, nullptr, &gr);
    CHECK(mg[35 * 64 + 60] == gr[35 * 64 + 60] && mg[10 * 64 + 40] == (uint8_t)std::lround(255 * kPlane), "behind the windows, and only there");
  }

  /* ---- what KWin draws out of its place ---- */
  {
    Moves mv;
    std::vector<Window> st = three;
    CHECK(!mv.step(st, 1.0), "nothing has moved");
    st[2].x += 30;
    CHECK(mv.step(st, 2.0) && mv.loose.size() == 1 && mv.loose["c"] == kDragReach, "an ordinary drag gets a narrow edge margin");
    CHECK(!mv.step(st, 2.01) && mv.loose["c"] == kDragReach, "a held margin does not request another paint");
    CHECK(mv.step(st, 2.0 + kDragHold + kDragOut / 2) && mv.loose["c"] > 0.0 && mv.loose["c"] < kDragReach &&
          mv.step(st, 2.12) && mv.loose.empty() && !mv.step(st, 2.13), "a stopped drag fades out quickly and paints once to clear the margin");
    st[2].x += 30;
    mv.step(st, 9.0);
    Depths dl;
    dl.step(places(st), 10.0);
    std::vector<uint8_t> hard, soft;
    paint(st, dl, 0, 0, 1920, 1080, 960, 540, hard);
    paint(st, dl, 0, 0, 1920, 1080, 960, 540, soft, nullptr, &mv.loose);
    const int row = 320;   /* y = 640: under the two others, beside c there is only the wallpaper */
    bool inside = true;
    for (int y = 60; y < 290; y++) inside = inside && soft[(size_t)y * 960 + 600] == hard[(size_t)y * 960 + 600];
    const bool outside = soft[(size_t)row * 960 + 940] == 0;
    CHECK(inside && outside, "inside it and far from it nothing changes");
    const size_t near = (size_t)200 * 960 + 786, far = (size_t)200 * 960 + 800;
    CHECK(soft[near] > hard[near] && soft[near] < soft[(size_t)200 * 960 + 700] && soft[far] == hard[far], "the drag margin fades near the edge and leaves farther pixels alone");
    CHECK(mv.step(st, 9.01, true) && mv.loose["c"] == kLooseReach && !mv.step(st, 9.50, true), "wobbly windows retain their larger margin without repeated paints");
    paint(st, dl, 0, 0, 1920, 1080, 960, 540, soft, nullptr, &mv.loose);
    CHECK(soft[far] > hard[far], "the wider margin covers more of the wobbly window");
    st[2].w += 40;
    CHECK(!mv.step(st, 9.51) && mv.loose["c"] == kLooseReach, "resize animations keep the larger margin even without wobbly windows");
    Moves scaled;
    std::vector<Window> zen{{"zen", 600, 496, 1368, 917, true}};
    scaled.step(zen, 1.0);
    zen[0].x += 150;
    zen[0].h = 916;
    CHECK(scaled.step(zen, 1.01) && scaled.loose["zen"] == kDragReach, "fractional rounding during a drag keeps the narrow margin");
    zen[0].x += 150;
    zen[0].h = 917;
    CHECK(!scaled.step(zen, 1.02) && scaled.loose["zen"] == kDragReach, "returning to the previous rounded height keeps the narrow margin");
    zen[0].h++;
    scaled.step(zen, 1.03);
    zen[0].h++;
    CHECK(scaled.step(zen, 1.04) && scaled.loose["zen"] == kLooseReach, "a slow resize still accumulates past the rounding tolerance");
    std::vector<uint8_t> f = hard;
    flatten(f, 0.0);
    CHECK(f == hard, "not flat");
    flatten(f, 1.0);
    CHECK(std::all_of(f.begin(), f.end(), [](uint8_t v) { return std::abs((int)v - (int)std::lround(255 * kPlane)) <= 1; }), "flat: all on the plane");
    CHECK(flattens("overview") && flattens("cube") && !flattens("wobblywindows") && !flattens("blur"), "the effects that take the windows out of their place");
    CHECK(flattens("magiclamp") && !flattens("slideback"), "Magic Lamp uses one surface while warping the window to the taskbar");
  }

  /* ---- what each game has chosen ---- */
  CHECK(ofGame(true, "nativa", true) == Source::Native && ofGame(true, "dlss", true) == Source::Dlss && ofGame(true, "neural", true) == Source::Neural && ofGame(true, "oem", true) == Source::Oem &&
            ofGame(true, "rendimiento", true) == Source::Performance && ofGame(true, "", true) == Source::Native,
        "a game goes with the depth that is chosen for it");
  CHECK(ofGame(false, "nativa", true) == Source::Flat && ofGame(false, "oem", true) == Source::Flat, "one in 2D stays in 2D");
  CHECK(ofGame(true, "nativa", false) == Source::Neural && ofGame(true, "dlss", false) == Source::Neural && ofGame(true, "oem", false) == Source::Flat, "without its own depth, the network; the OEM one, nothing");
  {
    std::vector<Window> g = three;
    const std::vector<GameWindow> in{{"c", false, Source::Native}}, full{{"c", true, Source::Dlss}}, other{{"b", true, Source::Dlss}};
    CHECK(!screenOf(g, in).game && screenOf(g, full).game && screenOf(g, full).source == Source::Dlss && screenOf(g, full).window == "c" && !screenOf(g, other).game, "at full screen and with the focus the screen is the game's, with its own; in a window, or without the focus, the desktop");
    g[2].active = false, g[0].active = true;
    CHECK(!screenOf(g, full).game, "on leaving it, the desktop comes back");
  }

  /* ---- a video inside a window ---- */
  {
    const std::vector<Window> two = {{"back", 0, 0, 1920, 1080, false, false}, {"front", 1200, 100, 600, 500, true, false}};
    Depths dd;
    dd.step(places(two), 10.0);
    std::vector<uint8_t> vid(64 * 36);
    for (int y = 0; y < 36; y++)
      for (int x = 0; x < 64; x++) vid[(size_t)y * 64 + x] = (uint8_t)(x < 20 ? 40 : x < 44 ? 128 : 230);
    std::vector<uint8_t> top;
    paint(two, dd, 0, 0, 1920, 1080, 480, 270, m, &top);
    const std::vector<uint8_t> flat = m;
    Content c{"back", 400, 200, 1360, 740, vid.data(), 64, 36, 1.0};
    paintContents(two, dd, {c}, 0, 0, 1920, 1080, 480, 270, m, top);
    auto at = [&](int x, int y) { return (int)m[(size_t)(y / 4) * 480 + (size_t)(x / 4)]; };
    auto was = [&](int x, int y) { return (int)flat[(size_t)(y / 4) * 480 + (size_t)(x / 4)]; };
    CHECK(at(880, 470) == was(880, 470) && at(600, 470) < was(600, 470) - 20 && at(1150, 680) > was(1150, 680) + 20, "a video: its middle on its window, the near comes out, the far goes in");
    CHECK(at(402, 470) == was(402, 470) || std::abs(at(402, 470) - was(402, 470)) < 3, "at its edge it is back at its window's depth");
    CHECK(at(1300, 300) == was(1300, 300) && at(1300, 300) == (int)std::lround(255 * kPlane), "what covers it is not touched");
    CHECK(at(200, 900) == was(200, 900), "nor what is around it");
    m = flat, c.amount = 0.5;
    paintContents(two, dd, {c}, 0, 0, 1920, 1080, 480, 270, m, top);
    const int half = at(600, 470);
    m = flat, c.amount = 0.0;
    paintContents(two, dd, {c}, 0, 0, 1920, 1080, 480, 270, m, top);
    CHECK(half < was(600, 470) && m == flat, "it comes and goes little by little");
    c.amount = 1.0, c.map = nullptr;
    paintContents(two, dd, {c}, 0, 0, 1920, 1080, 480, 270, m, top);
    CHECK(m == flat, "without a map, nothing");
  }

  {
    using namespace videoregions;
    Finder moved;
    moved.regions.push_back({"w", {0.2, 0.2, 0.5, 0.5}, true, 0.0, 0.0, {0.1, 0.1, 0.6, 0.6}});
    moved.follow({"w"}, {{0.3, 0.2, 0.8, 0.7}});
    CHECK(std::fabs(moved.regions[0].box.x0 - 0.4) < 1e-9 && std::fabs(moved.regions[0].box.y1 - 0.6) < 1e-9, "a window that moves takes its video along");
    moved.follow({"w"}, {{0.3, 0.2, 0.9, 0.7}});
    CHECK(std::fabs(moved.regions[0].box.x0 - 0.4) < 1e-9, "one that changes size does not: it is looked for again");
  }

  /* ---- telling the videos ---- */
  {
    using namespace videoregions;
    const int W = 480, H = 270;
    const std::vector<std::string> names = {"browser", "editor"};
    const std::vector<Box> boxes = {{0.05, 0.05, 0.75, 0.95}, {0.60, 0.40, 0.98, 0.98}};
    unsigned seed = 7;
    auto rnd = [&] { return seed = seed * 1103515245u + 12345u, (int)((seed >> 16) & 255); };
    /* a page with text that stands still; `draw` paints what changes over it */
    auto play = [&](double seconds, const std::function<void(std::vector<uint8_t> &, double)> &draw, Finder &f, double &now, const std::vector<std::string> &paused = {}) {
      std::vector<uint8_t> page((size_t)W * H);
      for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) page[(size_t)y * W + x] = (uint8_t)(((x / 3 + y / 5) % 4) ? 235 : 60);
      for (double end = now + seconds; now < end; now += 1.0 / 15.0) {
        std::vector<uint8_t> g = page;
        draw(g, now);
        f.look(g.data(), W, H, seenIn(W / kCell, H / kCell, boxes), names, boxes, paused, now);
      }
    };
    auto film = [&](std::vector<uint8_t> &g, double t, int x0, int y0, int x1, int y1, double still = 0.0) {   /* moving blobs; `still`: the bottom part that does not move */
      for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
          const bool moves = y < y1 - still * (y1 - y0);
          const double s = moves ? t : 0.0;
          g[(size_t)y * W + x] = (uint8_t)(128 + 90 * std::sin(0.11 * x + 5.0 * s) * std::cos(0.09 * y - 4.0 * s));
        }
    };
    Finder f;
    double now = 0.0;
    play(1.2, [&](std::vector<uint8_t> &g, double t) { film(g, t, 64, 40, 256, 148); }, f, now);
    CHECK(std::none_of(f.regions.begin(), f.regions.end(), [](const Region &r) { return r.sure; }), "a second of movement is not a video yet");
    play(2.5, [&](std::vector<uint8_t> &g, double t) { film(g, t, 64, 40, 256, 148); }, f, now);
    const Box want{64.0 / W, 40.0 / H, 256.0 / W, 148.0 / H};
    CHECK(f.regions.size() == 1 && f.regions[0].sure && f.regions[0].window == "browser" && overlap(f.regions[0].box, want) > 0.85, "a video in a page: found, in its place and of its window");
    play(3.0, [](std::vector<uint8_t> &, double) {}, f, now);
    CHECK(f.regions.size() == 1 && f.regions[0].sure, "a still shot does not lose it");
    play(3.0, [](std::vector<uint8_t> &, double) {}, f, now, {"browser"});
    CHECK(f.regions.size() == 1, "nor does pausing it, while the player says so");
    play(5.0, [](std::vector<uint8_t> &, double) {}, f, now);
    CHECK(f.regions.empty(), "ended, it is forgotten");

    Finder half;
    now = 0.0;
    play(2.0, [&](std::vector<uint8_t> &g, double t) { film(g, t, 64, 40, 256, 148, 0.5); }, half, now);
    play(4.0, [&](std::vector<uint8_t> &g, double t) { film(g, t, 64, 40, 256, 148); }, half, now);
    CHECK(half.regions.size() == 1 && overlap(half.regions[0].box, want) > 0.85, "with half of it still at first, the box grows to the whole");

    Finder type;
    now = 0.0;
    play(6.0, [&](std::vector<uint8_t> &g, double t) {
      for (int y = 60; y < 68; y++)
        for (int x = 80; x < 80 + (int)(t * 10) % 140; x++) g[(size_t)y * W + x] = (uint8_t)rnd();
      for (int y = 200; y < 216; y++)
        for (int x = 300; x < 316; x++) g[(size_t)y * W + x] = (uint8_t)rnd();   /* a spinner */
    }, type, now);
    CHECK(std::none_of(type.regions.begin(), type.regions.end(), [](const Region &r) { return r.sure; }), "typing and a spinner are not videos");

    Finder scroll;
    now = 0.0;
    for (int k = 0; k < 4; k++) {
      play(1.0, [&](std::vector<uint8_t> &g, double t) {
        for (int y = 20; y < 250; y++)
          for (int x = 30; x < 350; x++) g[(size_t)y * W + x] = (uint8_t)(((x / 3 + (y + (int)(t * 300)) / 5) % 4) ? 235 : 60);
      }, scroll, now);
      play(1.5, [](std::vector<uint8_t> &, double) {}, scroll, now);
    }
    CHECK(std::none_of(scroll.regions.begin(), scroll.regions.end(), [](const Region &r) { return r.sure; }), "nor is scrolling a page, one second each time");

    Finder covered;
    now = 0.0;
    play(4.0, [&](std::vector<uint8_t> &g, double t) { film(g, t, 296, 116, 460, 250); }, covered, now);
    CHECK(covered.regions.size() == 1 && covered.regions[0].window == "editor" && covered.regions[0].box.x0 >= boxes[1].x0 - 1e-9, "what is seen is of the window on top, and does not leave it");

    Finder whole;
    now = 0.0;
    play(4.0, [&](std::vector<uint8_t> &g, double t) { film(g, t, 288, 112, 470, 264); }, whole, now);
    CHECK(whole.regions.size() == 1 && whole.regions[0].box.x1 == boxes[1].x1 && whole.regions[0].box.y0 == boxes[1].y0, "one that fills its window takes it whole");

    /* another window in front, leaving a strip on each side */
    const std::vector<std::string> three2 = {"player", "over"};
    const std::vector<Box> strips = {{0.20, 0.20, 0.70, 0.80}, {0.27, 0.18, 0.63, 0.84}};
    auto cover = [&](Finder &fi, double &t0, double seconds, bool covered2) {
      const std::vector<Box> now2 = covered2 ? strips : std::vector<Box>{strips[0], {0.80, 0.80, 0.95, 0.95}};
      for (double end = t0 + seconds; t0 < end; t0 += 1.0 / 15.0) {
        std::vector<uint8_t> g((size_t)W * H, 220);
        film(g, t0, 96, 54, 336, 216);
        if (covered2)
          for (int y = 49; y < 227; y++)
            for (int x = 130; x < 302; x++) g[(size_t)y * W + x] = 30;
        fi.look(g.data(), W, H, seenIn(W / kCell, H / kCell, now2), three2, now2, {}, t0);
      }
    };
    Finder side;
    now = 0.0;
    cover(side, now, 4.0, true);
    CHECK(side.regions.size() == 1 && side.regions[0].sure && overlap(side.regions[0].box, strips[0]) > 0.85, "one that another window covers in the middle is told by its two sides");
    Finder later;
    now = 0.0;
    cover(later, now, 4.0, false);
    cover(later, now, 8.0, true);
    CHECK(later.regions.size() == 1 && later.regions[0].sure && overlap(later.regions[0].box, strips[0]) > 0.85, "and one that was known goes on being it when it is covered");

    Finder moved;
    now = 0.0;
    play(4.0, [&](std::vector<uint8_t> &g, double t) { film(g, t, 64, 40, 256, 148); }, moved, now);
    const std::vector<Box> elsewhere = {{0.10, 0.10, 0.80, 0.99}, boxes[1]};
    std::vector<uint8_t> blank((size_t)W * H, 200);
    moved.look(blank.data(), W, H, seenIn(W / kCell, H / kCell, elsewhere), names, elsewhere, {}, now);
    CHECK(moved.regions.empty() || !moved.regions[0].sure, "its window moved: it is looked for again");
  }
  std::printf("%s\n", failures ? "THERE ARE FAILURES" : "all ok");
  return failures ? 1 : 0;
}
