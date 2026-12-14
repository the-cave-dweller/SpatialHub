/* depth_pick.h — which of a game's depth buffers holds the scene, and when in the frame to copy it, for a hook inside
   the game that sees its draw calls (the DirectX hook, src/windows/dx; docs/PORT-WINDOWS.md, M5).

   A game draws into several depth surfaces in a frame: shadow maps (square, often 2048 or 4096), cube faces and
   reflection probes, the scene at the render resolution (the back buffer's, or a fraction of it under DLSS, FSR or a
   dynamic resolution), sometimes a second pass for the weapon or the HUD's 3D models that clears the scene's depth
   first. The Vulkan layer on Linux takes the depth the game hands DLSS, or the most used depth buffer (capa/protocolo.h,
   `origen` 1); this is the same idea with more evidence, scored per frame:
     - the work: the vertices drawn with the surface bound, and each draw call as kDrawWeight vertices more (a game
       that instances draws few vertices per call);
     - its size against the back buffer (sizeFit): the same size, or the same shape at a render scale, is the scene;
       another shape is a shadow map or a probe;
     - multisampled surfaces are left out (D3D11 cannot resolve depth; a copy would need a shader per sample count),
       and 16-bit ones count a little less (shadow maps often are);
     - the clears: the draws between two clears of a surface form a segment, and the copy is taken at the end of the
       heaviest one: before the clear that ends it, or at the present when nothing clears it after (ReShade's «copy
       before clear» idea). A game that clears the scene's depth for its weapon gets the scene's, not the weapon's;
     - reversed Z: the value the surface is cleared to (0 is a reversed-Z far plane, 1 a normal one), voted over the
       frames, so the readers know which way is near (the viewer's own readers also guess it from the picture). A frame
       whose clears the hook does not see (D3D11's runtime puts its own ClearDepthStencilView back in the vtable) votes
       with the depth tests drawn into the surface instead: GREATER is reversed Z, LESS a normal one.
   A pick only changes when another surface scores kSwitchRatio times more for kSwitchFrames frames in a row, so a menu
   or a loading screen does not throw the 3D around, and a pick with no draws for kDropFrames frames is let go.

   The frame's order. With D3D11 the hook sees the calls in the order the card runs them, so `clear` can say «copy now».
   With D3D12 the calls are recorded into command lists that run later: the hook replays each list's events into the
   tracker when the list is executed (to score), and decides a copy while recording with ListRule (below).

   Pure: no DirectX and no system calls. tools/test_depth_pick.cpp walks it on Linux. */
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace depthpick {

enum class Format : uint8_t { Unknown, D16, D24S8, D32, D32S8 };

constexpr double kDrawWeight = 64.0;
constexpr double kSwitchRatio = 1.5;
constexpr int kSwitchFrames = 4;
constexpr int kDropFrames = 30;
constexpr int kForgetFrames = 600;   /* a surface not drawn into for so long leaves the list */
constexpr int kVotes = 8;            /* how many frames of clears decide reversed Z */

/* what is known of a depth surface from its creation */
struct Surface {
  uint64_t id = 0;   /* the game's resource (its pointer value) */
  uint32_t width = 0, height = 0;
  uint32_t samples = 1;
  Format format = Format::Unknown;
};

/* the pick for the frame that comes */
struct Choice {
  uint64_t id = 0;   /* 0 = none */
  uint32_t width = 0, height = 0;
  Format format = Format::Unknown;
  bool reversed = false;        /* the far plane at 0 */
  bool reversedKnown = false;   /* some clear said so */
  int copyAtClear = -1;         /* copy before the chosen surface's clear number copyAtClear of the frame; -1: at the present */
  double score = 0.0;
  double bestSegment = 0.0;     /* the work of the heaviest segment, for ListRule */
  bool drawn = false;           /* the last frame drew into it (otherwise its copy would repeat a picture) */
};

/* how well a surface's size fits the back buffer's: 1 the same; 0.85 the same shape at a render scale from a third of
   the width up (DLSS, FSR, dynamic resolution) or up to twice it (supersampling); 0.3 another shape, at least a
   quarter of the width; 0.02 anything else (shadow maps, cube faces, probes) */
inline double sizeFit(uint32_t w, uint32_t h, uint32_t bw, uint32_t bh) {
  if (!w || !h || !bw || !bh) return 0.0;
  if (w == bw && h == bh) return 1.0;
  const double scale = (double)w / bw;
  const double shape = ((double)w / h) / ((double)bw / bh);
  if (shape > 0.98 && shape < 1.02 && scale >= 0.33 && scale <= 2.0) return 0.85;
  if (scale >= 0.25 && scale <= 2.0 && (double)h / bh >= 0.25) return 0.3;
  return 0.02;
}

inline double formatFit(Format f) { return f == Format::D16 ? 0.8 : 1.0; }

/* the heaviest segment of a frame (the draws between two clears): its index, or -1 if it is the last one (nothing
   clears it after, so the copy goes at the present). A tie goes to the later one: the picture the frame ends with */
inline int copySegment(const std::vector<double> &segments) {
  if (segments.empty()) return -1;
  size_t best = 0;
  for (size_t i = 1; i < segments.size(); i++)
    if (segments[i] >= segments[best]) best = i;
  return best + 1 == segments.size() ? -1 : (int)best;
}

class Tracker {
public:
  /* a depth surface the game made, or one seen for the first time (again: its description is updated) */
  void describe(const Surface &s) {
    if (!s.id) return;
    if (Entry *e = find(s.id)) {
      e->s = s;
      return;
    }
    Entry e;
    e.s = s;
    e.segments.assign(1, 0.0);
    entries_.push_back(e);
  }
  /* the game released it */
  void forget(uint64_t id) {
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(), [&](const Entry &e) { return e.s.id == id; }), entries_.end());
    if (bound_ == id) bound_ = 0;
    if (choice_.id == id) choice_ = Choice{}, votes_ = 0;
    if (challenger_ == id) challenger_ = 0, challengerFrames_ = 0;
  }
  /* the size the frame is presented at */
  void backBuffer(uint32_t w, uint32_t h) { bw_ = w, bh_ = h; }
  /* the depth bound for the next draws (0 = none) */
  void bind(uint64_t id) { bound_ = id; }
  /* the depth test the game set while a surface is bound: `greater` true for GREATER or GREATER_EQUAL, false for LESS or
     LESS_EQUAL (other tests do not tell) */
  void depthTest(bool greater) {
    if (Entry *e = find(bound_)) (greater ? e->testsGreater : e->testsLess)++;
  }
  /* a draw with the current binding, of so many vertices (or indices) */
  void draw(uint64_t vertices) {
    if (!bound_) return;
    Entry *e = find(bound_);
    if (!e) return;
    const double w = (double)vertices + kDrawWeight;
    e->draws++, e->work += w;
    e->segments.back() += w;
  }
  /* Before a clear of a depth surface runs. True = copy the chosen surface now, before the clear: the heaviest part of
     the last frame ended here. `clearsDepth` false: a stencil-only clear, which leaves the depth alone */
  bool clear(uint64_t id, float depth, bool clearsDepth = true) {
    if (!clearsDepth) return false;
    Entry *e = find(id);
    if (!e) return false;
    const int index = (int)e->segments.size() - 1;   /* this clear ends segment `index` */
    const bool copy = id == choice_.id && index == choice_.copyAtClear && e->segments.back() > 0.0;
    e->segments.push_back(0.0);
    e->lastClear = depth == 0.0f ? 0 : depth == 1.0f ? 1 : 2;
    return copy;
  }
  /* At the present: score the frame, pick for the next one, and start counting again */
  const Choice &present() {
    Entry *best = nullptr;
    double bestScore = 0.0;
    for (Entry &e : entries_) {
      e.score = score(e);
      if (e.score > bestScore) bestScore = e.score, best = &e;
    }
    Entry *cur = find(choice_.id);
    if (cur && cur->draws == 0) {
      if (++cur->idle >= kDropFrames) cur = nullptr, choice_ = Choice{}, votes_ = 0;
    } else if (cur) {
      cur->idle = 0;
    }
    /* an idle pick scores 0: whatever is drawn instead takes over after kSwitchFrames, as any challenger */
    if (!cur) {
      if (best) adopt(*best);
      challenger_ = 0, challengerFrames_ = 0;
    } else if (best && best != cur && best->score > kSwitchRatio * cur->score) {
      if (challenger_ == best->s.id) challengerFrames_++;
      else challenger_ = best->s.id, challengerFrames_ = 1;
      if (challengerFrames_ >= kSwitchFrames) {
        adopt(*best);
        challenger_ = 0, challengerFrames_ = 0;
      }
    } else {
      challenger_ = 0, challengerFrames_ = 0;
    }
    if (Entry *c = find(choice_.id)) {
      choice_.width = c->s.width, choice_.height = c->s.height, choice_.format = c->s.format;
      choice_.score = c->score;
      choice_.drawn = c->draws > 0;
      if (c->draws > 0) {
        choice_.copyAtClear = copySegment(c->segments);
        choice_.bestSegment = *std::max_element(c->segments.begin(), c->segments.end());
      }
      int vote = c->lastClear == 0 ? 1 : c->lastClear == 1 ? -1 : 0;
      if (c->lastClear == -1 && c->testsGreater != c->testsLess) vote = c->testsGreater > c->testsLess ? 1 : -1;   /* no clear seen */
      if (vote > 0) votes_ = std::min(kVotes, votes_ + 1);
      else if (vote < 0) votes_ = std::max(-kVotes, votes_ - 1);
      choice_.reversed = votes_ > 0;
      choice_.reversedKnown = votes_ != 0;
    }
    for (Entry &e : entries_) {
      if (e.draws == 0) e.unused++;
      else e.unused = 0;
      e.draws = 0, e.work = 0.0, e.lastClear = -1, e.testsGreater = 0, e.testsLess = 0;
      e.segments.assign(1, 0.0);
    }
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                  [&](const Entry &e) { return e.unused > kForgetFrames && e.s.id != choice_.id; }),
                   entries_.end());
    bound_ = 0;
    return choice_;
  }
  const Choice &choice() const { return choice_; }
  size_t surfaces() const { return entries_.size(); }

private:
  struct Entry {
    Surface s;
    uint32_t draws = 0;
    double work = 0.0;
    std::vector<double> segments;
    int lastClear = -1;   /* this frame's last depth clear: 0, 1, 2 another value, -1 none */
    uint32_t testsGreater = 0, testsLess = 0;   /* this frame's depth tests while bound (depthTest) */
    double score = 0.0;
    int idle = 0;         /* frames in a row without draws while chosen */
    int unused = 0;       /* frames in a row without draws */
  };
  Entry *find(uint64_t id) {
    if (!id) return nullptr;
    for (Entry &e : entries_)
      if (e.s.id == id) return &e;
    return nullptr;
  }
  double score(const Entry &e) const {
    if (e.draws == 0) return 0.0;
    if (e.s.samples > 1) return 0.0;
    return e.work * sizeFit(e.s.width, e.s.height, bw_, bh_) * formatFit(e.s.format);
  }
  void adopt(const Entry &e) {
    if (choice_.id != e.s.id) votes_ = 0;
    choice_ = Choice{};
    choice_.id = e.s.id;
  }

  std::vector<Entry> entries_;
  uint64_t bound_ = 0;
  uint32_t bw_ = 0, bh_ = 0;
  Choice choice_;
  uint64_t challenger_ = 0;
  int challengerFrames_ = 0;
  int votes_ = 0;
};

/* D3D12: a copy decided while a command list is recorded. The list's own work on the chosen surface since its last clear
   in that list says whether the surface holds this frame's scene at a clear: copy if it reaches half the heaviest segment
   of the last frame. A frame that ends without such a copy (the scene is drawn in one list and cleared in the next
   frame's first) gets its copy at the next frame's first clear of the surface: the scene one frame late, as the Linux
   layer's most used depth buffer (capa/protocolo.h, `origen` 1). */
struct ListRule {
  /* `workInList`: the list's work on the surface since its last clear in the list. `freshThisFrame`: a copy was already
     recorded this frame. `firstClearOfFrame`: no list has cleared the surface yet this frame. Returns 0 no copy, 1 a copy
     of this frame's scene, 2 a copy of the last frame's (late) */
  static int atClear(double workInList, const Choice &c, bool freshThisFrame, bool firstClearOfFrame, bool freshLastFrame) {
    if (!c.id) return 0;
    if (workInList > 0.0 && workInList >= 0.5 * c.bestSegment) return 1;
    if (firstClearOfFrame && !freshLastFrame && !freshThisFrame && c.drawn) return 2;
    return 0;
  }
};

}  // namespace depthpick
