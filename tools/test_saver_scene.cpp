/* test_saver_scene.cpp — src/saver_scene.h against the lines each screen-saver driver had before (2.7.7): the plan for every scene and
   «behind» choice, the cards made from windows, and the cards moving, the same numbers as the 2D driver's and the Full 3D one's.
   g++ -std=c++17 -O1 -Isrc tools/test_saver_scene.cpp -o /tmp/test_saver_scene && /tmp/test_saver_scene */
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
  std::printf(failures ? "test_saver_scene: %d failures\n" : "test_saver_scene: all passed\n", failures);
  return failures ? 1 : 0;
}
