/* test_net_card.cpp — (3.2.36) the rule of src/net_card.h: on which card the viewer's depth network may open. No Vulkan, no
   CUDA, no game: tools/test_net_card.sh builds and runs it. The cards are Rodolfo's (RTX 4090 at 0000:01:00.0, RTX 5080 at
   0000:03:00.0, the Radeon of the Ryzen at 0000:7a:00.0) in the layouts he has used. */
#include <cstdio>

#include "../src/net_card.h"

static int g_failed = 0, g_checks = 0;
#define CHECK(x)                                                              \
  do {                                                                        \
    g_checks++;                                                               \
    if (!(x)) g_failed++, std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); \
  } while (0)

using netcard::Card;
using netcard::Kind;
using netcard::Who;

static Card card(int gpu, const char *id, const char *name, bool dedicated = true, bool fits = true) {
  Card c;
  c.gpu = gpu, c.id = id, c.name = name, c.dedicated = dedicated, c.fits = fits;
  return c;
}

static const char *k4090 = "GPU-4973ad92-05ea-8a00-f23d-b81b1b2d141a", *k5080 = "GPU-ca3a3844-6cb5-2040-cebd-56c40b31a565";

int main() {
  /* the engine's order on his computer: CUDA 0 is the RTX 4090 */
  const std::vector<Card> two = {card(0, k4090, "RTX 4090"), card(1, k5080, "RTX 5080")};

  {   /* 12 Dec 2026: the game on the RTX 4090, the monitors and the viewer on the RTX 5080 */
    Who w;
    w.viewerUuid = "gpu-ca3a3844-6cb5-2040-cebd-56c40b31a565", w.viewerPci = "0000:03:00.0";
    w.gameUuid = "gpu-4973ad92-05ea-8a00-f23d-b81b1b2d141a", w.gamePci = "0000:01:00.0";
    CHECK(netcard::gameElsewhere(w));
    CHECK(netcard::isViewer(two[1], w) && !netcard::isViewer(two[0], w));
    CHECK(netcard::isGame(two[0], w) && !netcard::isGame(two[1], w));
    const netcard::Choice ch = netcard::candidates(two, w);
    CHECK(ch.cards.size() == 1 && ch.cards[0].gpu == 1 && ch.kind == Kind::Viewer);   /* the viewer's own, never the game's */
    CHECK(!netcard::allowed(two[0], w) && netcard::allowed(two[1], w));
    CHECK(netcard::forbidden(two, w) == std::vector<int>{0});
    /* the viewer's card has no room: no card at all (the CPU), not the game's */
    std::vector<Card> full = two;
    full[1].fits = false;
    const netcard::Choice none = netcard::candidates(full, w);
    CHECK(none.cards.empty() && none.kind == Kind::None);
    /* the tests' «measure them all» still sees every card with room */
    CHECK(netcard::candidates(two, w, true).cards.size() == 2);
    CHECK(netcard::candidates(two, w, true).cards[0].gpu == 0);
  }
  {   /* what happened that day: the rule ran before the game's card was known. By address it is known from the settings */
    Who early;
    early.viewerUuid = "gpu-ca3a3844-6cb5-2040-cebd-56c40b31a565", early.viewerPci = "0000:03:00.0";
    const netcard::Choice was = netcard::candidates(two, early);
    CHECK(was.cards.size() == 1 && was.cards[0].gpu == 0 && was.kind == Kind::Secondary);   /* the RTX 4090: «la secundaria» */
    CHECK(!netcard::gameElsewhere(early));
    early.gamePci = "0000:01:00.0";   /* only the address: the engine names an NVIDIA card by its UUID, so nothing matches yet */
    CHECK(netcard::gameElsewhere(early));
    CHECK(netcard::candidates(two, early).cards.size() == 1 && netcard::candidates(two, early).cards[0].gpu == 0);
    early.gameName = "RTX 4090";      /* its name, from the list of cards a game can be put on: enough while there is no UUID */
    CHECK(netcard::candidates(two, early).cards.size() == 1 && netcard::candidates(two, early).cards[0].gpu == 1);
    early.gameName.clear();
    early.gameUuid = k4090;           /* the UUID of the Vulkan device at that address, upper case as CUDA prints it */
    const netcard::Choice now = netcard::candidates(two, early);
    CHECK(now.cards.size() == 1 && now.cards[0].gpu == 1 && now.kind == Kind::Viewer);
  }
  {   /* until that day: the Odyssey, the viewer and the game on the RTX 4090, the RTX 5080 free */
    Who w;
    w.viewerUuid = "gpu-4973ad92-05ea-8a00-f23d-b81b1b2d141a", w.viewerPci = "0000:01:00.0";
    w.gameUuid = w.viewerUuid, w.gamePci = w.viewerPci;
    CHECK(!netcard::gameElsewhere(w));
    CHECK(!netcard::isGame(two[0], w) && !netcard::isGame(two[1], w));   /* one card for both: nothing to keep clear */
    const netcard::Choice ch = netcard::candidates(two, w);
    CHECK(ch.cards.size() == 1 && ch.cards[0].gpu == 1 && ch.kind == Kind::Secondary);   /* the RTX 5080, as always */
    CHECK(netcard::forbidden(two, w).empty());
  }
  {   /* the monitor on the RTX 4090 and the game sent to the RTX 5080 (4 Dec): neither is free, the viewer's own takes it */
    Who w;
    w.viewerUuid = "gpu-4973ad92-05ea-8a00-f23d-b81b1b2d141a", w.viewerPci = "0000:01:00.0";
    w.gameUuid = "gpu-ca3a3844-6cb5-2040-cebd-56c40b31a565", w.gamePci = "0000:03:00.0";
    const netcard::Choice ch = netcard::candidates(two, w);
    CHECK(ch.cards.size() == 1 && ch.cards[0].gpu == 0 && ch.kind == Kind::Viewer);
    CHECK(netcard::forbidden(two, w) == std::vector<int>{1});
  }
  {   /* three cards: the third dedicated one is the secondary, before the viewer's own */
    std::vector<Card> three = two;
    three.push_back(card(2, "GPU-00000000-1111-2222-3333-444444444444", "RTX 3060"));
    Who w;
    w.viewerUuid = "gpu-ca3a3844-6cb5-2040-cebd-56c40b31a565", w.viewerPci = "0000:03:00.0";
    w.gameUuid = "gpu-4973ad92-05ea-8a00-f23d-b81b1b2d141a";
    const netcard::Choice ch = netcard::candidates(three, w);
    CHECK(ch.cards.size() == 1 && ch.cards[0].gpu == 2 && ch.kind == Kind::Secondary);
  }
  {   /* an integrated one beside the viewer's: both are candidates (they are measured), the viewer's first */
    const std::vector<Card> withIgpu = {card(0, "0000:7a:00.0", "Radeon 610M", false), card(1, k4090, "RTX 4090"), card(2, k5080, "RTX 5080")};
    Who w;
    w.viewerUuid = "gpu-ca3a3844-6cb5-2040-cebd-56c40b31a565", w.viewerPci = "0000:03:00.0";
    w.gameUuid = "gpu-4973ad92-05ea-8a00-f23d-b81b1b2d141a", w.gamePci = "0000:01:00.0";
    const netcard::Choice ch = netcard::candidates(withIgpu, w);
    CHECK(ch.cards.size() == 2 && ch.cards[0].gpu == 2 && ch.cards[1].gpu == 0 && ch.kind == Kind::Viewer);
    /* an AMD card is known by its address: the viewer on the Radeon, the game on the RTX 4090 */
    Who amd;
    amd.viewerPci = "0000:7a:00.0", amd.gamePci = "0000:01:00.0", amd.gameUuid = k4090;
    CHECK(netcard::isViewer(withIgpu[0], amd) && netcard::isGame(withIgpu[1], amd));
    const netcard::Choice ch2 = netcard::candidates(withIgpu, amd);
    CHECK(ch2.cards.size() == 1 && ch2.cards[0].gpu == 2 && ch2.kind == Kind::Secondary);   /* the idle RTX 5080 */
  }
  {   /* only the game's name is known (its own line names a card): as before, by name */
    Who w;
    w.viewerUuid = "gpu-ca3a3844-6cb5-2040-cebd-56c40b31a565", w.viewerPci = "0000:03:00.0";
    w.gameName = "RTX 4090";
    CHECK(netcard::isGame(two[0], w));
    CHECK(netcard::candidates(two, w).cards.size() == 1 && netcard::candidates(two, w).cards[0].gpu == 1);
    /* two cards of the same model: the name says nothing, and the viewer's own is never «the game's» */
    const std::vector<Card> twins = {card(0, "GPU-aaaaaaaa-0000-0000-0000-000000000000", "RTX 4090"), card(1, k4090, "RTX 4090")};
    Who t;
    t.viewerUuid = "gpu-4973ad92-05ea-8a00-f23d-b81b1b2d141a";
    t.gameName = "RTX 4090";
    CHECK(!netcard::isGame(twins[1], t));   /* the viewer's own */
    CHECK(netcard::isGame(twins[0], t));    /* the other twin may be the game's: it is left alone */
    CHECK(netcard::candidates(twins, t).cards.size() == 1 && netcard::candidates(twins, t).cards[0].gpu == 1);
    /* and once the game's UUID says it is the viewer's own twin, the other one is the secondary again */
    t.gameUuid = t.viewerUuid;
    CHECK(!netcard::isGame(twins[0], t));
    CHECK(netcard::candidates(twins, t).cards.size() == 1 && netcard::candidates(twins, t).cards[0].gpu == 0 &&
          netcard::candidates(twins, t).kind == Kind::Secondary);
  }
  std::printf("%s: %d checks, %d failed\n", g_failed ? "FAILED" : "PASS", g_checks, g_failed);
  return g_failed ? 1 : 0;
}
