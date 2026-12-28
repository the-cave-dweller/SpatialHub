/* edge_menu.h — (v1.69) the frame generation menu at the right edge of the screen: when it comes out and when it hides. Rodolfo:
   «que los ajustes de framegen en los videos surjan de tocar el extremo derecho de la pantalla, de forma vertical, que se oculte al
   pperder foco, igual en los juegos». On its own, without Vulkan or Wayland, so that it can be tested (tools/prueba_edge_menu.cpp) */
#pragma once

namespace edgemenu {

// The top pill has a longer exit delay than a side drawer. Start the clock
// on the first idle frame so a hidden or busy interval can never count.
struct PillIdle {
  double idleSince = -1;
  bool shouldHide(double now, bool visible, bool busy) {
    if (!visible || busy) idleSince = -1;
    else if (idleSince < 0 || now < idleSince) idleSince = now;
    return idleSince >= 0 && now - idleSince >= 2.0;
  }
};

/* The strip that is touched, in the interface's points: as thin as it can be, because the compositor gives the viewer the clicks
   that fall on it, and free at the top (the pill and its corner) and at the bottom (the players' controls, whose full screen
   button is in that corner). */
constexpr float kStrip = 4.0f, kTop = 84.0f, kBottom = 96.0f;
/* on the strip this long before it comes out: crossing to the monitor on that side, or brushing past, does not bring it out */
constexpr double kDwell = 0.10;
/* and with a monitor on that side: KWin's edge barrier holds the mouse there until it has been pushed 100 px more, so a crossing slower
   than about 300 px/s is all that is taken for touching */
constexpr double kDwellNeighbour = 0.35;
/* out of it this long before it hides: a pixel too far does not close it */
constexpr double kGrace = 0.20;
/* the mouse left still on it (parked at the edge to have it out of the way, or a game played with the pad): it hides too */
constexpr double kIdle = 8.0;
/* over a game the mouse goes to the veil, which takes a moment to have it */
constexpr double kOnItsWay = 0.6;
/* the mouse that is already on the strip when it starts to count (parked there as the 3D opens, or as a card goes) has not touched it */
constexpr double kSettle = 1.0;
/* nobody asked for this long (the viewer minimised, or handed over with Tab): it starts to count again */
constexpr double kGap = 0.5;

enum Act { Stay, Open, Close };

struct Watch {
  bool armed = true;                                  /* once hidden, the strip has to be left before it comes out again */
  double dwell = kDwell;
  double on = -1.0, out = -1.0, moved = -1.0, opened = -1.0, allowedAt = -1.0, last = -1.0;
  double lastX = -1.0, lastY = -1.0;

  /* `allowed`: there is a video or a game below and nothing on top of it · `open`: it is out · `strip` and `panel`: the mouse is on
     them · `onItsWay`: the mouse was taken from the game and has not reached the veil yet */
  Act step(bool allowed, bool open, bool strip, bool panel, bool onItsWay, double x, double y, double now) {
    if (!allowed || (last >= 0.0 && now - last > kGap)) allowedAt = -1.0;
    last = now;
    if (allowed && allowedAt < 0.0) allowedAt = now;
    if (!open) {
      out = -1.0;
      if (!strip) armed = true;
      else if (!allowed || now - allowedAt < kSettle) armed = false;
      if (!strip || !allowed || !armed) {
        on = -1.0;
        return Stay;
      }
      if (on < 0.0) on = now;
      if (now - on < dwell) return Stay;
      on = -1.0, armed = false, opened = moved = now, lastX = x, lastY = y;
      return Open;
    }
    armed = false;
    if (!allowed) return Close;
    if (x != lastX || y != lastY || moved < 0.0) moved = now, lastX = x, lastY = y;
    if (onItsWay && now - opened < kOnItsWay) {
      out = -1.0, moved = now;
      return Stay;
    }
    if (strip || panel) {
      out = -1.0;
      return now - moved >= kIdle ? Close : Stay;
    }
    if (out < 0.0) out = now;
    return now - out >= kGrace ? Close : Stay;
  }
};

}  // namespace edgemenu
