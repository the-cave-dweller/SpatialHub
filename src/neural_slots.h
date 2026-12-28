// Per-model appearance memory. Use a separate backend so these snapshots
// never appear as named profiles or replace the user's own files.
#pragma once
#include "neural_model.h"
#include "neural_profiles.h"
#include <type_traits>

namespace neuralslots {
using Lines = neuralown::Lines;
inline std::string component(const std::string &key) {
  // Distinguish a game's own section, the viewer, a display and a global default.
  std::string out = "s";
  unsigned bytes=0;
  for (unsigned char c : key) {
    if (bytes == 100) { out += "/s"; bytes=0; }
    ++bytes;
    out += "0123456789abcdef"[c >> 4];
    out += "0123456789abcdef"[c & 15];
  }
  return out;
}
inline std::string bank(bool viewer, const std::string &scope, const std::string &model) {
  return std::string("model-memory/") + (viewer ? "viewer/" : "games/") + component(scope) + "/" + component(model);
}
inline Lines appearance(Lines values) {
  values.erase(std::remove_if(values.begin(), values.end(), [](const auto &kv) {
    const auto &k = kv.first;
    return k=="model" || k=="placement" || k=="debug" || k=="enabled" || k=="neural_forge" ||
           k=="paused_game_route" || k=="offload" || k=="compare" || k.rfind("compare_",0)==0;
  }), values.end());
  return values;
}
template <class Settings>
inline bool remember(bool viewer, const std::string &scope, const Settings &s, std::string *why) {
  return neuralprofiles::save(bank(viewer,scope,neuralmodel::effectiveName(s.model)),"selected","values",appearance(look(s)),why);
}
inline bool restore(bool viewer, const std::string &scope, const std::string &name, Lines &values) {
  return neuralprofiles::load(bank(viewer,scope,name),"selected","values",&values);
}
template <class Settings>
inline bool select(bool viewer, const std::string &scope, const std::string &choice, Settings &s, Settings fresh, std::string *why) {
  const std::string target = neuralmodel::effectiveName(choice);
  if (target != neuralmodel::effectiveName(s.model)) {
    if (!remember(viewer,scope,s,why)) return false;
    Lines values;
    if (!restore(viewer,scope,target,values)) {
      // A new game's first visit to this tab inherits the matching global
      // preset when it exists. Never inherit settings from the other tab.
      if constexpr (std::is_same_v<Settings,neuralown::Settings>) {
        if (!scope.empty()) {
          const auto base=neuralown::read("");
          if (neuralmodel::effectiveName(base.model)==target) fresh=base;
          else restore(false,"",target,values);
        }
      } else {
        const auto base = neuralviewer::baseOf(scope);
        const auto parent = base != scope ? base : base.rfind("viewer:",0)==0 ? std::string("viewer") : std::string();
        if (!parent.empty()) {
          const auto defaults=neuralviewer::read(parent);
          if (neuralmodel::effectiveName(defaults.model)==target) fresh=defaults;
          else restore(true,parent,target,values);
        }
      }
    }
    if (values.empty()) values=look(fresh);
    // Only values present in a look are allowed to cross the tab boundary.
    const auto allowed = appearance(look(fresh));
    values.erase(std::remove_if(values.begin(),values.end(),[&](const auto &kv) {
      // Keep video reuse consistent across both fresh and previously saved models.
      if (viewer && kv.first == neuralviewer::kReuseEditsKey &&
          neuralviewer::baseOf(scope) == neuralviewer::kSections[neuralviewer::Video]) return true;
      return !neuralown::laterExtraKey(kv.first) &&
             std::none_of(allowed.begin(),allowed.end(),[&](const auto &a) { return a.first==kv.first; });
    }),values.end());
    take(s,values);
    if (s.compareModel==target) s.compareModel.clear();
  }
  s.model=choice;
  return true;
}
} // namespace neuralslots
