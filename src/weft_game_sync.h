#pragma once

#include "desktop_sync.h"

namespace weftgamesync {
// Full batches and explicitly chosen display targets can both need
// an affordable neural pass. Selection of a batch is independent of this.
inline bool eligible(bool gameWeft, int multiplier, bool manual, bool fill, bool adaptive) {
  return gameWeft && multiplier >= 2 && (manual || fill || adaptive);
}

}  // namespace weftgamesync
