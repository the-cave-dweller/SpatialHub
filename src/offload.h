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

   (3.0.28: each stage has a row of its own now, see «every stage, on either card» below; what follows is how the two first
   options came to be.) The two options, each kept for its monitor (pantallas::keyOf) in ~/.config/spatialhub/offload, both off as they came:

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

#include "config_dir.h"
#include "util.h"

namespace offload {

struct Card {
  std::string pci;        /* «0000:05:00.0» */
  std::string name;       /* «RTX 5080» */
  int gen = 0;            /* the PCIe generation its link gives (the lesser of the card and its slot); 0 = not known */
  int width = 0;          /* the lanes negotiated (current_link_width, at most the slot's); 0 = not known */
  double nowGts = 0.0;    /* current_link_speed as read now, in GT/s (it drops at rest); 0 = not read */
  bool dedicated = true;  /* not the processor's */
  int busy = -1;          /* (3.0.28) how busy it is now, in %, where the driver says it (NVML, amdgpu); -1 = not known */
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

/* Warn about four-lane round trips. Automatic also checks generation, traffic and observed load. */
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

/* ---- (3.0.28) every stage, on either card ----
   Rodolfo, 7 Dec 2026: «debe haber una opción para la otra tarjeta por si conectamos el monitor a la misma, en todo offload»,
   and then «o sea, si esta es render card y la otra tiene el output» and «así no regresa los frames». Each stage of the viewer
   has its own row, and each row three choices, named by the card's ROLE so that they mean the same whichever card the monitor
   hangs from:
     auto     «Automático»: what this file decides (decide, below), shown with its reason;
     output   «Tarjeta de salida»: the card the monitor hangs from, which presents;
     other    the card that is NOT the output one: «Tarjeta de render» when the games are drawn there (render ≠ output), «Otra
              tarjeta» when the monitor hangs from the render card (Rodolfo's computer today: the Odyssey and the games on the
              RTX 4090, the RTX 5080 idle).
   The stages:
     viewer    the viewer's whole Vulkan device (the weave, ShaderBeam, the effects and Weft whole with it). On the other card,
               each real frame crosses there and each finished picture crosses back once per REFRESH. Before 3.0.28 only
               ShaderBeam's switch moved it; now it is a row of its own;
     analysis  Weft's analysis (weft_remote.h): luminance out, flow back, once per real frame;
     compose   Weft whole (weft_compose.h): the real frame goes, the analysis and the generated frames are made there, and only
               the generated frames that will be PRESENTED come back, at most one per refresh (in Mailbox the newest; the
               ones Mailbox would drop are never made nor carried). It carries the analysis with it;
     effects   the ReShade chain. It runs where the weave is (the depth map and the picture it draws on are the viewer's), so
               on the other card it goes with the viewer;
     beam      ShaderBeam, the last step of the weave on every refresh: it is the picture itself, so it runs where the viewer
               runs, and choosing it on the other card moves the viewer there (what «ShaderBeam: el visor en la otra
               tarjeta» did since 2.6.20).
   Automatic, render ≠ output: ONE WAY. The game draws on the render card, each real frame crosses once to the output card,
   and everything else (the viewer, Weft whole, the effects, ShaderBeam, the neural rendering «la muestra ella») runs there:
   nothing ever comes back. It is the recommended arrangement. Any «Tarjeta de render» choice sends frames back to the card
   that drew them and is marked as costlier, with its figures.
   Automatic, render = output (one card draws and shows): the viewer stays (moving it costs a picture per refresh across the
   link); Weft's analysis goes to the other card when its link is not narrow and that card is not busy; Weft whole goes when the
   frames it carries fit in the links, the card that draws is saturated and the other one is not. Otherwise each stays.
   Pure: tools/prueba_offload.cpp. */
enum Where { kAuto = 0, kOutput = 1, kOther = 2 };
enum Stage { kViewer = 0, kAnalysis, kCompose, kEffects, kBeam, kStages };
inline const char *stageWord(int s) {
  static const char *const k[kStages] = {"viewer", "analysis", "compose", "effects", "beam"};
  return s >= 0 && s < kStages ? k[s] : "?";
}
inline const char *whereWord(Where w) { return w == kOutput ? "output" : w == kOther ? "other" : "auto"; }
/* «si» and «no» are the words of before 3.0.28 (weft=si, beam=si): on the other card, or as it comes */
inline Where whereOf(const std::string &v) {
  if (v == "other" || v == "si") return kOther;
  if (v == "output") return kOutput;
  return kAuto;
}

/* ---- what was chosen, a line per monitor: «SAM-7861-305a4634 viewer=auto analysis=other compose=auto effects=auto beam=auto» ---- */
struct Choice {
  Where at[kStages] = {kAuto, kAuto, kAuto, kAuto, kAuto};
  /* (3.0) our neural rendering's card (neural_offload.h): auto · game · roundtrip · second, «auto» when the line says nothing */
  std::string neural = "auto";
  Where operator[](Stage s) const { return at[s]; }
  Choice &set(Stage s, Where w) {
    at[s] = w;
    return *this;
  }
  bool operator==(const Choice &o) const {
    for (int s = 0; s < kStages; s++)
      if (at[s] != o.at[s]) return false;
    return neural == o.neural;
  }
  bool operator!=(const Choice &o) const { return !(*this == o); }
  bool any(Where w) const {
    for (Where x : at)
      if (x == w) return true;
    return false;
  }
};
// Temporary policy only. Do not persist the shield over a monitor's preferences.
inline Choice viewerOnly() {
  Choice choice;
  for (auto &stage : choice.at) stage = kOutput;
  return choice;
}
/* Keep a mixed advanced choice visible until the user explicitly moves Weft.
   The live switch must not alter the placement of the viewer or the neural model. */
inline int weftPlacement(const Choice &choice) {
  if (choice[kCompose] == kOther) return kOther;
  return choice[kAnalysis] == choice[kCompose] ? int(choice[kAnalysis]) : -1;
}
inline Choice withWeft(Choice choice, Where where) {
  choice.set(kAnalysis, where).set(kCompose, where);
  return choice;
}

// Two boards can have the same marketing name. Keep them distinguishable.
inline std::string cardLabel(const std::vector<Card> &cards, const Card &card) {
  if (card.name.empty()) return card.pci;
  for (const auto &peer : cards)
    if (peer.dedicated && peer.pci != card.pci && peer.name == card.name)
      return card.name + " · " + card.pci;
  return card.name;
}

/* The game plugin reports an actual device. The outer window may be Gamescope
   and can name a different device. Never guess from a partial GPU name. */
inline std::string gameDevice(const std::vector<Card> &cards, const std::string &live, const std::string &configured,
                              const std::string &named, const std::string &fallback) {
  for (const auto *pci : {&live, &configured})
    if (const auto *card = byPci(cards, *pci); card && card->dedicated) return card->pci;
  const Card *match = nullptr;
  for (const auto &card : cards) {
    if (!card.dedicated || card.name.empty() || named.empty()) continue;
    if (card.name == named || (named.size() > card.name.size() && named.compare(named.size() - card.name.size(), card.name.size(), card.name) == 0)) {
      if (match) return fallback;
      match = &card;
    }
  }
  return match ? match->pci : fallback;
}
inline std::string path() { return confdir::ofHome() + "/offload"; }
/* The neural settings merge needs to distinguish a missing neural= from an explicit auto. */
inline std::map<std::string, Choice> told(const std::string &inheritedNeural = "auto") {
  std::map<std::string, Choice> out;
  std::ifstream f(path());
  for (std::string line; std::getline(f, line);) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream in(line);
    std::string key, word;
    if (!(in >> key)) continue;
    Choice c;
    c.neural = inheritedNeural;
    while (in >> word) {
      const size_t eq = word.find('=');
      if (eq == std::string::npos) continue;
      const std::string k = word.substr(0, eq), v = word.substr(eq + 1);
      if (k == "neural") c.neural = v;
      else if (k == "weft") c.at[kAnalysis] = whereOf(v);   /* before 3.0.28: Weft's analysis */
      else
        for (int s = 0; s < kStages; s++)
          if (k == stageWord(s)) c.at[s] = whereOf(v);
    }
    out[key] = c;
  }
  return out;
}
inline Choice of(const std::string &key, const std::string &inheritedNeural = "auto") {
  const std::map<std::string, Choice> all = told(inheritedNeural);
  const auto it = all.find(key);
  if (it != all.end()) return it->second;
  Choice c;
  c.neural = inheritedNeural;
  return c;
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
    f << "# Offload (Ajustes): which card runs each stage of the viewer, for each monitor. auto | output | other\n"
         "# output: the card the monitor hangs from · other: the one that is not (the render card when the games are drawn there)\n"
         "# viewer: the viewer whole · analysis: Weft's analysis · compose: Weft whole · effects: ReShade · beam: ShaderBeam\n"
         "# neural: which card runs SpatialHub's own neural rendering. auto | game | roundtrip | second\n";
    for (const auto &one : all) {
      f << one.first;
      for (int s = 0; s < kStages; s++) f << " " << stageWord(s) << "=" << whereWord(one.second.at[s]);
      f << (one.second.neural == "auto" || one.second.neural.empty() ? std::string() : " neural=" + one.second.neural) << "\n";
    }
    f.flush();
    if (!f) return false;
  }
  std::filesystem::rename(fresh, file, ec);
  return !ec;
}

/* ---- the cards' roles ---- */
struct Layout {
  bool known = false;    /* the monitor's card is known */
  bool second = false;   /* there is a card besides the output one */
  bool split = false;    /* the games are drawn on a card that is not the output one */
  Card output, render, other;   /* `other`: the card that is not the output one (the render card when split) */
};
inline Layout layoutOf(const std::vector<Card> &cards, const std::string &renderPci, const std::string &outputPci) {
  Layout l;
  const Card *out = byPci(cards, outputPci);
  if (!out) return l;
  l.known = true, l.output = *out;
  const Card *ren = byPci(cards, renderPci);
  l.render = ren && ren->dedicated ? *ren : *out;
  l.split = l.render.pci != l.output.pci;
  const Card *o = l.split ? &l.render : opposite(cards, outputPci);
  if (o) l.second = true, l.other = *o;
  return l;
}

/* ---- what is being shown: the figures are worked out for it ---- */
struct Load {
  int w = 3840, h = 2160;
  double hz = 165.0;      /* the panel's refresh */
  double fps = 60.0;      /* real frames a second */
  int mult = 2;           /* Weft's multiplier: so many frames shown for each real one */
  bool mailbox = false;   /* Weft presents in Mailbox */
  bool weft = true, effects = false, beam = false;   /* on for this monitor */
  bool beamApplies = false;   /* ShaderBeam is for this kind of screen */
};
/* frames shown a second, and of them the generated ones (what Weft whole sends back: the real ones are here already) */
inline double presentedPerSecond(const Load &l) {
  const double made = l.weft ? l.fps * std::max(1, l.mult) : l.fps;
  return std::max(0.0, std::min(l.hz, made));
}
inline double generatedBackPerSecond(const Load &l) {
  if (!l.weft || l.mult < 2) return 0.0;
  return presentedPerSecond(l) * (double)(l.mult - 1) / (double)l.mult;
}
/* the generated frames Weft composes a second where it composes them all: in Mailbox every one of the batch, shown or not */
inline double composedPerSecond(const Load &l) { return l.weft && l.mult > 1 ? l.fps * (double)(l.mult - 1) : 0.0; }

/* ---- what Automatic and the choices come to ---- */
enum Reason {
  kNoReason = 0,
  kChosen,            /* chosen in its row */
  kOneCard,           /* there is no other card */
  kOneWay,            /* render ≠ output: everything on the output card, nothing comes back */
  kPicturePerRefresh, /* the viewer stays: elsewhere a picture per refresh would cross */
  kNarrowLink,        /* insufficient link capacity or missing telemetry on a narrow link */
  kLinkFull,          /* what it carries would take too much of a link */
  kRenderIdle,        /* the card that draws is not saturated: nothing to win */
  kOtherBusy,         /* the other card is busy itself */
  kFits,              /* it fits: it goes */
  kWithViewer,        /* it goes where the viewer is */
  kNeedsViewer,       /* it can only go with the viewer, which stays */
  kWithCompose,       /* Weft's analysis goes with its composition */
  kOff                /* the thing is off for this monitor */
};
struct Decision {
  Where at[kStages] = {kOutput, kOutput, kOutput, kOutput, kOutput};   /* never kAuto */
  bool automatic[kStages] = {true, true, true, true, true};
  Reason why[kStages] = {};
  bool roundTrip = false;   /* something goes back to the card that drew it */
  Where operator[](Stage s) const { return at[s]; }
};

/* bytes a second a card's link takes one way, as measured with the plugin's tests/offload_bench (neural_offload.h): 84 % of the
   raw rate down (to the card) and 81 % up. `lanes` > 0: that many lanes instead of the card's own */
inline double rawRate(int gen, int width) {
  static const double kGts[] = {0.0, 2.5, 5.0, 8.0, 16.0, 32.0, 64.0};
  if (gen < 1 || gen > 6 || width < 1) return 0.0;
  const double code = gen <= 2 ? 0.8 : 128.0 / 130.0;
  return kGts[gen] * 1e9 * (double)width * code / 8.0;
}
inline double downRate(const Card &c, int lanes = 0) { return rawRate(c.gen, lanes > 0 ? lanes : c.width) * 0.84; }
inline double upRate(const Card &c, int lanes = 0) { return rawRate(c.gen, lanes > 0 ? lanes : c.width) * 0.81; }

/* what crosses, in bytes and whole frames a second, from the output card to the other one and back */
struct Traffic {
  double toOther = 0.0, toOutput = 0.0;           /* bytes a second */
  double framesToOther = 0.0, framesToOutput = 0.0;   /* whole frames a second (the luminance and the flow are not frames) */
  double outputShare = 0.0, otherShare = 0.0;     /* of each card's link, the busier way (1 = all of it); 0 = not known */
  double outputShare8 = 0.0, otherShare8 = 0.0;   /* the same with both cards at x8 */
  double pictureMs = 0.0;   /* one whole frame from one card to the other (its read-back and its upload) */
  bool any() const { return toOther > 0.0 || toOutput > 0.0; }
};
inline Traffic trafficOf(const Layout &l, const Decision &d, const Load &load) {
  Traffic t;
  if (!l.second) return t;
  const double frame = (double)load.w * (double)load.h * 4.0;
  const bool viewerAway = d[kViewer] == kOther;
  if (l.split) t.framesToOutput += load.fps;   /* the game's frame, from the card that draws to the one that shows: always */
  if (viewerAway) {
    t.framesToOther += load.fps;                 /* the capture, to the viewer */
    t.framesToOutput += load.hz;                   /* a picture each refresh: the output card presents every one */
  } else if (d[kCompose] == kOther && load.weft) {
    t.framesToOther += load.fps;
    t.framesToOutput += generatedBackPerSecond(load);
  } else if (d[kAnalysis] == kOther && load.weft) {
    t.toOther += load.fps * weftBytesOut(load.w, load.h);
    t.toOutput += load.fps * weftBytesBack(load.w, load.h);
  }
  t.toOther += t.framesToOther * frame, t.toOutput += t.framesToOutput * frame;
  const auto share = [&](const Card &c, double down, double up, int lanes) {
    const double dr = downRate(c, lanes), ur = upRate(c, lanes);
    if (dr <= 0.0 || ur <= 0.0) return 0.0;
    return std::max(down / dr, up / ur);
  };
  t.outputShare = share(l.output, t.toOutput, t.toOther, 0), t.otherShare = share(l.other, t.toOther, t.toOutput, 0);
  t.outputShare8 = share(l.output, t.toOutput, t.toOther, 8), t.otherShare8 = share(l.other, t.toOther, t.toOutput, 8);
  const double a = upRate(l.other) > 0.0 && downRate(l.output) > 0.0 ? frame / upRate(l.other) + frame / downRate(l.output) : 0.0;
  t.pictureMs = a * 1000.0;
  return t;
}

// A 4.0 x4 (or equivalent) link is enough to try offloading work. On
// narrow links require actual load readings on both cards. The split layout
// needs no round trip and should always keep the work on the display GPU.
inline bool helperLink(const Card &card) {
  return card.width >= 4 && bytesPerSecond(card.gen, card.width) >= bytesPerSecond(4, 4);
}
inline bool helperReady(const Layout &l) {
  return helperLink(l.output) && helperLink(l.other) && (!(narrow(l.output) || narrow(l.other)) ||
      (l.output.busy >= 0 && l.other.busy >= 0));
}
inline bool flowFits(const Layout &l, const Load &load) {
  if (load.w <= 0 || load.h <= 0 || !(load.fps > 0)) return false;
  const double ms = weftCrossingMs(load.w, load.h, l.output, l.other);
  return ms > 0.0 && ms * load.fps < 250.0;
}

// The same transfer budget applies when starting and when retaining a
// batch on another GPU. A change in frame rate can exhaust it mid-game.
inline bool wholeFits(const Layout &l, const Load &load) {
  Decision remote;
  remote.at[kCompose] = remote.at[kAnalysis] = kOther;
  const Traffic whole = trafficOf(l, remote, load);
  const double refreshMs = load.hz > 0.0 ? 1000.0 / load.hz : 16.7;
  return whole.outputShare > 0.0 && whole.outputShare <= 0.6 && whole.otherShare > 0.0 && whole.otherShare <= 0.6 &&
         whole.pictureMs <= refreshMs * 0.5 && 2.0 * whole.pictureMs + 3.0 <= 900.0 / std::max(1.0, load.fps);
}

/* Which card runs each stage. ShaderBeam chosen on the other card moves the viewer there only while it is on and for this screen
   (load.beam, load.beamApplies), as since 2.6.20 */
inline Decision decide(const Layout &l, const Choice &c, const Load &load) {
  Decision d;
  for (int s = 0; s < kStages; s++) d.automatic[s] = c.at[s] == kAuto, d.why[s] = kNoReason;
  if (!l.second) {
    for (int s = 0; s < kStages; s++) d.at[s] = kOutput, d.why[s] = kOneCard;
    return d;
  }
  /* the viewer: chosen, or moved by ShaderBeam chosen there while it is on; Automatic keeps it on the output card */
  const bool beamMoves = c[kBeam] == kOther && load.beam && load.beamApplies;
  if (c[kViewer] == kOther || beamMoves) d.at[kViewer] = kOther, d.why[kViewer] = kChosen;
  else d.at[kViewer] = kOutput, d.why[kViewer] = c[kViewer] == kOutput ? kChosen : l.split ? kOneWay : kPicturePerRefresh;
  if (d[kViewer] == kOther) {
    for (int s = kAnalysis; s < kStages; s++) d.at[s] = kOther, d.why[s] = kWithViewer;
    d.roundTrip = true;
    return d;
  }
  /* the viewer on the output card: ShaderBeam and the effects are with it */
  d.at[kBeam] = kOutput, d.why[kBeam] = c[kBeam] == kOther ? (load.beam && load.beamApplies ? kWithViewer : kOff) : c[kBeam] == kOutput ? kChosen : kWithViewer;
  d.at[kEffects] = kOutput, d.why[kEffects] = c[kEffects] == kOther ? kNeedsViewer : c[kEffects] == kOutput ? kChosen : kWithViewer;
  /* Weft whole, and its analysis */
  if (c[kCompose] == kOther) {
    d.at[kCompose] = kOther, d.why[kCompose] = kChosen;
  } else if (c[kCompose] == kOutput) {
    d.at[kCompose] = kOutput, d.why[kCompose] = kChosen;
  } else if (l.split) {
    d.at[kCompose] = kOutput, d.why[kCompose] = kOneWay;
  } else if (!load.weft) {
    d.at[kCompose] = kOutput, d.why[kCompose] = kOff;
  } else if (!helperReady(l)) {
    d.at[kCompose] = kOutput, d.why[kCompose] = kNarrowLink;
  } else if (load.mult < 2 || !flowFits(l, load) || !wholeFits(l, load)) {
    /* the link would be too full, a picture would take half a refresh, or a batch's first picture (the frame there and a picture
       back, and the work: MEASURED 11 ms at 2560x1440 on today's x4 link) would not be back within the real frame's interval,
       which is as late as FgVideo can show a batch (fg_pacing.h carry keeps one batch before) */
    d.at[kCompose] = kOutput, d.why[kCompose] = kLinkFull;
  } else if (l.other.busy >= 60) {
    d.at[kCompose] = kOutput, d.why[kCompose] = kOtherBusy;
  } else if (l.output.busy < 75) {   /* not known (-1) counts as not saturated: nothing is sent on a guess */
    d.at[kCompose] = kOutput, d.why[kCompose] = kRenderIdle;
  } else {
    d.at[kCompose] = kOther, d.why[kCompose] = kFits;
  }
  if (d[kCompose] == kOther) {
    d.at[kAnalysis] = kOther, d.why[kAnalysis] = kWithCompose;
  } else if (c[kAnalysis] != kAuto) {
    d.at[kAnalysis] = c[kAnalysis], d.why[kAnalysis] = kChosen;
  } else if (l.split) {
    d.at[kAnalysis] = kOutput, d.why[kAnalysis] = kOneWay;
  } else if (!load.weft) {
    d.at[kAnalysis] = kOutput, d.why[kAnalysis] = kOff;
  } else if (!helperReady(l)) {
    d.at[kAnalysis] = kOutput, d.why[kAnalysis] = kNarrowLink;
  } else if (!flowFits(l, load)) {
    d.at[kAnalysis] = kOutput, d.why[kAnalysis] = kLinkFull;
  } else if (l.other.busy >= 60) {
    d.at[kAnalysis] = kOutput, d.why[kAnalysis] = kOtherBusy;
  } else if (l.output.busy >= 0 && l.output.busy < 70) {
    d.at[kAnalysis] = kOutput, d.why[kAnalysis] = kRenderIdle;
  } else {
    d.at[kAnalysis] = kOther, d.why[kAnalysis] = kFits;
  }
  d.roundTrip = d[kAnalysis] == kOther || d[kCompose] == kOther;
  return d;
}
/* the figures of one row on the other card, everything else on the output card: what that row alone would add */
inline Traffic rowTraffic(const Layout &l, Stage s, const Load &load) {
  Decision d;
  d.at[s] = kOther;
  if (s == kCompose) d.at[kAnalysis] = kOther;
  if (s == kEffects || s == kBeam) d.at[kViewer] = kOther;   /* they go with the viewer */
  if (d[kViewer] == kOther)
    for (int k = kAnalysis; k < kStages; k++) d.at[k] = kOther;
  return trafficOf(l, d, load);
}
/* the arrangement with nothing on the other card: in a split layout, the one-way crossing that is there anyway */
inline Traffic baseTraffic(const Layout &l, const Load &load) { return trafficOf(l, Decision{}, load); }

/* (3.0.28) Which generated frames of a batch will be SHOWN, so that Weft whole on the other card composes and carries back only
   those. `dues`: when each slot of the batch is due (fgpacing::plan: the generated ones, then the real one that closes it).
   The first generated one is shown at once; after it, the next one due at least 85 % of a refresh later, and so on: at most
   one per refresh (FIFO with x3 at 60 on 165 Hz shows both of its, 5.6 ms apart: MEASURED, with 95 % only one came back). Where the refreshes fall is not known here, so this is what Mailbox shows on average (the newest of each
   refresh) and what FIFO or just in time present. 0 refresh: all of them */
inline std::vector<int> keptSlots(const std::vector<double> &dues, double refreshSeconds) {
  std::vector<int> kept;
  if (dues.size() < 2) return kept;
  for (int i = 0; i + 1 < (int)dues.size(); i++)
    if (kept.empty() || refreshSeconds <= 0.0 || dues[(size_t)i] - dues[(size_t)kept.back()] >= refreshSeconds * 0.85) kept.push_back(i);
  return kept;
}

/* ---- what the viewer does with it (vkview.cpp) ---- */
struct Plan {
  bool second = false;        /* there is a card besides the output one */
  Card card;                  /* that card */
  bool already = false;       /* the games are drawn on the other card: the viewer is on the output one, as it is */
  bool viewerMoves = false;   /* the viewer opens its device on the other card (looked at when the viewer starts) */
  bool weftRemote = false;    /* Weft's analysis there, through a second device of the viewer's */
  bool weftCompose = false;   /* (3.0.28) Weft whole there: the generated frames come back */
  /* something goes there and a link on its way is x4 or narrower: `slow` is the card with that link */
  bool warn = false;
  Card slow;
  std::string viewerPci;      /* the card the viewer's device goes on */
  Decision decision;
};
/* `drawingPci`: the card that draws what is under the viewer · `displayPci`: the one this monitor hangs from */
inline Plan plan(const std::vector<Card> &cards, const std::string &drawingPci, const std::string &displayPci, const Choice &choice,
                 const Load &load) {
  Plan p;
  p.viewerPci = displayPci;
  const Layout l = layoutOf(cards, drawingPci, displayPci);
  if (!l.second) return p;
  p.second = true, p.card = l.other, p.already = l.split;
  p.decision = decide(l, choice, load);
  p.viewerMoves = p.decision[kViewer] == kOther;
  if (p.viewerMoves) p.viewerPci = l.other.pci;
  p.weftCompose = !p.viewerMoves && p.decision[kCompose] == kOther;
  p.weftRemote = !p.viewerMoves && !p.weftCompose && p.decision[kAnalysis] == kOther;
  if (p.viewerMoves || p.weftRemote || p.weftCompose) {
    if (narrow(l.other)) p.warn = true, p.slow = l.other;
    else if (narrow(l.output)) p.warn = true, p.slow = l.output;
  }
  return p;
}

}  // namespace offload
