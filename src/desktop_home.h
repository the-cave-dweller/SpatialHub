#pragma once
#include "attract.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include <memory>
#include <optional>
#include <cstdint>

namespace prefs { struct Juego; }

namespace desktophome {
constexpr int firstCover = 4;
constexpr float gap = 10, pad = 12;
struct Tile { float x, y, w, h; };
enum class List { Installed, Stars, Recent, Hidden, Available, All, Count };
// Existing game sub-actions occupy 0..6. A menu never returns Play.
enum Action { Mode = 1, Profile, Effects, Visibility, Star, Shield, Product, Dismiss, SearchPick, ClearSearch, OpenProvider, RemoveFavourite, ListBase = 20 };
struct ShelfPoint {
  float x = 0, y = 0;   // Logical panel coordinates of the secondary press.
  uint64_t revision = 0;
};
struct Library {
  List list = List::Installed;
  bool lists = false;
  List scope = List::Installed;
  bool editing = false, refined = false;
  int match = -1;
  bool global() const { return scope == List::All; }
  bool needsHistory() const { return lists || scope == List::Available || global(); }
  void search(bool focus, bool query) {
    editing = focus;
    if (!query || editing) refined = false;
    scope = list != List::Hidden && (editing || (query && !refined)) ? List::All : list;
    if (!editing) match = -1;
  }
  void moveMatch(int delta, int count) {
    if (count <= 0) match = -1;
    else if (match < 0) match = delta > 0 ? 0 : count - 1;
    else match = (match + delta + count) % count;
  }
  std::shared_ptr<const std::vector<prefs::Juego>> history;
  std::string game; // Keep the store-qualified identity across asynchronous library refreshes.
  // Rows of the starred games, in the order they were starred. They form the
  // carousel beside the feature while the installed list is shown unfiltered.
  std::vector<int> shelf;
  int shelfFeatured = -1;
  uint64_t revision = 0;
  std::optional<ShelfPoint> shelfMenu;
  bool openShelf(int index, const std::vector<std::string> &ids, ShelfPoint point) {
    // Do not interpret a hit on a previous frame as a different game after a rescan.
    if (modal() || point.revision != revision || index < firstCover || size_t(index) >= ids.size() ||
        std::find(shelf.begin(),shelf.end(),index) == shelf.end() ||
        ids[index].compare(0,5,"pick:") || ids[index].size() <= 5) return false;
    game = ids[index].substr(5);
    shelfMenu = point;
    row = index;
    focus = 0;
    actions = {RemoveFavourite};
    return true;
  }
  int row = -1, focus = 0;
  std::vector<int> actions;
  bool changeList(int action) {
    if (!lists || action < ListBase || action >= ListBase + int(List::Count)) return false;
    list = List(action-ListBase);
    refined = true;
    close();
    return true;
  }
  bool modal() const { return lists || !game.empty(); }
  void close() { lists = false; shelfMenu.reset(); game.clear(); row = -1; focus = 0; actions.clear(); }
  void move(int delta) {
    if (!actions.empty()) focus = (focus + delta + int(actions.size())) % int(actions.size());
  }
  int current() const { return size_t(focus) < actions.size() ? actions[focus] : Dismiss; }
  bool offers(int action) const {
    return action == Dismiss || std::find(actions.begin(), actions.end(), action) != actions.end();
  }
};
inline bool split(float width, float height) { return width >= 740 && height >= 312; }
inline float toolbar(float width) { return width < 672 ? 92.f : 48.f; }
// The feature occupies the first cells of a single scrolling grid.
// Subsequent rows always begin at the left edge, even on filtered lists.
inline bool pinned(int row) { return row > 0 && row < firstCover; }
inline bool belowFeature(float width, float height) { return split(width,height) && height >= 410; }
// With a shelf, the first row beside the feature is kept for it and the
// covers begin on the next one. A narrow panel has no room for it.
inline Tile tile(float width, float height, int index, bool shelf = false) {
  const float w = width - 2*pad, start = toolbar(width), room = height - start - pad;
  const bool wide = split(width,height);
  const float target = std::clamp((room*.5f-30)/1.5f, 134.f, 172.f);
  const int cols = std::max(1, int(std::round((w+gap)/(target+gap))));
  const float pitch = (w+gap)/cols, cellW = pitch-gap;
  const float cellH = std::round(cellW*1.5f)+26;
  const int span = wide ? std::clamp(int(std::round(cols*.30f)),2,3) : cols;
  const float heroW = pitch*span-gap, heroH = wide ? cellH : 220.f;
  // The band of the first row, right of the feature.
  if (index < 0) return {pad+pitch*span, start, std::max(0.f, pitch*(cols-span)-gap), cellH};
  if (belowFeature(width,height)) {
    const float right = pad + pitch*span;
    if (index == 0) return {pad,5,heroW,heroH-5};
    if (index == 1) return {pad,heroH+4,heroW,44};
    if (index == 2) {
      const float l = std::min(184.f, width-pad-right-245);
      return {width-pad-l,0,l,44};
    }
    if (index == 3) return {right,0,163,44};
  }
  if (index == 0) return {pad, start, heroW, heroH};
  const float bar = width < 672 ? 44.f : 0.f;
  const float group = wide ? pad+std::max(245.f, pitch*span) : width < 672 ? pad : pad+245;
  const float lists = std::min(184.f, (width-pad-group)*.42f);
  if (index == 1) return {group, bar, width-pad-lists-group, 44};
  if (index == 2) return {width-pad-lists, bar, lists, 44};
  if (index == 3) return {pad, 0, 163, 44};
  const int k = index-firstCover+(wide ? (shelf && cols > span ? cols : span) : 0);
  return {pad+(k%cols)*pitch, start+(wide ? 0 : heroH+gap)+(k/cols)*(cellH+gap), cellW, cellH};
}
inline Tile shelfBand(float width, float height) { return tile(width,height,-1); }
inline bool shelved(float width, float height, bool shelf) {
  return shelf && split(width,height) && shelfBand(width,height).w > 0;
}

// One jacket of the shelf, relative to the middle of its band. The same
// projection as Console's carousel, scaled so the front jacket is `front` tall.
struct Sleeve { float x, y, w, h, yaw, light, alpha; };
inline Sleeve sleeve(float distance, float front, float reach) {
  constexpr double W = 1070, H = 570;  // Console's stage.
  const double arc = std::clamp(double(distance), -double(reach)-1, double(reach)+1);
  const auto p = attract::inLauncher(arc, W, H, 5, 0), centre = attract::inLauncher(0, W, H, 5, 0);
  const auto depth = [&](const attract::Pose &q) { return 1/(1-q.z/(attract::kEye*H)); };
  const double unit = front/(centre.h*depth(centre)), scale = depth(p)*unit;
  const float edge = std::clamp((reach+.5f-std::abs(distance))*2, 0.f, 1.f);
  return {float(p.x*scale), float(13*std::abs(arc)*unit), float(p.h*scale/1.5), float(p.h*scale),
          float(p.yaw), float(p.light), edge*edge*(3-2*edge)};
}
// Jackets a second the row turns with the pointer `lead` from its middle:
// none within `still`, and gathering speed up to the band's end at `half`.
inline float shelfPace(float lead, float still, float half) {
  const float t = std::clamp((lead - still) / std::max(1.f, half - still), 0.f, 1.f);
  return 4 * t * (.35f + .65f * t);
}
// How many jackets fit on each side of the front one.
// Match the original increasing index order, including half-turn ties
// across a wrap. The viewport reaches at most three jackets on each side.
constexpr int maxShelfReach = 3;
template<class Visit> void shelfCandidates(int count, int reach, float at, Visit visit) {
  if (count <= 0 || !std::isfinite(at)) return;
  reach = std::clamp(reach, 0, maxShelfReach);
  if (count <= 2 * reach + 1) {
    for (int k = 0; k < count; ++k) visit(k);
    return;
  }
  const double middle = std::fmod(double(at), double(count));
  const auto first = int64_t(std::floor(middle)) - reach;
  const auto last = int64_t(std::ceil(middle)) + reach;
  // Visit the wrapped low indices first to preserve pointer hit ordering.
  const auto start = int((first % count + count) % count);
  const auto end = int((last % count + count) % count);
  if (start > end)
    for (int k = 0; k <= end; ++k) visit(k);
  const int limit = start > end ? count : end + 1;
  for (int k = start; k < limit; ++k) visit(k);
}

inline int shelfReach(float width, float front) {
  int reach = 0;
  for (int d = 1; d <= maxShelfReach; ++d) {
    const auto s = sleeve(float(d), front, 3);
    if (s.x + s.w*.5f > width*.5f-6) break;
    reach = d;
  }
  return reach;
}
} // namespace desktophome
