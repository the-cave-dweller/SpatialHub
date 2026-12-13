// CPU-only regression for the panel and the settings sent to spatialhub-neural. All files are temporary.
// c++ -std=c++17 -O2 tools/test_neural_offload_choice.cpp -o /tmp/test_neural_offload_choice && /tmp/test_neural_offload_choice
#include "../src/neural_offload.h"

#include <cstdio>
#include <filesystem>
#include <stdexcept>

static void check(bool ok, const char *message) {
  if (!ok) throw std::runtime_error(message);
}

int main() {
  char root[] = "/tmp/spatialhub-neural-choice.XXXXXX";
  if (!mkdtemp(root)) return 1;
  setenv("HOME", root, 1);
  setenv("XDG_CONFIG_HOME", (std::string(root) + "/.config").c_str(), 1);
  int result = 0;
  try {
    using namespace neuraloffload;
    const std::string screen = "TEST-ODYSSEY", app = "1091500";
    const std::string render = "0000:01:00.0", output = "0000:03:00.0";
    const bool split = automaticIn(render, output) == SecondShows;
    const auto live = parseNow("offload = second\noffload_now = second\noffload_home_pci = 0000:01:00.0\nfps = 101.2\n");
    check(live.sourceFps == 101.2 && viewerHandoff(live, true, output, output) == ViewerHandoff::Explicit,
          "the game's live source clock and confirmed handoff to the actual display GPU");
    check(viewerHandoff(live, true, render, output) == ViewerHandoff::Waiting &&
              viewerHandoff(live, true, render, render) == ViewerHandoff::Waiting &&
              viewerHandoff(live, true, output, "") == ViewerHandoff::Waiting, "a fallback, game or unknown output device cannot run an explicit pass");
    check(viewerHandoff(parseNow("offload = second\noffload_now = second\noffload_home_pci = unknown\n"), true, output, output) == ViewerHandoff::Waiting &&
              viewerHandoff({}, true, output, output) == ViewerHandoff::Waiting, "a stale handoff or unknown game PCI cannot silently become a regular viewer pass");
    check(viewerHandoff(parseNow("offload = auto\noffload_now = second\noffload_home_pci = 0000:01:00.0\n"), false, output, output) == ViewerHandoff::Automatic &&
              viewerHandoff({}, false, output, output) == ViewerHandoff::None, "Automatic keeps refresh priority and an independent viewer has no handoff");
    check(split && automaticIn(render, render) == Auto && automaticIn(render, "") == Auto && automaticIn("", output) == Auto,
          "a handoff requires two known, distinct cards");
    const auto choice = [&](const std::string &id, bool apart) {
      return read(id, screen, offload::of(screen, "").neural, apart);
    };
    const auto save = [&](const std::string &id, const std::string &mode) { check(write(id, screen, mode), "write the selected scope"); };
    check(choice(app, split).mode == Auto, "fresh settings use the plugin's Automatic");
    offload::Choice legacy;
    legacy.neural = "game";
    legacy.set(offload::kEffects, offload::kOther);
    check(offload::tell(screen, legacy), "historical monitor preference");
    check(choice("", split).mode == Auto && choice(app, split).mode == Auto && !choice(app, split).own, "panel and inheriting game both request auto");
    check(choice(app, false).mode == GameCard && offload::of(screen) == legacy, "a shared or unknown output preserves the preference without rewriting");

    const std::string mirror = "[default]\noffload = second\n[default@" + screen + "]\noffload = roundtrip\n"
                               "[default@CRT]\noffload = second\n[730390]\noffload = game\n[viewer:1091500]\noffload = game\n";
    check(neuralown::writeWhole(mirror), "seed distinct scopes");
    check(choice("", split).mode == Auto && choice(app, false).mode == GameCard, "explicit neural= wins over a conflicting monitor mirror");
    check(resolve(mirror, app, "CRT", "", split).mode == SecondShows && resolve(mirror, app, "", "", split).mode == SecondShows,
          "another monitor and the global default keep their own choices");
    check(choice("730390", split).mode == GameCard && choice("730390", split).own, "an explicit all-monitor game override wins");
    check(offload::tell(screen, offload::Choice{}), "remove the explicit monitor token");
    check(choice(app, split).mode == RoundTrip, "the monitor section supplies the choice without neural=");
    check(neuralown::writeWhole("[default@" + screen + "]\noffload = off # legacy spelling\n"), "legacy mirror alone");
    check(choice(app, split).mode == Auto && choice(app, false).mode == GameCard, "legacy mirror also follows the layout");

    check(neuralown::writeWhole(mirror + "[1091500]\noffload = game\n"), "explicit per-game force");
    save("", "auto");
    check(choice("", false).mode == Auto && choice(app, split).mode == GameCard && choice(app, split).own,
          "choosing Automatic shadows a manual global default and preserves the game's explicit force");
    check(choice(app, split).inherited == GameCard, "clearing the local game choice would restore its all-monitor force");
    save(app, "auto");
    check(choice(app, split).mode == Auto && choice(app, split).own, "a local Automatic overrides a forced game default");
    save(app, "");
    check(choice(app, split).mode == GameCard, "removing the local override reveals the game's own force");
    save(app, "second");
    check(std::string(word(choice(app, split).mode)) == "second", "forcing the viewer sends second, distinguishable from auto selecting the viewer");
    check(neuralown::writeWhole("[default]\noffload = game\n"), "historical global game force");
    check(choice(app, split).mode == Auto && choice(app, false).mode == GameCard, "only an inherited game mode changes with the topology");
    save(app, "game");
    check(choice(app, split).mode == GameCard && choice(app, split).inherited == Auto, "the game page can force the render card against inherited auto");
  } catch (const std::exception &e) {
    std::fprintf(stderr, "FAIL: %s\n", e.what());
    result = 1;
  }
  std::filesystem::remove_all(root);
  return result;
}
