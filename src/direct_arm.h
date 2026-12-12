#pragma once
/* direct_arm.h — (3.2.34) when `spatialhub game` arms the direct frames (capa/direct_present.h, capa/direct_share.h) for a game.

   The direct path is for a game drawn on another card than the one the desktop is composited on: there a present to the game's
   window crosses cards pixel by pixel (MEASURED on 12 Dec 2026: 9 frames a second at 3840x2160, cut in bands). On the same card
   the window's own path hands the frame over as it is, and the direct one would only add a copy: not armed.

   The launcher knows the desktop's card (compositor_card.h) and what the game's settings say about the game's; the game may
   still end up on another one (its own launcher, a line that names a card), so the launcher also tells the layer the desktop's
   card (SPATIALHUB_DIRECT_DESKTOP_PCI) and the layer, which sees the card the game really opened, stands aside when it is
   that one.

   Not armed inside gamescope (the game presents to gamescope there, on its own card: what crosses cards is gamescope's window,
   which this layer does not see), nor with a frame generator inside the game (MAKO FG, lsfg-vk: they work on the presents the
   direct path takes away). SPATIALHUB_DIRECT_FRAMES in the game's line rules: 0 keeps it off, 1 arms it anyway (the layer still
   stands aside on the desktop's card). A value the launcher exported itself is marked with SPATIALHUB_DIRECT_BY_LAUNCHER, so
   that a launcher started from another does not take it for the user's; an empty value is as if it were not there.

   Pure. tools/test_direct_frames.cpp walks it. */
#include <cstddef>
#include <string>

namespace directarm {

enum class Why { Arm, UserSaid, InsideGamescope, GeneratorInGame, OneCard, NoDesktopCard, SameCard };

struct In {
  const char *userSaid = nullptr;   /* SPATIALHUB_DIRECT_FRAMES as the game's line brings it, or null */
  bool insideGamescope = false;
  bool generatesInGame = false;
  size_t cards = 0;                 /* graphics cards a game can be put on */
  std::string desktopCard;          /* PCI address of the card the desktop is composited on; empty = not known */
  std::string gameCard;             /* the one the game's settings put it on; empty = not known (the layer will see) */
};

struct Decision {
  bool arm = false;
  Why why = Why::OneCard;
};

inline Decision decide(const In &in) {
  if (in.userSaid && *in.userSaid) return {in.userSaid[0] == '1' && !in.userSaid[1], Why::UserSaid};
  if (in.insideGamescope) return {false, Why::InsideGamescope};
  if (in.generatesInGame) return {false, Why::GeneratorInGame};
  if (in.cards < 2) return {false, Why::OneCard};
  if (in.desktopCard.empty()) return {false, Why::NoDesktopCard};
  if (!in.gameCard.empty() && in.gameCard == in.desktopCard) return {false, Why::SameCard};
  return {true, Why::Arm};
}

/* for the launcher's log; empty where there is nothing worth a line (one card) */
inline const char *text(Why w) {
  switch (w) {
    case Why::Arm: return "its frames go straight to the viewer while it shows the game, not through its window";
    case Why::UserSaid: return "as SPATIALHUB_DIRECT_FRAMES in its line says";
    case Why::InsideGamescope: return "inside gamescope its frames go through gamescope's window, as always";
    case Why::GeneratorInGame: return "a frame generator works inside the game, so its frames go through its window, as always";
    case Why::NoDesktopCard: return "the desktop's card is not known, so its frames go through its window, as always";
    case Why::SameCard: return "it is drawn on the card the desktop is composited on, where its window costs nothing";
    default: return "";
  }
}

}  // namespace directarm
