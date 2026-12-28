// Dependencies of FX modules running in the viewer. A producer executes
// once per input frame, before its first consumer. Never write the expanded
// list back to the profile: disabling a consumer removes its private work.
#pragma once
#include <algorithm>
#include <string>
#include <vector>

namespace fxmodules {
inline const char *producer(const std::string &effect) {
  if (effect == "lumenite_LSAO" || effect == "lumenite_LSGI" || effect == "lumenite_SSSR" ||
      effect == "lumenite_TRAA") return "lumenite_Kernel";
  if (effect == "lumenite_PocketAO") return "lumenite_PocketMV";
  return "";
}
inline bool supplies(const std::string &effect) {
  return effect == "lumenite_Kernel" || effect == "lumenite_PocketMV";
}
inline bool viewerModule(const std::string &effect) {
  return supplies(effect) || *producer(effect) || effect == "lumenite_AnamorphicBloom";
}

template<class Effect>
std::vector<Effect> ordered(const std::vector<Effect> &input) {
  std::vector<Effect> out;
  auto add = [&](const std::string &name) {
    const auto matches = [&](const auto &item) { return item.nombre == name; };
    if (std::any_of(out.begin(), out.end(), matches)) return;
    const auto authored = std::find_if(input.begin(), input.end(), matches);
    Effect provider;
    if (authored != input.end()) provider = *authored;
    provider.nombre = name;
    provider.activo = true;
    out.push_back(provider);
  };
  for (const auto &effect : input) {
    if (!effect.activo) continue;
    if (supplies(effect.nombre)) add(effect.nombre);
    else {
      if (const char *name = producer(effect.nombre); *name) add(name);
      out.push_back(effect);
    }
  }
  return out;
}

// Names are qualified by the FX compiler. Sharing an unqualified tDepth
// would accidentally join unrelated render targets from other effects.
template<class Texture>
bool compatible(const Texture &out, const Texture &in) {
  return !in.unique_name.empty() && out.unique_name == in.unique_name && out.semantic.empty() &&
         in.semantic.empty() && !in.render_target && !in.storage_access && out.type == in.type &&
         out.format == in.format && out.width == in.width && out.height == in.height &&
         out.depth == in.depth && out.levels == in.levels;
}
}  // namespace fxmodules
