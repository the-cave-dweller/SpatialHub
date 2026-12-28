// CPU-only check of Neural Forge's second card (src/launch_decision.h, nfSecondCard) and of what a layer's file says it can
// do (src/neural_forge_ctl.h, layerIn). Nothing of Neural Forge runs. With a path, it also prints what that layer has:
//   c++ -std=c++17 -O1 -Wall -Wextra -Isrc tools/test_nf_offload.cpp src/util.cpp -o /tmp/test_nf_offload && /tmp/test_nf_offload
//   /tmp/test_nf_offload ~/.local/share/neural-forge/lib/neural-forge/libneural_forge_layer.so
#include "../src/neural_forge_ctl.h"

#include <cstdio>
#include <stdexcept>

using namespace launchdecision;

namespace {
void require(bool ok, const std::string &message) {
  if (!ok) throw std::runtime_error(message);
}
// The sentences and names each layer carries, as read from Neural Forge's source and from the layer installed on 5 Dec 2026.
const char *const kMain460 = "NEURAL_FORGE_ENABLE NEURAL_FORGE_TARGET_EXE NEURAL_FORGE_SHM NEURAL_FORGE_OFFLOAD_GPU NEURAL_FORGE_OFFLOAD_STANDIN "
                             "second GPU: not used here: the model runs on the game's GPU after DLSS; the second GPU covers only before DLSS";
const char *const kGpu470 = "NEURAL_FORGE_ENABLE NEURAL_FORGE_TARGET_EXE NEURAL_FORGE_SHM NEURAL_FORGE_OFFLOAD_GPU NEURAL_FORGE_OFFLOAD_TRIAL "
                            "NEURAL_FORGE_OFFLOAD_PACING NEURAL_FORGE_OFFLOAD_MOTION second_gpu_presentpreupscale_exposure "
                            "second GPU: the model runs on  before and after DLSS, its edits applied one frame later";
// (3.5.6) 4.8's layer adds the hand-over of the finished frame to the viewer (test build test-gpu2-sink-171, PR #107)
const std::string kGpu480 = std::string(kGpu470) + " NEURAL_FORGE_SECOND_GPU_SINK";
const char *const kBefore42 = "NEURAL_FORGE_ENABLE NEURAL_FORGE_TARGET_EXE NEURAL_FORGE_SHM";

NfInput input(NfMode mode, NfPlacement placement, const NfLayer &layer, bool keep = false, Tri desktop = Tri::Unknown, bool gamescope = false) {
  NfInput in;
  in.mode = mode, in.placement = placement, in.layer = layer, in.keepOnSecond = keep, in.desktopOnSecond = desktop, in.insideGamescope = gamescope;
  return in;
}
void print(const char *path) {
  const NfLayer l = nfctl::layerIn(nfctl::fileText(path));
  std::printf("%s\n  known %d · second card %d · after DLSS too %d · trial %d · pacing %d · the second card shows the frame %d\n", path, l.known,
              l.offload, l.afterDlss, l.trial, l.pacing, l.secondPresent);
}
} // namespace

int main(int argc, char **argv) {
  try {
    // what each layer's file says
    const NfLayer newer = nfctl::layerIn(kGpu470), main460 = nfctl::layerIn(kMain460), old = nfctl::layerIn(kBefore42), none = nfctl::layerIn("ELF");
    require(newer.known && newer.offload && newer.afterDlss && newer.trial && newer.pacing && newer.secondPresent, "4.7.0: everything");
    require(!newer.sink, "4.7.0: no hand-over to the viewer");
    const NfLayer sink480 = nfctl::layerIn(kGpu480);
    require(sink480.known && sink480.offload && sink480.secondPresent && sink480.sink, "4.8: the finished frame to the viewer");
    require(!nfctl::layerIn("NEURAL_FORGE_TARGET_EXE NEURAL_FORGE_SECOND_GPU_SINK").sink, "the variable without the second card is not the sink");
    require(main460.known && main460.offload && !main460.afterDlss && !main460.trial && !main460.pacing && !main460.secondPresent,
            "main's 4.6.0: the second card before DLSS and on the finished frame, nothing else");
    require(old.known && !old.offload && !old.afterDlss && !old.trial && !old.secondPresent, "before 4.2.0: no second card");
    require(!none.known && !none.offload, "another file: not Neural Forge's layer");
    const NfLayer later = nfctl::layerIn("NEURAL_FORGE_TARGET_EXE NEURAL_FORGE_OFFLOAD_GPU NEURAL_FORGE_OFFLOAD_TRIAL second_gpu_present");
    require(later.afterDlss, "a layer with neither sentence about DLSS is taken for a newer one");
    const NfLayer unknown;   // its file was not found

    // nothing chosen is Automatic
    require(NfInput().mode == NfMode::Auto, "what comes without choosing");

    // Automatic: the second card only where Neural Forge compares the two
    for (const NfPlacement p : {NfPlacement::Auto, NfPlacement::BeforeDlss, NfPlacement::AfterDlss, NfPlacement::FinishedFrame}) {
      NfDecision d = nfSecondCard(input(NfMode::Auto, p, newer));
      require(d.offloadGpu && !d.trialOff && !d.secondPresent && (d.notes & kNfTrialMayReturn) && !(d.notes & kNfNoTrial),
              "Automatic with the trial: the card named, the trial left on");
      for (const NfLayer &l : {main460, old, unknown}) {
        d = nfSecondCard(input(NfMode::Auto, p, l));
        require(!d.offloadGpu && !d.trialOff && !d.secondPresent && d.applied == NfApplied::GameCard && d.notes == kNfNoTrial,
                "Automatic without the trial, or without knowing: the game's card, and it says so");
      }
      d = nfSecondCard(input(NfMode::GameCard, p, newer, true, Tri::Yes, true));
      require(!d.offloadGpu && !d.trialOff && !d.secondPresent && d.applied == NfApplied::GameCard && d.notes == 0, "the game's card: nothing");
    }
    require(nfSecondCard(input(NfMode::Auto, NfPlacement::Auto, newer)).applied == NfApplied::ByGame &&
                nfSecondCard(input(NfMode::Auto, NfPlacement::BeforeDlss, newer)).applied == NfApplied::EditLate &&
                nfSecondCard(input(NfMode::Auto, NfPlacement::AfterDlss, newer)).applied == NfApplied::EditLate &&
                nfSecondCard(input(NfMode::Auto, NfPlacement::FinishedFrame, newer)).applied == NfApplied::RoundTrip,
            "what crosses follows where the model acts");

    // the second card by hand: the variable always, as `nf_offload = 1` always did
    for (const NfLayer &l : {newer, main460, unknown}) {
      NfDecision d = nfSecondCard(input(NfMode::RoundTrip, NfPlacement::BeforeDlss, l));
      require(d.offloadGpu && !d.trialOff && !d.secondPresent && d.applied == NfApplied::EditLate, "round trip before DLSS: the edit a frame late");
      require(((d.notes & kNfTrialMayReturn) != 0) == (!l.known || l.trial), "the trial may bring it back only where there is one (or it is not known)");
      d = nfSecondCard(input(NfMode::RoundTrip, NfPlacement::FinishedFrame, l, true));
      require(d.offloadGpu && d.trialOff && d.applied == NfApplied::RoundTrip && !(d.notes & kNfTrialMayReturn), "kept there: the trial off");
    }
    NfDecision d = nfSecondCard(input(NfMode::RoundTrip, NfPlacement::AfterDlss, main460));
    require(d.offloadGpu && d.applied == NfApplied::GameCard && d.notes == kNfAfterDlssStays, "4.6.0 after DLSS: the model stays on the game's card");
    d = nfSecondCard(input(NfMode::RoundTrip, NfPlacement::AfterDlss, unknown));
    require(d.applied == NfApplied::EditLate, "a layer that is not known is not ruled out");
    d = nfSecondCard(input(NfMode::RoundTrip, NfPlacement::FinishedFrame, old));
    require(d.offloadGpu && d.applied == NfApplied::GameCard && d.notes == kNfNotInLayer, "a layer without a second card: said, and the variable does nothing");

    // the second card shows the frame
    d = nfSecondCard(input(NfMode::SecondShows, NfPlacement::FinishedFrame, newer, false, Tri::Yes));
    require(d.offloadGpu && d.secondPresent && !d.trialOff && d.applied == NfApplied::SecondShows && d.notes == 0, "it shows it: one crossing, no trial");
    d = nfSecondCard(input(NfMode::SecondShows, NfPlacement::FinishedFrame, newer, true, Tri::Unknown));
    require(d.applied == NfApplied::SecondShows && !d.trialOff, "not knowing where the desktop draws rules nothing out, and its trial is not touched");
    d = nfSecondCard(input(NfMode::SecondShows, NfPlacement::FinishedFrame, newer, false, Tri::No));
    require(d.offloadGpu && d.secondPresent && d.applied == NfApplied::RoundTrip && (d.notes & kNfDesktopOnOtherCard) && (d.notes & kNfTrialMayReturn),
            "the desktop on another card: Neural Forge goes on with the round trip");
    for (const NfPlacement p : {NfPlacement::Auto, NfPlacement::BeforeDlss, NfPlacement::AfterDlss}) {
      d = nfSecondCard(input(NfMode::SecondShows, p, newer, false, Tri::Yes));
      require(d.secondPresent && d.applied != NfApplied::SecondShows && (d.notes & kNfNeedsFinishedFrame), "it only shows the finished frame");
    }
    d = nfSecondCard(input(NfMode::SecondShows, NfPlacement::FinishedFrame, main460, false, Tri::Yes));
    require(d.offloadGpu && d.secondPresent && d.applied == NfApplied::RoundTrip && (d.notes & kNfNotInLayer), "a layer without that setting: the round trip");
    d = nfSecondCard(input(NfMode::SecondShows, NfPlacement::FinishedFrame, newer, false, Tri::Yes, true));
    require(d.applied == NfApplied::SecondShows && (d.notes & kNfGamescopeUnmeasured), "inside gamescope: not measured, and said");

    require(nfTrialOff("off") && nfTrialOff("OFF") && nfTrialOff("0") && nfTrialOff("false") && !nfTrialOff("on") && !nfTrialOff("1") && !nfTrialOff(""),
            "the trial's variable");
    require(nfPlacement(0) == NfPlacement::Auto && nfPlacement(1) == NfPlacement::BeforeDlss && nfPlacement(2) == NfPlacement::AfterDlss &&
                nfPlacement(3) == NfPlacement::FinishedFrame && nfPlacement(9) == NfPlacement::Auto, "placements");
    require(nfctl::secondPresentOn("1") && !nfctl::secondPresentOn("0") && !nfctl::secondPresentOn("") && std::string(nfctl::defaultOf("second_gpu_present")) == "0",
            "Neural Forge's own setting");

    for (int k = 1; k < argc; k++) print(argv[k]);
    std::puts("PASS neural forge second card");
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "FAIL: %s\n", e.what());
    return 1;
  }
}
