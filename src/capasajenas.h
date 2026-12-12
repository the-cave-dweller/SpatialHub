/* capasajenas.h — what other Vulkan layers draw on top of the game (v1.15): vkDaedalus's menu, its HUD and MangoHud.
   MAKO, the frame generation, draws nothing.

   Rodolfo: «Voy a usar el frame generation de MAKO en vkdaedalus, checa que no te de problemas y procura que no
   choquen los overlay, que solo uno esté al frente a la vez»; and, when asked which: vkDaedalus's menu against the pill,
   a single FPS counter, and whatever the other layers draw flat in 3D.

   They draw on the finished frame, after the game's HUD, so the HUD mask (OdysseyVK's layer) does not see them and in 3D
   they would take the depth of the scene. Here they are watched from the outside, without touching them:
     - vkDaedalus's menu (End): while it is open, its input hook (the one vkdaedalus-run preloads, in a Wine game) writes
       the process that has it open to $XDG_RUNTIME_DIR/vkdaedalus-input-<dev>-<ino> (8 bytes: the process start time
       << 32 | its pid) to hold back the input of the whole prefix, and deletes it on closing. It counts as open if that
       process is still alive with that same start time (what vkDaedalus itself checks). The menu fills the screen, with
       a dark veil;
     - vkDaedalus's HUD: its library loaded in the game and `hud = true` in ~/.config/vkdaedalus/settings.conf; it goes
       at the top left;
     - MangoHud: its library loaded in the game, unless `no_display` is in MANGOHUD_CONFIG; it goes where its `position`
       says (top left by default). */
#ifndef ODYSSEY_CAPASAJENAS_H
#define ODYSSEY_CAPASAJENAS_H

#include <sys/types.h>

#include <string>
#include <vector>

#include "launch_decision.h"

namespace ajenas {

/* a piece of the image, from 0 to 1 (x to the right, y down) */
struct Zona {
  float x0, y0, x1, y1;
};

struct Estado {
  bool menuVkd = false;    /* vkDaedalus's menu, open */
  bool hudVkd = false;     /* vkDaedalus's HUD in view */
  bool fpsVkd = false;     /*   and with the FPS in it */
  bool mangohud = false;   /* MangoHud in view (it shows the FPS) */
  bool mako = false;       /* (v1.18) MAKO's layer (the frame generation) loaded in the game */
  std::string exe;         /* (v1.18) the game's executable («Raji-Win64-Shipping.exe»), for its MAKO profile */
  std::string fgHost;      /* (v1.18) its MAKO_FG_HOST (the MAKO generator it was given), or empty */
  /* (2.6.17) what it was launched with, from its environment (launch_decision.h): inside gamescope or not, through gamescope's
     WSI layer or its Xwayland, with MAKO or without, with Neural Forge. It holds until the game exits */
  launchdecision::Launched launched;
  /* (3.2.18) for a frame generation chosen with the game open (fg_next_launch.h): the game's own process (0 = not found yet) and
     when it started (clock ticks since boot, /proc/PID/stat), how many bits it is (32, 64; 0 = not known) and whether its
     gamescope was started with `--hdr-enabled` */
  pid_t game = 0;
  long long gameStart = 0;
  int bits = 0;
  bool gamescopeHdr = false;
  std::vector<Zona> planas;   /* what goes to the screen plane: everything with the menu; the corner of each HUD */
  bool hayFpsAjeno() const { return mangohud || fpsVkd; }
  bool operator==(const Estado &o) const {
    return menuVkd == o.menuVkd && hudVkd == o.hudVkd && fpsVkd == o.fpsVkd && mangohud == o.mangohud && mako == o.mako &&
           exe == o.exe && fgHost == o.fgHost && launched.known == o.launched.known && launched.insideGamescope == o.launched.insideGamescope &&
           launched.path == o.launched.path && launched.makoOut == o.launched.makoOut && launched.neuralForge == o.launched.neuralForge &&
           launched.effectsInGame == o.launched.effectsInGame && game == o.game && gameStart == o.gameStart && bits == o.bits &&
           gamescopeHdr == o.gamescopeHdr;
  }
};

/* the current state for the game `pid` (0 = unknown: only vkDaedalus's menu). The menu is checked every time (a few
   files in $XDG_RUNTIME_DIR); the game's libraries and the settings, every 3 s or when the pid changes */
Estado mirar(pid_t pid);

/* (v1.27) the process of the game in that window: the same one, or the one inside if it is a gamescope window (the one
   `mirar` looks at). The layer's frame counter carries the game's pid, not gamescope's */
pid_t juegoDeLaVentana(pid_t ventana);

}  // namespace ajenas

#endif
