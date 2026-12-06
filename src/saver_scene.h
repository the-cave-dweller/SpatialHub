/* saver_scene.h — (2.8.0) what the two screen-saver drivers decide the same way, in one place (the audit's R13). The 2D one
   (src/linux/saver.cpp, `spatialhub screensaver`, a window of its own per screen) and the Full 3D one (inside the desktop viewer,
   vkview.cpp, drawn into the weave) had these lines twice: what a choice shows behind the scene and whether its windows dodge or are
   gone around, the windows' pictures as cards, the cards moving out of the way, the pipes' turn and the folk in the scene's block.
   They are the Backgrounds plugin's logic; the drivers keep what is their own (their window or the weave, their idle and their
   fades). Header-only, no system calls. */
#pragma once

#include <algorithm>
#include <string>
#include <vector>

#include "dodge.h"
#include "pipes.h"
#include "saver_media.h"
#include "scene_pass.h"
#include "screensavers.h"

namespace saverscene {

/* what a choice shows and how it treats the windows */
struct Plan {
  bool isScene = false;      /* a drawing of the list (not a video of the user's) */
  std::string id;            /* the drawing to load: the scene's, or the video player's (screensavers::kX) */
  int folk = 0;              /* screensavers::folkOf(id) */
  int chosenBehind = 0;      /* what was chosen behind it (a video has black) */
  int behind = 0;            /* what is shown behind it (screensavers::behindShown) */
  bool around = false;       /* «Tus ventanas», gone around: they stay where they are (pipes and solids) */
  bool dodging = false;      /* «Tus ventanas» with solids, not gone around: their pictures get out of the way and come back */
  bool covers = false;       /* the screen is covered (anything but the windows behind) */
  bool usesWallpaper = false;   /* it plays the wallpaper's video, or has the system's wallpaper behind */
};
inline Plan plan(const screensavers::Choice &c) {
  Plan p;
  p.isScene = screensavers::find(c.mode) != nullptr;
  p.id = p.isScene ? c.mode : screensavers::kX;
  p.folk = screensavers::folkOf(p.id);
  p.chosenBehind = screensavers::isVideo(c) ? (int)screensavers::kBlack : screensavers::behindOf(c);
  p.around = p.chosenBehind == screensavers::kWindows && screensavers::goesAround(c);
  p.dodging = p.chosenBehind == screensavers::kWindows && screensavers::isSolid(screensavers::folkOf(c.mode)) && !p.around;
  p.behind = screensavers::behindShown(c);
  p.covers = p.behind != screensavers::kWindows;
  p.usesWallpaper = c.mode == screensavers::kWallpaper || p.behind == screensavers::kSystem;
  return p;
}

/* the windows whose pictures are taken: not the desktop's panels */
template <class B>
inline std::vector<std::string> windowIds(const std::vector<B> &boxes) {
  std::vector<std::string> ids;
  for (const B &x : boxes)
    if (x.id.rfind("panel ", 0) != 0) ids.push_back(x.id);
  return ids;
}
/* each window that has a picture becomes a card where it is now, on a screen of w x h pixels; `pics` point into `shots` */
template <class B, class Shot>
inline void cardsOf(const std::vector<B> &boxes, const std::vector<Shot> &shots, int w, int h, std::vector<dodge::Card> &cards,
                    std::vector<ScenePass::Card> &drawn, std::vector<ScenePass::Picture> &pics) {
  const double ratio = (double)h / (double)std::max(1, w);
  for (const B &x : boxes)
    for (const Shot &s : shots)
      if (s.id == x.id) {
        dodge::Card d;
        d.home = d.at = d.goal = {x.x * w, x.y * w, x.w * w, x.h * w};
        cards.push_back(d);
        ScenePass::Card c;
        c.picture = (int)pics.size();
        c.rect[0] = x.x, c.rect[1] = (float)(x.y / ratio), c.rect[2] = x.w, c.rect[3] = (float)(x.h / ratio);
        drawn.push_back(c);
        pics.push_back({s.w, s.h, s.rgba.data()});
      }
}
/* the cards out of the way of what comes (or back home when `going`), and where they are drawn; the one on top a little nearer */
inline void moveCards(std::vector<dodge::Card> &cards, std::vector<ScenePass::Card> &drawn, const std::vector<dodge::Threat> &threats, int w,
                      int h, double dt, double now, bool going) {
  static const std::vector<dodge::Threat> kNothing;
  dodge::step(cards, going ? kNothing : threats, w, h, dt, now, going);
  for (size_t k = 0; k < cards.size() && k < drawn.size(); k++) {
    const dodge::Rect &r = cards[k].at;
    drawn[k].rect[0] = (float)(r.x / w), drawn[k].rect[1] = (float)(r.y / h), drawn[k].rect[2] = (float)(r.w / w), drawn[k].rect[3] = (float)(r.h / h);
    drawn[k].far = 60.0f - 0.4f * (float)k, drawn[k].amount = 1.0f;
  }
}
/* one turn of the pipes, at the choice's speed and how many */
inline void stepPipes(pipes::Field &tubes, double dt, int many, int speed) {
  tubes.step(dt * speed / 100.0, 7.0, std::max(1, 4 * many / 100), (size_t)std::max(60, 420 * many / 100));
}
/* the folk (penguins, skeletons…) into the scene's block: four numbers each, an unused one marked with -1 */
inline void putFolk(SceneBlock &b, const std::vector<float> &folk) {
  for (size_t k = 0; k < 24 * 4; k++) b.folk[k] = k < folk.size() ? folk[k] : (k % 4 == 2 ? -1.0f : 0.0f);
}

}  // namespace saverscene
