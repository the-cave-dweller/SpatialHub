#pragma once

#include "pad_panel.h"

namespace padorder {
inline bool candidate(const Hud::State &s, Hud::Hit hit, int item, int sub) {
  if (!s.panel || !s.marco || !s.pad || s.padPointer || s.padCarousel || s.gamepadTesting || s.headCal.on ||
      padpanel::modal(s) || padpanel::menu(s)) return false;
  if (hit == Hud::HitPanelTesela)
    return sub >= 0 && sub < 1000 && (size_t)sub < s.teselas.size() && s.teselas.size() > 1 &&
           !s.teselas[sub].apagada && !s.teselas[sub].id.empty();
  if (hit != Hud::HitPanelItem || item < 0 || (size_t)item >= s.items.size() || (sub != 0 && sub != 1)) return false;
  const auto &row = s.items[item];
  if (!row.arrastrable || row.tipo != Hud::ItemPanel::Interruptor || row.bloque < 0) return false;
  for (const auto &other : s.items)
    if (other.arrastrable && &other != &row) return true;
  return false;
}

// The editor can rebuild on a status notification. Do not release onto another
// effect, including when only the hidden portion of a chain changed position.
class Move {
  struct Entry { int row, block; std::string key; };
  std::vector<Entry> entries_;
  Hud::PadTarget target_;
  int tab_ = -1, from_ = -1;
  float scroll_ = 0;
  bool option() const { return target_.hit == Hud::HitPanelTesela; }
public:
  bool armed() const { return from_ >= 0; }

  bool arm(const Hud::State &s, const Hud::PadTarget &t) {
    from_ = -1;
    entries_.clear();
    if (!candidate(s, t.hit, t.item, t.sub)) return false;
    target_ = t;
    tab_ = s.pestana;
    scroll_ = s.corrida;
    if (option()) {
      for (const auto &v : s.teselas) entries_.push_back({-1, -1, v.id});
      from_ = t.sub;
    } else {
      for (size_t i = 0; i < s.items.size(); ++i) {
        const auto &row = s.items[i];
        if (!row.arrastrable) continue;
        if (t.item == (int)i) from_ = (int)entries_.size();
        entries_.push_back({(int)i, row.bloque, row.rotulo});
      }
    }
    return armed();
  }

  bool valid(const Hud::State &s) const {
    if (!armed() || tab_ != s.pestana || !candidate(s, target_.hit, target_.item, target_.sub)) return false;
    size_t n = 0;
    if (option()) {
      for (const auto &v : s.teselas)
        if (n >= entries_.size() || entries_[n++].key != v.id) return false;
    } else {
      for (size_t i = 0; i < s.items.size(); ++i) {
        const auto &row = s.items[i];
        if (!row.arrastrable) continue;
        if (n >= entries_.size()) return false;
        const auto &e = entries_[n++];
        if (e.row != (int)i || row.bloque != e.block || row.rotulo != e.key) return false;
      }
    }
    return n == entries_.size();
  }

  void start(Hud::State &s) const {
    if (valid(s)) s.padOrder = {option() ? from_ : -1, target_.item, from_, (int)entries_.size()};
  }

  bool step(Hud::State &s, int dx, int dy) const {
    if (!s.padOrder.active() || !valid(s)) return false;
    const int next = s.padOrder.slot + (option() ? dx : dy);
    if (next < 0 || next >= (int)entries_.size() || next == s.padOrder.slot) return false;
    s.padOrder.slot = next;
    return true;
  }

  int destination(const Hud::State &s) const {
    return (size_t)s.padOrder.slot < entries_.size() ? entries_[s.padOrder.slot].row : -1;
  }

  struct Change { Hud::Hit hit = Hud::HitNone; int item = -1, sub = 0; };
  Change change(const Hud::State &s) const {
    const int to = s.padOrder.slot;
    if (!s.padOrder.active() || to == from_ || (size_t)to >= entries_.size() || !valid(s)) return {};
    if (option()) return {Hud::HitPanelTileMoved, from_, to};
    // The effects backend expects an index in the full chain, including hidden depth effects.
    return {Hud::HitPanelItem, target_.item, 200 + entries_[to].block};
  }

  void cancel(Hud::State &s) {
    if (s.padOrder.active() && valid(s)) {
      s.padHit = (int)target_.hit;
      s.padItem = target_.item;
      s.padSub = target_.sub;
      s.corrida = scroll_;
    }
    s.padOrder = {};
    from_ = -1;
    entries_.clear();
  }
};
}  // namespace padorder
