#pragma once
/* net_card.h — (3.2.36) on which graphics card the viewer's depth network may open: never on the one that draws the game.

   WHAT IT COMES FROM. Rodolfo, 12 Dec 2026, the first day with the game on one card (RTX 4090) and the monitors and the viewer on
   the other (RTX 5080): «la finalidad es librar a la tarjeta principal de toda carga complementaria». That day the viewer said
   «[tarjeta] lo pesado de la red (mde_large.onnx), en la RTX 4090, la secundaria; la RTX 5080 dibuja el 3D»: the rule sent the
   network's heavy part to «the secondary card», which it took to mean «a dedicated card that is not the viewer's», and in that
   layout the only such card is the game's own. Three things made it so:
     - the game's card was matched by NAME, read from the game's process, which the viewer does not have yet when the network
       opens (the window's pid arrives a second later): the rule ran with no game's card at all;
     - with no secondary card left, the rule fell back to «whatever else has room», in the engine's order, and the engine's first
       card was the game's;
     - a stored measurement, the network's own move to the card with most free memory and a retry on «GPU 1» could each land on
       the game's card too.

   THE RULE NOW. With the game drawn on another card than the viewer's, that card is not a candidate, a stored winner or a
   fallback: the network goes to a third dedicated card if there is one (the secondary one, as always), else to the viewer's own
   card, else to an integrated one, else to the CPU. With the game on the viewer's own card (one card for both, or the game on the
   monitor's card) nothing changes: the secondary card is the other one, as Rodolfo asked on 27 Nov («debe procesar lo pesado
   del modelo, no la principal»).

   The game's card is known by its PCI address (what the game's settings say: integ::renderCard, else the monitor's card), turned
   into the UUID the network's engine uses; its name is the last resort.

   Pure: no Vulkan, no CUDA. tools/test_net_card.cpp walks it. */
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace netcard {

/* a card as the network's engine sees it (DepthNet::Candidata) */
struct Card {
  int gpu = 0;            /* the engine's number (CUDA or HIP) */
  std::string id;         /* «gpu-<uuid>» (NVIDIA) or its PCI address (AMD) */
  std::string name;       /* short: «RTX 5080» */
  bool dedicated = true;  /* the processor's integrated one, no */
  bool fits = true;       /* the network has room on it */
};

struct Who {
  std::string viewerUuid, viewerPci;   /* the viewer's card (the monitor's) */
  std::string gameUuid, gamePci;       /* the card that draws the game under the viewer; both empty = not known by address */
  std::string gameName;                /* its name, when that is all there is (the game's own line) */
};

inline std::string lower(std::string s) {
  for (char &c : s)
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
  return s;
}

inline bool samePci(const std::string &a, const std::string &b) {
  unsigned d1 = 0, b1 = 0, s1 = 0, f1 = 0, d2 = 0, b2 = 0, s2 = 0, f2 = 0;
  return !a.empty() && !b.empty() && std::sscanf(a.c_str(), "%x:%x:%x.%x", &d1, &b1, &s1, &f1) == 4 &&
         std::sscanf(b.c_str(), "%x:%x:%x.%x", &d2, &b2, &s2, &f2) == 4 && d1 == d2 && b1 == b2 && s1 == s2 && f1 == f2;
}

inline bool isViewer(const Card &c, const Who &w) {
  return (!w.viewerUuid.empty() && lower(c.id) == lower(w.viewerUuid)) || samePci(c.id, w.viewerPci);
}

/* the card that draws the game, when that is ANOTHER card than the viewer's. With one card for both there is nothing to keep
   clear, and two cards of the same model cannot be told apart by name: the viewer's own is never «the game's» here */
inline bool isGame(const Card &c, const Who &w) {
  if (isViewer(c, w)) return false;
  if (!w.gameUuid.empty() && lower(c.id) == lower(w.gameUuid)) return true;
  if (samePci(c.id, w.gamePci)) return true;
  /* by name only while its UUID is not known: an address alone does not name an NVIDIA card to the network's engine */
  return w.gameUuid.empty() && !w.gameName.empty() && c.name == w.gameName;
}

/* whether the game is drawn on another card than the viewer's, as far as it is known by address */
inline bool gameElsewhere(const Who &w) {
  if (!w.gamePci.empty() && !w.viewerPci.empty()) return !samePci(w.gamePci, w.viewerPci);
  if (!w.gameUuid.empty() && !w.viewerUuid.empty()) return lower(w.gameUuid) != lower(w.viewerUuid);
  return false;
}

/* the network may run on this card at all (a stored winner, a fallback for lack of memory, a retry) */
inline bool allowed(const Card &c, const Who &w) { return !isGame(c, w); }

enum class Kind {
  None,        /* no card: the CPU */
  Secondary,   /* a dedicated card that is neither the viewer's nor the game's */
  Viewer,      /* the viewer's own card */
  Other        /* an integrated one */
};

struct Choice {
  std::vector<Card> cards;   /* best first; more than one = they are measured against each other */
  Kind kind = Kind::None;    /* of the first one */
};

/* Where the network's heavy part can go, of the cards with room. `measureAll` (ODYSSEYVK_TARJETA_MEDIR=todas, the tests'): every
   card with room, the game's included, in the engine's order */
inline Choice candidates(const std::vector<Card> &all, const Who &w, bool measureAll = false) {
  Choice ch;
  std::vector<Card> secondary, rest;
  for (const Card &c : all) {
    if (!c.fits) continue;
    if (measureAll) {
      rest.push_back(c);
      continue;
    }
    if (isGame(c, w)) continue;   /* the game has its card to itself */
    if (!isViewer(c, w) && c.dedicated) secondary.push_back(c);
    else rest.push_back(c);
  }
  if (!secondary.empty()) {
    ch.cards = secondary, ch.kind = Kind::Secondary;
    return ch;
  }
  if (!measureAll)   /* the viewer's own before an integrated one: it starts there, and is measured against the rest */
    std::stable_sort(rest.begin(), rest.end(), [&](const Card &a, const Card &b) { return isViewer(a, w) && !isViewer(b, w); });
  ch.cards = rest;
  ch.kind = rest.empty() ? Kind::None : isViewer(rest[0], w) ? Kind::Viewer : rest[0].dedicated ? Kind::Secondary : Kind::Other;
  return ch;
}

/* the engine numbers the network must never fall to by itself (DepthNet's own move for lack of memory) */
inline std::vector<int> forbidden(const std::vector<Card> &all, const Who &w) {
  std::vector<int> out;
  for (const Card &c : all)
    if (!allowed(c, w)) out.push_back(c.gpu);
  return out;
}

}  // namespace netcard
