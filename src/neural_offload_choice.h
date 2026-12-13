/* The card requested from the neural plugin, shared by the panel and the Vulkan layer. */
#pragma once

#include <optional>
#include <string>

#include "neural_plugin_ctl.h"

namespace neuraloffload {

constexpr size_t kConfigLimit = 64u << 10;   /* the layer's limit for neural.conf */

enum Mode { Auto = 0, GameCard = 1, RoundTrip = 2, SecondShows = 3 };
enum class ViewerHandoff { None, Automatic, Explicit, Waiting };
inline const char *word(Mode mode) {
  constexpr const char *names[] = {"auto", "game", "roundtrip", "second"};
  return names[mode];
}
/* The spellings understood by spatialhub-neural 0.5.11. */
inline Mode modeOf(const std::string &v) {
  if (v == "game" || v == "off" || v == "0") return GameCard;
  if (v == "roundtrip" || v == "round-trip" || v == "round_trip") return RoundTrip;
  if (v == "second" || v == "second-shows" || v == "shows") return SecondShows;
  return Auto;
}

/* The launcher supplies the display PCI address only when the viewer module is available. */
inline Mode automaticIn(const std::string &drawingPci, const std::string &displayPci) {
  return !drawingPci.empty() && !displayPci.empty() && drawingPci != displayPci ? SecondShows : Auto;
}

struct Selection {
  Mode mode;
  Mode inherited;   /* what removing [appid@monitor]'s offload line would select */
  bool own;         /* an explicit game choice, on all monitors or on this one */
};

inline Selection resolve(const std::string &text, const std::string &app, const std::string &monitor,
                         const std::string &storedMonitor, bool split) {
  const auto sections = neuralown::sections(text);
  const auto in = [&](const std::string &name) -> std::optional<Mode> {
    for (const auto &section : sections) {
      if (section.name != name) continue;
      for (auto it = section.lines.rbegin(); it != section.lines.rend(); ++it)
        if (it->first == "offload") return modeOf(it->second);
    }
    return std::nullopt;
  };

  Mode common = in("default").value_or(Auto);
  if (!monitor.empty()) {
    /* An explicit neural= in the monitor's offload file is authoritative. Its neural.conf
       mirror also supports older files and records an explicit auto over a manual [default]. */
    common = storedMonitor.empty() ? in("default@" + monitor).value_or(common) : modeOf(storedMonitor);
  }
  /* An inherited game-card preference predates the split layout. Let the plugin decide on the
     actual device. Explicit round trips, viewer placement and either kind of game override stand. */
  if (split && common == GameCard) common = Auto;
  if (app.empty()) return {common, common, false};
  const auto game = in(app);
  const Mode inherited = game.value_or(common);
  const auto local = monitor.empty() ? std::nullopt : in(app + "@" + monitor);
  return {local.value_or(inherited), inherited, game.has_value() || local.has_value()};
}

}  // namespace neuraloffload
