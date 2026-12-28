/* face_choice.h — (4.0) which face the tracker follows when the camera sees more than one.

   The detector's surest face was taken on every frame. With two people in front of the screen, or a face on a poster or a
   television behind, the surest one could change from frame to frame, and the pose with it.

   Now the face being followed is kept: among the faces of a frame, the one nearest to where it was last measured, as long
   as it is within kSame eye separations (some 15 cm at any distance) and was measured no longer than kHold seconds ago. A
   new search (nobody followed, or nobody near where they were) takes the nearest and most centred face, among those the
   detector is about as sure of as of its surest: the person sitting in front, not whoever passes behind.

   A frame with a single face is that face, as before. Nothing here refuses a face: a pose too far from the last one is
   still the jump guard's to judge (track.h). */
#pragma once

#include <algorithm>
#include <cmath>

namespace facechoice {

struct Face {
  double x = 0.0, y = 0.0;   /* between the eyes, in the view's pixels */
  double span = 0.0;         /* the eyes' separation, pixels */
  double score = 0.0;        /* the detector's */
};

/* the face being followed, as last measured in this view */
struct Lock {
  bool on = false;
  double x = 0.0, y = 0.0, span = 0.0;
};

inline constexpr double kSame = 2.5, kHold = 3.0, kScoreSlack = 0.15;

inline int choose(const Face *faces, int count, const Lock &lock, double viewWidth, double viewHeight) {
  if (count <= 0) return -1;
  if (count == 1) return 0;
  if (lock.on && lock.span > 1.0) {
    int same = -1;
    double nearest = kSame * lock.span;
    for (int i = 0; i < count; i++) {
      const double d = std::hypot(faces[i].x - lock.x, faces[i].y - lock.y);
      if (d <= nearest) nearest = d, same = i;
    }
    if (same >= 0) return same;
  }
  double surest = 0.0;
  for (int i = 0; i < count; i++) surest = std::max(surest, faces[i].score);
  int best = -1;
  double bestKey = -1.0;
  for (int i = 0; i < count; i++) {
    if (faces[i].score < surest - kScoreSlack) continue;
    const double rx = viewWidth > 1.0 ? (faces[i].x - 0.5 * viewWidth) / (0.5 * viewWidth) : 0.0;
    const double ry = viewHeight > 1.0 ? (faces[i].y - 0.5 * viewHeight) / (0.5 * viewHeight) : 0.0;
    /* the wider apart the eyes, the nearer the face; one at the picture's edge counts a quarter less */
    const double key = faces[i].span * (1.0 - 0.25 * std::min(1.0, rx * rx + ry * ry));
    if (key > bestKey) bestKey = key, best = i;
  }
  return best;
}

}  // namespace facechoice
