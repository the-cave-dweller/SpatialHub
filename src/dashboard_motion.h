#pragma once

#include "pad_dashboard.h"
#include "attract.h"
#include <algorithm>
#include <array>
#include <cstdint>

namespace dashboard {

// Use the same diagonal as the floating carousel. A compact polynomial
// profile reaches zero before either end of the pass, even on the rim.
struct Sheen {
  float position = 0, strength = 0;
  float light(float u, float v) const {
    const float d = (.80f * u + .35f * v - position) * 4.25f;
    const float broad = std::max(0.f, 1 - d * d);
    const float core = std::max(0.f, 1 - 6 * d * d);
    return strength * (.72f * broad * broad * broad + .28f * core * core);
  }
};

// Offsets are in dashboard points. Rotation is in radians, about the cover's
// own centre. The grid, the focus graph and the panel hit area never move.
struct CoverMotion {
  float tiltX = 0, tiltY = 0, scale = 1, glintX = .3f, glint = 0, alpha = 1, dy = 0;
  Sheen sheen;
};
struct TileMotion {
  float dx = 0, dy = 0, lift = 0, alpha = 1;
  CoverMotion cover;
};

// Use the desktop carousel's projection and yaw inside the controller panel.
struct Jacket {
  float cx, cy, w, h, tilt, alpha;
};
inline Jacket jacket(float distance) {
  // During rapid input the next jacket starts beyond the visible arc.
  // Fade it at the end of the arc instead of crossing the side actions.
  const float arc = std::clamp(distance, -2.5f, 2.5f);
  const auto p = attract::inLauncher(arc, 1070, 570, Model::capacity, 0);
  const double scale = 1 / (1 - p.z / (attract::kEye * 570));
  return {float(644 + p.x * scale), float(412 + 13 * std::abs(arc)), float(p.h * scale / 1.5),
          float(p.h * scale), float(p.yaw), float(p.alpha * p.light)};
}

class Motion {
  // Timed from the HUD clock. A long interval between paints mustn't consume
  // the first frame of a new gesture or leave it running indefinitely.
  double now_ = -1, entry_ = -1, slideStart_ = -1;
  float slideFrom_ = 0;
  bool list_ = false, stores_ = false;
  int page_ = -1, position_ = 0, focus_ = 0, direction_ = 0, pending_ = 0;
  bool enabled_ = false;
  double nextPass_ = -1;
  struct Slot {
    double loaded = -1, focus = -1;
    int direction = 0, game = -1;
    bool ready = false;
    double sweep = -1;
    int travel = 1;
    bool ambient = false;
  };
  // Match by game as covers move through the centre. Never own artwork here.
  std::array<Slot, Model::listCapacity> slots_{};

  static constexpr float focusTime = .120f, travelTime = .185f;
  static constexpr double stepDelay = .07;  // Between neighbours on a single step.
  float remainingTravel() const {
    const float t = phase(slideStart_, travelTime);
    return slideFrom_ * (1 - t) * (1 - t);
  }
  static float rise(float t) { return 1 - (1 - t) * (1 - t) * (1 - t); }
  static float pulse(float t) {
    const float v = 4 * t * (1 - t);
    return v * v;
  }
  float phase(double since, float duration, float delay = 0) const {
    if (since < 0)
      return 1;
    return std::clamp((float(now_ - since) - delay) / duration, 0.f, 1.f);
  }
  float sweepPhase(const Slot &slot) const { return phase(slot.sweep, slot.ambient ? 1.05f : .72f); }
  CoverMotion shelfPose(const Slot &slot, float t, float lit, float arrival) const {
    // As the light crosses the centre, the other edge comes forward. Both
    // ends of the turn have zero velocity. Leave room for three title lines.
    const float weight = (slot.ambient ? .58f : 1.f) * (1 - confirm);
    const float lift = pulse(t) * weight;
    const float turn = 7 * (.5f - t) * lift * slot.travel;
    CoverMotion c;
    c.tiltY = -.05f * lit + .21f * turn + .18f * slot.travel * arrival;
    c.tiltX = .016f * lit + .036f * lift - .045f * arrival;
    c.scale = 1 + .016f * lit + .012f * lift - .055f * arrival;
    c.dy = 5 * arrival - 4 * lift;
    c.glintX = .30f + .22f * turn;
    c.glint = .06f * lit;
    if (t > 0 && t < 1) {
      c.sheen.position = -.24f + 1.63f * (slot.travel < 0 ? 1 - t : t);
      c.sheen.strength = (.165f + .085f * lit) * weight;
    }
    return c;
  }
  static CoverMotion pose(float lit, float arrival, float impulse, float side) {
    CoverMotion c;
    // Turn the jacket towards the light once. The highlight moves with the
    // projected surface and comes to rest on the same corner on either side.
    c.tiltX = .032f * lit - .072f * arrival + .026f * impulse;
    c.tiltY = -.095f * lit + .20f * arrival - .088f * side;
    c.scale = 1 + .042f * lit - .058f * arrival + .012f * impulse;
    c.glintX = .30f + .46f * arrival + .22f * side;
    c.glint = .14f * lit + .085f * impulse;
    c.dy = 5 * arrival - 1.5f * impulse;
    return c;
  }

  // Reverse from the current value if Back arrives while the prompt opens.
  bool showing_ = false;
  double prompt_ = -1;
  float from_ = 0;
  float promptValue() const {
    const float target = showing_ ? 1.f : 0.f;
    const float t = phase(prompt_, showing_ ? .158f : .105f);
    return t == 1 ? target : from_ + (target - from_) * rise(t);
  }

public:
  float confirm = 0, confirmY = 0, slide = 0;
  int confirmGame = -1;
  CoverMotion confirmCover;

  // At a wrap (especially with exactly two shelves) indices alone cannot
  // tell which shoulder was pressed. Consume the hint on the next paint.
  void turn(int step) { pending_ = (step > 0) - (step < 0); }

  // Checked by the existing controller poll. No animation frames are
  // requested while the shelf is still.
  bool passDue(double now) const { return nextPass_ >= 0 && now >= nextPass_; }

  bool update(const Model &d, double now, bool animate) {
    const bool first = page_ < 0 || now < now_;
    const bool shelf = d.browsing();
    int delta = d.position - position_;
    if (shelf && int(d.order.size()) > 2) {
      if (delta == int(d.order.size()) - 1) delta = -1;
      else if (delta == 1 - int(d.order.size())) delta = 1;
    }
    // A list advances only when its first visible game changes. Wrapping to
    // the opposite end of a long list is a jump, not a fast scroll through it.
    const int shift = d.listView ? (d.position - d.focus) - (position_ - focus_) : delta;
    const bool entering = first || page_ != d.page || stores_ != d.storeView || list_ != d.listView ||
                          (shelf && (std::abs(delta) > 1 || std::abs(shift) > 1));
    now_ = now;
    enabled_ = animate;
    if (entering || !animate) {
      const int change = page_ != d.page ? d.page - page_ : delta;
      direction_ = first ? 0 : pending_ ? pending_ : (change > 0) - (change < 0);
      entry_ = animate ? now : -1;
      slots_ = {};
      slideStart_ = -1;
      slideFrom_ = 0;
    } else if (shelf && shift) {
      slideFrom_ = std::clamp(remainingTravel() + shift, -1.4f, 1.4f);
      slideStart_ = now;
      const auto before = slots_;
      slots_ = {};
      for (int i = 0; i < int(d.tiles.size()); ++i)
        for (const auto &old : before)
          if (old.game == d.tiles[i].game) slots_[i] = old;
    }
    slide = remainingTravel();
    pending_ = 0;
    const bool compact = d.playing;
    bool moving = slide != 0 || phase(entry_, compact ? .110f : .153f) < 1;
    const bool browse = animate && shelf && !d.confirming;
    const bool changedFocus = !entering && (d.focus != focus_ || (shelf && delta));
    const bool ambient = browse && !entering && !changedFocus && passDue(now);
    // A single carousel step turns the whole row, outwards from the centre.
    // Without it only the centre and the cover entering at the far end react.
    const int stepped = browse && !entering && !d.listView && delta ? (delta > 0 ? 1 : -1) : 0;
    bool hasArtwork = false;
    for (int i = 0; i < int(slots_.size()) && i < int(d.tiles.size()); ++i) {
      auto &slot = slots_[i];
      const int g = d.tiles[i].game;
      slot.game = g;
      const bool ready = g >= 0 && g < int(d.games.size()) && d.games[g].pixels;
      const bool loaded = ready && !slot.ready;
      if (ready != slot.ready) {
        slot.ready = ready;
        slot.loaded = animate && ready ? now : -1;
      }
      if (animate && changedFocus && i == d.focus && (shelf || (g >= 0 && !compact))) {
        slot.focus = now;
        slot.direction = (delta ? delta > 0 : i > focus_) ? 1 : -1;
      }
      if (browse && ready) {
        hasArtwork = true;
        if (loaded || ambient) {
          // One clock for the entire row, including images decoded after
          // the turn. Never skip the beginning of a late cover's pass.
          slot.ambient = ambient;
          slot.travel = !ambient && direction_ < 0 ? -1 : 1;
          const int order = slot.travel > 0 ? i : int(d.tiles.size()) - 1 - i;
          slot.sweep = ambient ? now + .22 * order : std::max(now, entry_ + .05 + .17 * order);
        }
        if (changedFocus && i == d.focus && (slot.sweep >= now || sweepPhase(slot) == 1)) {
          // A quick reversal on the same cover lets the current pass finish.
          slot.sweep = now;
          slot.travel = slot.direction;
          slot.ambient = false;
        }
        if (stepped && i != d.focus && (slot.sweep >= now || sweepPhase(slot) == 1)) {
          slot.sweep = now + stepDelay * std::abs(i - d.focus);
          slot.travel = stepped;
          slot.ambient = false;
        }
        moving |= sweepPhase(slot) < 1;
      } else if (!ready || !d.confirming) {
        slot.sweep = -1;
      }
      if (phase(slot.loaded, compact ? .115f : .145f) < 1 || phase(slot.focus, focusTime) < 1)
        moving = true;
    }
    if (!hasArtwork)
      nextPass_ = -1;
    else if (nextPass_ < 0 || entering || changedFocus || ambient)
      nextPass_ = now + 10;
    page_ = d.page;
    position_ = d.position;
    stores_ = d.storeView;
    list_ = d.listView;
    focus_ = d.focus;

    if (first) {
      showing_ = false;
      prompt_ = -1;
    }
    if (!animate || d.confirming != showing_) {
      from_ = promptValue();
      showing_ = d.confirming;
      prompt_ = animate ? now : -1;
    }
    confirm = promptValue();
    // Fade a turn out with the prompt, even if A was pressed mid-sweep.
    if (confirm == 1)
      for (auto &slot : slots_)
        slot.sweep = -1;
    if (showing_)
      confirmGame = d.current().game;
    else if (confirm == 0)
      confirmGame = -1;
    confirmY = animate ? 12 * (1 - confirm) : 0;
    confirmCover = animate ? pose(1, 1 - confirm, pulse(confirm), 0) : CoverMotion{};
    return moving || confirm != (showing_ ? 1.f : 0.f);
  }

  // The whole row leans into each turn, independently of the staggered
  // reflection. Neighbours keep moving even when no new artwork is decoded.
  float turnTilt() const {
    return enabled_ ? -.086f * slideFrom_ * pulse(phase(slideStart_, travelTime)) * (1 - confirm) : 0;
  }

  TileMotion tile(const Model &d, int i, float lit) const {
    TileMotion m;
    const auto &t = d.tiles[i];
    if (!enabled_)
      return m;

    // Open from the centre of Home, then along the direction of travel for
    // page changes. Only draw the incoming grid, with no retained old page.
    const bool compact = d.playing;
    const float cx = (t.x + .5f * t.w) / 12, cy = (t.y + .5f * t.h) / 6;
    const float order = direction_ ? (direction_ > 0 ? cx : 1 - cx) : d.section() == Home ? std::abs(cx - .5f) + .55f * cy : .6f * cx + .4f * cy;
    const float delay = compact ? 0.f : .033f * order;
    const float remaining = 1 - rise(phase(entry_, compact ? .110f : .120f, delay));
    m.dx = direction_ * (compact ? 14.f : 32.f) * remaining;
    m.dy = (direction_ ? 2.f : compact ? 4.f : 11.f) * remaining;
    m.alpha = 1 - (compact ? .25f : .55f) * remaining;

    if (i < int(slots_.size())) {
      const auto &slot = slots_[i];
      const float impulse = pulse(phase(slot.focus, focusTime));
      const float side = slot.direction * impulse;
      m.lift += 1.4f * impulse;
      if (slot.ready) {
        const float p = phase(slot.loaded, compact ? .115f : .145f);
        m.cover = d.section() == Games ? shelfPose(slot, sweepPhase(slot), lit, 1 - rise(p))
                                       : pose(lit, 1 - rise(p), impulse, side);
        m.cover.alpha = rise(std::min(1.f, p * 1.75f));
      }
    }
    return m;
  }
};
} // namespace dashboard
