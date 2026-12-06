/* gpus.h — which graphics card is which, by PCI address («0000:03:00.0»). Two different questions that used to share the
   name pciPrincipal():
   - bootCard(): the card the firmware booted on (`boot_vga`). It is not always the compositor's card: for that,
     compositorcard::compositorCard() (compositor_card.h), which falls back to this. Defined in util.cpp.
   - displayCard3d(): the card that drives SpatialHub's display: the `pantalla` output from serve.conf or the hub's state,
     else the 3D monitor found by its EDID, else a monitor on trial, else the boot card. Defined in integraciones.cpp.
   Both return an empty string when nothing is known. preferencias.cpp still has its own threeDMonitorCard(); it should move
   here once that file is free. */
#pragma once

#include <string>

namespace gpus {
std::string bootCard();
std::string displayCard3d();
}  // namespace gpus
