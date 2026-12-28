#pragma once

#include "fg_defaults.h"

namespace fgmenu {

// Games need the MAKO layer and at least one provider. Video can use
// the standalone host, but cannot use the game's Lossless Scaling DLL.
struct Choices {
  bool layer, host, lossless;
  bool games() const { return layer && (host || lossless); }
  bool selector(bool video) const { return video ? host : games(); }

  // Project stale game defaults into the controls without enabling a new
  // generator. Only an explicit edit will write the replacement choice.
  fgdefaults::Scope gameDefaults(fgdefaults::Scope d) const {
    if (!games() && !fgdefaults::weftModel(d.model)) {
      d.model = fgdefaults::Model::Weft;
      d.on = false;
    }
    return d;
  }
};

}  // namespace fgmenu
