// The table of options that break each other (src/option_conflicts.h).
// g++ -std=c++20 -O1 -o /tmp/test_option_conflicts tools/test_option_conflicts.cpp && /tmp/test_option_conflicts
//
// Each pair blocks both ways with its own reason, context rules only count with their context, "needs" rules block only the
// dependent side, the anticheat and gamescope are never blocked, and a file with a conflicting pair keeps the side the runtime
// honoured and marks the other inactive.
#include "../src/option_conflicts.h"

#include <cstdio>
#include <cstring>
#include <set>
#include <string>

using namespace optconflict;

static int failures = 0;
static void check(bool ok, const std::string &what) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) failures++;
}
static State with(std::initializer_list<Opt> on) {
  State s;
  for (Opt o : on) s.set(o);
  return s;
}
static bool blocked(const State &s, Opt o, Opt by) {
  const Verdict v = check(s, o);
  return !v.allowed && v.by == by && v.reason && v.reason[0];
}

int main() {
  // nothing on: everything allowed
  const auto needsSomething = [](Opt o) {
    return o == kHeadMotion || o == kNeuralOurs || o == kOffViewer || o == kOffAnalysis || o == kOffCompose || o == kOffEffects || o == kOffBeam;
  };
  for (int k = 0; k < kCount; k++) check(check(State(), (Opt)k).allowed || needsSomething((Opt)k),
                                         std::string("empty state allows ") + nameOf((Opt)k));
  // the table itself: unique ids, a reason on every blocked side, names that go back and forth
  std::set<std::string> ids;
  for (const Rule &r : rules()) {
    check(ids.insert(r.id).second, std::string("unique id ") + r.id);
    check(r.whyA && r.whyA[0], std::string(r.id) + " has a reason for its first side");
    if (r.kind == kExcludes && r.b != kAnticheat && r.b != kOwnWsi) check(r.whyB && r.whyB[0], std::string(r.id) + " has a reason for its second side");
  }
  for (int k = 0; k < kCount; k++) check(named(nameOf((Opt)k)) == (Opt)k && labelOf((Opt)k)[0], std::string("name and label of ") + nameOf((Opt)k));

  // Weft and MAKO in one game, both ways
  check(blocked(with({kWeftModel}), kMakoFg, kWeftModel), "Weft blocks MAKO");
  check(blocked(with({kMakoFg}), kWeftModel, kMakoFg), "MAKO blocks Weft");
  check(std::strstr(check(with({kWeftModel}), kMakoFg).reason, "Weft") != nullptr, "MAKO's reason names Weft");

  // gamescope's HDR and MAKO: only inside gamescope
  check(check(with({kHdrGamescope}), kMakoFg).allowed, "HDR without gamescope does not block MAKO");
  check(blocked(with({kHdrGamescope, kGamescope}), kMakoFg, kHdrGamescope), "HDR inside gamescope blocks MAKO");
  check(blocked(with({kMakoFg, kGamescope}), kHdrGamescope, kMakoFg), "MAKO inside gamescope blocks HDR");
  check(blocked(with({kMakoFg, kGamescope}), kNeuralForge, kMakoFg), "MAKO inside gamescope blocks Neural Forge");
  check(check(with({kMakoFg}), kNeuralForge).allowed, "MAKO outside gamescope leaves Neural Forge alone");
  check(check(with({kMakoFg, kGamescope}), kGamescope).allowed, "gamescope itself is never blocked");

  // (3.0.6) the game's own ENABLE_GAMESCOPE_WSI=1 keeps MAKO out inside gamescope only, and is never itself blocked
  check(blocked(with({kOwnWsi, kGamescope}), kMakoFg, kOwnWsi), "the game's own WSI blocks MAKO inside gamescope");
  check(check(with({kOwnWsi}), kMakoFg).allowed, "the game's own WSI leaves MAKO alone outside gamescope");
  check(check(with({kMakoFg, kGamescope}), kOwnWsi).allowed, "the game's own WSI is never blocked");
  {
    State s = with({kOwnWsi, kGamescope, kMakoFg, kHdrGamescope, kNeuralForge});
    const std::vector<Clash> c = resolve(s);
    check(c.size() == 1 && c[0].inactive == kMakoFg && c[0].kept == kOwnWsi, "own WSI makes MAKO inactive, and only MAKO");
    check(s[kHdrGamescope] && s[kNeuralForge], "with MAKO out, HDR and Neural Forge stay (no Xwayland)");
  }
  // (3.0.6) lsfg-vk by hand and MAKO's layer: the line adds DISABLE_LSFGVK=1, MAKO stays
  check(blocked(with({kOwnLsfgVk}), kMakoLoaded, kOwnLsfgVk), "lsfg-vk by hand blocks MAKO's layer");
  check(check(with({kMakoLoaded}), kOwnLsfgVk).allowed, "lsfg-vk by hand is never blocked");
  {
    State s = with({kOwnLsfgVk, kMakoLoaded});
    const std::vector<Clash> c = resolve(s);
    check(c.size() == 1 && c[0].inactive == kOwnLsfgVk && c[0].kept == kMakoLoaded && c[0].rule->whyA[0], "a file with both: lsfg-vk inactive, with its reason");
  }
  // (3.0.6) the old `juego_tarjeta` is overridden by «Tarjeta de render», which is always in force
  {
    State s = with({kLegacyCard, kRenderCard});
    const std::vector<Clash> c = resolve(s);
    check(c.size() == 1 && c[0].inactive == kLegacyCard && c[0].kept == kRenderCard && !s[kLegacyCard], "the old card is inactive");
    check(!check(with({kRenderCard}), kLegacyCard).allowed && check(with({kLegacyCard}), kRenderCard).allowed, "only the old card is held");
  }

  // FIFO by «Pantalla» and LSFG
  check(blocked(with({kLsfg, kMakoFg}), kFpsDisplay, kLsfg), "LSFG blocks «Pantalla»");
  check(blocked(with({kFpsDisplay}), kLsfg, kFpsDisplay), "«Pantalla» blocks LSFG");
  check(check(with({kFpsDisplay}), kMakoFg).allowed, "«Pantalla» leaves MAKO FG alone");

  // our neural rendering: the layer, and never with an anticheat (which is said first)
  check(blocked(State(), kNeuralOurs, kAnticheat) == false && blocked(State(), kNeuralOurs, kOwnLayer), "ours needs the layer");
  check(check(with({kOwnLayer}), kNeuralOurs).allowed, "ours with the layer");
  check(blocked(with({kOwnLayer, kAnticheat}), kNeuralOurs, kAnticheat), "anticheat blocks ours");
  check(blocked(with({kAnticheat}), kNeuralOurs, kAnticheat), "anticheat is said before the layer");
  check(check(with({kNeuralOurs}), kAnticheat).allowed && check(with({kNeuralOurs}), kOwnLayer).allowed, "neither the anticheat nor the layer switch is held");

  // the round trip and what it does not carry
  for (Opt o : {kExtraPasses, kCompareModel, kFaces}) {
    check(blocked(with({o}), kRoundTrip, o), std::string(nameOf(o)) + " blocks the round trip");
    check(blocked(with({kRoundTrip}), o, kRoundTrip), std::string("the round trip blocks ") + nameOf(o));
  }

  // ShaderBeam and Mailbox
  check(blocked(with({kBeamMultiRefresh}), kWeftMailbox, kBeamMultiRefresh), "beam blocks Mailbox");
  check(blocked(with({kWeftMailbox}), kBeamMultiRefresh, kWeftMailbox), "Mailbox blocks the beam");

  // Full 3D head motion needs tracking, and tracking can always be turned off
  check(blocked(State(), kHeadMotion, kHeadTracking), "head motion needs tracking");
  check(check(with({kHeadTracking}), kHeadMotion).allowed, "head motion with tracking");
  check(check(with({kHeadMotion}), kHeadTracking).allowed, "tracking is never held");

  // legacy mode wins over the weave's numbers, and is never held by them
  check(blocked(with({kLegacy}), kWeaveTuning, kLegacy), "legacy holds the weave's numbers");
  check(check(with({kWeaveTuning}), kLegacy).allowed, "and the numbers never hold legacy");
  {
    State s = with({kLegacy, kWeaveTuning});
    const std::vector<Clash> c = resolve(s);
    check(c.size() == 1 && c[0].rule->kind == kOverrides && s[kLegacy] && !s[kWeaveTuning], "legacy in a file: the numbers are inactive, no notice");
  }

  // a file with conflicting pairs
  {
    State s = with({kWeftModel, kMakoFg, kLsfg, kFpsDisplay, kGamescope, kHdrGamescope});
    const std::vector<Clash> c = resolve(s);
    check(c.size() == 1 && c[0].kept == kWeftModel && c[0].inactive == kMakoFg, "Weft and MAKO in a file: Weft stays, MAKO inactive");
    check(!s[kMakoFg] && !s[kLsfg] && s[kFpsDisplay] && s[kHdrGamescope], "MAKO inactive takes LSFG with it, so «Pantalla» and HDR stay");
  }
  {
    State s = with({kMakoFg, kLsfg, kFpsDisplay, kGamescope, kHdrGamescope, kNeuralForge});
    const std::vector<Clash> c = resolve(s);
    check(c.size() == 3 && s[kMakoFg] && !s[kHdrGamescope] && !s[kNeuralForge] && !s[kFpsDisplay], "MAKO in gamescope stays; HDR, Neural Forge and «Pantalla» inactive");
  }
  {
    State s = with({kRoundTrip, kExtraPasses, kFaces});
    const std::vector<Clash> c = resolve(s);
    check(c.size() == 1 && c[0].inactive == kRoundTrip && s[kExtraPasses] && s[kFaces], "round trip with passes in a file: the round trip is inactive");
  }
  {
    State s = with({kNeuralOurs, kAnticheat});
    const std::vector<Clash> c = resolve(s);
    check(c.size() == 1 && c[0].inactive == kNeuralOurs && s[kAnticheat], "anticheat never goes inactive");
  }
  {
    State s = with({kHeadMotion});
    const std::vector<Clash> c = resolve(s);
    check(c.size() == 1 && c[0].rule->kind == kNeeds && !s[kHeadMotion], "head motion without tracking: inactive (a need, no notice)");
  }
  {
    State s = with({kBeamMultiRefresh, kWeftMailbox});
    resolve(s);
    check(s[kBeamMultiRefresh] && !s[kWeftMailbox], "beam and Mailbox in a file: the beam stays, as the viewer did");
  }
  {
    State s = with({kWeftModel, kHdrGamescope, kGamescope, kOwnLayer, kNeuralOurs, kHeadTracking, kHeadMotion});
    check(resolve(s).empty(), "a clean file has no clashes");
  }

  // (3.0.26) Ajustes › Offload
  for (Opt o : {kOffViewer, kOffAnalysis, kOffCompose, kOffEffects, kOffBeam})
    check(blocked(State(), o, kSecondCard) && check(with({kSecondCard, kOffViewer}), o).allowed,
          std::string(nameOf(o)) + " needs a second card, and only that (with the viewer there)");
  check(check(with({kOffViewer}), kSecondCard).allowed, "the second card is never held");
  check(blocked(with({kSecondCard, kBeamMultiRefresh}), kOffCompose, kBeamMultiRefresh), "ShaderBeam's refreshes block Weft whole on the other card");
  check(blocked(with({kSecondCard, kOffCompose}), kBeamMultiRefresh, kOffCompose), "and Weft whole there blocks them");
  check(check(with({kSecondCard, kBeamMultiRefresh}), kOffAnalysis).allowed, "Weft's analysis alone there goes with ShaderBeam (it waits as it did)");
  check(blocked(with({kSecondCard}), kOffEffects, kOffViewer), "the effects there need the viewer there");
  check(blocked(with({kSecondCard, kOffViewer}), kBeamOutput, kOffViewer), "ShaderBeam kept on the output card is blocked with the viewer away");
  check(blocked(with({kSecondCard, kBeamOutput}), kOffViewer, kBeamOutput), "and the viewer cannot go while ShaderBeam is kept here");
  {
    State s = with({kOffCompose, kOffEffects, kOffViewer});   /* a file from another computer, with one card here */
    const std::vector<Clash> c = resolve(s);
    check(!s[kOffCompose] && !s[kOffEffects] && !s[kOffViewer] && c.size() == 3, "one card: every stage on the other card is inactive");
  }
  {
    State s = with({kSecondCard, kOffViewer, kBeamOutput});
    resolve(s);
    check(s[kOffViewer] && !s[kBeamOutput], "the viewer away and ShaderBeam kept here in a file: the viewer's choice stays");
  }
  std::printf("%s\n", failures ? "FAILED" : "all right");
  return failures ? 1 : 0;
}
