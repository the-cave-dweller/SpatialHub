/* desk_session.h — (2.0, in the making) the running side of Full 3D mode (desk3d.h has the rules): it follows the windows of the 3D screen
   and paints the map of depth the weave takes, in a thread of its own, so that the viewer's loop never waits for the compositor.

   It also finds the videos inside the windows (video_regions.h) and runs the network on each one's part of the screen, in another thread:
   the viewer brings the small copies of the image, of the whole screen to find them and of the part that is due.

   It also looks after the viewer's own window, which covers the whole screen: left out of the captures (or it would see itself, again and
   again), always on top, and never with the focus, which goes back to the window that had it. */
#pragma once

#include "desk3d.h"

#include <atomic>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace desk3d {

struct RevealFrame;
struct SeeThroughFrame;

class Session {
public:
  Session();
  ~Session();
  Session(const Session &) = delete;
  Session &operator=(const Session &) = delete;

  /* the screen to work on, by its connector: the 3D one, or `asked` if it is 3D (`any`, for tests: even if it is not). Empty, with why, if
     there is none */
  static std::string pick(const std::string &asked, bool any, std::string *err);
  /* where that screen is and what it measures, in the desktop's points */
  static bool where(const std::string &connector, Display &screen);

  /* `model`: the depth network for the videos (empty: without it), `gpu`: its card.
     With `placeWindow` false, prepare the capture without moving the viewer or changing its focus. */
  bool start(const std::string &connector, const std::string &model, int gpu, std::string *err, bool placeWindow = true);
  void enablePlacement();
  void stop();

  /* our window is already left out of the captures: from then on the screen can be asked for without seeing itself */
  bool leftOut() const;
  /* the screen is no longer there: the session is over */
  bool screenGone() const;
  /* (2.0) our window is not where the screen starts (KWin moved it): where it has to go back to, in the desktop's points */
  /* (2.4.1) and the size it should have, and where it is now and how large (for the log) */
  bool misplaced(int &x, int &y, int &w, int &h, int seen[4] = nullptr) const;
  /* the map, if it changed since the last call: two bytes per point, as the weave takes it. `w` x `h` is half the screen's own points.
     (3.5.14) `lateMs`: how long the oldest map not taken yet waited for this call */
  bool take(std::vector<uint8_t> &rg, int &w, int &h, std::array<float, 4> &gazeFront, double *lateMs = nullptr);
  /* (3.5.14) a map is there that take() has not given yet */
  bool fresh() const;
  /* (3.5.14) A descriptor that turns readable when a new map is painted or the reveal strips change (an eventfd that lives as
     long as this object), for the viewer's loop to sleep on; drainWake() empties it, before the loop looks at fresh() again */
  int wakeFd() const;
  void drainWake();
  void gazeTilt(bool on);
  std::shared_ptr<const RevealFrame> reveal() const;
  /* (3.6.32) the desktop and how much of it is seen through the windows over it (desk_see_through.h); none = nothing to correct */
  std::shared_ptr<const SeeThroughFrame> seeThrough(std::array<float, 8> &rects) const;
  /* ---- the videos ---- */
  struct Part { int id = 0; float at[4] = {0, 0, 0, 0}; };   /* x, y, width and height, from 0 to 1 of the screen */
  /* a small copy of the whole screen, `side` x `side`, RGBA: about 15 times per second, while the screen changes */
  void look(const std::vector<uint8_t> &rgba, int side);
  /* a video's depth is due: the small copy of that part is for give() */
  bool due(Part &part);
  void give(const Part &part, std::vector<uint8_t> &rgba, int side);

  /* (2.0) where the head is, -1 (left) to 1 (right): KDE's special views (the overview...) turn towards it (desk3d::turnTowards) */
  void head(float side);
  /* «Profundidad en los vídeos», and the wallpaper */
  void choose(const Options &o, int backdrop);
  /* (2.6.17) the settings' depth mode: performance mode (`exp_sin_red`) estimates the wallpaper's and the videos' depth from the
     image; any other mode uses the network, also when the desktop was started in the other one */
  void performance(bool on);
  /* (2.6.17) a mono video screen saver covers the screen (`on`): each new frame (RGBX, w x h; null if none) is offered to the network, which then goes
     to it first, about ten times per second. True when the map to draw changed: `map` side x side, 255 = near; empty when it ends */
  bool saverVideo(bool on, const uint8_t *rgbx, int w, int h, std::vector<uint8_t> &map, int &side);
  /* the screen saver that is out now (screensavers.h; empty = none), in percent how many there are and how fast, and whether it covers the windows */
  void saver(const std::string &id, int many = 100, int speed = 100, bool covers = false);
  /* part of the screen where the wallpaper is seen now, from 0 to 1 */
  double wallpaperSeen() const;
  /* something is at full screen there: nothing goes in front of it */
  bool fullScreen() const;
  bool backgroundPaused() const;
  bool saverPresent() const;
  /* the screen saver's penguins and the like, as its drawing takes them; empty if there are none */
  std::vector<float> folk() const;
  /* (2.2) with a screen saver that does not cover them, the windows of the screen: what goes around them (pipes.h, solids.h) */
  struct Seen {
    float x = 0, y = 0, w = 0, h = 0, near = 0;   /* in widths of the screen, and how near it is */
  };
  std::vector<Seen> windows() const;

  /* for the log: windows on the screen, and maps painted so far and what each one took on average */
  std::string told() const;

private:
  struct Impl;
  std::unique_ptr<Impl> d;
};

}  // namespace desk3d
