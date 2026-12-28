#pragma once
// Controller input belongs to the foremost layer of the panel.
#include "vkui.h"

namespace padpanel {
enum class Back { Normal, Mako, Picker, Menu, Page, Playback };

// A desktop menu defaults to directional navigation. A deliberate stick
// click switches to precision pointing. Playback retains its direct pointer.
inline bool stickNavigation(const Hud::State &s) {
  return s.controllerMenu && !s.padPointer && !s.panelKeyboard && !s.gamepadTesting;
}

// The full hub can make room below its card. Floating previews keep their side guide.
inline float footerHeight(const Hud::State &s, int width, int height, bool fullHub) {
  return fullHub && (s.pad || s.padPointer) && !s.padGuideCollapsed && !s.gamepadTesting &&
         width >= 1120 && height >= 600 ? 52.0f : 0.0f;
}

inline bool modal(const Hud::State &s) { return s.makoOffer.on || s.picker.on; }
inline bool menu(const Hud::State &s) { return s.desplegado >= 0 || s.menuIdioma || s.teselaMenu >= 0 || s.chipMenu >= 0; }

// The launcher's direct child has one exit for the header, Escape and
// controller Back. A nested page keeps its own parent.
inline bool launcherBack(const Hud::State &s, bool fromLauncher, int tab, const std::string &section,
                         bool effects, bool debug) {
  if (!fromLauncher || s.reportPage || !s.backTo.empty() || s.neuralPassEditor) return false;
  if (debug || (s.pestana == 5 && (effects || s.pageFrom < 0))) return true;
  return s.pestana == tab && tab >= 0 && (tab != 3 || s.settingsSection.empty() || s.settingsSection == section);
}

// Also validate queued actions. A click may have opened a dialog or disabled its button since the last frame.
inline bool allows(const Hud::State &s, int hit, int row) {
  if (s.makoOffer.on)
    return hit == Hud::HitMakoSkip || (hit == Hud::HitMakoInstall && s.makoOffer.phase != Hud::State::MakoOffer::Downloading);
  if (!s.picker.on) return true;
  if (hit == Hud::HitPickerSkip) return true;
  if (hit == Hud::HitPickerMain) return !s.picker.main.empty();
  return hit == Hud::HitPickerRow && row >= 0 && (size_t)row < s.picker.rows.size() && s.picker.rows[(size_t)row].active;
}

// B always dismisses a dialog. A requires a button that is still displayed.
inline bool canActivate(const Hud::State &s, int hit, int row) {
  if (hit == Hud::HitMakoSkip && s.makoOffer.phase == Hud::State::MakoOffer::Installed) return false;
  if (hit == Hud::HitPickerSkip && s.picker.skip.empty()) return false;
  return allows(s, hit, row);
}

inline Back back(const Hud::State &s) {
  if (s.makoOffer.on) return Back::Mako;
  if (s.picker.on) return Back::Picker;
  if (menu(s)) return Back::Menu;
  if (s.pestana == 5) return s.pageFrom < 0 ? Back::Playback : Back::Page;
  return Back::Normal;
}
}  // namespace padpanel
