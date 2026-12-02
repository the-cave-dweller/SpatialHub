/* kde_corners.h — (2.2) KDE's screen corners and edges do nothing while the hub is open. Rodolfo: «lock kde screen corners while in
   the hub, at any part». Out of the box KWin's top left corner opens the Overview, and the hub's way back («‹ Hub», at the top
   of Efectos' and Fondos' column) and its first tab are right there.
   How: KWin activates an edge only after the pointer has pushed against it for `ElectricBorderDelay` ms (kwinrc, [Windows];
   75 by default), and the reactivation waits at least that much more (ScreenEdges::reconfigure, Edge::canActivate in KWin
   6.8). While the hub is open that delay is an hour, and on closing it goes back to what it was; KWin is told to read its
   settings again, as its own settings window does. It covers every corner and edge, whatever is under the pointer. With
   `ElectricBorderPushbackPixels` at 0 KWin activates at once, without looking at the delay (Edge::check's directActivate):
   then that one is 1 meanwhile too.
   MEASURED in a virtual KWin 6.8.3 drawn by the CPU, with the pointer pushed into the top left corner by fake input: KWin's
   own delay, 1 activation; held, 0 in 1.5 s of pushing; given back, 1.
   Not a pointer constraint: KWin does stop the edges while the pointer is confined (Edge::activatesForPointer), but only the
   active window under the pointer can confine it, and Efectos' and Fondos' column (and the panel in a window) does not reach
   the screen's corners.
   What was there is noted first (~/.local/state/odysseyvk/corners: the hub's pid, the delay, -1 = not in kwinrc, and the
   pushback if it was changed), so a hub
   that dies without letting go is undone by the service (releaseIfOrphan) or by the next hub. A delay changed in KDE's
   settings meanwhile is theirs and stays. The part here does not touch the system (tools/prueba_kde_corners.cpp); what does,
   in src/linux/kde_corners.cpp */
#pragma once

#include <cstdlib>
#include <string>

namespace kdecorners {

constexpr long kHeld = 3600000;   /* ms: an hour of pushing against an edge */

constexpr long kPushback = 1;     /* px: what ElectricBorderPushbackPixels is while held, if it was 0 */
constexpr long kUntouched = -2;   /* Held::pushback: it was not changed */

/* kwinrc's [Windows] `key`, a whole number; -1 if it is not there («Key[$i]» is «Key») */
inline long valueIn(const std::string &kwinrc, const std::string &wanted) {
  bool in = false;
  long found = -1;
  size_t from = 0;
  while (from <= kwinrc.size()) {
    size_t to = kwinrc.find('\n', from);
    if (to == std::string::npos) to = kwinrc.size();
    std::string l = kwinrc.substr(from, to - from);
    from = to + 1;
    while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
    if (!l.empty() && l[0] == '[') {
      in = l == "[Windows]";
      continue;
    }
    const size_t eq = l.find('=');
    if (!in || eq == std::string::npos) continue;
    std::string key = l.substr(0, eq);
    if (const size_t b = key.find('['); b != std::string::npos) key.resize(b);
    while (!key.empty() && key.back() == ' ') key.pop_back();
    if (key != wanted) continue;
    char *end = nullptr;
    const std::string v = l.substr(eq + 1);
    const long n = std::strtol(v.c_str(), &end, 10);
    if (end != v.c_str()) found = n < 0 ? 0 : n;   /* KWin takes a negative pushback as none */
  }
  return found;
}
inline long delayIn(const std::string &kwinrc) { return valueIn(kwinrc, "ElectricBorderDelay"); }
inline long pushbackIn(const std::string &kwinrc) { return valueIn(kwinrc, "ElectricBorderPushbackPixels"); }

/* the note: who holds them and what was there before */
struct Held {
  long pid = 0;
  long original = -1;          /* the delay, ms; -1: the key was not in kwinrc */
  long pushback = kUntouched;  /* the pushback that was there, if it was 0 and is 1 meanwhile */
};
inline std::string heldText(const Held &h) { return std::to_string(h.pid) + " " + std::to_string(h.original) + " " + std::to_string(h.pushback) + "\n"; }
inline bool heldOf(const std::string &t, Held &h) {
  char *end = nullptr;
  const long pid = std::strtol(t.c_str(), &end, 10);
  if (end == t.c_str() || pid <= 0) return false;
  char *end2 = nullptr;
  const long original = std::strtol(end, &end2, 10);
  if (end2 == end || original < -1) return false;
  char *end3 = nullptr;
  const long pushback = std::strtol(end2, &end3, 10);
  h.pid = pid, h.original = original, h.pushback = end3 == end2 || pushback < kUntouched ? kUntouched : pushback;
  return true;
}
/* what goes back on letting go, with `now` what kwinrc says then: the original (-1, the key removed), or -2, nothing (it was
   changed in KDE's settings meanwhile: it is theirs) */
inline long restoreTo(const Held &h, long now) { return now != kHeld ? -2 : h.original == kHeld ? -1 : h.original; }
/* the same for the pushback: what was there (-1, the key removed), or -2, nothing (not changed by the hub, or changed in KDE since) */
inline long pushbackBack(const Held &h, long now) { return h.pushback == kUntouched || now != kPushback ? -2 : h.pushback; }

/* ---- what touches the system (src/linux/kde_corners.cpp) ---- */
bool hold(std::string *err);   /* the hub is open: the delay to an hour (again, if this same hub moved to another screen) */
void release();                /* the hub closes: back as it was */
void releaseIfOrphan();        /* the service and the uninstaller: a hub that died holding them */

}  // namespace kdecorners
