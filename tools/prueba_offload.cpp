/* prueba_offload.cpp — the Offload section's arithmetic (src/offload.h), without a card and in a HOME of its own: which card
   is opposite to the one that draws, what each option moves, the warning of a narrow link and what is kept for each monitor

     g++ -std=c++17 -O1 -Isrc tools/prueba_offload.cpp src/util.cpp -o /tmp/prueba_offload && /tmp/prueba_offload */
#include "offload.h"

#include <cmath>
#include <unistd.h>

using namespace offload;

static int bad = 0;
static void check(bool ok, const char *what) {
  std::printf("%s %s\n", ok ? "ok  " : "BAD ", what);
  bad += !ok;
}
static bool near(double a, double b, double within) { return std::fabs(a - b) <= within; }

int main() {
  char dir[] = "/tmp/prueba_offload.XXXXXX";
  if (!mkdtemp(dir)) return 1;
  setenv("HOME", dir, 1), setenv("XDG_STATE_HOME", (std::string(dir) + "/state").c_str(), 1), unsetenv("XDG_CONFIG_HOME");

  /* Rodolfo's computer as read on 5 Dec: the RTX 4090 at PCIe 4.0 x16 with the Odyssey, the RTX 5080 at x4 with the CRT, and
     the processor's own card */
  const Card big{"0000:01:00.0", "RTX 4090", 4, 16, 16.0, true}, small{"0000:05:00.0", "RTX 5080", 4, 4, 16.0, true},
      own{"0000:10:00.0", "Radeon Graphics", 4, 16, 16.0, false};
  const std::vector<Card> two = {big, small, own}, one = {big, own};

  /* ---- the card opposite to the one that draws ---- */
  check(opposite(two, big.pci) && opposite(two, big.pci)->pci == small.pci, "the game on the 4090: the opposite card is the 5080");
  check(opposite(two, small.pci) && opposite(two, small.pci)->pci == big.pci, "the game on the 5080: the opposite card is the 4090");
  check(!opposite(one, big.pci), "one dedicated card: there is no opposite one (the processor's does not count)");
  check(!opposite(two, ""), "the drawing card not known: none");
  check(opposite(two, own.pci) && opposite(two, own.pci)->pci == big.pci, "drawn by the processor's: the dedicated one with most link");
  {
    const Card third{"0000:08:00.0", "RX 9070", 5, 8, 32.0, true};
    const std::vector<Card> three = {big, small, third};
    check(opposite(three, big.pci)->pci == third.pci, "three cards: of the other two, the one with most link (5.0 x8 over 4.0 x4)");
    const Card twin{"0000:03:00.0", "RTX 5080", 4, 4, 16.0, true};
    check(opposite({big, small, twin}, big.pci)->pci == twin.pci, "two alike: the lowest address, always the same one");
  }

  /* ---- the link ---- */
  check(narrow(small) && !narrow(big), "x4 is narrow, x16 is not");
  check(narrow(Card{"a", "b", 5, 4, 32.0, true}) && narrow(Card{"a", "b", 3, 1, 8.0, true}), "x4 of any generation, and x1");
  check(!narrow(Card{"a", "b", 4, 8, 16.0, true}) && !narrow(Card{"a", "b", 0, 0, 0.0, true}), "x8 is not, and a link not read is not said to be");
  check(linkText(small) == "PCIe 4.0 x4" && linkText(Card{"a", "b", 0, 8, 0.0, true}) == "PCIe x8" && linkText(Card{}).empty(), "how the link is written");
  check(measuredText(small) == "x4 · 16.0 GT/s" && measuredText(Card{}).empty(), "and what was read now");
  check(genOf(2.5) == 1 && genOf(5.0) == 2 && genOf(8.0) == 3 && genOf(16.0) == 4 && genOf(32.0) == 5 && genOf(64.0) == 6 && genOf(0.0) == 0,
        "the generation of each speed");
  /* weft.h's figures: one 3840x2160 RGBA8 frame, 33.2 MB, in 5.0 ms on PCIe 4.0 x4 and 1.2 ms on 4.0 x16 */
  check(near(pictureBytes(3840, 2160), 33177600.0, 1.0), "a 3840x2160 picture is 33.2 MB");
  check(near(crossingMs(pictureBytes(3840, 2160), small), 5.0, 0.1) && near(crossingMs(pictureBytes(3840, 2160), big), 1.24, 0.05),
        "it takes 5.0 ms on a 4.0 x4 link and 1.2 ms on a 4.0 x16 one");
  check(near(pictureCrossingMs(3840, 2160, small, big), 6.2, 0.1), "from the 5080 to the 4090: 6.2 ms, more than a refresh at 165 Hz");
  check(near(pictureLinkShare(3840, 2160, 165.0, small, big), 0.82, 0.02), "a picture for each of 165 refreshes is 82 % of the x4 link");
  check(crossingMs(1e6, Card{}) == 0.0 && pictureLinkShare(3840, 2160, 165.0, Card{}, big) == 0.0, "a link not known gives no figure");
  {
    int aw = 0, ah = 0;
    analysisSize(3840, 2160, &aw, &ah);
    check(aw == 960 && ah == 540, "Weft analyses a 3840x2160 frame at 960x540");
    analysisSize(1600, 1200, &aw, &ah);
    check(aw == 800 && ah == 600, "and a 1600x1200 one at 800x600");
    analysisSize(1920, 1080, &aw, &ah);
    check(aw == 960 && ah == 540, "and a 1920x1080 one at 960x540");
    check(near(weftBytesOut(3840, 2160), 1036800.0, 1.0) && near(weftBytesBack(3840, 2160), 4147200.0, 1.0), "1.0 MB of luminance out and 4.1 MB of flow back");
    const double ms = weftCrossingMs(3840, 2160, big, small);
    check(ms > 0.85 && ms < 1.05, "which is about 1 ms of crossings between the 4090 and the 5080, against 6.2 for a frame");
  }

  /* ---- what each option moves ---- */
  {
    const Plan nothing = plan(two, big.pci, big.pci, Choice{}, true);
    check(nothing.second && nothing.card.pci == small.pci && !nothing.viewerMoves && !nothing.weftRemote && !nothing.warn && nothing.viewerPci == big.pci,
          "nothing chosen: a second card is there, and nothing moves");
    const Plan weft = plan(two, big.pci, big.pci, Choice{false, true}, true);
    check(weft.weftRemote && !weft.viewerMoves && weft.viewerPci == big.pci && weft.warn && weft.slow.pci == small.pci,
          "Weft: its analysis on the 5080, the viewer stays, and the 5080's x4 link is warned of");
    const Plan beam = plan(two, big.pci, big.pci, Choice{true, false}, true);
    check(beam.viewerMoves && beam.viewerPci == small.pci && !beam.weftRemote && beam.warn, "ShaderBeam: the viewer whole on the 5080, warned of too");
    const Plan both = plan(two, big.pci, big.pci, Choice{true, true}, true);
    check(both.viewerMoves && !both.weftRemote, "both: with the viewer there Weft is there whole, nothing of it is sent");
    const Plan crt = plan(two, small.pci, small.pci, Choice{true, true}, false);
    check(!crt.viewerMoves && crt.weftRemote && crt.card.pci == big.pci && crt.viewerPci == small.pci,
          "on the CRT (the 5080): ShaderBeam is not for it, and Weft's analysis goes to the 4090");
    check(crt.warn && crt.slow.pci == small.pci, "and it is warned of all the same: what crosses goes through the display card's own x4 link too");
    const Card wide{"0000:05:00.0", "RTX 5080", 5, 8, 32.0, true};
    const Plan fine = plan({big, wide}, big.pci, big.pci, Choice{true, true}, true);
    check(fine.viewerMoves && !fine.warn && fine.slow.pci.empty(), "with both links at x8 or more there is no warning");
    const Plan single = plan(one, big.pci, big.pci, Choice{true, true}, true);
    check(!single.second && !single.viewerMoves && !single.weftRemote && !single.warn && single.viewerPci == big.pci, "one card: nothing to choose, whatever was kept");
    const Plan across = plan(two, small.pci, big.pci, Choice{true, true}, true);
    check(across.second && across.already && !across.viewerMoves && !across.weftRemote && !across.warn && across.viewerPci == big.pci,
          "the game drawn on the other card: the viewer is on the opposite one already and nothing is moved");
    const Plan unknown = plan(two, "", big.pci, Choice{true, true}, true);
    check(!unknown.second && unknown.viewerPci == big.pci, "the drawing card not known: nothing is moved");
  }

  /* ---- the card the games are drawn on («Tarjeta de render») ---- */
  check(drawingCard(two, "", big.pci) == big.pci, "nothing chosen: the card that shows the game");
  check(drawingCard(two, small.pci, big.pci) == small.pci, "the 5080 chosen with the monitor on the 4090: the games are drawn on the 5080");
  check(drawingCard(two, "0000:99:00.0", big.pci) == big.pci, "a card that is no longer there: the one that shows the game");
  check(drawingCard(two, own.pci, big.pci) == big.pci, "the processor's is not one to draw games on");
  check(drawingCard(one, small.pci, big.pci) == big.pci, "chosen on another computer, with one card here: the one there is");
  {
    /* drawn on the 5080, shown on the 4090: the viewer is on the opposite card as it is, and nothing else is moved */
    const Plan drawn = plan(two, drawingCard(two, small.pci, big.pci), big.pci, Choice{true, true}, true);
    check(drawn.second && drawn.already && drawn.card.pci == big.pci && !drawn.viewerMoves && !drawn.weftRemote && drawn.viewerPci == big.pci,
          "then the monitor's card is the opposite one: the weave, ShaderBeam and Weft are there without moving anything");
    /* and back: the monitor's card chosen again is the same as nothing chosen */
    const Plan back = plan(two, drawingCard(two, big.pci, big.pci), big.pci, Choice{false, true}, true);
    check(!back.already && back.weftRemote, "the monitor's card chosen again: as before, with what was chosen below it");
  }

  /* ---- the board Rodolfo is moving to: the RTX 5080 at PCIe 5.0 x8 and the RTX 4090, a 4.0 card, at 4.0 x8 ---- */
  {
    const Card big8{"0000:01:00.0", "RTX 4090", 4, 8, 16.0, true}, small8{"0000:02:00.0", "RTX 5080", 5, 8, 32.0, true};
    const std::vector<Card> next = {big8, small8};
    check(!narrow(big8) && !narrow(small8), "neither link is narrow there");
    check(near(crossingMs(pictureBytes(3840, 2160), big8), 2.48, 0.05) && near(crossingMs(pictureBytes(3840, 2160), small8), 1.24, 0.05),
          "a 3840x2160 picture takes 2.5 ms on the 4.0 x8 link and 1.2 ms on the 5.0 x8 one");
    check(near(pictureCrossingMs(3840, 2160, small8, big8), 3.72, 0.08), "so 3.7 ms from one card to the other, against 6.2 on today's links");
    check(near(pictureLinkShare(3840, 2160, 165.0, small8, big8), 0.41, 0.02), "and a picture for each of 165 refreshes is 41 % of the 4.0 x8 link");
    const double ms = weftCrossingMs(3840, 2160, big8, small8);
    check(ms > 0.5 && ms < 0.65, "Weft's luminance and flow cross in about 0.6 ms there, against 1.0 on today's links");
    const Plan weft = plan(next, big8.pci, big8.pci, Choice{true, true}, true);
    check(weft.viewerMoves && !weft.warn, "and nothing is warned of");
    check(opposite(next, big8.pci)->pci == small8.pci && opposite(next, small8.pci)->pci == big8.pci, "each one is the other's opposite, whatever their addresses become");
  }

  /* ---- what is kept, for each monitor ---- */
  check(of("SAM-7861-305a4634") == Choice{}, "nothing kept: both off");
  check(tell("SAM-7861-305a4634", Choice{false, true}) && of("SAM-7861-305a4634") == (Choice{false, true}), "Weft on the Odyssey");
  check(of("CRT-0001-00000001-DP-7") == Choice{}, "and the CRT is not touched by it");
  check(tell("CRT-0001-00000001-DP-7", Choice{true, false}) && told().size() == 2 && of("SAM-7861-305a4634") == (Choice{false, true}), "each monitor its own line");
  check(tell("SAM-7861-305a4634", Choice{}) && of("SAM-7861-305a4634") == Choice{} && told().size() == 2, "changed, not added");
  check(!tell("", Choice{true, true}) && !tell("a b", Choice{true, true}) && !tell("#x", Choice{true, true}) && told().size() == 2, "a key that is not one is not kept");
  check(path().find("/.config/spatialhub/offload") != std::string::npos, "in the user's settings, not in the state");

  /* ---- the link as /sys gives it ---- */
  {
    const std::string root = std::string(dir) + "/sys", card = root + "/0000:05:00.0";
    std::filesystem::create_directories(card);
    std::ofstream(card + "/current_link_width") << "4\n";
    std::ofstream(card + "/current_link_speed") << "16.0 GT/s PCIe\n";
    std::ofstream(card + "/max_link_width") << "16\n";
    std::ofstream(card + "/max_link_speed") << "32.0 GT/s PCIe\n";
    const Link l = readLink("0000:05:00.0", root);
    check(l.width == 4 && l.maxWidth == 16 && near(l.gts, 16.0, 1e-9) && near(l.maxGts, 32.0, 1e-9), "the 5080's link as /sys says it: x4 of x16, 16 of 32 GT/s");
    const Link none = readLink("0000:99:00.0", root);
    check(none.width == 0 && none.gts == 0.0, "a card that is not there reads as not known");
  }

  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  std::printf("%s\n", bad ? "FAILED" : "all right");
  return bad != 0;
}
