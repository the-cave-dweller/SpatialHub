/* chip_page.h — (3.1.2) where Fondos and Efectos open when their chip at the end of the tab row opens them. Rodolfo: «que el menú de
   Fondos y el de Efectos aparezcan en el borde de abajo con el botón de retorno abajo si los abro desde ahí». The page docks to the edge
   the tab row is on and its way back goes on that edge, at the chips' end, so the button is near where the user clicked:
   - row at the bottom: over the whole screen, a sheet that slides up from the bottom edge, its head (way back and name) along its
     bottom; in the window, the card's head moves to the card's bottom.
   - row at the top: the same from the top edge, head on top.
   - column at a side: the classic column on that side, sliding in from it; its head along the column's bottom (the chips sit at the
     tab column's foot), the way back on that side.
   The chips sit at the row's right end (a row) or under the column (a column): in a row the way back goes to the head's right end.
   Opened any other way (a link, the controller's Efectos button, the viewer) the page keeps the classic left column.
   Header-only and pure; tools/test_chip_page.cpp */
#pragma once

#include <algorithm>
#include <cmath>

#include "pinned_tabs.h"

namespace chippage {

using pinnedtabs::Side;

struct Box {
  float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};

/* the edge a page docks to: the tab row's when a chip opened it, the classic left column otherwise. In halves (a wide screen) the row is
   always on top */
inline Side dockSide(bool fromChip, bool halves, int tabsSide) {
  if (!fromChip) return Side::Left;
  return halves ? Side::Top : (Side)std::clamp(tabsSide, 0, 3);
}
inline bool across(Side s) { return s == Side::Top || s == Side::Bottom; }   /* a sheet along a horizontal edge */
/* the head along the page's bottom edge: a sheet at the bottom, or a column opened from its chip (the chips are at the tab column's foot;
   coordinator, after Rodolfo's «el botón de retorno … si los abro desde ahí»). The left column opened any other way keeps its head on top */
inline bool headBelow(Side s, bool fromChip) { return s == Side::Bottom || (fromChip && (s == Side::Left || s == Side::Right)); }
/* the way back at the head's right end: in a row the chips are at its right end; a column on the right has them on the right */
inline bool backAtRight(Side s) { return s != Side::Left; }

/* (3.2.4) Rodolfo: «que los botones de back de las categorías se muevan a la derecha con las tabs dinámicamente». The pinned way back of the
   hub's card (Categorías, Ajustes, a sub-page, a page not opened from a chip) sits on the tab column's side: at the head's right end with the
   column on the right, at the left end with it on the left, and with a row (top, bottom, or halves) at the left, as it always was. It follows
   the column live, as it is read every frame. A page opened from its chip keeps the chip rule above (dockSide) */
inline Side cardBackSide(int tabsSide, bool halves) {
  return !halves && (Side)std::clamp(tabsSide, 0, 3) == Side::Right ? Side::Right : Side::Left;
}
/* the way back's arrow points toward the tab column when this is on the right: «Categorías ›» */
inline bool backArrowForward(Side tabColumn) { return tabColumn == Side::Right; }

/* over the whole screen: the page's panel. `screen` the canvas, `m` its margin, `colW` a column's width, `cardX`/`cardW` where the hub's
   card was (a sheet goes there, as wide as the card up to `sheetMostW`, against the card's right end, under or over the chips), `wantH` the
   height its rows want (< 0: not known yet, the most), `s` the scale, `fromChip` whether its chip opened it. A sheet takes up to 55 % of the screen's height (at least 340 points
   times the scale), so the preview above or below it stays in sight */
struct Sheet {
  Box box;     /* where it rests */
  float most = 0.0f;   /* the tallest it may be */
};
inline Sheet place(Side side, Box screen, float m, float colW, float cardX, float cardW, float wantH, float s, float sheetMostW, bool fromChip = false) {
  Sheet out;
  const float full = std::max(0.0f, screen.h - 2.0f * m);
  if (across(side)) {
    out.most = std::min(full, std::max(340.0f * s, std::floor(0.55f * screen.h)));
    const float h = wantH < 0.0f ? out.most : std::clamp(wantH, std::min(120.0f, out.most), out.most);
    const float w = std::min({cardW, sheetMostW, screen.w - 2.0f * m});
    const float x = std::clamp(cardX + cardW - w, screen.x + m, screen.x + screen.w - m - w);
    out.box = {x, side == Side::Bottom ? screen.y + screen.h - m - h : screen.y + m, w, h};
  } else {
    out.most = full;
    const float h = wantH < 0.0f ? full : std::clamp(wantH, std::min(120.0f, full), full);
    /* opened from its chip (at the tab column's foot) it stands on the bottom edge, its head there, however few rows it has */
    out.box = {side == Side::Right ? screen.x + screen.w - m - colW : screen.x + m, fromChip ? screen.y + screen.h - m - h : screen.y + m, colW, h};
  }
  return out;
}

/* how far from its resting place it is while it slides in from its edge: `t` 0 (just opened, out of sight past the edge) to 1 (in place;
   the caller's animation gives it its easing). dx, dy to add to it */
inline void slide(Side side, const Box &b, Box screen, float t, float *dx, float *dy) {
  const float away = 1.0f - std::clamp(t, 0.0f, 1.0f);
  *dx = *dy = 0.0f;
  if (side == Side::Bottom) *dy = away * (screen.y + screen.h - b.y);
  else if (side == Side::Top) *dy = -away * (b.y + b.h - screen.y);
  else if (side == Side::Right) *dx = away * (screen.x + screen.w - b.x);
  else *dx = -away * (b.x + b.w - screen.x);
}

/* inside a page's panel (the sheet, the column or the window's card): its head (way back and name), its rows and its footer, `headH` and
   `footH` tall, `inset` the rows' side margin. With the head below, the rows first, then the footer and the head along the bottom edge */
struct Bands {
  Box head, body, foot;
};
inline Bands bands(Side side, bool fromChip, const Box &p, float headH, float footH, float inset, float topPad) {
  Bands b;
  if (headBelow(side, fromChip)) {
    b.head = {p.x, p.y + p.h - headH, p.w, headH};
    b.foot = {p.x, b.head.y - footH, p.w, footH};
    b.body = {p.x + inset, p.y + topPad, p.w - 2.0f * inset, std::max(0.0f, b.foot.y - p.y - topPad)};
  } else {
    b.head = {p.x, p.y, p.w, headH};
    b.foot = {p.x, p.y + p.h - footH, p.w, footH};
    b.body = {p.x + inset, p.y + headH, p.w - 2.0f * inset, std::max(0.0f, p.h - headH - footH)};
  }
  return b;
}
/* the way back, `w` wide, in the head: `pad` from its left end, or from its right end */
inline Box backButton(Side side, const Box &head, float w, float h, float pad, float top) {
  return {backAtRight(side) ? head.x + head.w - pad - w : head.x + pad, head.y + top, w, h};
}

}  // namespace chippage
