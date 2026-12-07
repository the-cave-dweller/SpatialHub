/* offload.h — (2.6.20) the Offload section of Ajustes: what the viewer does on the card that is NOT drawing.
   Rodolfo: «que haya un offload section en ajustes, y esa tenga opciones para el offload de crt beam y este [Weft], y que en
   ambos casos unicamente se corran en la tarjeta opuesta a la que hace el render actual, asi se puede tener el juego
   corriendo a full frame sin cortarlo a la mitad». And his rule from before: only the card the monitor hangs from presents,
   the other one only computes and hands its result over once, and nothing goes back.

   Three cards have a part: the one that DRAWS (the game's: integ::pciJuego, the card of the monitor chosen for games; over
   a video, the viewer's own), the one the monitor hangs from (the viewer's, where the weave is presented) and the one
   OPPOSITE to the one that draws (`opposite`: a dedicated card that is not it; with several, the one with most link).
   Since 2.6.12 the game is always sent to the card that shows it, so the first two are normally the same card and the
   opposite one is the card with nothing to do. Without one there is nothing to choose, and nothing is shown.

   The two options, each kept for its monitor (pantallas::keyOf) in ~/.config/spatialhub/offload, both off as they come:

     weft   Weft's ANALYSIS on the opposite card (weft_remote.h). The display card makes the newest frame's luminance at the
            analysis size (it has the frame; about 1 MB at any frame size), which crosses once; the opposite card builds the
            pyramid and measures the flow (the block matching, the medians and the filling: Weft's heavy part), and the flow
            (about 4 MB) crosses back once. The display card then projects it and composes each generated frame from the two
            real frames it already holds, weaves and presents. No frame ever crosses, in either direction: carrying whole
            frames (33 MB each at 3840x2160) would cost the display card an upload per generated frame, about what composing
            it there costs, and 5 ms of link each on an x4 one. What stays on the display card is the part that is cheaper
            there than its own transport.
     beam   ShaderBeam is the LAST step of the weave, after weaving and for each subpixel (shaders/weave.frag, haz()), and it
            runs on every refresh of the panel: its result IS the picture of that refresh. There is no smaller thing to hand
            over, so it cannot leave the card that weaves on its own. The one way it runs on the opposite card is with the
            whole viewer there (the weave, the beam, the effects and Weft whole): the viewer opens its Vulkan device on the
            opposite card, each real frame crosses once to it (the capture, in ordinary memory when it cannot be imported)
            and each finished picture crosses once to the card the monitor hangs from, which only shows it. That is one
            crossing per REFRESH of the full picture: 33 MB at 165 Hz is 5.5 GB/s, 82 % of a PCIe 4.0 x4 link. It is decided
            when the viewer starts, so it applies from the next session.

   And a third choice, which is the same for every monitor and lives with the games' other launch settings
   (integraciones.conf, `tarjeta_render`; drawingCard, below):

     render the card the games are DRAWN on. Empty, the one that shows them (since 2.6.12). Another one, and the viewer's
            card already is the opposite one: the weave, ShaderBeam and Weft whole run there with nothing moved, each real
            frame crosses once to it (the compositor's copy, or the capture in ordinary memory) and nothing goes back. It is
            the arrangement with the fewest crossings of all, one per REAL frame, and the only one in which the game's card
            does nothing but draw the game. It goes in each game's launch line (DXVK_FILTER_DEVICE_NAME,
            VKD3D_FILTER_DEVICE_NAME, MESA_VK_DEVICE_SELECT), so it holds from the next time the game is opened; nothing of
            the session or the system is touched, and choosing the monitor's card again takes it out of the lines.

   The times this file gives are the links' own arithmetic, which is a link with nothing else on it. MEASURED on 5 Dec 2026 by
   the KWin bench: the RTX 4090's link gives 1.3 ms for a 3840x2160 frame each way, as the arithmetic says, but the RTX 5080's
   x4 link, with the desktop already drawn on that card and pushing 4 to 6 GB/s through it, took 18 to 20 ms for one (5 ms
   free). So a busy link is several times slower than its figure, and the section says so where a link is narrow. Nothing
   here leans on where the compositor draws: the luminance Weft sends is made on the card that shows the frame.

   Pure but for the file of what was chosen and the link read from /sys: tools/prueba_offload.cpp. */
#pragma once

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "util.h"

namespace offload {

struct Card {
  std::string pci;        /* «0000:05:00.0» */
  std::string name;       /* «RTX 5080» */
  int gen = 0;            /* the PCIe generation its link gives (the lesser of the card and its slot); 0 = not known */
  int width = 0;          /* the lanes negotiated (current_link_width, at most the slot's); 0 = not known */
  double nowGts = 0.0;    /* current_link_speed as read now, in GT/s (it drops at rest); 0 = not read */
  bool dedicated = true;  /* not the processor's */
};

/* ---- the link ---- */
/* «16.0 GT/s PCIe» → 4 */
inline int genOf(double gts) { return gts >= 60 ? 6 : gts >= 30 ? 5 : gts >= 15 ? 4 : gts >= 7 ? 3 : gts >= 4 ? 2 : gts > 0 ? 1 : 0; }

struct Link {
  int width = 0, maxWidth = 0;   /* current_link_width, max_link_width */
  double gts = 0.0, maxGts = 0.0;   /* current_link_speed, max_link_speed */
};
/* what /sys says of a card's link now. `root`: /sys/bus/pci/devices (another one in the test) */
inline Link readLink(const std::string &pci, const std::string &root = "/sys/bus/pci/devices") {
  Link l;
  const auto read = [&](const char *file) {
    std::string s;
    return readSmallFile(root + "/" + pci + "/" + file, s) ? strTrim(s) : std::string();
  };
  l.width = std::atoi(read("current_link_width").c_str()), l.maxWidth = std::atoi(read("max_link_width").c_str());
  l.gts = std::atof(read("current_link_speed").c_str()), l.maxGts = std::atof(read("max_link_speed").c_str());
  return l;
}

/* x4 or narrower: every crossing is slow there, whatever the generation. Rodolfo's own second card is on one */
inline bool narrow(const Card &c) { return c.width > 0 && c.width <= 4; }

/* «PCIe 4.0 x4», «PCIe x4» without the generation, empty without either */
inline std::string linkText(const Card &c) {
  if (c.gen <= 0 && c.width <= 0) return std::string();
  std::string t = "PCIe";
  if (c.gen > 0) t += " " + std::to_string(c.gen) + ".0";
  if (c.width > 0) t += " x" + std::to_string(c.width);
  return t;
}
/* what was read now, for the warning and the log: «x4 at 16.0 GT/s» */
inline std::string measuredText(const Card &c) {
  char t[64];
  if (c.width > 0 && c.nowGts > 0.0) std::snprintf(t, sizeof t, "x%d · %.1f GT/s", c.width, c.nowGts);
  else if (c.width > 0) std::snprintf(t, sizeof t, "x%d", c.width);
  else return std::string();
  return t;
}

/* bytes a second the link carries, by its own arithmetic: the line code (8b/10b up to PCIe 2.0, 128b/130b after) and 85 % of
   it as payload, which is an assumption (the same one weft.h's figures were made with). 0 = not known */
inline double bytesPerSecond(int gen, int width) {
  static const double kGts[] = {0.0, 2.5, 5.0, 8.0, 16.0, 32.0, 64.0};
  if (gen < 1 || gen > 6 || width < 1) return 0.0;
  const double code = gen <= 2 ? 0.8 : 128.0 / 130.0;
  return kGts[gen] * 1e9 * (double)width * code / 8.0 * 0.85;
}
/* milliseconds `bytes` take to leave or reach that card. 0 = not known */
inline double crossingMs(double bytes, const Card &c) {
  const double rate = bytesPerSecond(c.gen, c.width);
  return rate > 0.0 ? bytes / rate * 1000.0 : 0.0;
}
/* from one card to the other: a read-back on one link and an upload on the other (two cards share no image) */
inline double crossingMs(double bytes, const Card &from, const Card &to) {
  const double a = crossingMs(bytes, from), b = crossingMs(bytes, to);
  return a > 0.0 && b > 0.0 ? a + b : 0.0;
}

/* Weft's analysis size for a frame, the same arithmetic as Weft::init (weft.cpp): about 540 rows, a whole reduction of the
   frame. The luminance that goes is R16F (2 bytes a texel) and the flow that comes back RGBA16F (8) */
inline void analysisSize(int w, int h, int *aw, int *ah, int rows = 540) {
  rows = std::max(64, rows);
  const int factor = std::max(1, (h + rows / 2) / rows);
  *aw = std::max(8, w / factor), *ah = std::max(8, h / factor);
}
inline double weftBytesOut(int w, int h) {
  int aw = 0, ah = 0;
  analysisSize(w, h, &aw, &ah);
  return (double)aw * (double)ah * 2.0;
}
inline double weftBytesBack(int w, int h) {
  int aw = 0, ah = 0;
  analysisSize(w, h, &aw, &ah);
  return (double)aw * (double)ah * 8.0;
}
/* what Weft's analysis on `there` adds to each real frame in crossings alone (its luminance out, its flow back), with the
   display card at `here`. The opposite card's own work and the two waits are on top, and are not known without measuring */
inline double weftCrossingMs(int w, int h, const Card &here, const Card &there) {
  const double out = crossingMs(weftBytesOut(w, h), here, there), back = crossingMs(weftBytesBack(w, h), there, here);
  return out > 0.0 && back > 0.0 ? out + back : 0.0;
}
/* the viewer on `there`: each finished picture (RGBA8) to the card the monitor hangs from */
inline double pictureBytes(int w, int h) { return (double)w * (double)h * 4.0; }
inline double pictureCrossingMs(int w, int h, const Card &there, const Card &here) { return crossingMs(pictureBytes(w, h), there, here); }
/* the part of the narrower of the two links that a picture for each refresh takes (1 = all of it). 0 = not known */
inline double pictureLinkShare(int w, int h, double hz, const Card &there, const Card &here) {
  const double a = bytesPerSecond(there.gen, there.width), b = bytesPerSecond(here.gen, here.width);
  if (a <= 0.0 || b <= 0.0 || hz <= 0.0) return 0.0;
  return pictureBytes(w, h) * hz / std::min(a, b);
}

/* ---- which card ---- */
/* The card opposite to the one that draws: a dedicated one that is not it. With several, the one with most link (lanes times
   two to the generation, as integ::secundariaNf counts it) and, level, the lowest address. nullptr when the drawing card is
   not known or there is no other: then there is nothing to choose */
inline const Card *opposite(const std::vector<Card> &cards, const std::string &drawingPci) {
  if (drawingPci.empty()) return nullptr;
  const auto reach = [](const Card &c) { return (long)c.width << std::max(0, c.gen); };
  const Card *best = nullptr;
  for (const Card &c : cards) {
    if (!c.dedicated || c.pci == drawingPci) continue;
    if (!best || reach(c) > reach(*best) || (reach(c) == reach(*best) && c.pci < best->pci)) best = &c;
  }
  return best;
}
inline const Card *byPci(const std::vector<Card> &cards, const std::string &pci) {
  for (const Card &c : cards)
    if (c.pci == pci) return &c;
  return nullptr;
}
/* (2.6.20) «Tarjeta de render». Rodolfo: «añade un boton de rendering card para el offload». Which card draws the games: the
   one chosen (`tarjeta_render` of integraciones.conf: everybody's from the Offload section, a game's own from its page),
   when it names one of this computer's dedicated cards; if not (nothing chosen, a card that is no longer there, the
   processor's), the card that shows the game, as since 2.6.12. With the games drawn on the card the monitor does NOT hang
   from, the viewer's card is the opposite one as it is: the weave, ShaderBeam and Weft all run there, each real frame
   crosses once to it and nothing goes back */
inline std::string drawingCard(const std::vector<Card> &cards, const std::string &chosenPci, const std::string &displayPci) {
  if (const Card *c = byPci(cards, chosenPci); c && c->dedicated) return c->pci;
  return displayPci;
}

/* ---- what was chosen, a line per monitor: «SAM-7861-305a4634 beam=no weft=si» ---- */
struct Choice {
  bool beam = false, weft = false;
  /* (3.0) our neural rendering's card (neural_offload.h): auto · game · roundtrip · second, «auto» when the line says nothing */
  std::string neural = "auto";
  bool operator==(const Choice &o) const { return beam == o.beam && weft == o.weft && neural == o.neural; }
  bool operator!=(const Choice &o) const { return !(*this == o); }
};
inline std::string path() { return rutaConfigOdyssey("offload"); }
inline std::map<std::string, Choice> told() {
  std::map<std::string, Choice> out;
  std::ifstream f(path());
  for (std::string line; std::getline(f, line);) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream in(line);
    std::string key, word;
    if (!(in >> key)) continue;
    Choice c;
    while (in >> word) {
      if (word == "beam=si") c.beam = true;
      else if (word == "weft=si") c.weft = true;
      else if (word.rfind("neural=", 0) == 0) c.neural = word.substr(7);
    }
    out[key] = c;
  }
  return out;
}
inline Choice of(const std::string &key) {
  const std::map<std::string, Choice> all = told();
  const auto it = all.find(key);
  return it == all.end() ? Choice() : it->second;
}
inline bool tell(const std::string &key, const Choice &choice) {
  if (key.empty() || key[0] == '#' || key.find_first_of(" \t\n") != std::string::npos) return false;
  std::map<std::string, Choice> all = told();
  all[key] = choice;
  std::error_code ec;
  const std::string file = path(), fresh = file + ".nuevo";
  std::filesystem::create_directories(std::filesystem::path(file).parent_path(), ec);
  {
    std::ofstream f(fresh, std::ios::trunc);
    f << "# Offload (Ajustes): what the viewer does on the card opposite to the one that draws, for each monitor.\n"
         "# beam: the viewer whole (the weave and ShaderBeam) there · weft: Weft's analysis there. si | no\n"
         "# neural: which card runs SpatialHub's own neural rendering. auto | game | roundtrip | second\n";
    for (const auto &one : all)
      f << one.first << " beam=" << (one.second.beam ? "si" : "no") << " weft=" << (one.second.weft ? "si" : "no")
        << (one.second.neural == "auto" || one.second.neural.empty() ? std::string() : " neural=" + one.second.neural) << "\n";
    f.flush();
    if (!f) return false;
  }
  std::filesystem::rename(fresh, file, ec);
  return !ec;
}

/* ---- what comes of it ---- */
struct Plan {
  bool second = false;        /* there is a card opposite to the one that draws */
  Card card;                  /* that card */
  bool already = false;       /* the monitor hangs from it: the viewer is there without moving anything */
  bool viewerMoves = false;   /* beam: the viewer opens its device there (looked at when the viewer starts) */
  bool weftRemote = false;    /* weft: its analysis there, through a second device of the viewer's */
  /* something goes there and a link on its way is x4 or narrower: the opposite card's or the display card's own (what
     crosses goes through both). `slow` is the card with that link */
  bool warn = false;
  Card slow;
  /* the card the viewer's device goes on */
  std::string viewerPci;
};
/* `drawingPci`: the card that draws what is under the viewer · `displayPci`: the one this monitor hangs from · `beamApplies`:
   ShaderBeam is for this monitor (a real CRT has its own beam) */
inline Plan plan(const std::vector<Card> &cards, const std::string &drawingPci, const std::string &displayPci, const Choice &choice,
                 bool beamApplies) {
  Plan p;
  p.viewerPci = displayPci;
  const Card *other = opposite(cards, drawingPci);
  if (!other) return p;
  p.second = true, p.card = *other;
  p.already = !displayPci.empty() && other->pci == displayPci;
  if (p.already) return p;   /* everything of the viewer is on the opposite card as it is */
  p.viewerMoves = choice.beam && beamApplies;
  if (p.viewerMoves) p.viewerPci = other->pci;
  /* with the viewer there, Weft is there whole: nothing of it is left to send */
  p.weftRemote = choice.weft && !p.viewerMoves;
  if (p.viewerMoves || p.weftRemote) {
    const Card *display = byPci(cards, displayPci);
    if (narrow(*other)) p.warn = true, p.slow = *other;
    else if (display && narrow(*display)) p.warn = true, p.slow = *display;
  }
  return p;
}

}  // namespace offload
