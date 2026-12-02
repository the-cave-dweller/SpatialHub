/* pad_keyboard_hud.h — (2.0) the controller's on-screen keyboard (pad_keyboard.h) as the Hud draws it (Hud::drawPadKeyboard): how big the
   panel is for a screen, and its keys put in the Hud's state. The keyboard's surface (src/linux/teclado.cpp) and `ctl hud` use it */
#pragma once

#include <algorithm>
#include <cmath>

#include "pad_keyboard.h"
#include "vkui.h"

namespace padkb {

/* the panel, in the screen's points: as wide as a phone's on its side at most (a 32:9 screen does not get a keyboard from edge to edge),
   keys a little lower than wide, and never more than 45 % of the screen's height */
struct Geometry {
  float w = 0.0f, h = 0.0f;
  float keyH = 50.0f, gap = 8.0f, pad = 12.0f;
  float keysY = 44.0f;   /* the keys start under the line of the controller's buttons */
  float hide[4] = {0.0f, 0.0f, 0.0f, 0.0f};
};
inline Geometry geometryFor(float screenW, float screenH, bool cyrillic) {
  Geometry g;
  g.w = std::round(std::max(360.0f, std::min(1040.0f, screenW - 24.0f)));
  const float unit = (g.w - 2.0f * g.pad + g.gap) / (cyrillic ? 11.0f : 10.0f);
  g.keyH = std::round(std::max(36.0f, std::min(58.0f, unit * 0.74f)));
  if (screenH > 0.0f)
    while (g.keyH > 30.0f && g.keysY + Board::height(g.keyH, g.gap) + g.pad > screenH * 0.45f) g.keyH -= 2.0f;
  g.h = std::round(g.keysY + Board::height(g.keyH, g.gap) + g.pad);
  g.hide[0] = g.w - g.pad - 44.0f, g.hide[1] = 9.0f, g.hide[2] = 44.0f, g.hide[3] = 26.0f;
  return g;
}

/* the board's current page in the Hud's state: `lit` the key pressed just now, `under` the one under the mouse (-1 none); the panel's top
   left corner at (ox, oy) of the canvas (its own surface: 0, 0) */
inline void toHud(Board &b, Hud::State &st, const Geometry &g, int lit, int under, bool hideUnder, bool showRing, float ox = 0.0f,
                  float oy = 0.0f) {
  b.place(ox + g.pad, oy + g.keysY, g.w - 2.0f * g.pad, g.keyH, g.gap);
  st.padKeyboard = true;
  st.padKbBox[0] = ox, st.padKbBox[1] = oy, st.padKbBox[2] = g.w, st.padKbBox[3] = g.h;
  for (int i = 0; i < 4; i++) st.padKbHide[i] = g.hide[i] + (i == 0 ? ox : i == 1 ? oy : 0.0f);
  st.padKbHideUnder = hideUnder;
  st.padKbSigns = !b.lettersPage();
  st.padKeys.clear();
  const std::vector<Key> &ks = b.keys();
  for (size_t i = 0; i < ks.size(); i++) {
    const Key &k = ks[i];
    Hud::State::PadKey p;
    p.x = k.x, p.y = k.y, p.w = k.w, p.h = k.h;
    p.command = k.act != Act::Text && k.act != Act::Space;
    p.icon = k.act == Act::Shift ? 1 : k.act == Act::Back ? 2 : k.act == Act::Enter ? 3 : k.act == Act::Left ? 4 : k.act == Act::Right ? 5
             : k.act == Act::Lang ? 6 : 0;
    if (p.icon == 0) p.label = k.act == Act::Space ? "" : b.label(k), p.alt = b.altLabel(k);
    if (k.act == Act::Shift) p.on = b.shift();
    p.focus = showRing && (int)i == b.focus();
    p.lit = (int)i == lit;
    p.under = (int)i == under;
    st.padKeys.push_back(p);
  }
}

}  // namespace padkb
