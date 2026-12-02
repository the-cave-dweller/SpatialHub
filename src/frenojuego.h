/* frenojuego.h — (v1.18) the brake of a game that loses full screen when the 3D comes in.
   MEASURED in Rodolfo's log of 27 Nov (Cyberpunk, 18:26:53-18:27:47 and 18:31:47-18:33:02): the viewer keeps the focus, the
   game minimises, on being taken out it comes back as a window (2554x1408) for 1.1 s and the service closed the 3D because
   «salio de pantalla completa», which does not count as a death: 4 s after the game went back to full screen it launched it
   again. Seven rounds in 54 s and another five later, with the game remaking its swapchain in each one.
   The rule: two such closings in a row on the same window, with sessions of less than 15 s, and the 3D is not launched by
   itself on that window for a minute; each further short closing, five minutes. A session that holds 15 s clears it, and a
   window that ceases to exist is forgotten (one that only leaves full screen keeps it: that is what the loop is about).
   Apart from the service so that it can be tested with a clock in hand: tools/prueba_freno.cpp */
#pragma once

#include <iterator>
#include <map>
#include <set>
#include <string>

struct FrenoJuego {
  static constexpr double kCorta = 15.0;      /* a session of less than this «closed as soon as it started» */
  static constexpr double kPrimera = 60.0;    /* the wait at the second short closing in a row */
  static constexpr double kDespues = 300.0;   /* and that of each further one */

  static constexpr double enterWait(bool fillsTheOutput, bool fromTheHub, bool shaderHub) {
    return !fillsTheOutput ? 4.0 : shaderHub ? 1.0 : fromTheHub ? 1.5 : 4.0;
  }

  static constexpr double missingWindowWait(bool shaderHub, bool regularDesktop, bool modeSettled) {
    return shaderHub || (regularDesktop && modeSettled) ? 0.15 : 1.5;
  }

  std::string cortasUuid;                 /* the window of the short closings being counted */
  int cortasSeguidas = 0;
  std::map<std::string, double> hasta;    /* per window: until when the 3D is not launched on it by itself */

  /* A session over `uuid` that lasted `duro` seconds was collected. `porPantallaCompleta`: it was closed because the
     window left full screen; `juego`: the window is a game's. Returns the wait just set on that window (0 if none) */
  double cierre(const std::string &uuid, double duro, bool porPantallaCompleta, bool juego, double now) {
    if (uuid.empty()) return 0.0;
    if (duro >= kCorta) {   /* it held: neither brake nor noted closings */
      if (cortasUuid == uuid) cortasUuid.clear(), cortasSeguidas = 0;
      hasta.erase(uuid);
      return 0.0;
    }
    if (!porPantallaCompleta || !juego) return 0.0;
    if (cortasUuid != uuid) cortasUuid = uuid, cortasSeguidas = 0;
    if (++cortasSeguidas < 2) return 0.0;
    const double espera = cortasSeguidas == 2 ? kPrimera : kDespues;
    hasta[uuid] = now + espera;
    return espera;
  }
  /* the 3D is not launched by itself on this window yet */
  bool frenada(const std::string &uuid, double now) const {
    const auto it = hasta.find(uuid);
    return it != hasta.end() && now < it->second;
  }
  /* `estan`: the windows that exist now, full screen or not */
  void podar(const std::set<std::string> &estan) {
    for (auto it = hasta.begin(); it != hasta.end();) it = estan.count(it->first) ? std::next(it) : hasta.erase(it);
    if (!cortasUuid.empty() && !estan.count(cortasUuid)) cortasUuid.clear(), cortasSeguidas = 0;
  }
};
