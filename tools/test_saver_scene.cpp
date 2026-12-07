/* test_saver_scene.cpp — src/saver_scene.h against the lines each screen-saver driver had before (2.7.7): the plan for every scene and
   «behind» choice, the cards made from windows, and the cards moving, the same numbers as the 2D driver's and the Full 3D one's.
   (3.0.46) And the kittens of «cats» (penguins.h, the folk both drivers put in the scene's block) with a maximized window and the panel:
   they peek in from the screen's edges over it, and not with something at full screen.
   g++ -std=c++17 -O1 -Isrc tools/test_saver_scene.cpp -o /tmp/test_saver_scene && /tmp/test_saver_scene */
#include "penguins.h"
#include "saver_scene.h"

#include <cmath>
#include <cstdio>

struct B {
  float x, y, w, h, depth;
  std::string id;
};
struct Shot {
  std::string id;
  int w, h;
  std::vector<uint8_t> rgba;
};

int main() {
  int failures = 0;
  auto check = [&](bool ok, const char *what) {
    if (!ok) std::printf("FAIL %s\n", what), failures++;
  };
  /* the plan: the 2D driver's and the Full 3D driver's own lines, for every scene and every behind */
  int plans = 0;
  for (const auto &sc : screensavers::all())
    for (int behind = (int)screensavers::kAuto; behind <= (int)screensavers::kBehinds; behind++)
      for (int around = 0; around < 2; around++) {
        screensavers::Choice c;
        c.mode = sc.id, c.behind = behind;
        if (around) c.around.insert(sc.id);
        const saverscene::Plan p = saverscene::plan(c);
        /* the 2D driver (saver.cpp, 2.7.7) */
        const int chosenBehind = screensavers::isVideo(c) ? (int)screensavers::kBlack : screensavers::behindOf(c);
        const bool dodging = chosenBehind == screensavers::kWindows && screensavers::isSolid(screensavers::folkOf(c.mode)) && !screensavers::goesAround(c);
        const int shown = screensavers::behindShown(c);
        check(p.dodging == dodging && p.behind == shown && p.covers == (shown != screensavers::kWindows), "2D plan");
        check(p.usesWallpaper == (c.mode == screensavers::kWallpaper || shown == screensavers::kSystem), "uses wallpaper");
        check(p.id == (screensavers::find(c.mode) ? c.mode : std::string(screensavers::kX)), "id");
        /* the Full 3D driver (vkview.cpp, 2.7.7) */
        const bool around3d = chosenBehind == screensavers::kWindows && screensavers::goesAround(c);
        check(p.around == around3d && p.isScene == (screensavers::find(c.mode) != nullptr), "3D plan");
        plans++;
      }
  check(plans > 40, "every scene");

  /* the cards */
  const int W = 3840, H = 2160;
  std::vector<B> boxes = {{0.1f, 0.05f, 0.3f, 0.2f, 0.f, "a"}, {0.5f, 0.1f, 0.2f, 0.25f, 0.f, "panel top"}, {0.6f, 0.2f, 0.3f, 0.1f, 0.f, "b"}};
  const std::vector<std::string> ids = saverscene::windowIds(boxes);
  check(ids.size() == 2 && ids[1] == "b", "panels are left out");
  std::vector<Shot> shots = {{"b", 10, 10, std::vector<uint8_t>(400)}, {"a", 20, 10, std::vector<uint8_t>(800)}};
  std::vector<dodge::Card> cards;
  std::vector<ScenePass::Card> drawn;
  std::vector<ScenePass::Picture> pics;
  saverscene::cardsOf(boxes, shots, W, H, cards, drawn, pics);
  check(cards.size() == 2 && drawn.size() == 2 && pics.size() == 2 && drawn[1].picture == 1 && pics[0].w == 20, "a card per window with a picture");
  /* the 3D driver's first rectangle; after moving, the same rectangle as before in both */
  const double ratio = (double)H / (double)W;
  check(std::fabs(drawn[0].rect[1] - (float)(0.05 / ratio)) < 1e-6f, "first rectangle");
  saverscene::moveCards(cards, drawn, {}, W, H, 0.016, 1.0, false);
  const dodge::Rect r = cards[0].at;
  check(drawn[0].rect[0] == (float)(r.x / W) && drawn[0].rect[3] == (float)(r.h / H) && drawn[1].far == 60.0f - 0.4f && drawn[0].amount == 1.0f,
        "moved as before");
  SceneBlock b;
  saverscene::putFolk(b, {1, 2, 3, 4});
  check(b.folk[2] == 3 && b.folk[6] == -1.0f && b.folk[5] == 0.0f, "folk");

  /* (3.0.46) the kittens that peek, over two minutes: where they are, which way they look and how near, as cats.frag reads them */
  struct Peeks {
    int left = 0, right = 0, outward = 0, inward = 0, wrong = 0;
  };
  const auto peeks = [](const penguins::World &w, int folk, double windowDepth) {
    Peeks n;
    penguins::Troupe t;
    for (int f = 0; f < 60 * 120; f++) {
      const std::vector<float> all = t.step(w, folk, 100, 1.0, 1.0 / 60.0);
      for (size_t k = 0; k + 3 < all.size(); k += 4) {
        const int code = (int)std::floor(all[k + 3]);
        if (!(code & 512) || (code & 128) || all[k + 3] - (float)code < 0.3f) continue;
        const double x = all[k] * w.w, depth = all[k + 2];
        const bool right = (code & 64) != 0, top = (code & 4) != 0, over = depth > windowDepth;
        if (over) n.inward++;
        else n.outward++;
        if (over && !top && x < 2.0 && right) n.left++;
        else if (over && !top && x > w.w - 2.0 && !right) n.right++;
        else if (over) n.wrong++;   /* in front of its window anywhere but at the screen's edge, looking into it */
      }
    }
    return n;
  };
  penguins::World screen;
  screen.w = 2560, screen.h = 1440, screen.floorY = 1396, screen.size = 0.030 * 2560;   /* a panel 44 points tall at the bottom */
  screen.ledges = {{"maximized", 0, 0, 2560, 1396, 0.78}};
  const Peeks maximized = peeks(screen, 3, 0.78);
  std::printf("maximized: %d from the left, %d from the right, %d outward, %d wrong\n", maximized.left, maximized.right, maximized.outward, maximized.wrong);
  check(maximized.left > 300 && maximized.right > 300 && maximized.outward == 0 && maximized.wrong == 0,
        "kittens peek in from both sides of a maximized window, over it");
  screen.ledges = {{"maximized", 0, 44, 2560, 1352, 0.78}};   /* and under a panel at the top */
  const Peeks underTop = peeks(screen, 3, 0.78);
  check(underTop.left > 300 && underTop.right > 300 && underTop.wrong == 0, "also under a panel at the top");
  screen.full = true;
  screen.ledges = {{"game", 0, 0, 2560, 1440, 0.78}};
  const Peeks full = peeks(screen, 3, 0.78);
  check(full.inward == 0 && full.outward == 0, "none over something at full screen");
  screen.full = false;
  screen.ledges = {{"middle", 640, 300, 1280, 800, 0.78}};
  const Peeks middle = peeks(screen, 3, 0.78);
  check(middle.inward == 0 && middle.outward > 300, "a window in the middle: from behind it, as before");
  screen.ledges = {{"tiled", 0, 0, 1280, 1396, 0.78}};
  const Peeks tiled = peeks(screen, 3, 0.78);
  check(tiled.left > 300 && tiled.right == 0 && tiled.wrong == 0 && tiled.outward > 300, "a tiled window: in at the screen's edge, out at its other side");
  screen.ledges = {{"maximized", 0, 0, 2560, 1396, 0.78}};
  const Peeks skeletons = peeks(screen, 4, 0.78);
  check(skeletons.inward == 0, "the skeletons keep to the screen's edge peekers of their own");
  std::printf(failures ? "test_saver_scene: %d failures\n" : "test_saver_scene: all passed\n", failures);
  return failures ? 1 : 0;
}
