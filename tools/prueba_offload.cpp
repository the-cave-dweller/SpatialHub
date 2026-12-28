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

  {
    Choice before;
    before.neural = "second";
    before.set(kBeam, kOutput).set(kEffects, kOutput);
    auto other = withWeft(before, kOther);
    check(weftPlacement(other) == kOther && other[kAnalysis] == kOther && other[kCompose] == kOther, "both Weft stages move together");
    check(withWeft(other, kAuto) == before, "resetting Weft preserves the other stages and Neural");
    check(weftPlacement(other.set(kCompose, kOutput)) < 0, "an advanced split is not reported as automatic");
    const auto locked = viewerOnly();
    check(!locked.any(kOther) && !locked.any(kAuto) && before.neural == "second", "viewer shield is temporary and local");
    Card twin = small;
    twin.name = big.name;
    const std::vector<Card> twins{twin, big};
    check(cardLabel(twins, twin) != cardLabel(twins, big), "identical GPU names include the bus ID");
    check(cardLabel(two, small) == small.name && cardLabel(two, big) == big.name, "unique GPU names stay compact");
    check(gameDevice(twins, twin.pci, big.pci, big.name, big.pci) == twin.pci, "live PCI identifies identical cards");
    check(gameDevice(two, big.pci, small.pci, small.name, small.pci) == big.pci, "live game PCI wins over the outer window");
    check(gameDevice(two, "", big.pci, "Gamescope", small.pci) == big.pci, "an unknown window does not erase the game profile");
    check(gameDevice(two, "", "", big.name, small.pci) == big.pci, "device name is a fallback");
  }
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
  Load beamOn;
  beamOn.beam = beamOn.beamApplies = true;
  const Choice weftThere = Choice().set(kAnalysis, kOther), beamThere = Choice().set(kBeam, kOther);
  const Choice both = Choice().set(kAnalysis, kOther).set(kBeam, kOther);
  {
    const Plan nothing = plan(two, big.pci, big.pci, Choice{}, beamOn);
    check(nothing.second && nothing.card.pci == small.pci && !nothing.viewerMoves && !nothing.weftRemote && !nothing.warn && nothing.viewerPci == big.pci,
          "nothing chosen: a second card is there, and nothing moves (its x4 link keeps Automatic home)");
    const Plan weft = plan(two, big.pci, big.pci, weftThere, beamOn);
    check(weft.weftRemote && !weft.viewerMoves && weft.viewerPci == big.pci && weft.warn && weft.slow.pci == small.pci,
          "Weft: its analysis on the 5080, the viewer stays, and the 5080's x4 link is warned of");
    const Plan beam = plan(two, big.pci, big.pci, beamThere, beamOn);
    check(beam.viewerMoves && beam.viewerPci == small.pci && !beam.weftRemote && beam.warn, "ShaderBeam: the viewer whole on the 5080, warned of too");
    const Plan bothPlan = plan(two, big.pci, big.pci, both, beamOn);
    check(bothPlan.viewerMoves && !bothPlan.weftRemote, "both: with the viewer there Weft is there whole, nothing of it is sent");
    const Plan crt = plan(two, small.pci, small.pci, both, Load{});
    check(!crt.viewerMoves && crt.weftRemote && crt.card.pci == big.pci && crt.viewerPci == small.pci,
          "on the CRT (the 5080): ShaderBeam is not for it, and Weft's analysis goes to the 4090");
    check(crt.warn && crt.slow.pci == small.pci, "and it is warned of all the same: what crosses goes through the display card's own x4 link too");
    const Card wide{"0000:05:00.0", "RTX 5080", 5, 8, 32.0, true};
    const Plan fine = plan({big, wide}, big.pci, big.pci, both, beamOn);
    check(fine.viewerMoves && !fine.warn && fine.slow.pci.empty(), "with both links at x8 or more there is no warning");
    const Plan single = plan(one, big.pci, big.pci, both, beamOn);
    check(!single.second && !single.viewerMoves && !single.weftRemote && !single.warn && single.viewerPci == big.pci, "one card: nothing to choose, whatever was kept");
    const Plan across = plan(two, small.pci, big.pci, Choice{}, beamOn);
    check(across.second && across.already && !across.viewerMoves && !across.weftRemote && !across.weftCompose && !across.warn && across.viewerPci == big.pci,
          "the game drawn on the other card: Automatic leaves everything on the output card");
    const Plan unknown = plan(two, "", "", both, beamOn);
    check(!unknown.second && unknown.viewerPci.empty(), "the monitor's card not known: nothing is moved");
    /* (3.0.28) ShaderBeam chosen there while it is off moves nothing; the viewer's own row does */
    check(!plan(two, big.pci, big.pci, beamThere, Load{}).viewerMoves, "ShaderBeam chosen there but off: the viewer stays");
    check(plan(two, big.pci, big.pci, Choice().set(kViewer, kOther), Load{}).viewerMoves, "«Visor completo» moves it without ShaderBeam");
    const Plan whole = plan(two, big.pci, big.pci, Choice().set(kCompose, kOther), Load{});
    check(whole.weftCompose && !whole.weftRemote && !whole.viewerMoves && whole.decision[kAnalysis] == kOther && whole.decision.why[kAnalysis] == kWithCompose,
          "Weft whole on the 5080 carries its analysis with it");
  }

  /* ---- (3.0.28) the roles and Automatic ---- */
  {
    const Layout same = layoutOf(two, big.pci, big.pci), split = layoutOf(two, big.pci, small.pci);
    check(same.known && same.second && !same.split && same.output.pci == big.pci && same.other.pci == small.pci, "monitor on the render card: the other is the 5080");
    check(split.split && split.output.pci == small.pci && split.render.pci == big.pci && split.other.pci == big.pci,
          "monitor on the 5080, games on the 4090: the other card is the render card");
    check(!layoutOf(one, big.pci, big.pci).second && !layoutOf(two, big.pci, "").known, "one card, or the monitor's not known");
    Load l;   /* 3840x2160, 165 Hz, 60 real frames, x2 */
    const Decision one_way = decide(split, Choice{}, l);
    bool all = true;
    for (int s = 0; s < kStages; s++) all = all && one_way.at[s] == kOutput && one_way.automatic[s];
    check(all && !one_way.roundTrip && one_way.why[kViewer] == kOneWay && one_way.why[kCompose] == kOneWay, "render ≠ output: Automatic is one way, all on the output card");
    const Traffic base = trafficOf(split, one_way, l);
    check(near(base.framesToOutput, 60.0, 1e-9) && base.framesToOther == 0.0 && near(base.toOutput, 60.0 * pictureBytes(3840, 2160), 1.0),
          "and only the 60 real frames cross, once, to it: 2.0 GB/s");
    check(near(base.otherShare, 2.0e9 / upRate(big), 0.01) && base.otherShare < 0.1, "a small part of the 4090's x16 link going up");
    check(base.outputShare > 0.25 && base.outputShare < 0.32, "and about 29 % of the 5080's x4 link coming down");
    const Decision rt = decide(split, Choice().set(kCompose, kOther), l);
    check(rt.roundTrip && rt[kCompose] == kOther && !rt.automatic[kCompose], "a stage on the render card is a round trip");
    const Traffic rtT = trafficOf(split, rt, l);
    check(near(rtT.framesToOther, 60.0, 1e-9) && near(rtT.framesToOutput, 60.0 + 60.0, 1e-9), "Weft whole there: the frame goes back and the generated ones come again");

    /* monitor on the render card (today), the 5080 on x4: Automatic keeps it all home and says why */
    const Decision today = decide(same, Choice{}, l);
    check(today[kAnalysis] == kOutput && today.why[kAnalysis] == kNarrowLink && today[kCompose] == kOutput && today.why[kCompose] == kNarrowLink,
          "today: the 5080's x4 link keeps Weft on the 4090");
    check(today[kViewer] == kOutput && today.why[kViewer] == kPicturePerRefresh, "and the viewer stays: a picture per refresh would cross");
    /* the x8 board, the game's card saturated and the other idle */
    const Card big8{"0000:01:00.0", "RTX 4090", 4, 8, 16.0, true, 98}, small8{"0000:02:00.0", "RTX 5080", 5, 8, 32.0, true, 5};
    const Layout next = layoutOf({big8, small8}, big8.pci, big8.pci);
    Load q;
    q.w = 2560, q.h = 1440, q.fps = 60.0, q.mult = 4, q.mailbox = true;
    {
      Card game = big8, helper = small8;
      game.busy = 80; helper.width = 4; helper.gen = 4;
      auto route = [&](Load load) { return decide(layoutOf({game,helper},game.pci,game.pci),Choice{},load); };
      Load low{1920,1080,120,50,3}, high{3840,2160,165,60,6};
      check(route(low)[kCompose] == kOther && route(low)[kAnalysis] == kOther, "4.0 x4 can assist with 1080p when the timing and bus budgets fit");
      check(route(high)[kCompose] == kOutput && route(high)[kAnalysis] == kOther, "4K x6: only small motion data crosses when full frames cost too much");
      helper.gen = 5;
      check(route(q)[kCompose] == kOther, "5.0 x4 can handle this 1440p batch");
      helper.busy = 85;
      check(!route(low).roundTrip, "do not send to a busy helper");
      helper.busy = 5; helper.gen = 3;
      check(!route(low).roundTrip, "3.0 x4 is below the minimum");
      helper.gen = 0;
      check(!route(low).roundTrip, "unknown link is not a reason to start copying");
      helper.gen = 4;
      auto splitGpu = decide(layoutOf({game,helper},game.pci,helper.pci),Choice{},high);
      check(!splitGpu.roundTrip && splitGpu[kCompose] == kOutput && splitGpu[kAnalysis] == kOutput &&
            splitGpu[kViewer] == kOutput && splitGpu[kEffects] == kOutput, "split GPUs: the display card handles heavy stages without sending generated pictures back");
    }
    const Decision busy = decide(next, Choice{}, q);
    check(busy[kCompose] == kOther && busy.why[kCompose] == kFits && busy[kAnalysis] == kOther, "x8, the 4090 saturated, 1440p: Weft whole goes to the 5080");
    const Traffic wt = trafficOf(next, busy, q);
    check(near(wt.framesToOutput, 165.0 * 3.0 / 4.0, 1e-6) && near(wt.framesToOther, 60.0, 1e-9),
          "Mailbox x4: at most a frame per refresh comes back, the generated ones of it (124 a second), not the 180 composed");
    check(near(composedPerSecond(q), 180.0, 1e-9), "where the 4090 would compose 180 a second");
    Card idle4090 = big8;
    idle4090.busy = 40;
    check(decide(layoutOf({idle4090, small8}, big8.pci, big8.pci), Choice{}, q).why[kCompose] == kRenderIdle, "the 4090 not saturated: nothing to win");
    Card busy5080 = small8;
    busy5080.busy = 90;
    check(decide(layoutOf({big8, busy5080}, big8.pci, big8.pci), Choice{}, q).why[kCompose] == kOtherBusy, "the 5080 busy itself: it stays");
    Load k4 = q;
    k4.w = 3840, k4.h = 2160;
    check(decide(next, Choice{}, k4).why[kCompose] == kLinkFull, "4K at 165 Hz is too much for the 4.0 x8 link: it stays");
    check(decide(next, Choice{}, k4)[kAnalysis] == kOther, "but the analysis alone goes");
    /* the effects only go with the viewer, and ShaderBeam is where the viewer is */
    const Decision fx = decide(same, Choice().set(kEffects, kOther), l);
    check(fx[kEffects] == kOutput && fx.why[kEffects] == kNeedsViewer, "the effects chosen there without the viewer: they stay, saying why");
    const Decision viewer = decide(same, Choice().set(kViewer, kOther).set(kBeam, kOutput), l);
    bool with = true;
    for (int s = kAnalysis; s < kStages; s++) with = with && viewer.at[s] == kOther && viewer.why[s] == kWithViewer;
    check(with && viewer.roundTrip, "the viewer there takes every stage with it");
    const Traffic vt = trafficOf(same, viewer, l);
    check(near(vt.framesToOutput, 165.0, 1e-9) && near(vt.framesToOther, 60.0, 1e-9), "and a picture crosses back each refresh: 165 a second");
    check(vt.otherShare > 0.8, "which is more than 80 % of the 5080's x4 link");
    check(vt.otherShare8 < vt.otherShare * 0.55, "and about half with x8");
    const Traffic row = rowTraffic(same, kAnalysis, l);
    check(near(row.toOther, 60.0 * weftBytesOut(3840, 2160), 1.0) && near(row.toOutput, 60.0 * weftBytesBack(3840, 2160), 1.0) && row.framesToOther == 0.0,
          "the analysis row alone: luminance out and flow back, no frame");
    check(near(rowTraffic(same, kEffects, l).framesToOutput, 165.0, 1e-9), "the effects row: what the viewer costs, since they go with it");
    check(!trafficOf(layoutOf(one, big.pci, big.pci), viewer, l).any(), "one card: nothing crosses");
    check(near(generatedBackPerSecond(Load{}), 60.0, 1e-9) && generatedBackPerSecond([] { Load z; z.weft = false; return z; }()) == 0.0,
          "x2 at 60 sends back the 60 generated ones; without Weft, none");
  }

  /* ---- (3.0.28) which generated frames come back: one per refresh at most ---- */
  {
    const double r = 1.0 / 165.0;
    /* 60 real frames, x4: a slot every 4.17 ms, the real one at 12.5 ms. A 6.06 ms refresh takes one of each two */
    const std::vector<double> x4 = {0.0, 0.25 / 60.0, 0.5 / 60.0, 0.75 / 60.0};
    const std::vector<int> k4 = keptSlots(x4, r);
    check(k4 == std::vector<int>({0, 2}), "x4 at 60 on 165 Hz: of three generated frames, two come back, a refresh apart");
    /* x2: 8.3 ms apart, every one is shown */
    check(keptSlots({0.0, 0.5 / 60.0}, r) == std::vector<int>({0}), "x2 at 60: the generated frame is shown");
    /* x6 at 100: 1.67 ms apart, a refresh holds three of them */
    const std::vector<int> k6 = keptSlots({0.0, 1 / 600.0, 2 / 600.0, 3 / 600.0, 4 / 600.0, 5 / 600.0}, r);
    check(k6 == std::vector<int>({0, 4}), "x6 at 100 on 165 Hz: two of five, a refresh apart");
    check(keptSlots({0.0, 0.001, 0.002}, 0.0).size() == 2, "no refresh known: all of them");
    check(keptSlots({0.0, 1.0 / 180.0, 2.0 / 180.0}, r) == std::vector<int>({0, 1}), "x3 at 60: both generated frames, 5.6 ms apart, have a refresh each");
    check(keptSlots({0.0}, r).empty() && keptSlots({}, r).empty(), "a batch without generated frames: none");
  }

  /* ---- the card the games are drawn on («Tarjeta de render») ---- */
  check(drawingCard(two, "", big.pci) == big.pci, "nothing chosen: the card that shows the game");
  check(drawingCard(two, small.pci, big.pci) == small.pci, "the 5080 chosen with the monitor on the 4090: the games are drawn on the 5080");
  check(drawingCard(two, "0000:99:00.0", big.pci) == big.pci, "a card that is no longer there: the one that shows the game");
  check(drawingCard(two, own.pci, big.pci) == big.pci, "the processor's is not one to draw games on");
  check(drawingCard(one, small.pci, big.pci) == big.pci, "chosen on another computer, with one card here: the one there is");
  {
    /* drawn on the 5080, shown on the 4090: the viewer is on the opposite card as it is, and nothing else is moved */
    const Plan drawn = plan(two, drawingCard(two, small.pci, big.pci), big.pci, Choice{}, beamOn);
    check(drawn.second && drawn.already && drawn.card.pci == small.pci && !drawn.viewerMoves && !drawn.weftRemote && drawn.viewerPci == big.pci,
          "then the monitor's card does it all with nothing moved, and the other is the render card");
    /* and back: the monitor's card chosen again is the same as nothing chosen */
    const Plan back = plan(two, drawingCard(two, big.pci, big.pci), big.pci, weftThere, beamOn);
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
    const Plan weft = plan(next, big8.pci, big8.pci, both, beamOn);
    check(weft.viewerMoves && !weft.warn, "and nothing is warned of");
    check(opposite(next, big8.pci)->pci == small8.pci && opposite(next, small8.pci)->pci == big8.pci, "each one is the other's opposite, whatever their addresses become");
  }

  /* ---- what is kept, for each monitor ---- */
  check(of("SAM-7861-305a4634") == Choice{}, "nothing kept: all automatic");
  check(tell("SAM-7861-305a4634", weftThere) && of("SAM-7861-305a4634") == weftThere, "Weft's analysis on the Odyssey");
  check(of("CRT-0001-00000001-DP-7") == Choice{}, "and the CRT is not touched by it");
  check(tell("CRT-0001-00000001-DP-7", beamThere) && told().size() == 2 && of("SAM-7861-305a4634") == weftThere, "each monitor its own line");
  check(tell("SAM-7861-305a4634", Choice{}) && of("SAM-7861-305a4634") == Choice{} && told().size() == 2, "changed, not added");
  check(!tell("", both) && !tell("a b", both) && !tell("#x", both) && told().size() == 2, "a key that is not one is not kept");
  check(path().find("/.config/spatialhub/offload") != std::string::npos, "in the user's settings, not in the state");
  {
    Choice all;
    all.set(kViewer, kOutput).set(kAnalysis, kOther).set(kCompose, kOther).set(kEffects, kOutput).set(kBeam, kAuto), all.neural = "second";
    check(tell("SAM-7861-305a4634", all) && of("SAM-7861-305a4634") == all, "every row and the neural one, back as written");
    std::ofstream(path(), std::ios::app) << "OLD-0001-00000001 beam=si weft=no\nOLD-0002-00000002 beam=no weft=si neural=roundtrip\n";
    check(of("OLD-0001-00000001")[kBeam] == kOther && of("OLD-0001-00000001")[kAnalysis] == kAuto, "a line of before 3.0.28: beam=si is ShaderBeam on the other card");
    check(of("OLD-0002-00000002")[kAnalysis] == kOther && of("OLD-0002-00000002").neural == "roundtrip", "and weft=si its analysis there");
  }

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
