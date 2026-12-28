#pragma once

// The hub already owns the controller and the text field. Use the desktop keyboard's layout
// locally so a compositor connection, keyboard focus and injected key events are unnecessary.
#include "pad_keyboard_hud.h"
#include <optional>

namespace padkb {

class PanelKeyboard {
public:
  struct Edit {
    std::string combo, text;
    bool empty() const { return combo.empty() && text.empty(); }
  };

  bool active() const { return board_.has_value(); }
  void open(bool russian) {
    releaseAll();
    board_.emplace(russian);
    dirty_ = true;
  }
  void releaseAll() {
    if (lit_ >= 0) dirty_ = true;
    held_ = pad::kButtons;
    key_ = lit_ = -1;
  }
  void close(Hud::State &s) {
    releaseAll();
    board_.reset();
    s.panelKeyboard = false;
    s.padKeys.clear();
  }

  // Only update geometry and labels for a changed board or window.
  bool sync(Hud::State &s, float x, float y, float w, float h) {
    if (!active() || w <= 0 || h <= 0) return false;
    if (!dirty_ && s.panelKeyboard && x_ == x && y_ == y && w_ == w && h_ == h) return false;
    x_ = x, y_ = y, w_ = w, h_ = h;
    Geometry g = geometryFor(w, h, board_->page() == Cyrillic);
    g.w = std::min(g.w, w - 12);
    g.keysY = g.w >= 900 ? 86 : 108;   // The field above the button hints.
    g.keyH = std::min(g.keyH, std::max(16.0f, std::floor((h - g.keysY - g.pad - 3 * g.gap - 12) / 4)));
    g.h = g.keysY + Board::height(g.keyH, g.gap) + g.pad;
    g.hide[0] = g.w - 48, g.hide[1] = 12, g.hide[2] = 36, g.hide[3] = 32;
    toHud(*board_, s, g, lit_, -1, false, true, x + std::round((w - g.w) * 0.5f), y + h - g.h - 6);
    s.padKeyboard = false;
    s.panelKeyboard = true;
    dirty_ = false;
    return true;
  }

  Edit input(pad::Event event, double now) {
    if (!active()) return {};
    const auto button = event.button;
    if (event.kind == pad::Event::Release) {
      if (held_ != button) return {};
      Edit out;
      if (key_ >= 0) out = press(key_, now - heldAt_ >= kHold, now);
      held_ = pad::kButtons;
      key_ = -1;
      return out;
    }
    if (pad::isDirection(button)) {
      board_->move(button == pad::Left ? -1 : button == pad::Right ? 1 : 0, button == pad::Up ? -1 : button == pad::Down ? 1 : 0);
      dirty_ = true;
      return {};
    }
    if (event.kind != pad::Event::Press) return {};
    switch (button) {
      case pad::Menu: return {"Return", ""};
      case pad::Y: case pad::View: return {"Escape", ""};
      case pad::LT: case pad::RT:
        releaseAll();   // Do not append a pending accent or repeat a delete after replacing the selection.
        return {button == pad::LT ? "Ctrl+A" : "Ctrl+V", ""};
      case pad::LB: board_->shiftTap(now); dirty_ = true; break;
      case pad::RB: releaseAll(); board_->toggleSigns(); dirty_ = true; break;
      case pad::X: return {"", " "};
      case pad::B: case pad::A: {
        releaseAll();
        const int i = board_->focus();
        if (button == pad::B || board_->keys()[(size_t)i].act == Act::Back) {
          held_ = button;
          repeatAt_ = now + 0.40;
          return {"Backspace", ""};
        }
        if (board_->writesOnPress(i)) return press(i, false, now);
        held_ = button;
        key_ = lit_ = i;
        dirty_ = true;
        heldAt_ = now;
        break;
      }
      default: break;
    }
    return {};
  }

  Edit tick(double now) {
    if (!active()) return {};
    if (key_ >= 0 && now - heldAt_ >= kHold) {
      const int i = key_;
      key_ = -1;
      held_ = pad::kButtons;
      return press(i, true, now);
    }
    if (held_ != pad::kButtons && key_ < 0 && now >= repeatAt_) {
      repeatAt_ = now + pad::kRepeatEvery;
      return {"Backspace", ""};
    }
    if (key_ < 0 && lit_ >= 0 && now >= until_) lit_ = -1, dirty_ = true;
    return {};
  }

  Edit click(int i, double now) {
    if (!active() || i < 0 || (size_t)i >= board_->keys().size()) return {};
    releaseAll();
    board_->setFocus(i);
    return press(i, false, now);
  }

private:
  Edit press(int i, bool held, double now) {
    const int before = board_->page();
    const Board::Out result = board_->press(i, held, now);
    lit_ = board_->page() == before ? i : -1;
    until_ = now + 0.10;
    dirty_ = true;
    switch (result.keysym) {
      case kReturn: return {"Return", ""};
      case kBackSpace: return {"Backspace", ""};
      case kLeft: return {"Left", ""};
      case kRight: return {"Right", ""};
      default: return {"", result.text};
    }
  }

  std::optional<Board> board_;
  pad::Button held_ = pad::kButtons;
  int key_ = -1, lit_ = -1;
  bool dirty_ = false;
  double heldAt_ = 0, repeatAt_ = 0, until_ = 0;
  float x_ = 0, y_ = 0, w_ = 0, h_ = 0;
};
} // namespace padkb
