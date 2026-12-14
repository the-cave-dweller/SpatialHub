/* Windows stub for M1 of docs/PORT-WINDOWS.md: compositor_card.h asks which card KWin composites on. Windows' compositor (DWM)
   has no such question for the viewer, which follows the monitor's adapter (its LUID): the card is unknown here. */
#include "compositor_card.h"

namespace compositorcard {
Card compositorCard() { return {}; }
}  // namespace compositorcard
